/**
 * @file TseitinEncoder.h
 * @brief Tseitin CNF encoding for boolean formulas
 *
 * Converts arbitrary boolean formulas into equisatisfiable CNF using
 * Tseitin transformation with auxiliary variables.
 */

#ifndef REGSPLIT_UTILS_TSEITIN_ENCODER_H
#define REGSPLIT_UTILS_TSEITIN_ENCODER_H

#include "dag.h"
#include "utils/Types.h"
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace REGSplit {

// Forward declaration
class Context;

/**
 * @brief Tseitin CNF encoder
 *
 * Converts boolean formulas to CNF using Tseitin transformation:
 * - Theory atoms → direct index mapping
 * - Auxiliary variables → allocated for intermediate results
 * - Caching within single encoding to avoid duplicate subformulas
 */
class TseitinEncoder {
public:
  explicit TseitinEncoder(Context &ctx);
  ~TseitinEncoder() = default;

  /**
   * @brief Encode a formula to CNF
   * @param formula Input boolean formula (may contain nested operators)
   * @param iteration Current CEGAR iteration
   * @return SAT literal representing the root of the formula
   *
   * The returned literal is guaranteed to be true iff the formula is true.
   * All generated clauses are stored internally and can be retrieved via
   * getClauses().
   */
  int encode(NodeRef formula, int iteration);

  /**
   * @brief Get all generated CNF clauses
   */
  const std::vector<Clause> &getClauses() const { return clauses_; }

  /**
   * @brief Reset encoder state for new encoding
   *
   * Clears all internal state (clauses, cache).
   * Call this before encoding a new formula.
   */
  void reset();

private:
  Context &ctx_;
  std::vector<Clause> clauses_;            // Generated CNF clauses
  std::unordered_map<NodeRef, int> cache_; // Subformula → literal cache
  int current_iteration_;                  // Current iteration

  // Core encoding dispatch
  int encodeNode(NodeRef node);

  // Operator-specific encoding
  int encodeNot(NodeRef child);
  int encodeAnd(const std::vector<NodeRef> &children);
  int encodeOr(const std::vector<NodeRef> &children);
  int encodeImplies(NodeRef lhs, NodeRef rhs);
  int encodeIff(NodeRef lhs, NodeRef rhs);

  // Helpers
  void addClause(const Clause &clause);
  bool isLiteral(NodeRef node) const;
  int allocateAux();

  // Statistics (optional)
  size_t aux_count_ = 0;
};

} // namespace REGSplit

#endif // REGSPLIT_UTILS_TSEITIN_ENCODER_H
