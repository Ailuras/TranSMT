#ifndef REGSPLIT_PREPROCESS_SATPROCESSOR_H
#define REGSPLIT_PREPROCESS_SATPROCESSOR_H

#include "utils/Types.h"
#include <unordered_map>
#include <vector>

namespace REGSplit {

/**
 * @brief DAGNode-based SAT processor
 *
 * Phase 1: Pass-through mode - no simplification
 * Accepts CNF clauses as DAGNodes and returns them unchanged.
 * Future: Implement unit propagation, tautology removal, subsumption.
 */
class SatProcessor {
public:
  SatProcessor() = default;
  ~SatProcessor() = default;

  /**
   * @brief Load CNF formula (clause nodes)
   * @param clauses Vector of clause DAGNodes from Tseitin CNF
   */
  void loadFormula(const std::vector<NodeRef> &clauses);

  /**
   * @brief Process formula (currently pass-through)
   * @return true if consistent, false if UNSAT detected
   */
  bool process();

  /**
   * @brief Get simplified clauses
   * @return Vector of clause nodes (currently unchanged)
   */
  const std::vector<NodeRef> &getClauses() const { return clauses_; }

  /**
   * @brief Get boolean variable assignments
   * @return Map of atom → true/false
   */
  const std::unordered_map<NodeRef, bool> &getAssignment() const {
    return assignment_;
  }

  /**
   * @brief Reset processor state
   */
  void reset();

private:
  std::vector<NodeRef> clauses_;                 // CNF clauses as DAGNodes
  std::unordered_map<NodeRef, bool> assignment_; // atom → bool assignment

  // Helper: Check if clause is a unit clause
  // Returns: {is_unit, atom, polarity}
  std::tuple<bool, NodeRef, bool> isUnitClause(NodeRef clause);
};

} // namespace REGSplit

#endif // REGSPLIT_PREPROCESS_SATPROCESSOR_H
