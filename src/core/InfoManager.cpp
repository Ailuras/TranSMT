/**
 * @file core/InfoManager.cpp
 * @brief Simplified InfoManager implementation (NodeRef-based)
 */

#include "core/InfoManager.h"
#include "core/ParserWrapper.h"
#include "kind.h"
#include "utils/Logger.h"

namespace REGSplit {

InfoManager::InfoManager(ParserWrapper &parser) : parser_(parser) {}

// ==========================================================================
// New Variable Tracking
// ==========================================================================

void InfoManager::markNew(NodeRef node) {
  if (node) {
    new_atoms_.insert(node);
  }
}

bool InfoManager::isNew(NodeRef node) const {
  return new_atoms_.find(node) != new_atoms_.end();
}

void InfoManager::resetNewFlags() { new_atoms_.clear(); }

// ==========================================================================
// Lemma Management
// ==========================================================================

void InfoManager::addLemma(NodeRef lemma_expr, const std::string &type,
                           const std::string &comment) {
  if (!lemma_expr) {
    LOG_WARN("Attempted to add null lemma");
    return;
  }

  Lemma lemma;
  lemma.id = next_lemma_id_++;
  lemma.formula = lemma_expr;
  lemma.type = type;
  lemma.comment = comment;

  lemmas_.push_back(lemma);
  LOG_DEBUG("Added lemma #", lemma.id, " type=", type);
}

// ==========================================================================
// Variable Scanning
// ==========================================================================

void InfoManager::scanVariables() {
  variables_.clear();
  auto vars = parser_.getVariables();
  for (const auto &var : vars) {
    // All our variables are String type
    variables_.emplace_back(var->getName(), "String");
  }
  LOG_DEBUG("Scanned ", variables_.size(), " variables");
}

// ==========================================================================
// Assertion Access
// ==========================================================================

std::vector<NodeRef> InfoManager::getAssertions() const {
  return parser_.getAssertions();
}

// ==========================================================================
// Boolean Structure Check
// ==========================================================================

bool InfoManager::isBooleanStruct(NodeRef node) const {
  if (!node)
    return false;
  return isBooleanOpKind(node->getKind());
}

bool InfoManager::isBooleanOpKind(SMTParser::NODE_KIND kind) const {
  using namespace SMTParser;
  switch (kind) {
  case NODE_KIND::NT_AND:
  case NODE_KIND::NT_OR:
  case NODE_KIND::NT_NOT:
  case NODE_KIND::NT_IMPLIES:
  case NODE_KIND::NT_XOR:
    return true;
  default:
    return false;
  }
}

// Static helper for character extraction from regex
CharBitSet InfoManager::extractChars(NodeRef regex) {
  CharBitSet result;
  if (!regex)
    return result;

  using namespace SMTParser;
  NODE_KIND kind = regex->getKind();

  // String constant
  if (regex->isCStr()) {
    for (char c : regex->getName()) {
      if (c != '"') {
        result.set(c);
      }
    }
    return result;
  }

  // str.to_re "..."
  if (kind == NODE_KIND::NT_STR_TO_REG && regex->getChildrenSize() > 0) {
    return extractChars(regex->getChild(0));
  }

  // re.range "a" "z"
  if (kind == NODE_KIND::NT_REG_RANGE && regex->getChildrenSize() >= 2) {
    std::string start = regex->getChild(0)->getName();
    std::string end = regex->getChild(1)->getName();
    char start_c = (start.size() > 1 && start[0] == '"') ? start[1] : start[0];
    char end_c = (end.size() > 1 && end[0] == '"') ? end[1] : end[0];
    for (char c = start_c; c <= end_c; ++c) {
      result.set(c);
    }
    return result;
  }

  // Recurse into children
  for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
    CharBitSet child_chars = extractChars(regex->getChild(i));
    result |= child_chars;
  }

  return result;
}

} // namespace REGSplit
