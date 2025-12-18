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
  // Default: process all atoms
  return getAtom(result.id) != nullptr;
}

NodeRef Simplifier::getAtom(LitId id) const { return ctx_.info().getAtom(id); }

} // namespace REGSplit
