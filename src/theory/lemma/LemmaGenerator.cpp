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

bool LemmaGenerator::shouldProcess(const AtomInfo &info) const {
  NodeRef atom = getAtom(info);

  // Skip if already processed and not new
  if (isProcessed(atom) && !info.is_new) {
    return false;
  }

  return atom != nullptr;
}

void LemmaGenerator::reset() {
  processed_atoms_.clear();
  lemma_count_ = 0;
}

void LemmaGenerator::markProcessed(NodeRef atom) {
  processed_atoms_.insert(atom);
}

bool LemmaGenerator::isProcessed(NodeRef atom) const {
  return processed_atoms_.find(atom) != processed_atoms_.end();
}

NodeRef LemmaGenerator::getAtom(const AtomInfo &info) const {
  return ctx_.parser().getCNFAtom(info.bool_var);
}

NodeRef LemmaGenerator::mkImplication(NodeRef premise, NodeRef conclusion) {
  // A → B  ≡  ¬A ∨ B
  NodeRef not_premise = mkNot(premise);
  return mkOr({not_premise, conclusion});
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

bool LemmaGenerator::isStrInRe(NodeRef node) const {
  if (!node)
    return false;
  return node->getKind() == SMTParser::NODE_KIND::NT_STR_IN_REG;
}

} // namespace REGSplit
