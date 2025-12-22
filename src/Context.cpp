/**
 * @file Context.cpp
 * @brief Implementation of unified Context class (merged with InfoManager)
 */

#include "Context.h"
#include "utils/Logger.h"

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
//  SAT Clauses Management
// ==========================================================================

void Context::addSatClause(NodeRef clause) {
  if (clause) {
    sat_clauses_.emplace_back(clause, current_iteration_);
  }
}

void Context::addSatClauses(const std::vector<NodeRef> &clauses) {
  for (const auto &clause : clauses) {
    addSatClause(clause);
  }
}

void Context::updateClausesWithReplacement(
    const std::unordered_map<NodeRef, NodeRef> &replacement_map) {
  if (replacement_map.empty()) {
    return;
  }

  for (auto &sat_clause : sat_clauses_) {
    if (sat_clause.clause) {
      NodeRef replaced =
          parser_.replaceAtoms(sat_clause.clause, replacement_map);
      if (replaced != sat_clause.clause) {
        sat_clause.clause = replaced;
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
      results.push_back(info);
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

void Context::pushSimplifyPair(NodeRef bool_var, NodeRef new_atom) {
  if (bool_var && new_atom) {
    simplify_queue_.push({bool_var, new_atom});
  }
}

SimplifyPair Context::popSimplifyPair() {
  if (simplify_queue_.empty()) {
    return {nullptr, nullptr};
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

void Context::scanVariables() {
  variables_.clear();
  // TODO: Implement variable scanning if needed
  LOG_DEBUG("Scanned ", variables_.size(), " variables");
}

} // namespace REGSplit
