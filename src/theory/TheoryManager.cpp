/**
 * @file TheoryManager.cpp
 * @brief Implementation of TheoryManager
 */

#include "theory/TheoryManager.h"
#include "dag.h"
#include "Context.h"
#include "dag.h"
#include "utils/Logger.h"
#include "dag.h"

#include "Context.h"
#include "dag.h"
#include "utils/ParserWrapper.h"
#include "dag.h"

namespace REGSplit {

TheoryManager::TheoryManager(Context &ctx) : ctx_(ctx) {}

void TheoryManager::registerSimplifier(std::unique_ptr<Simplifier> simplifier) {
  simplifier_registry_.registerSimplifier(std::move(simplifier));
}

void TheoryManager::registerLemmaGenerator(
    std::unique_ptr<LemmaGenerator> generator) {
  lemma_registry_.registerGenerator(std::move(generator));
}

std::vector<NodeRef>
TheoryManager::process(const std::vector<AtomInfo> &atom_results) {
  LOG_DEBUG("TheoryManager: Processing ", atom_results.size(), " atoms");

  // Step 1: Run all lemma generators (based on current atom structure)
  auto lemmas = lemma_registry_.runAll(atom_results);

  // Step 2: Assert lemmas directly and record them (using ctx_)
  for (auto &lemma : lemmas) {
    ctx_.addLemma(lemma, "theory");
    ctx_.parser().assertNode(lemma);
  }

  // Step 3: Run all simplifiers (modify atoms for next iteration)
  simplifier_registry_.runAll(atom_results);

  LOG_DEBUG("TheoryManager: Generated ", lemmas.size(), " total lemmas");
  return lemmas;
}

} // namespace REGSplit
