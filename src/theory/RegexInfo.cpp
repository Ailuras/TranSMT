/**
 * @file RegexInfo.cpp
 * @brief Implementation of regex atom-variable mappings and character
 * collection
 */

#include "theory/RegexInfo.h"
#include "common/Logger.h"
#include "dag.h"
#include "kind.h"

namespace REGSplit {

void RegexInfo::registerAtom(LitId id, NodeRef node) {
  if (!node)
    return;

  using namespace SMTParser;

  // Only process str.in_re atoms
  if (node->getKind() != NODE_KIND::NT_STR_IN_REG ||
      node->getChildrenSize() < 2) {
    return;
  }

  NodeRef lhs = node->getChild(0);
  NodeRef rhs = node->getChild(1);

  AtomInfo info;
  info.atom_id = id;
  info.node = node;
  info.vars = extractVars(lhs);
  info.possible_chars = extractChars(rhs);
  info.single_var = (info.vars.size() == 1);
  if (info.single_var) {
    info.single_var_name = *info.vars.begin();
  }

  atom_info_[id] = info;

  // Update variable info
  for (const auto &var_name : info.vars) {
    auto &vinfo = var_info_[var_name];
    vinfo.var_name = var_name;
    vinfo.atoms.push_back(id);
    if (info.single_var) {
      vinfo.single_var_atoms.push_back(id);
    }
  }

  // Debug: show actual chars
  std::string chars_str;
  for (char c : info.possible_chars) {
    if (c >= 32 && c < 127) {
      chars_str += c;
    } else {
      chars_str += "[" + std::to_string(static_cast<int>(c)) + "]";
    }
  }
  LOG_DEBUG("RegexInfo: Registered atom ", id, " with ", info.vars.size(),
            " vars, chars='", chars_str, "', single_var=", info.single_var);
}

const AtomInfo *RegexInfo::getAtomInfo(LitId id) const {
  auto it = atom_info_.find(id);
  return it != atom_info_.end() ? &it->second : nullptr;
}

VarCharInfo *RegexInfo::getVarInfo(const std::string &var_name) {
  auto it = var_info_.find(var_name);
  return it != var_info_.end() ? &it->second : nullptr;
}

const VarCharInfo *RegexInfo::getVarInfo(const std::string &var_name) const {
  auto it = var_info_.find(var_name);
  return it != var_info_.end() ? &it->second : nullptr;
}

void RegexInfo::updateVarCharsFromTrueAtoms(
    const std::vector<LitId> &true_atoms) {
  // For each variable, compute intersection of possible chars from all its
  // TRUE atoms
  for (auto &[var_name, var_info] : var_info_) {
    bool first_constraint = true;
    std::set<char> intersection;

    for (LitId atom_id : var_info.atoms) {
      // Check if this atom is in true_atoms
      bool is_true = std::find(true_atoms.begin(), true_atoms.end(), atom_id) !=
                     true_atoms.end();
      if (!is_true)
        continue;

      auto atom_it = atom_info_.find(atom_id);
      if (atom_it == atom_info_.end())
        continue;

      const auto &atom_chars = atom_it->second.possible_chars;
      LOG_DEBUG("RegexInfo: Atom ", atom_id, " for var ", var_name, " has ",
                atom_chars.size(), " chars");

      if (first_constraint) {
        intersection = atom_chars;
        first_constraint = false;
      } else {
        // Compute intersection
        std::set<char> new_intersection;
        for (char c : intersection) {
          if (atom_chars.count(c)) {
            new_intersection.insert(c);
          }
        }
        LOG_DEBUG("RegexInfo: Intersection ", intersection.size(), " -> ",
                  new_intersection.size(), " chars");
        intersection = std::move(new_intersection);
      }
    }

    // Update variable info only if we found at least one TRUE atom
    if (!first_constraint) {
      if (var_info.is_universal) {
        // First concrete constraint
        var_info.allowed_chars = intersection;
        var_info.is_universal = false;
        LOG_DEBUG("RegexInfo: Variable ", var_name,
                  " first constraint: ", intersection.size(), " chars");
      } else {
        // Intersect with existing
        std::set<char> new_allowed;
        for (char c : var_info.allowed_chars) {
          if (intersection.count(c)) {
            new_allowed.insert(c);
          }
        }
        if (new_allowed.size() < var_info.allowed_chars.size()) {
          LOG_DEBUG("RegexInfo: Variable ", var_name,
                    " refined: ", var_info.allowed_chars.size(), " -> ",
                    new_allowed.size(), " chars");
        }
        var_info.allowed_chars = std::move(new_allowed);
      }
    }
  }
}

std::optional<std::set<char>>
RegexInfo::getVarAllowedChars(const std::string &var_name) const {
  auto it = var_info_.find(var_name);
  if (it == var_info_.end() || it->second.is_universal) {
    return std::nullopt; // Universal (no constraint yet)
  }
  return it->second.allowed_chars;
}

void RegexInfo::clear() {
  atom_info_.clear();
  var_info_.clear();
}

// Helper to strip quotes from string constant name
static std::string stripQuotes(const std::string &str) {
  if (str.size() >= 2 && str.front() == '"' && str.back() == '"') {
    return str.substr(1, str.size() - 2);
  }
  return str;
}

std::set<char> RegexInfo::extractChars(NodeRef regex) {
  std::set<char> result;
  if (!regex)
    return result;

  using namespace SMTParser;
  NODE_KIND kind = regex->getKind();

  // String constant: "abc" -> {'a', 'b', 'c'} (skip quote chars)
  if (regex->isCStr()) {
    std::string clean = stripQuotes(regex->getName());
    for (char c : clean) {
      result.insert(c);
    }
    return result;
  }

  // str.to_re "abc"
  if (kind == NODE_KIND::NT_STR_TO_REG && regex->getChildrenSize() > 0) {
    return extractChars(regex->getChild(0));
  }

  // re.range "a" "z" -> {'a', 'b', ..., 'z'}
  if (kind == NODE_KIND::NT_REG_RANGE && regex->getChildrenSize() >= 2) {
    std::string start_str = stripQuotes(regex->getChild(0)->getName());
    std::string end_str = stripQuotes(regex->getChild(1)->getName());
    if (!start_str.empty() && !end_str.empty()) {
      char start = start_str[0];
      char end = end_str[0];
      for (char c = start; c <= end; ++c) {
        result.insert(c);
      }
    }
    return result;
  }

  // re.++, re.union, re.*, re.+ -> recursive collect
  if (kind == NODE_KIND::NT_REG_CONCAT || kind == NODE_KIND::NT_REG_UNION ||
      kind == NODE_KIND::NT_REG_STAR || kind == NODE_KIND::NT_REG_PLUS) {
    for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
      auto child_chars = extractChars(regex->getChild(i));
      result.insert(child_chars.begin(), child_chars.end());
    }
    return result;
  }

  return result;
}

std::set<std::string> RegexInfo::extractVars(NodeRef lhs) {
  std::set<std::string> result;
  if (!lhs)
    return result;

  using namespace SMTParser;

  // Check if it's a variable
  if (isStringVariable(lhs)) {
    result.insert(lhs->getName());
    return result;
  }

  // str.++ - recursive collect
  if (lhs->getKind() == NODE_KIND::NT_STR_CONCAT) {
    for (size_t i = 0; i < lhs->getChildrenSize(); ++i) {
      auto child_vars = extractVars(lhs->getChild(i));
      result.insert(child_vars.begin(), child_vars.end());
    }
  }

  return result;
}

bool RegexInfo::isStringVariable(NodeRef node) const {
  if (!node)
    return false;

  using namespace SMTParser;

  // A string variable is a leaf node with String sort
  if (!node->isLeaf())
    return false;

  auto sort = node->getSort();
  if (!sort)
    return false;

  // Check if sort is String by comparing name
  std::string sort_name = sort->toString();
  return sort_name == "String";
}

void RegexInfo::printStatus() const {
  LOG_INFO("RegexInfo: ", atom_info_.size(), " atoms, ", var_info_.size(),
           " variables");
  for (const auto &[var_name, info] : var_info_) {
    if (info.is_universal) {
      LOG_DEBUG("  ", var_name, ": UNIVERSAL (", info.atoms.size(), " atoms)");
    } else {
      LOG_DEBUG("  ", var_name, ": ", info.allowed_chars.size(), " chars (",
                info.atoms.size(), " atoms, ", info.single_var_atoms.size(),
                " single)");
    }
  }
}

} // namespace REGSplit
