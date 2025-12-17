/**
 * @file SatProcessor.h
 * @brief SAT processor for pure integer-based CNF processing
 *
 * Handles CNF simplification using integer literals only,
 * without knowledge of the underlying theory atoms.
 */

#ifndef REGSPLIT_PREPROCESS_SATPROCESSOR_H
#define REGSPLIT_PREPROCESS_SATPROCESSOR_H

#include "utils/Types.h"
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace REGSplit {

/**
 * @brief Manages SAT formula processing (CNF simplification, propagation)
 *
 * This class works purely with integer literals, without any knowledge
 * of the underlying theory atoms. The mapping between atoms and integers
 * is managed externally by PreprocessManager.
 */
class SatProcessor {
public:
  SatProcessor() = default;
  ~SatProcessor() = default;

  /**
   * @brief Literal status after propagation
   */
  enum class LitStatus { TRUE, FALSE, UNKNOWN };

  /**
   * @brief Clear all data and load new clauses
   * @param clauses CNF formula as vector of integer clause vectors
   */
  void loadFormula(const std::vector<Clause> &clauses);

  /**
   * @brief Perform Unit Propagation
   * @return true if consistent, false if conflict (UNSAT)
   */
  bool propagate();

  /**
   * @brief Remove tautology clauses (A or ~A)
   * @return number of clauses removed
   */
  size_t removeTautologies();

  /**
   * @brief Remove subsumed clauses
   * @return number of clauses removed
   */
  size_t removeSubsumed();

  /**
   * @brief Apply all simplification strategies
   * @return true if any simplification was applied
   */
  bool simplify();

  /**
   * @brief Full processing pipeline: simplify + propagate
   * @return true if consistent, false if UNSAT
   */
  bool process();

  /**
   * @brief Get the current simplified formula
   */
  const std::vector<Clause> &getClauses() const { return clauses_; }

  /**
   * @brief Get assignment map (variable ID -> true/false)
   */
  const std::unordered_map<LitId, bool> &getAssignment() const {
    return assignment_;
  }

  /**
   * @brief Get the status of all literals
   */
  std::unordered_map<LitId, LitStatus> getLitStatus() const;

  /**
   * @brief Get list of variables assigned TRUE
   */
  std::vector<LitId> getTrueVars() const;

  /**
   * @brief Get list of variables assigned FALSE
   */
  std::vector<LitId> getFalseVars() const;

  /**
   * @brief Get statistics
   */
  size_t getClauseCount() const { return clauses_.size(); }
  size_t getAssignmentCount() const { return assignment_.size(); }

private:
  std::vector<Clause> clauses_;
  std::unordered_map<LitId, bool> assignment_;
};

} // namespace REGSplit

#endif // REGSPLIT_PREPROCESS_SATPROCESSOR_H
