/**
 * @file CharSimplifier.cpp
 * @brief Implementation of character-based regex simplification
 */

#include "theory/simplify/CharSimplifier.h"
#include "Context.h"
#include "dag.h"
#include "kind.h"
#include "utils/Logger.h"

namespace REGSplit {

// Helper to strip quotes from string constant name
static std::string stripQuotes(const std::string &str) {
  if (str.size() >= 2 && str.front() == '"' && str.back() == '"') {
    return str.substr(1, str.size() - 2);
  }
  return str;
}

CharSimplifier::CharSimplifier(Context &ctx)
    : Simplifier(ctx, "CharSimplifier") {}

bool CharSimplifier::shouldProcess(const AtomResult &result) const {
  // Only process TRUE atoms that are str.in_re
  if (result.status != SatStatus::TRUE) {
    return false;
  }
  NodeRef node = getAtom(result.id);
  if (!node) {
    return false;
  }
  return node->getKind() == SMTParser::NODE_KIND::NT_STR_IN_REG;
}

void CharSimplifier::simplify(const std::vector<AtomResult> &atom_results) {
  simplified_count_ = 0;
  simplify_map_.clear();

  // Step 1: Build atom status map for updateVarCharsFromTrueAtoms
  std::vector<bool> atom_status_map(ctx_.info().getAtomCount() + 1, false);
  for (const auto &result : atom_results) {
    if (result.status == SatStatus::TRUE &&
        static_cast<size_t>(result.id) < atom_status_map.size()) {
      atom_status_map[result.id] = true;
    }
  }

  // Step 2: Update variable allowed chars from TRUE atoms
  ctx_.info().updateVarCharsFromTrueAtoms(atom_status_map);

  // Step 3: For each TRUE atom, try to simplify
  for (const auto &result : atom_results) {
    if (!shouldProcess(result)) {
      continue;
    }

    LitId atom_id = result.id;
    const AtomInfo *atom_info = ctx_.info().getAtomInfo(atom_id);
    if (!atom_info || !atom_info->single_var) {
      continue;
    }

    // Get allowed chars for this variable
    auto allowed = ctx_.info().getVarAllowedChars(atom_info->single_var_name);
    if (!allowed) {
      continue; // Still universal, no simplification possible
    }

    if (allowed->none()) {
      LOG_WARN("Variable ", atom_info->single_var_name,
               " has empty allowed chars - UNSAT");
      continue;
    }

    // Get current atom node
    NodeRef current_node = getAtom(atom_id);
    if (!current_node || current_node->getChildrenSize() < 2) {
      continue;
    }

    NodeRef lhs = current_node->getChild(0);
    NodeRef rhs = current_node->getChild(1);

    // Simplify the regex (RHS)
    NodeRef simplified_rhs = removeTabuChars(rhs, *allowed);

    if (!simplified_rhs) {
      LOG_DEBUG("CharSimplifier: Atom ", atom_id, " simplified to FALSE");
      continue;
    }

    // Check if actually changed
    if (simplified_rhs == rhs) {
      continue;
    }

    // Create new atom with simplified RHS
    using namespace SMTParser;
    NodeRef new_atom = std::make_shared<DAGNode>(
        current_node->getSort(), NODE_KIND::NT_STR_IN_REG, "str.in_re",
        std::vector<NodeRef>{lhs, simplified_rhs});

    // Record mapping for batch replacement
    simplify_map_[current_node] = new_atom;
    simplified_count_++;
  }

  // Step 4: Apply batch replacement if any simplifications were made
  if (!simplify_map_.empty()) {
    LOG_INFO("CharSimplifier: Applying ", simplify_map_.size(),
             " simplifications");

    auto assertions = ctx_.parser().getAssertions();
    std::vector<NodeRef> new_assertions;
    new_assertions.reserve(assertions.size());

    for (const auto &assertion : assertions) {
      NodeRef replaced = ctx_.parser().replaceAtoms(assertion, simplify_map_);
      new_assertions.push_back(replaced);
    }

    ctx_.parser().setAssertions(new_assertions);

    LOG_INFO("CharSimplifier: Simplified ", simplified_count_, " atoms");
  }
}

NodeRef CharSimplifier::removeTabuChars(NodeRef regex,
                                        const CharBitSet &allowed) {
  if (!regex)
    return nullptr;

  using namespace SMTParser;
  NODE_KIND kind = regex->getKind();

  // String constant
  if (regex->isCStr()) {
    const std::string &str = regex->getName();
    if (str.empty())
      return regex;
    if (!isAllowed(str, allowed))
      return nullptr;
    return regex;
  }

  // str.to_re "..."
  if (kind == NODE_KIND::NT_STR_TO_REG && regex->getChildrenSize() > 0) {
    NodeRef child = regex->getChild(0);
    if (child->isCStr()) {
      const std::string &str = child->getName();
      if (str.empty())
        return regex;
      if (!isAllowed(str, allowed))
        return nullptr;
    }
    return regex;
  }

  // re.range "a" "z"
  if (kind == NODE_KIND::NT_REG_RANGE && regex->getChildrenSize() >= 2) {
    std::string start_str = stripQuotes(regex->getChild(0)->getName());
    std::string end_str = stripQuotes(regex->getChild(1)->getName());
    if (start_str.empty() || end_str.empty())
      return regex;

    char start_c = start_str[0];
    char end_c = end_str[0];
    return optimizeRange(start_c, end_c, allowed, regex->getSort());
  }

  // re.++ (concat)
  if (kind == NODE_KIND::NT_REG_CONCAT) {
    std::vector<NodeRef> new_children;
    for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
      NodeRef simplified = removeTabuChars(regex->getChild(i), allowed);
      if (!simplified)
        return nullptr;

      if (simplified->getKind() == NODE_KIND::NT_STR_TO_REG &&
          simplified->getChildrenSize() > 0 &&
          simplified->getChild(0)->isCStr() &&
          simplified->getChild(0)->getName().empty()) {
        continue;
      }
      new_children.push_back(simplified);
    }

    if (new_children.empty()) {
      return std::make_shared<DAGNode>(
          regex->getSort(), NODE_KIND::NT_STR_TO_REG, "str.to_re",
          std::vector<NodeRef>{std::make_shared<DAGNode>("")});
    }
    if (new_children.size() == 1)
      return new_children[0];

    return std::make_shared<DAGNode>(regex->getSort(), NODE_KIND::NT_REG_CONCAT,
                                     "re.++", new_children);
  }

  // re.union
  if (kind == NODE_KIND::NT_REG_UNION) {
    std::vector<NodeRef> new_children;
    for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
      NodeRef simplified = removeTabuChars(regex->getChild(i), allowed);
      if (simplified) {
        new_children.push_back(simplified);
      }
    }

    if (new_children.empty())
      return nullptr;
    if (new_children.size() == 1)
      return new_children[0];

    return std::make_shared<DAGNode>(regex->getSort(), NODE_KIND::NT_REG_UNION,
                                     "re.union", new_children);
  }

  // re.* and re.+
  if (kind == NODE_KIND::NT_REG_STAR || kind == NODE_KIND::NT_REG_PLUS) {
    NodeRef body = removeTabuChars(regex->getChild(0), allowed);
    if (!body) {
      if (kind == NODE_KIND::NT_REG_STAR) {
        return std::make_shared<DAGNode>(
            regex->getSort(), NODE_KIND::NT_STR_TO_REG, "str.to_re",
            std::vector<NodeRef>{std::make_shared<DAGNode>("")});
      } else {
        return nullptr;
      }
    }
    return std::make_shared<DAGNode>(regex->getSort(), kind,
                                     kind == NODE_KIND::NT_REG_STAR ? "re.*"
                                                                    : "re.+",
                                     std::vector<NodeRef>{body});
  }

  return regex;
}

NodeRef CharSimplifier::optimizeRange(char start, char end,
                                      const CharBitSet &allowed, SortRef sort) {
  using namespace SMTParser;

  std::vector<char> valid_chars;
  for (char c = start; c <= end; ++c) {
    if (allowed.test(c)) {
      valid_chars.push_back(c);
    }
  }

  if (valid_chars.empty())
    return nullptr;

  std::vector<std::pair<char, char>> ranges;
  char range_start = valid_chars[0];
  char range_end = range_start;

  for (size_t i = 1; i < valid_chars.size(); ++i) {
    if (valid_chars[i] == range_end + 1) {
      range_end = valid_chars[i];
    } else {
      ranges.emplace_back(range_start, range_end);
      range_start = valid_chars[i];
      range_end = range_start;
    }
  }
  ranges.emplace_back(range_start, range_end);

  std::vector<NodeRef> union_children;
  for (const auto &[rs, re] : ranges) {
    if (rs == re) {
      std::string quoted_char = "\"" + std::string(1, rs) + "\"";
      auto char_node = std::make_shared<DAGNode>(quoted_char);
      union_children.push_back(
          std::make_shared<DAGNode>(sort, NODE_KIND::NT_STR_TO_REG, "str.to_re",
                                    std::vector<NodeRef>{char_node}));
    } else {
      std::string quoted_start = "\"" + std::string(1, rs) + "\"";
      std::string quoted_end = "\"" + std::string(1, re) + "\"";
      auto start_node = std::make_shared<DAGNode>(quoted_start);
      auto end_node = std::make_shared<DAGNode>(quoted_end);
      union_children.push_back(std::make_shared<DAGNode>(
          sort, NODE_KIND::NT_REG_RANGE, "re.range",
          std::vector<NodeRef>{start_node, end_node}));
    }
  }

  if (union_children.size() == 1)
    return union_children[0];

  return std::make_shared<DAGNode>(sort, NODE_KIND::NT_REG_UNION, "re.union",
                                   union_children);
}

bool CharSimplifier::isAllowed(const std::string &str,
                               const CharBitSet &allowed) {
  for (char c : str) {
    if (c == '"')
      continue;
    if (!allowed.test(c))
      return false;
  }
  return true;
}

} // namespace REGSplit
