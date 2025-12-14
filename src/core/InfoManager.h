#pragma once

#include <vector>
#include <map>
#include <string>
#include <memory>
#include <set>
#include "core/Expression.h"

namespace regsplit {

// Forward declarations if needed
class RewriteProcessor; 

struct SMTVar {
    int index;
    std::string name;
    std::string type;
    std::set<char> allow;
    std::vector<int> lit_indices;
    bool used = false;
    // Assuming original_line needed for comments?
    
    std::string get_smt2() const; // Helper to generate smt2 decl
};

struct SMTClause {
    int index;
    ExprPtr expr_tree;
    std::string type; // "assert" etc
    
    std::string get_smt2() const;
};

struct SMTLit {
    int index;
    ExprPtr expr;
    std::string type; // "string", "arith", "bool"
    // pure/unit status
    std::string pure; // "true", "false", or empty
    std::string unit; // "true", "false", or empty
    bool origin = false;

    std::vector<int> clause_indices;
    std::vector<int> lemma_indices;
};

struct SMTLemma {
    int index;
    ExprPtr expr_tree;
    std::string type;
    std::string comment;
    
    std::string get_smt2() const;
};

class InfoManager {
public:
    InfoManager(bool no_expand_union = false);
    ~InfoManager();

    void process_line(const std::string& line);
    void update_info();

    // Data Access
    std::vector<SMTVar> vars;
    std::vector<SMTVar> tmp_vars;
    std::vector<SMTClause> clauses;
    std::vector<SMTLit> literals;
    std::vector<SMTLemma> lemmas;
    
    std::vector<std::string> preamble;
    std::vector<std::string> postamble;

    // Helpers
    SMTVar* get_var(const std::string& name);
    int add_literal(SMTLit lit);
    SMTLit* find_literal(const SMTLit& lit); // Need equality check for ExprPtr content
    int add_lemma(SMTLemma lemma);
    int add_tmp_var(SMTVar var);

private:
    std::map<std::string, int> var_map;
    std::map<std::string, int> tmp_var_map;
    
    // Processors
    // std::unique_ptr<RewriteProcessor> rewrite_processor; // Pending Phase 3 implementation
    
    void parse_declare(ExprPtr expr);
    void parse_assert(ExprPtr expr);
    
    // Helper to extract literals from AST
    void extract_literals(ExprPtr expr, int clause_index);
};

} // namespace regsplit
