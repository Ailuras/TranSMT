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
  if (isProcessed(result.atom) && !result.is_new) {
    return false;
  }

  // Basic check: must be a valid atom node
  return result.atom != nullptr;
}

void Simplifier::reset() { processed_atoms_.clear(); }

void Simplifier::markProcessed(NodeRef atom) { processed_atoms_.insert(atom); }

bool Simplifier::isProcessed(NodeRef atom) const {
  return processed_atoms_.find(atom) != processed_atoms_.end();
}

} // namespace REGSplit
