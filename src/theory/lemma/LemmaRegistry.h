/**
 * @file LemmaRegistry.h
 * @brief Registry for managing lemma generators
 *
 * Maintains a list of lemma generators and provides unified execution.
 */

#ifndef REGSPLIT_LEMMA_LEMMAREGISTRY_H
#define REGSPLIT_LEMMA_LEMMAREGISTRY_H

#include "theory/lemma/LemmaGenerator.h"
#include <memory>
#include <vector>

namespace REGSplit {

/**
 * @brief Registry for lemma generators
 *
 * Manages a collection of lemma generators and runs them in order.
 */
class LemmaRegistry {
public:
  /**
   * @brief Constructor - registers all lemma generators
   */
  explicit LemmaRegistry(Context &ctx);
  ~LemmaRegistry() = default;

  /**
   * @brief Register a lemma generator
   * Generators are run in registration order.
   */
  void registerGenerator(std::unique_ptr<LemmaGenerator> generator);

  /**
   * @brief Run all registered generators
   * @param atom_results Vector of AtomInfo from preprocessing
   * @return All generated lemmas from all generators
   */
  std::vector<NodeRef> runAll(const std::vector<AtomInfo> &atom_results);

  /**
   * @brief Get number of registered generators
   */
  size_t size() const { return generators_.size(); }

  /**
   * @brief Clear all generators
   */
  void clear() { generators_.clear(); }

private:
  std::vector<std::unique_ptr<LemmaGenerator>> generators_;
};

} // namespace REGSplit

#endif // REGSPLIT_LEMMA_LEMMAREGISTRY_H
