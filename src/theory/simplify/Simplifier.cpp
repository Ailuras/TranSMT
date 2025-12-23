/**
 * @file Simplifier.cpp
 * @brief Implementation of Simplifier base class
 */

#include "theory/simplify/Simplifier.h"
#include "Context.h"
#include "dag.h"

namespace REGSplit {

Simplifier::Simplifier(Context &ctx, const std::string &name)
    : ctx_(ctx), name_(name) {}

bool Simplifier::shouldProcess(const AtomInfo &result) const {
  // If we've already simplified this atom, skip it
  if (isProcessed(getAtom(result))) {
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
  // In new architecture, atom is directly in AtomInfo
  return info.atom;
}

} // namespace REGSplit
