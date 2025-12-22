/**
 * @file SimplifierRegistry.cpp
 * @brief Implementation of SimplifierRegistry
 */

#include "theory/simplify/SimplifierRegistry.h"
#include "theory/simplify/CharSimplifier.h"
#include "utils/Logger.h"

namespace REGSplit {

SimplifierRegistry::SimplifierRegistry(Context &ctx) {
  // Register all simplifiers here
  // Temporarily disabled for debugging preprocessing phase
  // registerSimplifier(std::make_unique<CharSimplifier>(ctx));
  LOG_INFO("SimplifierRegistry: All simplifiers disabled for debugging");
}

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
