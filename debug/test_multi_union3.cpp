/**
 * @file test_multi_union3.cpp
 * @brief Test case for (aaa|aaaa|aaaaa)* - gcd > 1 case
 */

#include "SemiLinearSet.h"
#include "SemiLinearOperations.h"
#include "FrobeniusUtil.h"
#include <iostream>
#include <cassert>

int main() {
  std::cout << "=== Testing (aaa|aaaaaaa)* ===\n";
  std::cout << "This is a challenging case: gcd(3, 7) = 1\n\n";

  // Create the union (aaa|aaaaaaa)
  SemiLinearSet inner;
  inner.add_disjunct(LinearSet(3, 0));   // aaa
  inner.add_disjunct(LinearSet(7, 0));   // aaaaaaa

  std::cout << "Inner union: " << inner.to_string() << "\n\n";

  // Apply Kleene star
  auto result = SemiLinearOps::kleene_star(inner);

  std::cout << "After Kleene star: " << result.to_string() << "\n\n";

  if (!result.disjuncts.empty()) {
    const auto& first = result.disjuncts[0];
    std::cout << "Details:\n";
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

  // Test membership
  std::cout << "\nMembership test [0, 25]:\n";
  std::cout << "  Present: {";
  for (int i = 0; i <= 25; ++i) {
    if (result.contains(i)) std::cout << i << " ";
  }
  std::cout << "}\n";

  std::cout << "  Missing: {";
  for (int i = 0; i <= 25; ++i) {
    if (!result.contains(i)) std::cout << i << " ";
  }
  std::cout << "}\n";

  // Theoretical analysis
  std::cout << "\n=== Theoretical Analysis ===\n";
  std::cout << "Frobenius number F(3,7) = 3*7 - 3 - 7 = "
            << FrobeniusUtil::frobenius_two(3, 7) << "\n";

  auto theoretical_exc = FrobeniusUtil::compute_exceptions_two(3, 7);
  std::cout << "Theoretical exceptions (from Frobenius): {";
  for (int e : theoretical_exc) std::cout << e << " ";
  std::cout << "}\n";
  std::cout << "Count: " << theoretical_exc.size() << " (should be (3-1)(7-1)/2 = 6)\n";

  std::cout << "\n✅ Test completed!\n";
  return 0;
}
