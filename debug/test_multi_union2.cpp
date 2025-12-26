/**
 * @file test_multi_union2.cpp
 * @brief Test case for (aa|aaa|aaaa|aaaaa)* - no single 'a'
 */

#include "SemiLinearSet.h"
#include "SemiLinearOperations.h"
#include "FrobeniusUtil.h"
#include <iostream>
#include <cassert>

int main() {
  std::cout << "=== Testing (aa|aaa|aaaa|aaaaa)* ===\n\n";

  // Step 1: Create the union (aa|aaa|aaaa|aaaaa)
  SemiLinearSet inner;
  inner.add_disjunct(LinearSet(2, 0));   // aa
  inner.add_disjunct(LinearSet(3, 0));   // aaa
  inner.add_disjunct(LinearSet(4, 0));   // aaaa
  inner.add_disjunct(LinearSet(5, 0));   // aaaaa

  std::cout << "Inner union (aa|aaa|aaaa|aaaaa):\n";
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
      for (int e : first.exceptions) {
        std::cout << e << " ";
      }
      std::cout << "}\n";
    }
  }

  // Step 3: Test membership for first 20 values
  std::cout << "\nMembership test [0, 20]:\n  Present: {";
  for (int i = 0; i <= 20; ++i) {
    if (result.contains(i)) {
      std::cout << i << " ";
    }
  }
  std::cout << "}\n";

  std::cout << "  Missing: {";
  for (int i = 0; i <= 20; ++i) {
    if (!result.contains(i)) {
      std::cout << i << " ";
    }
  }
  std::cout << "}\n";

  // Step 4: Verify key properties
  std::cout << "\n=== Verification ===\n";

  // Should contain 0 (empty string)
  assert(result.contains(0));
  std::cout << "✓ Contains 0 (ε)\n";

  // Should NOT contain 1 (impossible with {2,3,4,5})
  assert(!result.contains(1));
  std::cout << "✓ Does NOT contain 1 (as expected)\n";

  // Should contain 2,3,4,5 (single repetitions)
  assert(result.contains(2));
  assert(result.contains(3));
  assert(result.contains(4));
  assert(result.contains(5));
  std::cout << "✓ Contains 2,3,4,5 (single branches)\n";

  // Should contain 6=2+2+2 or 3+3, 7=2+2+3, etc.
  assert(result.contains(6));
  assert(result.contains(7));
  assert(result.contains(8));
  std::cout << "✓ Contains 6,7,8,... (combinations)\n";

  // Check if period is 1 (since gcd(2,3,4,5)=1)
  if (!result.disjuncts.empty()) {
    int period = result.disjuncts[0].period;
    std::cout << "✓ Period = " << period << " (gcd of {2,3,4,5})\n";

    if (period == 1) {
      std::cout << "\n⭐ Key insight: gcd(2,3,4,5)=1\n";
      std::cout << "   So eventually all large enough integers are representable.\n";
      std::cout << "   Only small values have exceptions!\n";
    }
  }

  // Test with FrobeniusUtil directly
  std::cout << "\n=== FrobeniusUtil Analysis ===\n";
  std::vector<int> periods = {2, 3, 4, 5};
  int gcd_result = FrobeniusUtil::gcd_list(periods);
  std::cout << "GCD({2,3,4,5}) = " << gcd_result << "\n";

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
  }

  std::cout << "\n📊 Summary:\n";
  std::cout << "   (aa|aaa|aaaa|aaaaa)* can represent lengths:\n";
  std::cout << "   {0, 2, 3, 4, 5, 6, 7, 8, 9, 10, ...}\n";
  std::cout << "   Only 1 is impossible!\n";

  std::cout << "\n✅ Test completed!\n";
  return 0;
}
