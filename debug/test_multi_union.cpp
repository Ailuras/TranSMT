/**
 * @file test_multi_union.cpp
 * @brief Test case for multi-branch union: (a|ab|abc|abcd)*
 */

#include "SemiLinearSet.h"
#include "SemiLinearOperations.h"
#include "FrobeniusUtil.h"
#include <iostream>
#include <cassert>

int main() {
  std::cout << "=== Testing (a|ab|abc|abcd)* ===\n\n";

  // Step 1: Create the union (a|ab|abc|abcd)
  SemiLinearSet inner;
  inner.add_disjunct(LinearSet(1, 0));  // a
  inner.add_disjunct(LinearSet(2, 0));  // ab
  inner.add_disjunct(LinearSet(3, 0));  // abc
  inner.add_disjunct(LinearSet(4, 0));  // abcd

  std::cout << "Inner union (a|ab|abc|abcd):\n";
  std::cout << "  " << inner.to_string() << "\n";
  std::cout << "  Number of disjuncts: " << inner.disjuncts.size() << "\n\n";

  // Step 2: Apply Kleene star
  auto result = SemiLinearOps::kleene_star(inner);

  std::cout << "After Kleene star:\n";
  std::cout << "  " << result.to_string() << "\n";
  std::cout << "  Number of disjuncts: " << result.disjuncts.size() << "\n\n";

  if (!result.disjuncts.empty()) {
    const auto& first = result.disjuncts[0];
    std::cout << "First disjunct details:\n";
    std::cout << "  Base: " << first.base << "\n";
    std::cout << "  Period: " << first.period << "\n";
    std::cout << "  Exception count: " << first.exceptions.size() << "\n";

    if (!first.exceptions.empty()) {
      std::cout << "  Exceptions: {";
      int count = 0;
      for (int e : first.exceptions) {
        if (count++ > 10) {
          std::cout << "...";
          break;
        }
        std::cout << e;
        if (count <= 10 && e != *first.exceptions.rbegin()) std::cout << ", ";
      }
      std::cout << "}\n";
    }
  }

  // Step 3: Test membership for first 30 values
  std::cout << "\nMembership test [0, 30]:\n  {";
  for (int i = 0; i <= 30; ++i) {
    if (result.contains(i)) {
      std::cout << i;
      if (i < 30) std::cout << ", ";
    }
  }
  std::cout << "}\n";

  // Step 4: Verify key properties
  std::cout << "\n=== Verification ===\n";

  // Should contain 0 (empty string)
  assert(result.contains(0));
  std::cout << "✓ Contains 0 (ε)\n";

  // Should contain 1,2,3,4 (single repetitions)
  assert(result.contains(1));
  assert(result.contains(2));
  assert(result.contains(3));
  assert(result.contains(4));
  std::cout << "✓ Contains 1,2,3,4 (single branches)\n";

  // Should contain 5=1+4, 6=2+4, 7=3+4, etc.
  assert(result.contains(5));
  assert(result.contains(6));
  assert(result.contains(7));
  std::cout << "✓ Contains sums: 5,6,7,...\n";

  // Check if period is 1 (since gcd(1,2,3,4)=1)
  if (!result.disjuncts.empty()) {
    int period = result.disjuncts[0].period;
    std::cout << "✓ Period = " << period << " (gcd of {1,2,3,4})\n";

    if (period == 1) {
      std::cout << "\n⭐ Conclusion: Since period=1 and we have 1 in the basis,\n";
      std::cout << "   ALL non-negative integers >= base can be represented!\n";
    }
  }

  // Test with FrobeniusUtil directly
  std::cout << "\n=== FrobeniusUtil Analysis ===\n";
  std::vector<int> periods = {1, 2, 3, 4};
  int gcd_result = FrobeniusUtil::gcd_list(periods);
  std::cout << "GCD({1,2,3,4}) = " << gcd_result << "\n";

  int bound = FrobeniusUtil::estimate_frobenius_bound(periods);
  std::cout << "Estimated Frobenius bound: " << bound << "\n";

  auto exceptions = FrobeniusUtil::compute_exceptions_multiple(periods, bound);
  std::cout << "Exceptions up to bound: " << exceptions.size() << " elements\n";

  if (!exceptions.empty()) {
    std::cout << "Exception set: {";
    for (int e : exceptions) {
      std::cout << e << " ";
    }
    std::cout << "}\n";
  } else {
    std::cout << "Exception set: {} (empty - all values representable!)\n";
  }

  std::cout << "\n✅ Test completed!\n";
  return 0;
}
