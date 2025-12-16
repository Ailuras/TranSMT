/**
 * @file CharSimplifier.cpp
 * @brief Implementation of character-based regex simplification
 */

#include "theory/CharSimplifier.h"
#include "InfoManager.h"
#include "common/Logger.h"
#include "dag.h"
#include "kind.h"
#include <algorithm>

namespace REGSplit {

// Helper to strip quotes from string constant name
static std::string stripQuotes(const std::string &str) {
  if (str.size() >= 2 && str.front() == '"' && str.back() == '"') {
    return str.substr(1, str.size() - 2);
  }
  return str;
}

CharSimplifier::CharSimplifier(RegexInfo &regex_info, InfoManager &info)
    : regex_info_(regex_info), info_(info) {}

bool CharSimplifier::simplify(
    const std::unordered_map<LitId, bool> &atom_status) {
  simplified_count_ = 0;
  bool changed = false;

  // Step 1: Collect TRUE atoms
  std::vector<LitId> true_atoms;
  for (const auto &[id, status] : atom_status) {
    if (status) {
      true_atoms.push_back(id);
    }
  }

  // Step 2: Update variable allowed chars from TRUE atoms
  regex_info_.updateVarCharsFromTrueAtoms(true_atoms);

  // Step 3: For each variable, simplify its single-var atoms
  for (size_t i = 0; i < info_.getAtomCount(); ++i) {
    LitId atom_id = static_cast<LitId>(i + 1);

    const AtomInfo *atom_info = regex_info_.getAtomInfo(atom_id);
    if (!atom_info || !atom_info->single_var)
      continue;

    // Get allowed chars for this variable
    auto allowed = regex_info_.getVarAllowedChars(atom_info->single_var_name);
    if (!allowed)
      continue; // Still universal, no simplification possible

    if (allowed->empty()) {
      LOG_WARN("Variable ", atom_info->single_var_name,
               " has empty allowed chars - UNSAT");
      continue;
    }

    // Get current atom node
    NodeRef current_node = info_.getAtom(atom_id);
    if (!current_node)
      continue;

    using namespace SMTParser;
    if (current_node->getKind() != NODE_KIND::NT_STR_IN_REG ||
        current_node->getChildrenSize() < 2)
      continue;

    NodeRef lhs = current_node->getChild(0);
    NodeRef rhs = current_node->getChild(1);

    // Simplify the regex (RHS)
    NodeRef simplified_rhs = removeTabuChars(rhs, *allowed);

    if (!simplified_rhs) {
      // Regex became empty/impossible
      LOG_DEBUG("CharSimplifier: Atom ", atom_id, " simplified to FALSE");
      // TODO: Handle this case - mark as conflict?
      continue;
    }

    // Check if actually changed (use dumpSMTLIB2 for full comparison)
    std::string before = SMTParser::dumpSMTLIB2(rhs);
    std::string after = SMTParser::dumpSMTLIB2(simplified_rhs);
    LOG_DEBUG("CharSimplifier: Atom ", atom_id, " rhs before='", before,
              "' after='", after, "'");
    if (before == after) {
      continue; // No change
    }

    // Create new atom with simplified RHS
    NodeRef new_atom = std::make_shared<DAGNode>(
        current_node->getSort(), NODE_KIND::NT_STR_IN_REG, "str.in_re",
        std::vector<NodeRef>{lhs, simplified_rhs});

    // Replace in InfoManager
    // Note: This directly modifies the stored atom
    info_.replaceAtom(atom_id, new_atom);

    simplified_count_++;
    changed = true;
    LOG_DEBUG("CharSimplifier: Simplified atom ", atom_id);
  }

  if (simplified_count_ > 0) {
    LOG_INFO("CharSimplifier: Simplified ", simplified_count_, " atoms");
  }

  return changed;
}

NodeRef CharSimplifier::removeTabuChars(NodeRef regex,
                                        const std::set<char> &allowed) {
  if (!regex)
    return nullptr;

  using namespace SMTParser;
  NODE_KIND kind = regex->getKind();

  // String constant
  if (regex->isCStr()) {
    const std::string &str = regex->getName();
    if (str.empty())
      return regex; // Empty string is always allowed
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
        return nullptr; // Any part impossible -> whole impossible

      // Skip empty strings in concat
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
      // Skip nullptr (impossible branches)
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
        // re.* of impossible -> empty string
        return std::make_shared<DAGNode>(
            regex->getSort(), NODE_KIND::NT_STR_TO_REG, "str.to_re",
            std::vector<NodeRef>{std::make_shared<DAGNode>("")});
      } else {
        // re.+ of impossible -> impossible
        return nullptr;
      }
    }
    return std::make_shared<DAGNode>(regex->getSort(), kind,
                                     kind == NODE_KIND::NT_REG_STAR ? "re.*"
                                                                    : "re.+",
                                     std::vector<NodeRef>{body});
  }

  // Default: return as-is
  return regex;
}

NodeRef CharSimplifier::optimizeRange(char start, char end,
                                      const std::set<char> &allowed,
                                      SortRef sort) {
  using namespace SMTParser;

  // Find valid chars in range
  std::vector<char> valid_chars;
  for (char c = start; c <= end; ++c) {
    if (allowed.count(c)) {
      valid_chars.push_back(c);
    }
  }

  if (valid_chars.empty())
    return nullptr;

  // Find contiguous ranges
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

  // Build result
  std::vector<NodeRef> union_children;
  for (const auto &[rs, re] : ranges) {
    if (rs == re) {
      // Single char - use quoted format for string constant
      std::string quoted_char = "\"" + std::string(1, rs) + "\"";
      auto char_node = std::make_shared<DAGNode>(quoted_char);
      union_children.push_back(
          std::make_shared<DAGNode>(sort, NODE_KIND::NT_STR_TO_REG, "str.to_re",
                                    std::vector<NodeRef>{char_node}));
    } else {
      // Range - use quoted format for string constants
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
                               const std::set<char> &allowed) {
  for (char c : str) {
    // Skip quote characters that may be part of the string representation
    if (c == '"')
      continue;
    if (!allowed.count(c))
      return false;
  }
  return true;
}

} // namespace REGSplit
