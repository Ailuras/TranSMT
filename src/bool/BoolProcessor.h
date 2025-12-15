/**
 * @file BoolProcessor.h
 * @brief Boolean processing and CNF conversion using DAGNodes directly
 */

#ifndef REGSPLIT_BOOL_BOOLPROCESSOR_H
#define REGSPLIT_BOOL_BOOLPROCESSOR_H

#include "InfoManager.h"
#include "common/Types.h"
#include <map>
#include <unordered_map>
#include <vector>

namespace REGSplit {

/**
 * @brief Manages boolean logic, CNF conversion, and unit propagation
 */
class BoolProcessor {
public:
  explicit BoolProcessor(InfoManager &info);
  ~BoolProcessor() = default;

  /**
   * @brief Process assertions to extract atoms and build internal CNF
   */
  void process(const std::vector<NodeRef> &formulas);

  /**
   * @brief Add a lemma (convert to CNF and add to solver)
   */
  void addLemma(NodeRef lemma);

  /**
   * @brief Perform Unit Propagation
   * @return true if consistent, false if conflict
   */
  bool propagate();

  /**
   * @brief Remove tautology clauses (A or ~A)
   * @return number of clauses removed
   */
  size_t removeTautologies();

  /**
   * @brief Remove subsumed clauses
   * If clause A is subset of clause B, then B is subsumed and can be removed
   * @return number of clauses removed
   */
  size_t removeSubsumed();

  /**
   * @brief Apply all simplification strategies
   * @return true if any simplification was applied
   */
  bool simplify();

  /**
   * @brief Rebuild a DAGNode formula from current CNF clauses and assignments
   * @return AND of all remaining clauses (after simplification)
   */
  NodeRef rebuildFormula();

  /**
   * @brief Synchronize simplified formula back to Parser
   * Updates parser.assertions with the rebuilt formula
   */
  void syncToParser();

  /**
   * @brief Atom status after boolean processing
   */
  enum class AtomStatus {
    TRUE,     // Atom is assigned TRUE
    FALSE,    // Atom is assigned FALSE (i.e., NOT atom is true)
    UNKNOWN   // Atom's truth value is undetermined
  };

  /**
   * @brief Get the status map of all atoms currently in use
   * 
   * Returns a map from LitId to AtomStatus based on:
   * 1. Current assignment (from unit propagation)
   * 2. Which atoms still appear in remaining clauses
   * 
   * Note: This map is dynamic and should be recomputed after each
   * process() or addLemma() call.
   * 
   * @return Map of LitId -> AtomStatus for all active atoms
   */
  std::unordered_map<LitId, AtomStatus> getAtomStatusMap() const;

  /**
   * @brief Check if a node is assigned true/false
   */
  SatResult getValue(NodeRef node) const;

  // Debug helper
  void printStatus() const;

private:
  InfoManager &info_;

  // The current set of clauses in the solver
  std::vector<Clause> clauses_;

  // Assignment: LitId -> True/False/Unknown (represented by map presence)
  // We store assignment for positive literals
  std::unordered_map<LitId, bool> assignment_;

  // Helper methods
  LitId traverseAndMap(
      NodeRef node); // Returns LitId for the node (recursively adds clauses via
                     // Tseitin if needed? Or just Tree traversal?)

  // Since we are doing CDCL-like or just DPLL-like, or just basic CNF.
  // For simplicity, we assume assertions are already somewhat clause-like or we
  // do simple recursive conversion. If we want to support arbitrary formulas,
  // we might need Tseitin transformation. Let's implement a simple recursive
  // convert-to-CNF.

  void convertToCNF(NodeRef node, std::vector<Clause> &out_clauses);

  // For unit prop:
  std::vector<Clause> watch_list_; // Simplified
};

} // namespace REGSplit

#endif // REGSPLIT_BOOL_BOOLPROCESSOR_H
