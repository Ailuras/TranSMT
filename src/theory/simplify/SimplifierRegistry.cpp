/**
 * @file SimplifierRegistry.cpp
 * @brief Implementation of SimplifierRegistry
 */

#include "theory/simplify/SimplifierRegistry.h"
#include "dag.h"
#include "utils/Logger.h"
#include "dag.h"

namespace REGSplit {

void SimplifierRegistry::registerSimplifier(
    std::unique_ptr<Simplifier> simplifier) {
  if (simplifier) {
    LOG_DEBUG("SimplifierRegistry: Registered simplifier '",
              simplifier->getName(), "'");
    simplifiers_.push_back(std::move(simplifier));
  }
}

void SimplifierRegistry::runAll(const std::vector<AtomInfo> &atom_results) {
  for (auto &simplifier : simplifiers_) {
    LOG_DEBUG("SimplifierRegistry: Running simplifier '", simplifier->getName(),
              "'");
    simplifier->simplify(atom_results);
  }
}

} // namespace REGSplit
