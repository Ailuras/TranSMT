/**
 * @file LemmaGenerator.cpp
 * @brief Implementation of LemmaGenerator base class
 */

#include "theory/lemma/LemmaGenerator.h"
#include "Context.h"
#include "dag.h"
#include "kind.h"
#include "utils/Logger.h"

namespace REGSplit {

LemmaGenerator::LemmaGenerator(Context &ctx, const std::string &name)
    : ctx_(ctx), name_(name) {}

bool LemmaGenerator::shouldProcess(const AtomResult &result) const {
  // If we've already generated lemmas for this atom and it's not a new/modified
  // assertion in this iteration, we can skip it.
  if (isProcessed(result.id) && !result.is_new) {
    return false;
  }

  // Basic check: must be a valid atom node
  NodeRef node = ctx_.info().getAtom(result.id);
  return node != nullptr;
}

void LemmaGenerator::reset() {
  processed_atoms_.clear();
  lemma_count_ = 0;
}

void LemmaGenerator::markProcessed(LitId id) { processed_atoms_.insert(id); }

bool LemmaGenerator::isProcessed(LitId id) const {
  return processed_atoms_.find(id) != processed_atoms_.end();
}

NodeRef LemmaGenerator::mkImplication(NodeRef premise, NodeRef conclusion) {
  // A → B  ≡  ¬A ∨ B
  NodeRef not_premise = mkNot(premise);
  return mkOr({not_premise, conclusion});
}

NodeRef LemmaGenerator::mkImplication(LitId premise_id, LitId conclusion_id) {
  NodeRef premise = getAtom(premise_id);
  NodeRef conclusion = getAtom(conclusion_id);
  if (!premise || !conclusion) {
    LOG_WARN(name_, ": Cannot create implication - invalid atom IDs");
    return nullptr;
  }
  return mkImplication(premise, conclusion);
}

NodeRef LemmaGenerator::mkOr(const std::vector<NodeRef> &nodes) {
  if (nodes.empty())
    return nullptr;
  if (nodes.size() == 1)
    return nodes[0];

  using namespace SMTParser;
  return std::make_shared<DAGNode>(nodes[0]->getSort(), NODE_KIND::NT_OR, "or",
                                   nodes);
}

NodeRef LemmaGenerator::mkAnd(const std::vector<NodeRef> &nodes) {
  if (nodes.empty())
    return nullptr;
  if (nodes.size() == 1)
    return nodes[0];

  using namespace SMTParser;
  return std::make_shared<DAGNode>(nodes[0]->getSort(), NODE_KIND::NT_AND,
                                   "and", nodes);
}

NodeRef LemmaGenerator::mkNot(NodeRef node) {
  if (!node)
    return nullptr;

  using namespace SMTParser;
  return std::make_shared<DAGNode>(node->getSort(), NODE_KIND::NT_NOT, "not",
                                   std::vector<NodeRef>{node});
}

NodeRef LemmaGenerator::getAtom(LitId id) const {
  return ctx_.info().getAtom(id);
}

bool LemmaGenerator::isStrInRe(NodeRef node) const {
  if (!node)
    return false;
  return node->getKind() == SMTParser::NODE_KIND::NT_STR_IN_REG;
}

} // namespace REGSplit
