#include "SatProcessor.h"
#include "Context.h"
#include "utils/Logger.h"
#include <algorithm>
#include <cstdlib>

namespace REGSplit {

bool SatProcessor::process(Context &ctx) {
  CNF &cnf = ctx.getCNFMutable();

  if (cnf.empty()) {
    LOG_DEBUG("SatProcessor: CNF is empty, trivially SAT");
    return true;
  }

  // ============================================================================
  // Step 1: Initialize assignment array
  // ============================================================================
  int max_var = ctx.getMaxIndex();
  if (max_var <= 0) {
    LOG_DEBUG("SatProcessor: No variables, trivially SAT");
    return true;
  }

  std::vector<int8_t> assign(max_var + 1, 0); // 0=unknown, 1=true, -1=false

  // ============================================================================
  // Step 2: Seed with known statuses from AtomInfos
  // ============================================================================
  for (const auto &info : ctx.getAtomInfos()) {
    if (info.isTombstone())
      continue;

    if (info.status == SatStatus::TRUE) {
      assign[info.index] = 1;
    } else if (info.status == SatStatus::FALSE) {
      assign[info.index] = -1;
    }
  }

  // ============================================================================
  // Step 3: Unit propagation main loop
  // ============================================================================
  bool changed = true;
  int iterations = 0;

  while (changed) {
    changed = false;
    iterations++;

    for (auto &clause : cnf.clauses) {
      if (clause.empty())
        continue;

      // Check clause status
      int unassigned_count = 0;
      int unassigned_lit = 0;
      bool satisfied = false;

      for (int lit : clause) {
        int var = std::abs(lit);
        if (var > max_var)
          continue;

        int8_t val = assign[var];
        bool polarity = (lit > 0);

        // Check if literal is satisfied
        if ((val > 0 && polarity) || (val < 0 && !polarity)) {
          satisfied = true;
          break;
        }

        // Count unassigned
        if (val == 0) {
          unassigned_count++;
          unassigned_lit = lit;
        }
      }

      if (satisfied)
        continue;

      // Unit clause: exactly one unassigned literal
      if (unassigned_count == 1) {
        int var = std::abs(unassigned_lit);
        int8_t new_val = (unassigned_lit > 0) ? 1 : -1;

        if (assign[var] == 0) {
          assign[var] = new_val;
          changed = true;

          // ✅ Write back to Context immediately
          SatStatus new_status =
              (new_val > 0) ? SatStatus::TRUE : SatStatus::FALSE;
          ctx.setAtomStatusByIndex(var, new_status);

          LOG_DEBUG("Unit propagation: atom[", var,
                    "] = ", (new_val > 0 ? "TRUE" : "FALSE"));
        } else if (assign[var] != new_val) {
          // Conflict!
          LOG_INFO("UNSAT: Conflict detected for atom[", var, "]");
          return false;
        }
      }

      // Empty clause (all literals false)
      if (unassigned_count == 0 && !satisfied) {
        LOG_INFO("UNSAT: Empty clause detected");
        return false;
      }
    }
  }

  LOG_INFO("SatProcessor: Completed in ", iterations, " iterations");
  return true;
}

} // namespace REGSplit
