/**
 * @file Context.cpp
 * @brief Implementation of unified Context class (merged with InfoManager)
 */

#include "Context.h"
#include "dag.h"
#include "utils/Logger.h"
#include <cstdlib>

namespace REGSplit {

Context::Context() : parser_() {}

Context::~Context() = default;

bool Context::loadFile(const std::string &filename) {
  LOG_INFO("Loading file: ", filename);

  // Parse the file
  if (!parser_.parse(filename)) {
    LOG_ERROR("Failed to parse file: ", filename);
    return false;
  }

  LOG_INFO("Context initialized successfully");
  return true;
}

bool Context::isValid() const { return parser_.isValid(); }

// ==========================================================================
//  CNF Management (轻量级)
// ==========================================================================

int Context::ensureAtomIndex(NodeRef bool_var) {
  if (!bool_var)
    return 0;

  auto it = atom_to_index_.find(bool_var);
  if (it != atom_to_index_.end()) {
    return it->second;
  }

  // 优先使用理论原子作为回写载体
  NodeRef atom = parser_.getCNFAtom(bool_var);
  if (!atom)
    atom = bool_var;

  int new_index = static_cast<int>(index_to_atom_.size()) + 1; // 1-based
  index_to_atom_.push_back(atom);
  index_to_bool_var_.push_back(bool_var);
  atom_to_index_[bool_var] = new_index;
  return new_index;
}

NodeRef Context::getAtomByIndex(int index) const {
  if (index <= 0 || static_cast<size_t>(index) > index_to_atom_.size())
    return nullptr;
  return index_to_atom_[static_cast<size_t>(index - 1)];
}

NodeRef Context::getBoolVarByIndex(int index) const {
  if (index <= 0 || static_cast<size_t>(index) > index_to_bool_var_.size())
    return nullptr;
  return index_to_bool_var_[static_cast<size_t>(index - 1)];
}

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
// Boolean Variable Info Management
// ==========================================================================

void Context::registerBoolVar(NodeRef bool_var, AtomType type) {
  if (!bool_var)
    return;

  // Check if already registered
  if (bool_var_map_.find(bool_var) != bool_var_map_.end()) {
    return; // Already registered
  }

  AtomInfo info(bool_var, type, current_iteration_);
  info.index = ensureAtomIndex(bool_var);
  bool_var_map_[bool_var] = info;

  // Update reverse map (atom → bool_var)
  NodeRef atom = parser_.getCNFAtom(bool_var);
  if (atom) {
    atom_to_bool_var_[atom] = bool_var;
  }
}

const AtomInfo *Context::getAtomInfo(NodeRef bool_var) const {
  auto it = bool_var_map_.find(bool_var);
  return (it != bool_var_map_.end()) ? &it->second : nullptr;
}

const AtomInfo *Context::getAtomInfoByAtom(NodeRef atom) const {
  auto it = atom_to_bool_var_.find(atom);
  if (it != atom_to_bool_var_.end()) {
    return getAtomInfo(it->second);
  }
  return nullptr;
}

void Context::updateBoolVarStatus(NodeRef bool_var, SatStatus status) {
  auto it = bool_var_map_.find(bool_var);
  if (it != bool_var_map_.end()) {
    it->second.status = status;
  }
}

void Context::updateBoolVarStatusByIndex(int index, SatStatus status) {
  if (index <= 0)
    return;
  NodeRef var = getBoolVarByIndex(index);
  if (var)
    updateBoolVarStatus(var, status);
}

void Context::resetNewFlags() {
  for (auto &[_, info] : bool_var_map_) {
    info.is_new = false;
  }
}

std::vector<AtomInfo> Context::getAtomInfos() const {
  std::vector<AtomInfo> results;
  results.reserve(bool_var_map_.size());

  for (const auto &[_, info] : bool_var_map_) {
    // Get atom from parser
    NodeRef atom = parser_.getCNFAtom(info.bool_var);

    // Only include entries that have a theory atom
    if (atom) {
      AtomInfo copy = info;
      results.push_back(copy);
    }
  }

  return results;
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
// Legacy Lemma Storage
// ==========================================================================

void Context::addLemma(NodeRef lemma, const std::string &source) {
  if (!lemma)
    return;
  lemmas_.push_back({lemma, source});
}

// ==========================================================================
// Variable Information
// ==========================================================================

void Context::addVariable(const VariableInfo &var) {
  variables_.push_back(var);
}

} // namespace REGSplit
