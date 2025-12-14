/**
 * @file BoolProcessor.cpp
 * @brief BoolProcessor implementation
 */

#include "bool/BoolProcessor.h"
#include "common/Logger.h"
#include "dag.h"
#include "kind.h"

namespace REGSplit {

BoolProcessor::BoolProcessor(InfoManager &info) : info_(info) {}

// Helper to check if node is boolean operator
bool isBoolKind(SMTParser::NODE_KIND k) {
  using namespace SMTParser;
  return k == NODE_KIND::NT_AND || k == NODE_KIND::NT_OR ||
         k == NODE_KIND::NT_NOT || k == NODE_KIND::NT_IMPLIES;
}

// Convert a single formula into a set of clauses (CNF)
// This is a simplified version: handle AND/OR/NOT/IMPLIES structure.
// Atoms are treated as leaves.
void BoolProcessor::convertToCNF(NodeRef node,
                                 std::vector<Clause> &out_clauses) {
  using namespace SMTParser;
  if (!node)
    return;

  NODE_KIND kind = node->getKind();

  // 1. Handle True/False constants
  if (kind == NODE_KIND::NT_CONST_TRUE) {
    // True assertion: adds no constraints (empty clause? no, empty clause is
    // false) Actually, if we assert True, we do nothing.
    return;
  }
  if (kind == NODE_KIND::NT_CONST_FALSE) {
    // Assert False: Unsatisfiable. Add empty clause or interaction that fails.
    // We add a clause that is always false: e.g., (1) and (-1)
    Clause fail_clause; // Empty clause usually means UNSAT
    out_clauses.push_back(fail_clause);
    return;
  }

  // 2. Handle NOT
  if (kind == NODE_KIND::NT_NOT) {
    auto child = node->getChildren()[0];
    NODE_KIND ck = child->getKind();

    // Double negation
    if (ck == NODE_KIND::NT_NOT) {
      convertToCNF(child->getChildren()[0], out_clauses);
      return;
    }
    // De Morgan: NOT (A AND B) -> (NOT A) OR (NOT B) -> One clause
    // This block was incomplete and is being removed.
  }

  // 3. Handle IMPLIES (A => B) -> (NOT A) OR B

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
      // Check if child is literal-convertible
      if (info_.isBooleanStruct(child) &&
          child->getKind() != NODE_KIND::NT_NOT) {
        // Pass NOT is allowed if child of NOT is atom
        // If nested OR/AND, we need distribution.
        // Too complex for simple recursive descent.
        // Fallback: Treat as Atom? No, that loses logic.
        // For this MVP refactor, we rely on the fact that SMT assertions
        // usually are somewhat normalized or we treat complex sub-formulas as
        // Atoms.
        all_literals = false;
        break;
      }
    }

    if (all_literals) {
      for (auto &child : node->getChildren()) {
        // Extract literal                // Handle NOT atom
        if (child->getKind() == NODE_KIND::NT_NOT) {
          LitId id = info_.getOrRegisterAtom(child->getChildren()[0]);
          c.push_back(-id);
        } else {
          LitId id = info_.getOrRegisterAtom(child);
          c.push_back(id);
        }
      }
      out_clauses.push_back(c);
      return;
    }
  }

  // Fallback: Treat as Unit Clause (Atom)
  Clause unit;

  // Handle negated atom case
  if (kind == NODE_KIND::NT_NOT) {
    LitId id = info_.getOrRegisterAtom(node->getChildren()[0]);
    unit.push_back(-id);
  } else {
    LitId id = info_.getOrRegisterAtom(node);
    unit.push_back(id);
  }
  out_clauses.push_back(unit);
}

void BoolProcessor::process(const std::vector<NodeRef> &formulas) {
  LOG_INFO("Processing ", formulas.size(), " assertions...");
  clauses_.clear();
  for (const auto &f : formulas) {
    convertToCNF(f, clauses_);
  }
  LOG_INFO("Generated ", clauses_.size(), " CNF clauses");

  // Initial Unit Propagation
  propagate();
}

void BoolProcessor::addLemma(NodeRef lemma) {
  if (!lemma)
    return;
  info_.addLemma(lemma, "bool-lemma");

  // Incremental CNF update
  std::vector<Clause> new_clauses;
  convertToCNF(lemma, new_clauses);
  clauses_.insert(clauses_.end(), new_clauses.begin(), new_clauses.end());

  propagate();
}

bool BoolProcessor::propagate() {
  bool changed = true;
  while (changed) {
    changed = false;
    for (const auto &c : clauses_) {
      if (c.empty())
        return false; // Conflict (empty clause)

      // Check satisfied
      bool specific_clause_sat = false;
      int unknown_count = 0;
      LitId last_unknown = 0;

      for (LitId lit : c) {
        LitId var = std::abs(lit);
        bool is_pos = (lit > 0);

        auto it = assignment_.find(var);
        if (it != assignment_.end()) {
          bool val = it->second;
          if (val == is_pos) {
            specific_clause_sat = true;
            break;
          }
        } else {
          unknown_count++;
          last_unknown = lit;
        }
      }

      if (specific_clause_sat)
        continue;

      // Unit Clause found
      if (unknown_count == 1) {
        LitId var = std::abs(last_unknown);
        bool val = (last_unknown > 0);
        assignment_[var] = val;
        changed = true;
        LOG_DEBUG("Propagated unit: ", last_unknown);
      }

      // Conflict check
      if (unknown_count == 0 && !specific_clause_sat) {
        LOG_INFO("Conflict detected in clause!");
        return false;
      }
    }
  }
  return true;
}

SatResult BoolProcessor::getValue(NodeRef node) const {
  if (!node)
    return SatResult::UNKNOWN;

  // Query InfoManager for this atom's ID
  // Note: We use const_cast here because getOrRegisterAtom modifies state
  // A better design would be to have a separate findAtom method, but for now
  // this works
  LitId id = const_cast<InfoManager &>(info_).getOrRegisterAtom(node);
  if (id == 0)
    return SatResult::UNKNOWN;

  auto assign_it = assignment_.find(id);
  if (assign_it != assignment_.end()) {
    return assign_it->second ? SatResult::SAT : SatResult::UNSAT;
  }

  return SatResult::UNKNOWN;
}

void BoolProcessor::printStatus() const {
  LOG_INFO("BoolProcessor status: ", clauses_.size(), " clauses, ",
           assignment_.size(), " assigned vars");
}

} // namespace REGSplit
