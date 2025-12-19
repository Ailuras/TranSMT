/**
 * @file Simplifier.cpp
 * @brief Implementation of Simplifier base class
 */

#include "theory/simplify/Simplifier.h"
#include "Context.h"

namespace REGSplit {

Simplifier::Simplifier(Context &ctx, const std::string &name)
    : ctx_(ctx), name_(name) {}

bool Simplifier::shouldProcess(const AtomResult &result) const {
  // If we've already simplified this atom and it hasn't changed, we can skip
  // it.
  if (isProcessed(result.id) && !result.is_new) {
    return false;
  }

  // Basic check: must be a valid atom node
  return getAtom(result.id) != nullptr;
}

void Simplifier::reset() { processed_atoms_.clear(); }

void Simplifier::markProcessed(LitId id) { processed_atoms_.insert(id); }

bool Simplifier::isProcessed(LitId id) const {
  return processed_atoms_.find(id) != processed_atoms_.end();
}

NodeRef Simplifier::getAtom(LitId id) const { return ctx_.info().getAtom(id); }

} // namespace REGSplit
