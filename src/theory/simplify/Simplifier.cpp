/**
 * @file Simplifier.cpp
 * @brief Implementation of Simplifier base class
 */

#include "theory/simplify/Simplifier.h"
#include "dag.h"
#include "Context.h"
#include "dag.h"

namespace REGSplit {

Simplifier::Simplifier(Context &ctx, const std::string &name)
    : ctx_(ctx), name_(name) {}

bool Simplifier::shouldProcess(const AtomInfo &result) const {
  // If we've already simplified this atom and it hasn't changed, we can skip
  // it.
  if (isProcessed(getAtom(result)) && !result.is_new) {
    return false;
  }

  // Basic check: must be a valid atom node
  return getAtom(result) != nullptr;
}

void Simplifier::reset() { processed_atoms_.clear(); }

void Simplifier::markProcessed(NodeRef atom) { processed_atoms_.insert(atom); }

bool Simplifier::isProcessed(NodeRef atom) const {
  return processed_atoms_.find(atom) != processed_atoms_.end();
}

NodeRef Simplifier::getAtom(const AtomInfo &info) const {
  return ctx_.parser().getCNFAtom(info.bool_var);
}

} // namespace REGSplit
