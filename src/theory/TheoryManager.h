/**
 * @file TheoryManager.h
 * @brief Orchestrates theory-level processing (lemma generation +
 * simplification)
 *
 * Manages the execution order:
 * 1. Run all lemma generators (Length, Split, ...)
 * 2. Run all simplifiers (CharSimplifier, ...)
 */

#ifndef REGSPLIT_THEORY_THEORYMANAGER_H
#define REGSPLIT_THEORY_THEORYMANAGER_H

#include "theory/lemma/LemmaRegistry.h"
#include "theory/simplify/SimplifierRegistry.h"
#include "utils/Types.h"
#include <memory>
#include <vector>

namespace REGSplit {

class Context;

/**
 * @brief Manages theory-level processing
 *
 * Coordinates simplifiers and lemma generators to process
 * atoms based on their SAT assignments.
 */
class TheoryManager {
public:
  explicit TheoryManager(Context &ctx);
  ~TheoryManager() = default;

  /**
   * @brief Register a simplifier
   */
  void registerSimplifier(std::unique_ptr<Simplifier> simplifier);

  /**
   * @brief Register a lemma generator
   */
  void registerLemmaGenerator(std::unique_ptr<LemmaGenerator> generator);

  /**
   * @brief Process atoms through simplifiers and lemma generators
   * @param atom_results Vector of AtomInfo from preprocessing
   * @return Generated lemmas
   *
   * Execution order:
   * 1. Run all lemma generators (generate new lemmas)
   * 2. Run all simplifiers (may modify atoms or assert constraints)
   */
  std::vector<NodeRef> process(const std::vector<AtomInfo> &atom_results);

  /**
   * @brief Get number of registered simplifiers
   */
  size_t getSimplifierCount() const { return simplifier_registry_.size(); }

  /**
   * @brief Get number of registered lemma generators
   */
  size_t getLemmaGeneratorCount() const { return lemma_registry_.size(); }

private:
  [[maybe_unused]] Context &ctx_;
  SimplifierRegistry simplifier_registry_;
  LemmaRegistry lemma_registry_;
};

} // namespace REGSplit

#endif // REGSPLIT_THEORY_THEORYMANAGER_H
