/**
 * @file SatProcessor.cpp
 * @brief DAGNode-based SAT processor implementation
 *
 * Implements basic SAT-level processing:
 * - Unit clause detection and propagation
 * - Variable assignment extraction
 */

#include "preprocess/SatProcessor.h"
#include "dag.h"
#include "kind.h"
#include "utils/Logger.h"

namespace REGSplit {

void SatProcessor::loadFormula(const std::vector<NodeRef> &clauses) {
  clauses_ = clauses;
  assignment_.clear();
}

bool SatProcessor::process() {
  LOG_DEBUG("SatProcessor: Processing ", clauses_.size(), " clauses");

  // Extract unit clauses and build initial assignment
  bool changed = true;
  while (changed) {
    changed = false;

    for (size_t i = 0; i < clauses_.size(); ++i) {
      NodeRef clause = clauses_[i];
      if (!clause)
        continue;

      // Check if this is a unit clause (single literal)
      auto [is_unit, atom, polarity] = isUnitClause(clause);
      if (is_unit && atom) {
        // Check for conflict with existing assignment
        auto it = assignment_.find(atom);
        if (it != assignment_.end()) {
          if (it->second != polarity) {
            LOG_INFO("SatProcessor: Conflict detected on unit clause");
            return false; // UNSAT
          }
          // Already assigned same value, continue
        } else {
          // New assignment
          assignment_[atom] = polarity;
          LOG_DEBUG("SatProcessor: Assigned ", SMTParser::dumpSMTLIB2(atom),
                    " = ", polarity);
          changed = true;
        }
      }
    }

    // TODO: Propagate assignments and simplify clauses
    // For now, just extract unit clauses in one pass
    if (changed)
      break; // Exit after first round to avoid infinite loop without
             // propagation
  }

  LOG_INFO("SatProcessor: Extracted ", assignment_.size(), " assignments");
  return true; // No conflict detected
}

std::tuple<bool, NodeRef, bool> SatProcessor::isUnitClause(NodeRef clause) {
  using namespace SMTParser;

  if (!clause)
    return {false, nullptr, false};

  NODE_KIND kind = clause->getKind();

  // Case 1: Single literal (positive atom)
  if (kind != NODE_KIND::NT_OR && kind != NODE_KIND::NT_AND &&
      kind != NODE_KIND::NT_NOT) {
    // This is a positive atom
    return {true, clause, true};
  }

  // Case 2: NOT(atom) - negative unit clause
  if (kind == NODE_KIND::NT_NOT && clause->getChildrenSize() == 1) {
    NodeRef inner = clause->getChild(0);
    // Check if inner is an atom (not a complex formula)
    if (inner->getKind() != NODE_KIND::NT_OR &&
        inner->getKind() != NODE_KIND::NT_AND &&
        inner->getKind() != NODE_KIND::NT_NOT) {
      return {true, inner, false};
    }
  }

  // Case 3: OR with single child (shouldn't happen but handle it)
  if (kind == NODE_KIND::NT_OR && clause->getChildrenSize() == 1) {
    return isUnitClause(clause->getChild(0));
  }

  // Not a unit clause
  return {false, nullptr, false};
}

void SatProcessor::reset() {
  clauses_.clear();
  assignment_.clear();
}

} // namespace REGSplit
