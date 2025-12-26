/**
 * @file test_debug_concat.cpp
 * @brief Debug the (26,54) concatenation to see where exceptions disappear
 */

#include "SemiLinearSet.h"
#include "SemiLinearOperations.h"
#include "FrobeniusUtil.h"
#include <iostream>

int main() {
  std::cout << "=== Debugging (a^26)* · (a^54)* ===\n\n";

  // Create the sets
  LinearSet l1(0, 26);
  LinearSet l2(0, 54);

  std::cout << "Input:\n";
  std::cout << "  L1 = " << l1.to_string() << "\n";
  std::cout << "  L2 = " << l2.to_string() << "\n\n";

  // Manually trace concat_linear logic
  std::cout << "=== Manual trace of concat_linear(L1, L2) ===\n\n";

  int new_base = l1.base + l2.base;
  std::cout << "Step 1: new_base = " << l1.base << " + " << l2.base << " = " << new_base << "\n\n";

  std::vector<int> all_increments;
  if (l1.base > 0) all_increments.push_back(l1.base);
  if (l1.period > 0) all_increments.push_back(l1.period);
  if (l2.base > 0) all_increments.push_back(l2.base);
  if (l2.period > 0) all_increments.push_back(l2.period);

  std::cout << "Step 2: Collect increments: {";
  for (int inc : all_increments) std::cout << inc << " ";
  std::cout << "}\n";

  int new_period = FrobeniusUtil::gcd_list(all_increments);
  std::cout << "        new_period = gcd = " << new_period << "\n\n";

  std::vector<int> periods;
  if (l1.period > 0) periods.push_back(l1.period);
  if (l2.period > 0) periods.push_back(l2.period);

  std::cout << "Step 3: Periods for DP: {";
  for (int p : periods) std::cout << p << " ";
  std::cout << "}\n";

  int bound = FrobeniusUtil::estimate_frobenius_bound(periods);
  std::cout << "        Estimated bound = " << bound << "\n\n";

  std::cout << "Step 4: Compute exceptions via DP\n";
  auto base_exceptions = FrobeniusUtil::compute_exceptions_multiple(periods, bound);
  std::cout << "        Found " << base_exceptions.size() << " exceptions\n";

  if (base_exceptions.size() <= 30) {
    std::cout << "        Exceptions: {";
    for (int e : base_exceptions) std::cout << e << " ";
    std::cout << "}\n";
  } else {
    std::cout << "        First 20: {";
    int count = 0;
    for (int e : base_exceptions) {
      if (count++ >= 20) break;
      std::cout << e << " ";
    }
    std::cout << "...}\n";
  }

  std::cout << "\nStep 5: Shift exceptions by new_base = " << new_base << "\n";
  std::set<int> new_exceptions;
  for (int exc : base_exceptions) {
    new_exceptions.insert(new_base + exc);
  }
  std::cout << "        Shifted exceptions count: " << new_exceptions.size() << "\n";

  if (new_exceptions.size() <= 30) {
    std::cout << "        Shifted exceptions: {";
    for (int e : new_exceptions) std::cout << e << " ";
    std::cout << "}\n";
  }

  std::cout << "\nStep 6: Process l1.exceptions and l2.exceptions\n";
  std::cout << "        l1.exceptions.size() = " << l1.exceptions.size() << "\n";
  std::cout << "        l2.exceptions.size() = " << l2.exceptions.size() << "\n";
  std::cout << "        (Both should be 0)\n";

  std::cout << "\n=== Constructing final LinearSet ===\n";
  LinearSet result(new_base, new_period, new_exceptions);
  std::cout << "Result: " << result.to_string() << "\n";
  std::cout << "  Base: " << result.base << "\n";
  std::cout << "  Period: " << result.period << "\n";
  std::cout << "  Exceptions count: " << result.exceptions.size() << "\n\n";

  // Now use actual concat function
  std::cout << "=== Now calling actual SemiLinearOps::concat ===\n";
  SemiLinearSet s1(l1);
  SemiLinearSet s2(l2);
  auto concat_result = SemiLinearOps::concat(s1, s2);

  std::cout << "Result: " << concat_result.to_string() << "\n";
  if (!concat_result.disjuncts.empty()) {
    const auto& first = concat_result.disjuncts[0];
    std::cout << "  Base: " << first.base << "\n";
    std::cout << "  Period: " << first.period << "\n";
    std::cout << "  Exceptions count: " << first.exceptions.size() << "\n\n";

    if (first.exceptions.size() > 0 && first.exceptions.size() <= 20) {
      std::cout << "  Exceptions: {";
      for (int e : first.exceptions) std::cout << e << " ";
      std::cout << "}\n";
    }
  }

  std::cout << "\n=== Comparison ===\n";
  std::cout << "Manual calculation: " << new_exceptions.size() << " exceptions\n";
  std::cout << "Actual result:      " << (concat_result.disjuncts.empty() ? 0 : concat_result.disjuncts[0].exceptions.size()) << " exceptions\n";

  if (!concat_result.disjuncts.empty() && concat_result.disjuncts[0].exceptions.size() != new_exceptions.size()) {
    std::cout << "\n❌ MISMATCH! Something went wrong in concat_linear!\n";
  } else if (!concat_result.disjuncts.empty() && concat_result.disjuncts[0].exceptions.size() > 0) {
    std::cout << "\n✓ Match! Exceptions were computed correctly.\n";
  } else {
    std::cout << "\n❌ Exceptions were lost!\n";
  }

  return 0;
}
