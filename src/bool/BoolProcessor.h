/**
 * @file BoolProcessor.h
 * @brief Boolean processing and CNF conversion using DAGNodes directly
 */

#ifndef REGSPLIT_BOOL_BOOLPROCESSOR_H
#define REGSPLIT_BOOL_BOOLPROCESSOR_H

#include "utils/Types.h"
#include <map>
#include <unordered_map>
#include <vector>

namespace REGSplit {

class Context; // Forward declaration

/**
 * @brief Manages boolean logic, CNF conversion, and unit propagation
 */
class BoolProcessor {
public:
  explicit BoolProcessor(Context &ctx);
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
   * @return number of clauses removed
   */
  size_t removeSubsumed();

  /**
   * @brief Apply all simplification strategies
   * @return true if any simplification was applied
   */
  bool simplify();

  /**
   * @brief Rebuild a DAGNode formula from current CNF clauses
   */
  NodeRef rebuildFormula();

  /**
   * @brief Synchronize simplified formula back to Parser
   */
  void syncToParser();

  /**
   * @brief Atom status after boolean processing
   */
  enum class AtomStatus { TRUE, FALSE, UNKNOWN };

  /**
   * @brief Get the status map of all atoms
   */
  std::unordered_map<LitId, AtomStatus> getAtomStatusMap() const;

  /**
   * @brief Check if a node is assigned true/false
   */
  SatResult getValue(NodeRef node) const;

  void printStatus() const;

private:
  Context &ctx_;

  std::vector<Clause> clauses_;
  std::unordered_map<LitId, bool> assignment_;

  LitId traverseAndMap(NodeRef node);
  void convertToCNF(NodeRef node, std::vector<Clause> &out_clauses);
  std::vector<Clause> watch_list_;
};

} // namespace REGSplit

#endif // REGSPLIT_BOOL_BOOLPROCESSOR_H
