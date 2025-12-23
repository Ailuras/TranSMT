/**
 * @file Context.cpp
 * @brief Implementation of unified Context class
 *
 * NEW ARCHITECTURE: Direct atom ↔ index mapping (no bool_var layer)
 */

#include "Context.h"
#include "dag.h"
#include "utils/Logger.h"
#include <cstdlib>

namespace REGSplit {

Context::Context() : parser_() {}

Context::~Context() = default;

// ==========================================================================
// Atom-Index Mapping (UNIFIED ARCHITECTURE)
// ==========================================================================

int Context::getOrCreateAtomIndex(NodeRef atom, AtomType type, int iteration) {
  if (!atom)
    return 0;

  // ✅ Embed rewriter: canonicalize atom before registration
  NodeRef canonical = Rewriter::rewrite(atom);
  if (!canonical) {
    canonical = atom; // Fallback if rewrite fails
  }

  // Check if already exists (using canonical form)
  auto it = atom_to_index_.find(canonical);
  if (it != atom_to_index_.end()) {
    return it->second; // Auto-deduplication
  }

  // Allocate new index
  int idx = next_index_++;
  atom_to_index_[canonical] = idx;

  // Expand vector if needed
  if (idx >= static_cast<int>(atom_infos_.size())) {
    atom_infos_.resize(idx + 1);
  }

  // Initialize AtomInfo with canonical atom
  atom_infos_[idx] = AtomInfo(idx, canonical, type, iteration);

  LOG_DEBUG("Registered theory atom[", idx,
            "]: ", SMTParser::dumpSMTLIB2(canonical));

  return idx;
}

int Context::allocateAuxiliaryVar(AtomType type, int iteration) {
  // Allocate new index for auxiliary variable (no atom)
  int idx = next_index_++;

  // Expand vector if needed
  if (idx >= static_cast<int>(atom_infos_.size())) {
    atom_infos_.resize(idx + 1);
  }

  // Initialize AtomInfo with null atom (auxiliary variable)
  atom_infos_[idx] = AtomInfo(idx, nullptr, type, iteration);

  LOG_DEBUG("Allocated auxiliary var[", idx, "] type=", static_cast<int>(type));

  return idx;
}

// ==========================================================================
// New Interfaces for Preprocessing
// ==========================================================================

AtomInfo *Context::getAtomInfoByIndexMutable(int index) {
  if (index > 0 && index < static_cast<int>(atom_infos_.size())) {
    return &atom_infos_[index];
  }
  return nullptr;
}

int Context::getIndexByAtom(NodeRef atom) const {
  if (!atom)
    return 0;

  auto it = atom_to_index_.find(atom);
  return (it != atom_to_index_.end()) ? it->second : 0;
}

void Context::removeAtomFromMap(NodeRef atom) {
  if (atom) {
    atom_to_index_.erase(atom);
  }
}

void Context::updateAtomInMap(NodeRef old_atom, NodeRef new_atom, int index) {
  if (old_atom) {
    atom_to_index_.erase(old_atom);
  }
  if (new_atom) {
    atom_to_index_[new_atom] = index;
  }
}

void Context::replaceIndexInCNF(int from_idx, int to_idx) {
  for (auto &clause : cnf_.clauses) {
    for (int &lit : clause) {
      int var = std::abs(lit);
      if (var == from_idx) {
        lit = (lit > 0) ? to_idx : -to_idx;
      }
    }
  }
  LOG_DEBUG("Replaced index ", from_idx, " -> ", to_idx, " in CNF");
}

// ==========================================================================
// Atom Info Access
// ==========================================================================

const AtomInfo *Context::getAtomInfo(NodeRef atom) const {
  if (!atom)
    return nullptr;
  auto it = atom_to_index_.find(atom);
  if (it == atom_to_index_.end())
    return nullptr;
  int idx = it->second;
  if (idx <= 0 || idx >= static_cast<int>(atom_infos_.size()))
    return nullptr;
  if (atom_infos_[idx].isTombstone())
    return nullptr;
  return &atom_infos_[idx];
}

AtomInfo *Context::getAtomInfoMutable(NodeRef atom) {
  return const_cast<AtomInfo *>(
      static_cast<const Context *>(this)->getAtomInfo(atom));
}

const AtomInfo *Context::getAtomInfoByIndex(int index) const {
  if (index <= 0 || index >= static_cast<int>(atom_infos_.size()))
    return nullptr;
  if (atom_infos_[index].isTombstone())
    return nullptr;
  return &atom_infos_[index];
}

NodeRef Context::getAtomByIndex(int index) const {
  const AtomInfo *info = getAtomInfoByIndex(index);
  return info ? info->atom : nullptr;
}

void Context::setAtomStatus(NodeRef atom, SatStatus status) {
  auto it = atom_to_index_.find(atom);
  if (it != atom_to_index_.end()) {
    int idx = it->second;
    if (idx > 0 && idx < static_cast<int>(atom_infos_.size())) {
      atom_infos_[idx].status = status;
    }
  }
}

void Context::setAtomStatusByIndex(int index, SatStatus status) {
  if (index > 0 && index < static_cast<int>(atom_infos_.size())) {
    atom_infos_[index].status = status;
  }
}

void Context::removeAtom(NodeRef atom) {
  auto it = atom_to_index_.find(atom);
  if (it == atom_to_index_.end())
    return;

  int idx = it->second;
  if (idx > 0 && idx < static_cast<int>(atom_infos_.size())) {
    atom_infos_[idx].index = 0; // Tombstone marker
    atom_infos_[idx].atom = nullptr;
  }
  atom_to_index_.erase(it);

  LOG_DEBUG("Removed atom[", idx, "] (tombstone)");
}

std::vector<AtomInfo> Context::getAtomInfos() const {
  std::vector<AtomInfo> result;
  for (size_t i = 1; i < atom_infos_.size(); ++i) {
    if (!atom_infos_[i].isTombstone()) {
      result.push_back(atom_infos_[i]);
    }
  }
  return result;
}

bool Context::isValidIndex(int index) const {
  return index > 0 && index < static_cast<int>(atom_infos_.size()) &&
         !atom_infos_[index].isTombstone();
}

std::vector<Context::IndexedAtomInfo> Context::getIndexedAtomInfos() const {
  std::vector<IndexedAtomInfo> result;
  for (int i = 1; i < static_cast<int>(atom_infos_.size()); ++i) {
    if (!atom_infos_[i].isTombstone()) {
      result.push_back({i, atom_infos_[i].atom, atom_infos_[i].type,
                        atom_infos_[i].status, atom_infos_[i].iteration});
    }
  }
  return result;
}

// ==========================================================================
// Legacy Compatibility Functions
// ==========================================================================

int Context::ensureAtomIndex(NodeRef atom) {
  // Legacy wrapper: assume THEORY_ATOM type and current iteration
  return getOrCreateAtomIndex(atom, AtomType::THEORY_ATOM, current_iteration_);
}

void Context::updateBoolVarStatusByIndex(int index, SatStatus status) {
  // Legacy wrapper
  setAtomStatusByIndex(index, status);
}

// ==========================================================================
// CNF Management
// ==========================================================================

void Context::addClauseFromNode(NodeRef clause) {
  if (!clause)
    return;

  Clause c;

  auto push_literal = [&](NodeRef lit) {
    if (!lit)
      return;
    bool positive = true;
    NodeRef var = lit;
    if (lit->isNot() && lit->getChildrenSize() > 0) {
      positive = false;
      var = lit->getChild(0);
    }
    int idx = ensureAtomIndex(var);
    if (idx > 0) {
      c.push_back(positive ? idx : -idx);
    }
  };

  if (clause->isOr()) {
    for (size_t i = 0; i < clause->getChildrenSize(); ++i) {
      push_literal(clause->getChild(i));
    }
  } else {
    push_literal(clause);
  }

  if (!c.empty()) {
    cnf_.clauses.push_back(std::move(c));
  }
}

void Context::addCNFFromNode(NodeRef cnf_expr) {
  if (!cnf_expr)
    return;

  if (cnf_expr->isAnd()) {
    for (size_t i = 0; i < cnf_expr->getChildrenSize(); ++i) {
      addClauseFromNode(cnf_expr->getChild(i));
    }
  } else if (cnf_expr->isTrue()) {
    return; // tautology
  } else if (cnf_expr->isFalse()) {
    // add empty clause to indicate UNSAT
    cnf_.clauses.push_back(Clause{});
  } else {
    addClauseFromNode(cnf_expr);
  }
}

void Context::updateClausesWithReplacement(
    const std::unordered_map<int, int> &replacement_map) {
  if (replacement_map.empty())
    return;

  for (auto &clause : cnf_.clauses) {
    for (auto &lit : clause) {
      int var = std::abs(lit);
      auto it = replacement_map.find(var);
      if (it != replacement_map.end()) {
        int new_var = it->second;
        lit = (lit > 0) ? new_var : -new_var;
      }
    }
  }
}

// ==========================================================================
// Lemma Queue
// ==========================================================================

void Context::pushLemma(NodeRef lemma) {
  if (lemma) {
    lemma_queue_.push(lemma);
  }
}

NodeRef Context::popLemma() {
  if (lemma_queue_.empty()) {
    return nullptr;
  }
  NodeRef lemma = lemma_queue_.front();
  lemma_queue_.pop();
  return lemma;
}

// ==========================================================================
// Simplification Queue
// ==========================================================================

void Context::pushSimplifyPair(int atom_index, NodeRef new_atom) {
  if (atom_index > 0 && new_atom) {
    simplify_queue_.push({atom_index, new_atom});
  }
}

SimplifyPair Context::popSimplifyPair() {
  if (simplify_queue_.empty()) {
    return {0, nullptr};
  }
  SimplifyPair pair = simplify_queue_.front();
  simplify_queue_.pop();
  return pair;
}

// ==========================================================================
// Variable Information
// ==========================================================================

void Context::addVariable(const VariableInfo &var) {
  variables_.push_back(var);
}

// ==========================================================================
// Variable Character Set Management
// ==========================================================================

VarInfo *Context::getVarInfoByNode(NodeRef var) {
  if (!var)
    return nullptr;

  std::string var_name = var->getName();
  for (auto &v : variables_) {
    if (v.name == var_name) {
      return &v;
    }
  }
  return nullptr;
}

const VarInfo *Context::getVarInfoByNode(NodeRef var) const {
  if (!var)
    return nullptr;

  std::string var_name = var->getName();
  for (const auto &v : variables_) {
    if (v.name == var_name) {
      return &v;
    }
  }
  return nullptr;
}

void Context::updateVarAllowedChars(NodeRef var,
                                    const std::set<char> &chars) {
  VarInfo *var_info = getVarInfoByNode(var);
  if (var_info) {
    var_info->allowed_chars = chars;
  }
}

void Context::intersectVarAllowedChars(NodeRef var,
                                       const std::set<char> &chars) {
  VarInfo *var_info = getVarInfoByNode(var);
  if (!var_info)
    return;

  // Compute intersection
  std::set<char> intersection;
  for (char c : var_info->allowed_chars) {
    if (chars.count(c)) {
      intersection.insert(c);
    }
  }

  var_info->allowed_chars = intersection;
}

} // namespace REGSplit
