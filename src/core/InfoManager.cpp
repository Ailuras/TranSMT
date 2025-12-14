#include "core/InfoManager.h"
#include "utils/Logger.h"
#include "utils/Parser.h"
#include <iostream>
#include <algorithm>

namespace regsplit {

// --- SMTVar ---
std::string SMTVar::get_smt2() const {
    return "(declare-fun " + name + " () " + type + ")";
}

// --- SMTClause ---
std::string SMTClause::get_smt2() const {
    if (!expr_tree) return "";
    return "(assert " + expr_tree->toString() + ")";
}

// --- SMTLemma ---
std::string SMTLemma::get_smt2() const {
    if (!expr_tree) return "";
    return "(assert " + expr_tree->toString() + ")";
}

// --- InfoManager ---
InfoManager::InfoManager(bool no_expand_union) {
    // Initialize processors if any
}

InfoManager::~InfoManager() = default;

void InfoManager::process_line(const std::string& line) {
    // Tokenize and Parse
    // Note: line might contain comments or partials.
    // Assuming simple line-based structure for now matching Python logic.
    std::string trimmed = line; 
    // Remove comments
    size_t comment_pos = trimmed.find(';');
    if (comment_pos != std::string::npos) {
        trimmed = trimmed.substr(0, comment_pos);
    }
    // Trim whitespace
    // ... (skip for brevity, Parser handles tokenizing)
    
    if (trimmed.empty()) {
        if (!line.empty()) {
            // It might be a comment line or empty line, just preserve in preamble if needed?
            // Python: appends to preamble if not declare/assert
            // Actually Python logic is: if valid command -> process, else -> preamble/postamble
        }
        return;
    }

    if (trimmed.find("(declare-fun") != std::string::npos) {
        ExprPtr expr = Parser::parse(trimmed);
        if (expr) parse_declare(expr);
    } else if (trimmed.find("(assert") != std::string::npos) {
        ExprPtr expr = Parser::parse(trimmed);
        if (expr) {
            parse_assert(expr);
        }
    } else if (trimmed.find("(check-sat)") != std::string::npos || 
               trimmed.find("(get-model)") != std::string::npos) {
        postamble.push_back(line);
    } else {
        preamble.push_back(line);
    }
}

void InfoManager::parse_declare(ExprPtr expr) {
    // (declare-fun name () type)
    // List: [declare-fun, name, [], type]
    auto list = expr->as<ListExpr>();
    if (!list || list->elements.size() < 4) return;
    
    auto nameAtom = list->elements[1]->as<AtomExpr>();
    auto typeAtom = list->elements[3]->as<AtomExpr>();
    
    if (nameAtom && typeAtom) {
        SMTVar var;
        var.name = nameAtom->value;
        var.type = typeAtom->value;
        var.index = vars.size();
        // Initialize allow set (Python: printable ascii)
        for (char c = 32; c < 127; ++c) {
            var.allow.insert(c);
        }
        vars.push_back(var);
        var_map[var.name] = var.index;
        LOG_D3("Declared var: ", var.name, " type: ", var.type);
    }
}

void InfoManager::parse_assert(ExprPtr expr) {
    // (assert body)
    auto list = expr->as<ListExpr>();
    if (!list || list->elements.size() < 2) return;
    
    ExprPtr body = list->elements[1];
    
    SMTClause clause;
    clause.index = clauses.size();
    clause.expr_tree = body;
    clause.type = "assert";
    
    clauses.push_back(clause);
    
    // Extract literals
    extract_literals(body, clause.index);
}

void InfoManager::extract_literals(ExprPtr expr, int clause_index) {
    if (!expr) return;
    
    // Check if expr is a literal candidate
    // Python logic: SMTLit._determine_type(expr) checks op code
    // ops: str.in_re, =, str.len, etc.
    // If it is a leaf (bool var), it is also a literal? 
    // Python parser converts leaf to SMTLit? No.
    // Boolean structure is handled in BoolProcessor.
    // InfoManager extracts "atoms" of interest (string constraints).
    
    if (expr->type() == ExprType::List) {
        auto list = expr->as<ListExpr>();
        if (list->elements.empty()) return;
        
        auto opExpr = list->elements[0]->as<AtomExpr>();
        if (!opExpr) return; // Should be atom op
        std::string op = opExpr->value;
        LOG_D4("Visiting Op: ", op); // Debug
        
        bool is_lit = false;
        std::string type = "";
        
        if (op == "str.in.re" || op == "str.in_re") {
            is_lit = true; type = "string";
        } else if (op == "=") {
            // Check if operands are strings.
            // Simplified check: if any child is str.++ or a known string var.
            // Or just check if arguments look like string expressions.
            bool has_string_op = false;
            for (size_t i = 1; i < list->elements.size(); ++i) {
                auto childList = list->elements[i]->as<ListExpr>();
                if (childList && !childList->elements.empty()) {
                    auto childOp = childList->elements[0]->as<AtomExpr>();
                    if (childOp && (childOp->value == "str.++" || childOp->value == "str.replace" || childOp->value == "str.at")) {
                        has_string_op = true;
                        break;
                    }
                }
                auto childAtom = list->elements[i]->as<AtomExpr>();
                if (childAtom) {
                    if (childAtom->value.size() >= 2 && childAtom->value.front() == '"') {
                        // String constant
                        has_string_op = true;
                        break;
                    }
                    if (var_map.count(childAtom->value)) {
                         if (vars[var_map[childAtom->value]].type == "String") {
                             has_string_op = true;
                             break;
                         }
                    }
                }
            }
            
            if (has_string_op) {
                is_lit = true; 
                type = "string";
            }
        }
        
        if (is_lit) {
            SMTLit lit;
            lit.expr = expr;
            lit.type = type;
            lit.origin = true;
            lit.clause_indices.push_back(clause_index);
            add_literal(lit);
            return; // Don't descend into literal? Python stops at literal level.
        }
        
        // Recurse
        for (size_t i = 1; i < list->elements.size(); ++i) {
            extract_literals(list->elements[i], clause_index);
        }
    }
}

int InfoManager::add_literal(SMTLit lit) {
    // De-duplication logic would go here
    // For now simple add
    lit.index = literals.size();
    literals.push_back(lit);
    LOG_D2("Added literal ", lit.index, " type: ", lit.type);
    return lit.index;
}

SMTVar* InfoManager::get_var(const std::string& name) {
    if (var_map.find(name) != var_map.end()) {
        return &vars[var_map[name]];
    }
    return nullptr;
}

void InfoManager::update_info() {
    // Post-processing after reading file
    // e.g. linking vars to literals
}

int InfoManager::add_lemma(SMTLemma lemma) {
    lemma.index = lemmas.size();
    lemmas.push_back(lemma);
    return lemma.index;
}

int InfoManager::add_tmp_var(SMTVar var) {
    var.index = tmp_vars.size();
    tmp_vars.push_back(var);
    tmp_var_map[var.name] = var.index;
    return var.index;
}

SMTLit* InfoManager::find_literal(const SMTLit& lit) {
    // TODO: Implement deep comparison of expr
    return nullptr;
}

} // namespace regsplit
