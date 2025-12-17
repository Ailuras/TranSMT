/**
 * @file SatProcessor.cpp
 * @brief Implementation of SatProcessor (pure integer SAT processing)
 */

#include "preprocess/SatProcessor.h"
#include "utils/Logger.h"
#include <algorithm>
#include <unordered_set>

namespace REGSplit {

void SatProcessor::loadFormula(const std::vector<Clause> &clauses) {
  clauses_ = clauses;
  assignment_.clear();
}

bool SatProcessor::process() {
  // Apply simplification
  simplify();
  LOG_INFO("After simplification: ", clauses_.size(), " clauses");

  // Propagate
  return propagate();
}

bool SatProcessor::propagate() {
  bool changed = true;
  while (changed) {
    changed = false;

    for (const auto &c : clauses_) {
      // 1. Empty clause = UNSAT
      if (c.empty()) {
        LOG_INFO("Empty clause detected - UNSAT!");
        return false;
      }

      // 2. Check for tautology: A or ~A (skip this clause)
      std::unordered_set<LitId> clause_vars;
      bool is_tautology = false;
      for (LitId lit : c) {
        LitId var = std::abs(lit);
        if (clause_vars.count(var)) {
          // Found both +var and -var in same clause
          is_tautology = true;
          break;
        }
        clause_vars.insert(var);
      }
      if (is_tautology)
        continue; // Skip tautology clauses

      // 3. Check satisfied and count unknowns
      bool clause_sat = false;
      int unknown_count = 0;
      LitId last_unknown = 0;

      for (LitId lit : c) {
        LitId var = std::abs(lit);
        bool is_pos = (lit > 0);

        auto it = assignment_.find(var);
        if (it != assignment_.end()) {
          bool val = it->second;
          if (val == is_pos) {
            clause_sat = true;
            break;
          }
        } else {
          unknown_count++;
          last_unknown = lit;
        }
      }

      if (clause_sat)
        continue;

      // 4. Unit Clause: propagate
      if (unknown_count == 1) {
        LitId var = std::abs(last_unknown);
        bool val = (last_unknown > 0);

        // Check for conflict before assigning
        auto existing = assignment_.find(var);
        if (existing != assignment_.end() && existing->second != val) {
          LOG_INFO("Conflict detected: variable ", var,
                   " assigned both True and False!");
          return false;
        }

        assignment_[var] = val;
        changed = true;
        LOG_DEBUG("Propagated unit: ", last_unknown);
      }

      // 5. All literals false = conflict
      if (unknown_count == 0 && !clause_sat) {
        LOG_INFO("Conflict: all literals in clause are false!");
        return false;
      }
    }
  }
  return true;
}

size_t SatProcessor::removeTautologies() {
  size_t removed = 0;
  auto it = clauses_.begin();

  while (it != clauses_.end()) {
    const Clause &c = *it;

    // Check if clause contains both A and ~A
    std::unordered_set<LitId> vars;
    bool is_tautology = false;

    for (LitId lit : c) {
      LitId var = std::abs(lit);
      if (vars.count(var)) {
        // Found both polarities
        is_tautology = true;
        break;
      }
      vars.insert(var);
    }

    if (is_tautology) {
      LOG_DEBUG("Removing tautology clause");
      it = clauses_.erase(it);
      removed++;
    } else {
      ++it;
    }
  }

  if (removed > 0) {
    LOG_INFO("Removed ", removed, " tautology clauses");
  }
  return removed;
}

size_t SatProcessor::removeSubsumed() {
  size_t removed = 0;

  // For each pair of clauses, check subsumption
  // Clause A subsumes clause B if A is subset of B
  // We can remove B in that case

  for (size_t i = 0; i < clauses_.size(); i++) {
    if (clauses_[i].empty())
      continue; // Skip already marked

    std::unordered_set<LitId> clause_i_set(clauses_[i].begin(),
                                           clauses_[i].end());

    for (size_t j = i + 1; j < clauses_.size(); j++) {
      if (clauses_[j].empty())
        continue;

      // Check if clauses_[i] ⊆ clauses_[j]
      bool i_subsumes_j = true;
      for (LitId lit : clauses_[i]) {
        if (std::find(clauses_[j].begin(), clauses_[j].end(), lit) ==
            clauses_[j].end()) {
          i_subsumes_j = false;
          break;
        }
      }

      if (i_subsumes_j) {
        LOG_DEBUG("Clause ", i, " subsumes clause ", j);
        clauses_[j].clear(); // Mark for removal
        removed++;
        continue;
      }

      // Check if clauses_[j] ⊆ clauses_[i]
      bool j_subsumes_i = true;
      for (LitId lit : clauses_[j]) {
        if (clause_i_set.find(lit) == clause_i_set.end()) {
          j_subsumes_i = false;
          break;
        }
      }

      if (j_subsumes_i) {
        LOG_DEBUG("Clause ", j, " subsumes clause ", i);
        clauses_[i].clear(); // Mark for removal
        removed++;
        break; // clause_i is removed, move to next i
      }
    }
  }

  // Remove empty clauses (marked for removal)
  clauses_.erase(std::remove_if(clauses_.begin(), clauses_.end(),
                                [](const Clause &c) { return c.empty(); }),
                 clauses_.end());

  if (removed > 0) {
    LOG_INFO("Removed ", removed, " subsumed clauses");
  }
  return removed;
}

bool SatProcessor::simplify() {
  LOG_DEBUG("Running simplification strategies...");

  size_t taut_removed = removeTautologies();
  size_t subs_removed = removeSubsumed();

  return (taut_removed + subs_removed) > 0;
}

std::unordered_map<LitId, SatProcessor::LitStatus>
SatProcessor::getLitStatus() const {
  std::unordered_map<LitId, LitStatus> result;

  // Collect all atoms that appear in current clauses
  std::unordered_set<LitId> active_atoms;
  for (const Clause &c : clauses_) {
    for (LitId lit : c) {
      LitId var = std::abs(lit);
      active_atoms.insert(var);
    }
  }

  // Determine status for each active atom
  for (LitId var : active_atoms) {
    auto it = assignment_.find(var);
    if (it != assignment_.end()) {
      result[var] = it->second ? LitStatus::TRUE : LitStatus::FALSE;
    } else {
      result[var] = LitStatus::UNKNOWN;
    }
  }

  // Also include atoms that have been assigned but may not be in clauses
  for (const auto &[var, val] : assignment_) {
    if (result.find(var) == result.end()) {
      result[var] = val ? LitStatus::TRUE : LitStatus::FALSE;
    }
  }

  return result;
}

std::vector<LitId> SatProcessor::getTrueVars() const {
  std::vector<LitId> result;
  for (const auto &[var, val] : assignment_) {
    if (val) {
      result.push_back(var);
    }
  }
  return result;
}

std::vector<LitId> SatProcessor::getFalseVars() const {
  std::vector<LitId> result;
  for (const auto &[var, val] : assignment_) {
    if (!val) {
      result.push_back(var);
    }
  }
  return result;
}

} // namespace REGSplit
