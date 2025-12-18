/**
 * @file InfoManager.cpp
 * @brief InfoManager class implementation
 */

#include "core/InfoManager.h"
#include "core/ParserWrapper.h"
#include "kind.h"
#include "preprocess/Rewriter.h"
#include "utils/Comment.h"
#include "utils/Logger.h"

namespace REGSplit {

// Helper to strip quotes from string constant name
static std::string stripQuotes(const std::string &str) {
  if (str.size() >= 2 && str.front() == '"' && str.back() == '"') {
    return str.substr(1, str.size() - 2);
  }
  return str;
}

InfoManager::InfoManager(ParserWrapper &parser) : parser_(parser) {}

void InfoManager::loadAssertions() {
  // No copy needed - assertions are stored in parser
  LOG_INFO("Loaded ", parser_.getAssertions().size(),
           " assertions from parser");
}

std::vector<NodeRef> InfoManager::getAssertions() const {
  return parser_.getAssertions();
}

void InfoManager::loadscanVariables() {
  auto vars = parser_.getVariables();
  variables_.reserve(vars.size());

  for (auto &var : vars) {
    std::string name = var->getName();
    std::string sort_name = var->getSort()->toString();
    variables_.emplace_back(name, sort_name);
    LOG_DEBUG("Variable: ", name, " : ", sort_name);
  }
  LOG_INFO("Scanned ", variables_.size(), " variables");
}

// =============================================================================
// Atom Management (Refactored for AtomRecord)
// =============================================================================

std::pair<LitId, bool> InfoManager::registerOrGetAtom(NodeRef rewritten_node) {
  if (!rewritten_node)
    return {0, false};

  // Check if already registered (pointer-based deduplication)
  auto it = rewritten_to_id_.find(rewritten_node);
  if (it != rewritten_to_id_.end()) {
    // Existing atom, mark as not new
    atoms_[it->second].is_new = false;
    return {it->second, false};
  }

  // New atom - assign ID and create record
  LitId id = next_atom_id_++;

  AtomRecord record;
  record.id = id;
  record.node =
      rewritten_node; // Store original form (same as rewritten in this flow)
  record.rewritten = rewritten_node;
  record.is_new = true;

  // Expand atoms_ vector if needed
  if (static_cast<size_t>(id) >= atoms_.size()) {
    atoms_.resize(static_cast<size_t>(id) + 1);
  }
  atoms_[id] = record;
  rewritten_to_id_[rewritten_node] = id;

  LOG_DEBUG("Registered Atom(", id,
            ", new): ", Comment::toReadable(rewritten_node));
  return {id, true};
}

const AtomRecord &InfoManager::getAtomRecord(LitId id) const {
  static const AtomRecord empty_record{};
  if (id > 0 && static_cast<size_t>(id) < atoms_.size()) {
    return atoms_[id];
  }
  return empty_record;
}

NodeRef InfoManager::getAtom(LitId id) const {
  if (id > 0 && static_cast<size_t>(id) < atoms_.size()) {
    return atoms_[id].rewritten;
  }
  return nullptr;
}

void InfoManager::resetNewFlags() {
  for (auto &atom : atoms_) {
    atom.is_new = false;
  }
  LOG_DEBUG("Reset is_new flags for all atoms");
}

// =============================================================================
// Lemma Management
// =============================================================================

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
  LOG_DEBUG("Added Lemma(", l.id, ") [", type,
            "]: ", SMTParser::dumpSMTLIB2(lemma_expr));
}

// =============================================================================
// Boolean Structure Checking
// =============================================================================

bool InfoManager::isBooleanOpKind(SMTParser::NODE_KIND kind) const {
  using namespace SMTParser;
  return kind == NODE_KIND::NT_AND || kind == NODE_KIND::NT_OR ||
         kind == NODE_KIND::NT_NOT || kind == NODE_KIND::NT_IMPLIES ||
         kind == NODE_KIND::NT_XOR || kind == NODE_KIND::NT_EQ_BOOL ||
         kind == NODE_KIND::NT_ITE;
}

bool InfoManager::isBooleanStruct(NodeRef node) const {
  using namespace SMTParser;
  if (!node)
    return false;

  NODE_KIND kind = node->getKind();

  if (kind == NODE_KIND::NT_CONST_TRUE || kind == NODE_KIND::NT_CONST_FALSE) {
    return true;
  }

  auto sort = node->getSort();
  if (!sort || !sort->isBool())
    return false;

  if (isBooleanOpKind(kind))
    return true;

  return false;
}

// =============================================================================
// Regex Atom Info (Merged from RegexInfo)
// =============================================================================

void InfoManager::registerRegexAtom(LitId id, NodeRef node) {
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
  info.vars = extractVars(lhs);
  info.possible_chars = extractChars(rhs);
  info.single_var = (info.vars.size() == 1);
  if (info.single_var) {
    info.single_var_name = *info.vars.begin();
  }

  regex_atom_info_[id] = info;

  // Update variable info
  for (const auto &var_name : info.vars) {
    auto &vinfo = var_char_info_[var_name];
    vinfo.var_name = var_name;
    vinfo.atoms.push_back(id);
    if (info.single_var) {
      vinfo.single_var_atoms.push_back(id);
    }
  }

  LOG_DEBUG("InfoManager: Registered regex atom ", id, " with ",
            info.vars.size(), " vars, char_count=", info.possible_chars.count(),
            ", single_var=", info.single_var);
}

const AtomInfo *InfoManager::getAtomInfo(LitId id) const {
  auto it = regex_atom_info_.find(id);
  return it != regex_atom_info_.end() ? &it->second : nullptr;
}

VarCharInfo *InfoManager::getVarInfo(const std::string &var_name) {
  auto it = var_char_info_.find(var_name);
  return it != var_char_info_.end() ? &it->second : nullptr;
}

const VarCharInfo *InfoManager::getVarInfo(const std::string &var_name) const {
  auto it = var_char_info_.find(var_name);
  return it != var_char_info_.end() ? &it->second : nullptr;
}

void InfoManager::updateVarCharsFromTrueAtoms(
    const std::vector<bool> &atom_status_map) {
  for (auto &[var_name, var_info] : var_char_info_) {
    bool first_constraint = true;
    CharBitSet intersection;

    for (LitId atom_id : var_info.atoms) {
      // O(1) status check
      if (static_cast<size_t>(atom_id) >= atom_status_map.size() ||
          !atom_status_map[atom_id]) {
        continue;
      }

      auto atom_it = regex_atom_info_.find(atom_id);
      if (atom_it == regex_atom_info_.end())
        continue;

      const auto &atom_chars = atom_it->second.possible_chars;

      if (first_constraint) {
        intersection = atom_chars;
        first_constraint = false;
      } else {
        intersection &= atom_chars;
      }

      if (intersection.none()) {
        break;
      }
    }

    if (!first_constraint) {
      if (var_info.is_universal) {
        var_info.allowed_chars = intersection;
        var_info.is_universal = false;
        LOG_DEBUG("InfoManager: Variable ", var_name,
                  " first constraint: ", intersection.count(), " chars");
      } else {
        size_t old_size = var_info.allowed_chars.count();
        var_info.allowed_chars &= intersection;
        size_t new_size = var_info.allowed_chars.count();
        if (new_size < old_size) {
          LOG_DEBUG("InfoManager: Variable ", var_name, " refined: ", old_size,
                    " -> ", new_size, " chars");
        }
      }
    }
  }
}

std::optional<CharBitSet>
InfoManager::getVarAllowedChars(const std::string &var_name) const {
  auto it = var_char_info_.find(var_name);
  if (it == var_char_info_.end() || it->second.is_universal) {
    return std::nullopt;
  }
  return it->second.allowed_chars;
}

void InfoManager::clearRegexInfo() {
  regex_atom_info_.clear();
  var_char_info_.clear();
}

CharBitSet InfoManager::extractChars(NodeRef regex) {
  CharBitSet result;
  if (!regex)
    return result;

  using namespace SMTParser;
  NODE_KIND kind = regex->getKind();

  // String constant
  if (regex->isCStr()) {
    std::string clean = stripQuotes(regex->getName());
    for (char c : clean) {
      result.set(c);
    }
    return result;
  }

  // str.to_re
  if (kind == NODE_KIND::NT_STR_TO_REG && regex->getChildrenSize() > 0) {
    return extractChars(regex->getChild(0));
  }

  // re.range
  if (kind == NODE_KIND::NT_REG_RANGE && regex->getChildrenSize() >= 2) {
    std::string start_str = stripQuotes(regex->getChild(0)->getName());
    std::string end_str = stripQuotes(regex->getChild(1)->getName());
    if (!start_str.empty() && !end_str.empty()) {
      char start = start_str[0];
      char end = end_str[0];
      for (char c = start; c <= end; ++c) {
        result.set(c);
      }
    }
    return result;
  }

  // Recursive cases: re.++, re.union, re.*, re.+
  if (kind == NODE_KIND::NT_REG_CONCAT || kind == NODE_KIND::NT_REG_UNION ||
      kind == NODE_KIND::NT_REG_STAR || kind == NODE_KIND::NT_REG_PLUS) {
    for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
      auto child_chars = extractChars(regex->getChild(i));
      result |= child_chars;
    }
    return result;
  }

  return result;
}

std::set<std::string> InfoManager::extractVars(NodeRef lhs) {
  std::set<std::string> result;
  if (!lhs)
    return result;

  using namespace SMTParser;

  if (isStringVariable(lhs)) {
    result.insert(lhs->getName());
    return result;
  }

  if (lhs->getKind() == NODE_KIND::NT_STR_CONCAT) {
    for (size_t i = 0; i < lhs->getChildrenSize(); ++i) {
      auto child_vars = extractVars(lhs->getChild(i));
      result.insert(child_vars.begin(), child_vars.end());
    }
  }

  return result;
}

bool InfoManager::isStringVariable(NodeRef node) const {
  if (!node)
    return false;

  using namespace SMTParser;

  if (!node->isLeaf())
    return false;

  auto sort = node->getSort();
  if (!sort)
    return false;

  return sort->toString() == "String";
}

void InfoManager::printRegexStatus() const {
  LOG_INFO("InfoManager: ", regex_atom_info_.size(), " regex atoms, ",
           var_char_info_.size(), " variables");
  for (const auto &[var_name, info] : var_char_info_) {
    if (info.is_universal) {
      LOG_DEBUG("  ", var_name, ": UNIVERSAL (", info.atoms.size(), " atoms)");
    } else {
      LOG_DEBUG("  ", var_name, ": ", info.allowed_chars.count(), " chars (",
                info.atoms.size(), " atoms, ", info.single_var_atoms.size(),
                " single)");
    }
  }
}

} // namespace REGSplit
