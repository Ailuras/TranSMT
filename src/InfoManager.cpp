/**
 * @file InfoManager.cpp
 * @brief InfoManager class implementation
 */

#include "InfoManager.h"
#include "common/Comment.h"
#include "common/Logger.h"
#include "common/Rewriter.h"
#include "kind.h"

namespace REGSplit {

InfoManager::InfoManager(SMTParser::Parser &parser) : parser_(parser) {}

void InfoManager::loadAssertions() {
  assertions_ = parser_.getAssertions();
  LOG_INFO("Loaded ", assertions_.size(), " assertions from parser");
}

void InfoManager::loadscanVariables() {
  auto vars = parser_.getDeclaredVariables();
  variables_.reserve(vars.size());

  for (auto &var : vars) {
    std::string name = var->getName();
    // Use sort->toString() for meta-data
    std::string sort_name = var->getSort()->toString();
    variables_.emplace_back(name, sort_name);

    LOG_DEBUG("Variable: ", name, " : ", sort_name);
  }
  LOG_INFO("Scanned ", variables_.size(), " variables");
}

LitId InfoManager::getOrRegisterAtom(NodeRef node) {
  if (!node)
    return 0;

  // Rewrite to canonical form before registering
  NodeRef canonical = Rewriter::rewrite(node);

  // Check hash map
  size_t h = canonical->hashCode();
  auto it = atom_hash_to_id_.find(h);
  if (it != atom_hash_to_id_.end()) {
    // Verify hash collision by checking node equality
    NodeRef existing = id_to_atom_[it->second];
    if (existing->toString() == canonical->toString()) {
      return it->second;
    }
  }

  // New atom - assign ID
  LitId id = next_atom_id_++;
  atom_hash_to_id_[h] = id;
  id_to_atom_[id] = canonical;

  LOG_DEBUG("Registered Atom(", id, "): ", Comment::toReadable(canonical));
  return id;
}

NodeRef InfoManager::getAtom(LitId id) const {
  auto it = id_to_atom_.find(id);
  if (it != id_to_atom_.end()) {
    return it->second;
  }
  return nullptr;
}

void InfoManager::replaceAtom(LitId id, NodeRef new_node) {
  auto it = id_to_atom_.find(id);
  if (it != id_to_atom_.end()) {
    it->second = new_node;
    LOG_DEBUG("Replaced Atom(", id, "): ", Comment::toReadable(new_node));
  }
}

void InfoManager::addLemma(NodeRef lemma_expr, const std::string &type,
                           const std::string &comment) {
  if (!lemma_expr)
    return;

  Lemma l;
  l.id = static_cast<LemmaId>(lemmas_.size());
  l.formula = lemma_expr;
  l.type = type;
  l.comment = comment;

  lemmas_.push_back(l);

  // Also assert to parser if we want to keep it in sync for output
  // parser_.addAssertion(lemma_expr); // SMTParser might not have addAssertion
  // public or it might be different. Actually, SMTParser::Parser usually parses
  // into internal state. If we want to output later, we might just dump lemmas
  // separately.

  LOG_DEBUG("Added Lemma(", l.id, ") [", type,
            "]: ", SMTParser::dumpSMTLIB2(lemma_expr));
}

bool InfoManager::isBooleanOpKind(SMTParser::NODE_KIND kind) const {
  using namespace SMTParser;
  return kind == NODE_KIND::NT_AND || kind == NODE_KIND::NT_OR ||
         kind == NODE_KIND::NT_NOT || kind == NODE_KIND::NT_IMPLIES ||
         kind == NODE_KIND::NT_XOR ||
         kind ==
             NODE_KIND::NT_EQ_BOOL || // equality on bools is boolean structure
         kind == NODE_KIND::NT_ITE;   // ITE can be structural
}

bool InfoManager::isBooleanStruct(NodeRef node) const {
  using namespace SMTParser;
  if (!node)
    return false;

  NODE_KIND kind = node->getKind();

  // Constants are atoms for our purpose (units)
  if (kind == NODE_KIND::NT_CONST_TRUE || kind == NODE_KIND::NT_CONST_FALSE) {
    return true;
  }

  // If it returns Bool, it *might* be structure.
  // But if it's Eq/Distinct/StrInRe on non-bools, it's an atom.

  auto sort = node->getSort();
  if (!sort || !sort->isBool())
    return false;

  // It is boolean sort. Check if it's a structural operator.
  if (isBooleanOpKind(kind))
    return true;

  // If it's pure boolean variable, it's an atom for SAT, but part of structure?
  // Usually SAT solvers treat variables as atoms.
  // InfoManager just provides helpers.

  return false;
}

} // namespace REGSplit
