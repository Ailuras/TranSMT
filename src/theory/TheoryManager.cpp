/**
 * @file TheoryManager.cpp
 * @brief Implementation of TheoryManager
 */

#include "theory/TheoryManager.h"
#include "Context.h"
#include "utils/Logger.h"

namespace REGSplit {

TheoryManager::TheoryManager(Context &ctx) : ctx_(ctx) {}

void TheoryManager::registerSimplifier(std::unique_ptr<Simplifier> simplifier) {
  if (simplifier) {
    LOG_DEBUG("TheoryManager: Registered simplifier '", simplifier->getName(),
              "'");
    simplifiers_.push_back(std::move(simplifier));
  }
}

void TheoryManager::registerLemmaGenerator(
    std::unique_ptr<LemmaGenerator> generator) {
  lemma_registry_.registerGenerator(std::move(generator));
}

std::vector<NodeRef>
TheoryManager::process(const std::vector<AtomResult> &atom_results) {
  LOG_DEBUG("TheoryManager: Processing ", atom_results.size(), " atoms");

  // Step 1: Run all simplifiers
  for (auto &simplifier : simplifiers_) {
    LOG_DEBUG("TheoryManager: Running simplifier '", simplifier->getName(),
              "'");
    simplifier->simplify(atom_results);
  }

  // Step 2: Run all lemma generators
  auto lemmas = lemma_registry_.runAll(atom_results);

  LOG_DEBUG("TheoryManager: Generated ", lemmas.size(), " total lemmas");
  return lemmas;
}

} // namespace REGSplit
