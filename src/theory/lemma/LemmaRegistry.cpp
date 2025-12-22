/**
 * @file LemmaRegistry.cpp
 * @brief Implementation of LemmaRegistry
 */

#include "theory/lemma/LemmaRegistry.h"
#include "theory/lemma/LengthProcessor.h"
#include "theory/lemma/SplitProcessor.h"
#include "theory/lemma/SubsumptionProcessor.h"
#include "utils/Logger.h"

namespace REGSplit {

LemmaRegistry::LemmaRegistry(Context &ctx) {
  // Register all lemma generators here
  // Temporarily disabled for debugging preprocessing phase
  // registerGenerator(std::make_unique<LengthProcessor>(ctx));
  // registerGenerator(std::make_unique<SplitProcessor>(ctx));
  // registerGenerator(std::make_unique<SubsumptionProcessor>(ctx));
  LOG_INFO("LemmaRegistry: All generators disabled for debugging");
}

void LemmaRegistry::registerGenerator(
    std::unique_ptr<LemmaGenerator> generator) {
  if (generator) {
    LOG_DEBUG("LemmaRegistry: Registered generator '", generator->getName(),
              "'");
    generators_.push_back(std::move(generator));
  }
}

std::vector<NodeRef>
LemmaRegistry::runAll(const std::vector<AtomInfo> &atom_results) {
  std::vector<NodeRef> all_lemmas;

  for (auto &gen : generators_) {
    auto lemmas = gen->generate(atom_results);

    if (!lemmas.empty()) {
      LOG_INFO(gen->getName(), ": Generated ", lemmas.size(), " lemmas");
      all_lemmas.insert(all_lemmas.end(), lemmas.begin(), lemmas.end());
    }
  }

  return all_lemmas;
}

} // namespace REGSplit
