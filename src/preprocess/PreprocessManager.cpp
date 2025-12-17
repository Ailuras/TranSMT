/**
 * @file PreprocessManager.cpp
 * @brief Implementation of PreprocessManager
 */

#include "preprocess/PreprocessManager.h"
#include "Context.h"
#include "dag.h"
#include "kind.h"
#include "utils/Logger.h"

namespace REGSplit {

PreprocessManager::PreprocessManager(Context &ctx)
    : ctx_(ctx), char_simplifier_(std::make_unique<CharSimplifier>(ctx)),
      sat_processor_(std::make_unique<SatProcessor>()) {
  // Reserve index 0 (IDs start from 1)
  int_to_atom_.push_back(nullptr);
}

void PreprocessManager::reset() {
  atom_to_int_.clear();
  int_to_atom_.clear();
  int_to_atom_.push_back(nullptr); // Reserve index 0
  is_unsat_ = false;
}

std::vector<LitId> PreprocessManager::process() {
  LOG_INFO("=== Preprocessing Phase ===");

  // Clear previous state
  reset();

  // Step 1: Collect atoms (will also register them)
  collectAtoms();
  LOG_INFO("Collected ", int_to_atom_.size() - 1, " atoms");

  // Step 2: Rewrite/simplify atoms
  rewriteAtoms();

  // Step 3: Build CNF formula
  auto cnf_clauses = buildCnfFormula();
  LOG_INFO("Generated ", cnf_clauses.size(), " CNF clauses");

  // Step 4: SAT processing
  sat_processor_->loadFormula(cnf_clauses);
  bool consistent = sat_processor_->process();

  if (!consistent) {
    LOG_INFO("UNSAT detected during preprocessing");
    is_unsat_ = true;
    return {};
  }

  // Step 5: Rebuild assertions
  rebuildAssertions();

  // Step 6: Extract true atoms
  return extractTrueAtoms();
}

void PreprocessManager::collectAtoms() {
  // Get all assertions from parser
  auto assertions = ctx_.parser().getAssertions();

  // Traverse and collect all atoms
  for (const auto &assertion : assertions) {
    collectAtomsFromNode(assertion);
  }
}

// Helper function to recursively collect atoms
void PreprocessManager::collectAtomsFromNode(NodeRef node) {
  if (!node)
    return;

  using namespace SMTParser;
  NODE_KIND kind = node->getKind();

  // Check if this is a boolean operator
  if (kind == NODE_KIND::NT_AND || kind == NODE_KIND::NT_OR ||
      kind == NODE_KIND::NT_IMPLIES) {
    // Recurse into children
    for (size_t i = 0; i < node->getChildrenSize(); ++i) {
      collectAtomsFromNode(node->getChild(i));
    }
    return;
  }

  // Handle NOT: recurse into child
  if (kind == NODE_KIND::NT_NOT) {
    collectAtomsFromNode(node->getChild(0));
    return;
  }

  // Handle constants
  if (kind == NODE_KIND::NT_CONST_TRUE || kind == NODE_KIND::NT_CONST_FALSE) {
    return;
  }

  // This is an atom - register it
  getOrCreateAtomId(node);
}

void PreprocessManager::rewriteAtoms() {
  // Use CharSimplifier to simplify based on allowed characters
  // For first iteration, this may not change much
  // The status vector tracks which atoms are true/false/unknown

  std::vector<bool> atom_status(int_to_atom_.size(), false);

  // Get assignment from SAT processor (if any from previous round)
  auto assignment = sat_processor_->getAssignment();
  for (const auto &[var, val] : assignment) {
    if (var > 0 && static_cast<size_t>(var) < atom_status.size()) {
      atom_status[var] = val;
    }
  }

  // Run character simplification
  char_simplifier_->simplify(atom_status);
}

LitId PreprocessManager::getOrCreateAtomId(NodeRef atom) {
  if (!atom)
    return 0;

  // Check if already registered
  auto it = atom_to_int_.find(atom);
  if (it != atom_to_int_.end()) {
    return it->second;
  }

  // Register new atom
  LitId new_id = static_cast<LitId>(int_to_atom_.size());
  atom_to_int_[atom] = new_id;
  int_to_atom_.push_back(atom);

  // Also register with InfoManager for compatibility
  ctx_.info().getOrRegisterAtom(atom);

  return new_id;
}

NodeRef PreprocessManager::getAtomById(LitId id) const {
  if (id <= 0 || static_cast<size_t>(id) >= int_to_atom_.size()) {
    return nullptr;
  }
  return int_to_atom_[id];
}

std::vector<Clause> PreprocessManager::buildCnfFormula() {
  std::vector<Clause> clauses;

  auto assertions = ctx_.parser().getAssertions();
  for (const auto &assertion : assertions) {
    convertToCNF(assertion, clauses);
  }

  return clauses;
}

// Convert a single formula into a set of clauses (CNF)
void PreprocessManager::convertToCNF(NodeRef node,
                                     std::vector<Clause> &out_clauses) {
  using namespace SMTParser;
  if (!node)
    return;

  NODE_KIND kind = node->getKind();

  // 1. Handle True/False constants
  if (kind == NODE_KIND::NT_CONST_TRUE) {
    return; // True adds no constraints
  }
  if (kind == NODE_KIND::NT_CONST_FALSE) {
    Clause fail_clause; // Empty clause = UNSAT
    out_clauses.push_back(fail_clause);
    return;
  }

  // 2. Handle NOT
  if (kind == NODE_KIND::NT_NOT) {
    auto child = node->getChildren()[0];
    NODE_KIND ck = child->getKind();

    // Double negation: NOT (NOT A) -> A
    if (ck == NODE_KIND::NT_NOT) {
      convertToCNF(child->getChildren()[0], out_clauses);
      return;
    }

    // De Morgan: NOT (A AND B) -> (NOT A) OR (NOT B)
    if (ck == NODE_KIND::NT_AND) {
      std::vector<NodeRef> neg_children;
      for (auto &c : child->getChildren()) {
        auto neg_child = std::make_shared<DAGNode>(
            c->getSort(), NODE_KIND::NT_NOT, "not", std::vector<NodeRef>{c});
        neg_children.push_back(neg_child);
      }
      auto or_node = std::make_shared<DAGNode>(
          child->getSort(), NODE_KIND::NT_OR, "or", neg_children);
      convertToCNF(or_node, out_clauses);
      return;
    }

    // De Morgan: NOT (A OR B) -> (NOT A) AND (NOT B)
    if (ck == NODE_KIND::NT_OR) {
      for (auto &c : child->getChildren()) {
        auto neg_child = std::make_shared<DAGNode>(
            c->getSort(), NODE_KIND::NT_NOT, "not", std::vector<NodeRef>{c});
        convertToCNF(neg_child, out_clauses);
      }
      return;
    }

    // NOT (A IMPLIES B) -> A AND (NOT B)
    if (ck == NODE_KIND::NT_IMPLIES) {
      auto a = child->getChildren()[0];
      auto b = child->getChildren()[1];
      convertToCNF(a, out_clauses);
      auto not_b = std::make_shared<DAGNode>(b->getSort(), NODE_KIND::NT_NOT,
                                             "not", std::vector<NodeRef>{b});
      convertToCNF(not_b, out_clauses);
      return;
    }
  }

  // 3. Handle IMPLIES: (A => B) -> (NOT A) OR B
  if (kind == NODE_KIND::NT_IMPLIES) {
    auto a = node->getChildren()[0];
    auto b = node->getChildren()[1];
    auto not_a = std::make_shared<DAGNode>(a->getSort(), NODE_KIND::NT_NOT,
                                           "not", std::vector<NodeRef>{a});
    auto or_node =
        std::make_shared<DAGNode>(node->getSort(), NODE_KIND::NT_OR, "or",
                                  std::vector<NodeRef>{not_a, b});
    convertToCNF(or_node, out_clauses);
    return;
  }

  // 4. Handle AND (Split into multiple clauses)
  if (kind == NODE_KIND::NT_AND) {
    for (auto &child : node->getChildren()) {
      convertToCNF(child, out_clauses);
    }
    return;
  }

  // 5. Handle OR (A single clause IF all children are literals)
  if (kind == NODE_KIND::NT_OR) {
    Clause c;
    bool all_literals = true;

    for (auto &child : node->getChildren()) {
      NODE_KIND ck = child->getKind();
      if (ck == NODE_KIND::NT_NOT) {
        auto grandchild = child->getChildren()[0];
        if (isBoolOperator(static_cast<int>(grandchild->getKind()))) {
          all_literals = false;
          break;
        }
      } else if (isBoolOperator(static_cast<int>(ck))) {
        all_literals = false;
        break;
      }
    }

    if (all_literals) {
      for (auto &child : node->getChildren()) {
        if (child->getKind() == NODE_KIND::NT_NOT) {
          LitId id = getOrCreateAtomId(child->getChildren()[0]);
          c.push_back(-id);
        } else {
          LitId id = getOrCreateAtomId(child);
          c.push_back(id);
        }
      }
      out_clauses.push_back(c);
      return;
    } else {
      LOG_WARN("Complex OR structure encountered");
    }
  }

  // Fallback: Treat as Unit Clause (Atom)
  Clause unit;
  if (kind == NODE_KIND::NT_NOT) {
    LitId id = getOrCreateAtomId(node->getChildren()[0]);
    unit.push_back(-id);
  } else {
    LitId id = getOrCreateAtomId(node);
    unit.push_back(id);
  }
  out_clauses.push_back(unit);
}

bool PreprocessManager::isBoolOperator(int kind) {
  using namespace SMTParser;
  return kind == static_cast<int>(NODE_KIND::NT_AND) ||
         kind == static_cast<int>(NODE_KIND::NT_OR) ||
         kind == static_cast<int>(NODE_KIND::NT_NOT) ||
         kind == static_cast<int>(NODE_KIND::NT_IMPLIES);
}

void PreprocessManager::rebuildAssertions() {
  using namespace SMTParser;

  const auto &clauses = sat_processor_->getClauses();

  if (clauses.empty()) {
    // No clauses = formula is trivially satisfied
    auto true_node = std::make_shared<DAGNode>("true");
    ctx_.parser().replaceAssertions(true_node);
    return;
  }

  std::vector<NodeRef> clause_nodes;

  for (const Clause &c : clauses) {
    if (c.empty()) {
      // Empty clause = UNSAT
      auto false_node = std::make_shared<DAGNode>("false");
      ctx_.parser().replaceAssertions(false_node);
      return;
    }

    if (c.size() == 1) {
      // Unit clause
      LitId lit = c[0];
      LitId var = std::abs(lit);
      NodeRef atom = getAtomById(var);

      if (!atom) {
        LOG_WARN("Atom ", var, " not found during rebuild");
        continue;
      }

      if (lit > 0) {
        clause_nodes.push_back(atom);
      } else {
        auto not_node =
            std::make_shared<DAGNode>(atom->getSort(), NODE_KIND::NT_NOT, "not",
                                      std::vector<NodeRef>{atom});
        clause_nodes.push_back(not_node);
      }
    } else {
      // Multi-literal clause: create OR
      std::vector<NodeRef> literals;
      for (LitId lit : c) {
        LitId var = std::abs(lit);
        NodeRef atom = getAtomById(var);

        if (!atom) {
          LOG_WARN("Atom ", var, " not found during rebuild");
          continue;
        }

        if (lit > 0) {
          literals.push_back(atom);
        } else {
          auto not_node =
              std::make_shared<DAGNode>(atom->getSort(), NODE_KIND::NT_NOT,
                                        "not", std::vector<NodeRef>{atom});
          literals.push_back(not_node);
        }
      }

      if (literals.size() == 1) {
        clause_nodes.push_back(literals[0]);
      } else if (literals.size() > 1) {
        auto or_node = std::make_shared<DAGNode>(
            literals[0]->getSort(), NODE_KIND::NT_OR, "or", literals);
        clause_nodes.push_back(or_node);
      }
    }
  }

  if (clause_nodes.empty()) {
    auto true_node = std::make_shared<DAGNode>("true");
    ctx_.parser().replaceAssertions(true_node);
    return;
  }

  if (clause_nodes.size() == 1) {
    ctx_.parser().replaceAssertions(clause_nodes[0]);
  } else {
    // Create AND of all clauses
    auto and_node = std::make_shared<DAGNode>(
        clause_nodes[0]->getSort(), NODE_KIND::NT_AND, "and", clause_nodes);
    ctx_.parser().replaceAssertions(and_node);
  }

  LOG_INFO("Rebuilt assertions with ", clause_nodes.size(), " clauses");
}

std::vector<LitId> PreprocessManager::extractTrueAtoms() {
  std::vector<LitId> result;

  auto true_vars = sat_processor_->getTrueVars();
  for (LitId var : true_vars) {
    // Map back using InfoManager's atom ID
    NodeRef atom = getAtomById(var);
    if (atom) {
      LitId info_id = ctx_.info().getOrRegisterAtom(atom);
      result.push_back(info_id);
    }
  }

  LOG_INFO("Identified ", result.size(), " true atoms");
  return result;
}

} // namespace REGSplit
