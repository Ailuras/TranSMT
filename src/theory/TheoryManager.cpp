#include "theory/TheoryManager.h"
#include "Context.h"
#include "utils/Logger.h"

namespace REGSplit {

TheoryManager::TheoryManager(Context &ctx)
    : ctx_(ctx),
      simplifier_registry_(
          ctx), // Pass Context to SimplifierRegistry (auto-registers)
      lemma_registry_(ctx) { // Pass Context to LemmaRegistry (auto-registers)
}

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

  // Step 2: Record lemmas for logging (will be processed via lemma queue)
  for (auto &lemma : lemmas) {
    ctx_.addLemma(lemma, "theory");
    // Note: Lemmas are returned to Processor, which pushes them to lemma_queue_
    // This ensures all lemmas go through PreprocessManager for uniform
    // processing
  }

  // Step 3: Run all simplifiers (modify atoms for next iteration)
  simplifier_registry_.runAll(atom_results);

  LOG_DEBUG("TheoryManager: Generated ", lemmas.size(), " total lemmas");
  return lemmas;
}

} // namespace REGSplit
