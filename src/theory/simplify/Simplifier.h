/**
 * @file Simplifier.h
 * @brief Base class for theory-level simplifiers
 *
 * Simplifiers analyze atom assignments and generate simplified
 * or equivalent constraints based on theory semantics.
 */

#ifndef REGSPLIT_THEORY_SIMPLIFIER_H
#define REGSPLIT_THEORY_SIMPLIFIER_H

#include "utils/Types.h"
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace REGSplit {

class Context;

/**
 * @brief Base class for theory simplifiers
 *
 * Simplifiers process atoms after SAT assignment to:
 * - Generate simplified constraints
 * - Assert equivalent but simpler formulas
 * - Prune search space based on theory semantics
 */
class Simplifier {
public:
  /**
   * @brief Constructor
   * @param ctx Reference to Context
   * @param name Name of the simplifier (for logging)
   */
  explicit Simplifier(Context &ctx, const std::string &name);
  virtual ~Simplifier() = default;

  // ==========================================================================
  // Core Interface (must implement)
  // ==========================================================================

  /**
   * @brief Simplify atoms based on their SAT assignment
   * @param atom_results Vector of AtomInfo from preprocessing
   *
   * This method may:
   * - Update atoms via InfoManager
   * - Assert new constraints to the parser
   * - Generate simplified equivalents
   */
  virtual void simplify(const std::vector<AtomInfo> &atom_results) = 0;

  // ==========================================================================
  // Optional Overrides
  // ==========================================================================

  /**
   * @brief Check if a specific atom should be processed by this simplifier
   * @param result The AtomInfo with status and is_new flag
   * @return true if this simplifier should process the atom
   */
  virtual bool shouldProcess(const AtomInfo &result) const;

  /**
   * @brief Reset tracking state
   */
  virtual void reset();

  // ==========================================================================
  // Accessors
  // ==========================================================================

  const std::string &getName() const { return name_; }
  size_t getProcessedCount() const { return processed_atoms_.size(); }

protected:
  Context &ctx_;
  std::string name_;

  /// Set of atom IDs that have been processed by this simplifier
  std::set<NodeRef> processed_atoms_;

  /**
   * @brief Mark an atom as processed
   */
  void markProcessed(NodeRef atom);

  /**
   * @brief Check if an atom has already been processed
   */
  bool isProcessed(NodeRef atom) const;

  /**
   * @brief Get the theory atom from AtomInfo
   */
  NodeRef getAtom(const AtomInfo &info) const;
};

} // namespace REGSplit

#endif // REGSPLIT_THEORY_SIMPLIFIER_H
