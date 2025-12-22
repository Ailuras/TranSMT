/**
 * @file LemmaRegistry.cpp
 * @brief Implementation of LemmaRegistry
 */

#include "theory/lemma/LemmaRegistry.h"
#include "dag.h"
#include "utils/Logger.h"
#include "dag.h"

namespace REGSplit {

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
