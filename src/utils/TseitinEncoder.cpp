/**
 * @file TseitinEncoder.cpp
 * @brief Implementation of Tseitin CNF encoder
 */

#include "utils/TseitinEncoder.h"
#include "Context.h"
#include "kind.h"
#include "utils/Logger.h"

namespace REGSplit {

TseitinEncoder::TseitinEncoder(Context &ctx)
    : ctx_(ctx), current_iteration_(0) {}

void TseitinEncoder::reset() {
  clauses_.clear();
  cache_.clear();
  aux_count_ = 0;
}

int TseitinEncoder::encode(NodeRef formula, int iteration) {
  reset();
  current_iteration_ = iteration;

  if (!formula) {
    LOG_WARN("TseitinEncoder: null formula");
    return 0;
  }

  // Encode the formula recursively
  int root_lit = encodeNode(formula);

  // Add unit clause: root literal must be true
  addClause({root_lit});

  LOG_DEBUG("TseitinEncoder: encoded formula, ", clauses_.size(), " clauses, ",
            aux_count_, " auxiliary vars");

  return root_lit;
}

// =============================================================================
// Core Encoding Dispatch
// =============================================================================

int TseitinEncoder::encodeNode(NodeRef node) {
  if (!node)
    return 0;

  // Check cache first
  auto it = cache_.find(node);
  if (it != cache_.end()) {
    return it->second;
  }

  int result = 0;

  // Dispatch based on node kind
  using namespace SMTParser;
  NODE_KIND kind = node->getKind();

  switch (kind) {
    // Note: SMTParser doesn't have TRUE/FALSE constants as separate nodes
    // They are handled as atoms or via simplification

  case NODE_KIND::NT_NOT:
    if (node->getChildrenSize() > 0) {
      result = encodeNot(node->getChild(0));
    }
    break;

  case NODE_KIND::NT_AND:
    result = encodeAnd(node->getChildren());
    break;

  case NODE_KIND::NT_OR:
    result = encodeOr(node->getChildren());
    break;

  case NODE_KIND::NT_IMPLIES:
    if (node->getChildrenSize() >= 2) {
      result = encodeImplies(node->getChild(0), node->getChild(1));
    }
    break;

    // Note: SMTParser may not have IFF, handle as (A→B)∧(B→A) if needed
    // case NODE_KIND::NT_IFF:
    //   if (node->getChildrenSize() >= 2) {
    //     result = encodeIff(node->getChild(0), node->getChild(1));
    //   }
    //   break;

  default:
    // Leaf node: theory atom
    result = ctx_.getOrCreateAtomIndex(node, AtomType::THEORY_ATOM,
                                       current_iteration_);
    break;
  }

  // Cache the result
  cache_[node] = result;
  return result;
}

// =============================================================================
// Operator-Specific Encoding
// =============================================================================

int TseitinEncoder::encodeNot(NodeRef child) {
  // Optimization: if child is already a literal, just negate it
  if (isLiteral(child)) {
    if (child->isNot() && child->getChildrenSize() > 0) {
      // ¬¬A = A
      return encodeNode(child->getChild(0));
    }
    // ¬atom
    int child_lit = encodeNode(child);
    return -child_lit;
  }

  // General case: introduce auxiliary variable
  int child_lit = encodeNode(child);
  int aux = allocateAux();

  // aux ↔ ¬child
  // (¬aux ∨ ¬child) ∧ (child ∨ aux)
  addClause({-aux, -child_lit});
  addClause({child_lit, aux});

  return aux;
}

int TseitinEncoder::encodeAnd(const std::vector<NodeRef> &children) {
  if (children.empty())
    return 0;

  // Optimization: single child
  if (children.size() == 1) {
    return encodeNode(children[0]);
  }

  // Encode all children
  std::vector<int> child_lits;
  for (NodeRef child : children) {
    int lit = encodeNode(child);
    if (lit != 0) {
      child_lits.push_back(lit);
    }
  }

  if (child_lits.empty())
    return 0;
  if (child_lits.size() == 1)
    return child_lits[0];

  // Allocate auxiliary variable: aux ↔ (c1 ∧ c2 ∧ ... ∧ cn)
  int aux = allocateAux();

  // aux → ci  ≡  ¬aux ∨ ci
  for (int lit : child_lits) {
    addClause({-aux, lit});
  }

  // (c1 ∧ ... ∧ cn) → aux  ≡  ¬c1 ∨ ... ∨ ¬cn ∨ aux
  Clause clause;
  for (int lit : child_lits) {
    clause.push_back(-lit);
  }
  clause.push_back(aux);
  addClause(clause);

  return aux;
}

int TseitinEncoder::encodeOr(const std::vector<NodeRef> &children) {
  if (children.empty())
    return 0;

  // Optimization: single child
  if (children.size() == 1) {
    return encodeNode(children[0]);
  }

  // Encode all children
  std::vector<int> child_lits;
  for (NodeRef child : children) {
    int lit = encodeNode(child);
    if (lit != 0) {
      child_lits.push_back(lit);
    }
  }

  if (child_lits.empty())
    return 0;
  if (child_lits.size() == 1)
    return child_lits[0];

  // Allocate auxiliary variable: aux ↔ (c1 ∨ c2 ∨ ... ∨ cn)
  int aux = allocateAux();

  // ci → aux  ≡  ¬ci ∨ aux
  for (int lit : child_lits) {
    addClause({-lit, aux});
  }

  // aux → (c1 ∨ ... ∨ cn)  ≡  ¬aux ∨ c1 ∨ ... ∨ cn
  Clause clause = {-aux};
  for (int lit : child_lits) {
    clause.push_back(lit);
  }
  addClause(clause);

  return aux;
}

int TseitinEncoder::encodeImplies(NodeRef lhs, NodeRef rhs) {
  // A → B  ≡  ¬A ∨ B
  int lhs_lit = encodeNode(lhs);
  int rhs_lit = encodeNode(rhs);

  // Create OR node conceptually
  std::vector<int> lits = {-lhs_lit, rhs_lit};

  // Allocate auxiliary: aux ↔ (¬A ∨ B)
  int aux = allocateAux();

  // ¬lhs → aux, rhs → aux
  addClause({lhs_lit, aux});
  addClause({-rhs_lit, aux});

  // aux → (¬lhs ∨ rhs)
  addClause({-aux, -lhs_lit, rhs_lit});

  return aux;
}

int TseitinEncoder::encodeIff(NodeRef lhs, NodeRef rhs) {
  // A ↔ B  ≡  (A → B) ∧ (B → A)
  int lhs_lit = encodeNode(lhs);
  int rhs_lit = encodeNode(rhs);

  int aux = allocateAux();

  // aux ↔ (lhs ↔ rhs)
  // Equivalently: aux ↔ ((lhs ∧ rhs) ∨ (¬lhs ∧ ¬rhs))

  // aux → (lhs → rhs)  ≡  aux → (¬lhs ∨ rhs)  ≡  ¬aux ∨ ¬lhs ∨ rhs
  addClause({-aux, -lhs_lit, rhs_lit});

  // aux → (rhs → lhs)  ≡  aux → (¬rhs ∨ lhs)  ≡  ¬aux ∨ ¬rhs ∨ lhs
  addClause({-aux, -rhs_lit, lhs_lit});

  // (lhs ↔ rhs) → aux
  // ≡ ((lhs ∧ rhs) ∨ (¬lhs ∧ ¬rhs)) → aux
  // ≡ (¬lhs ∨ ¬rhs ∨ aux) ∧ (lhs ∨ rhs ∨ aux)
  addClause({-lhs_lit, -rhs_lit, aux});
  addClause({lhs_lit, rhs_lit, aux});

  return aux;
}

// =============================================================================
// Helpers
// =============================================================================

void TseitinEncoder::addClause(const Clause &clause) {
  if (!clause.empty()) {
    clauses_.push_back(clause);
  }
}

bool TseitinEncoder::isLiteral(NodeRef node) const {
  if (!node)
    return false;

  using namespace SMTParser;
  NODE_KIND kind = node->getKind();

  // A literal is either an atom or its negation
  if (kind == NODE_KIND::NT_NOT) {
    if (node->getChildrenSize() > 0) {
      NodeRef child = node->getChild(0);
      // ¬atom is a literal if atom is not a boolean operator
      return !child->isNot() && !child->isAnd() && !child->isOr();
    }
  }

  // atom is a literal if not a boolean operator
  return !node->isNot() && !node->isAnd() && !node->isOr() &&
         kind != NODE_KIND::NT_IMPLIES;
  // Note: NT_IFF may not exist in SMTParser
}

int TseitinEncoder::allocateAux() {
  aux_count_++;
  return ctx_.allocateAuxiliaryVar(AtomType::TSEITIN_VAR, current_iteration_);
}

} // namespace REGSplit
