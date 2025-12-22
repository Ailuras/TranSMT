/**
 * @file SimplifierRegistry.h
 * @brief Registry for managing theory simplifiers
 *
 * Maintains a list of simplifiers and provides unified execution.
 */

#ifndef REGSPLIT_THEORY_SIMPLIFIERREGISTRY_H
#define REGSPLIT_THEORY_SIMPLIFIERREGISTRY_H

#include "theory/simplify/Simplifier.h"
#include <memory>
#include <vector>

namespace REGSplit {

/**
 * @brief Registry for simplifiers
 *
 * Manages a collection of simplifiers and runs them in order.
 */
class SimplifierRegistry {
public:
  /**
   * @brief Constructor - registers all simplifiers
   */
  explicit SimplifierRegistry(Context &ctx);
  ~SimplifierRegistry() = default;

  /**
   * @brief Register a simplifier
   * Simplifiers are run in registration order.
   */
  void registerSimplifier(std::unique_ptr<Simplifier> simplifier);

  /**
   * @brief Run all registered simplifiers
   * @param atom_results Vector of AtomInfo from preprocessing
   */
  void runAll(const std::vector<AtomInfo> &atom_results);

  /**
   * @brief Get number of registered simplifiers
   */
  size_t size() const { return simplifiers_.size(); }

  /**
   * @brief Clear all simplifiers
   */
  void clear() { simplifiers_.clear(); }

private:
  std::vector<std::unique_ptr<Simplifier>> simplifiers_;
};

} // namespace REGSplit

#endif // REGSPLIT_THEORY_SIMPLIFIERREGISTRY_H
