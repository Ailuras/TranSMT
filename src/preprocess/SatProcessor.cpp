/**
 * @file SatProcessor.cpp
 * @brief 轻量级 CNF 单元传播实现 (DISABLED DURING REFACTORING)
 */

#include "preprocess/SatProcessor.h"
#include <cstdlib>
#include <queue>

namespace REGSplit {

// NOTE: All SAT processing functions are disabled during architecture
// refactoring These will be re-implemented using the new atom-index mapping
// architecture

int SatProcessor::maxVar(const CNF &cnf) {
  int m = 0;
  for (const auto &clause : cnf.clauses) {
    for (int lit : clause) {
      int v = std::abs(lit);
      if (v > m)
        m = v;
    }
  }
  return m;
}

void SatProcessor::seedAssignments(const std::vector<AtomInfo *> &atoms,
                                   std::vector<int8_t> &assign) {
  // DISABLED - will be reimplemented with new architecture
}

void SatProcessor::applyAssignmentsToAtoms(
    const std::vector<int8_t> &assign, const std::vector<AtomInfo *> &atoms) {
  // DISABLED - will be reimplemented with new architecture
}

bool SatProcessor::process(CNF &cnf, const std::vector<AtomInfo *> &atoms) {
  // DISABLED - SAT processing is disabled during refactoring
  // Just return true to indicate no conflict detected
  return true;
}

} // namespace REGSplit
