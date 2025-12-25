/**
 * @file test_operations.cpp
 * @brief Test cases for semi-linear set operations
 */

#include "SemiLinearSet.h"
#include "SemiLinearOperations.h"
#include <iostream>
#include <cassert>

void test_concat() {
  std::cout << "Testing concatenation...\n";

  // Test 1: (ab)* · (bcd)* · a
  // (ab)* = (0, 2, {})
  LinearSet ab_star(0, 2);
  // (bcd)* = (0, 3, {})
  LinearSet bcd_star(0, 3);
  // a = (1, 0)
  LinearSet a_single(1, 0);

  auto step1 = SemiLinearOps::concat_linear(ab_star, bcd_star);
  std::cout << "  (ab)* · (bcd)* = " << step1.to_string() << "\n";

  auto result = SemiLinearOps::concat_linear(step1, a_single);
  std::cout << "  Final result = " << result.to_string() << "\n";

  // Expected: base=1, period=1, exceptions should include 2
  assert(result.base == 1);
  assert(result.period == 1);
  assert(result.exceptions.find(2) != result.exceptions.end());

  std::cout << "  ✓ Concatenation test passed\n";
}

void test_union() {
  std::cout << "Testing union...\n";

  // Test: (aa)* | (aaa)*
  LinearSet aa_star(0, 2);  // {0, 2, 4, 6, ...}
  LinearSet aaa_star(0, 3);  // {0, 3, 6, 9, ...}

  SemiLinearSet s1(aa_star);
  SemiLinearSet s2(aaa_star);

  auto result = SemiLinearOps::union_sets(s1, s2);
  std::cout << "  (aa)* | (aaa)* = " << result.to_string() << "\n";

  // Should have 2 disjuncts
  assert(result.disjuncts.size() == 2);

  // Check membership
  assert(result.contains(0));   // 0 in both
  assert(result.contains(2));   // in first
  assert(result.contains(3));   // in second
  assert(!result.contains(1));  // in neither
  assert(!result.contains(5));  // in neither

  std::cout << "  ✓ Union test passed\n";
}

void test_kleene_star() {
  std::cout << "Testing Kleene star...\n";

  // Test: (abc)* where abc has length 3
  LinearSet abc(3, 0);  // Singleton {3}
  auto result = SemiLinearOps::kleene_star_linear(abc);
  std::cout << "  (abc)* = " << result.to_string() << "\n";

  // Expected: (0, 3, {}) = {0, 3, 6, 9, ...}
  assert(result.base == 0);
  assert(result.period == 3);
  assert(result.contains(0));
  assert(result.contains(3));
  assert(result.contains(6));
  assert(!result.contains(1));
  assert(!result.contains(2));

  std::cout << "  ✓ Kleene star test passed\n";
}

void test_complex_example() {
  std::cout << "Testing complex example: (a|aa)*(b|bb)*...\n";

  // (a|aa)* = (0,1,{}) | (0,2,{})
  LinearSet a_star(0, 1);
  LinearSet aa_star(0, 2);
  SemiLinearSet a_or_aa_star;
  a_or_aa_star.add_disjunct(a_star);
  a_or_aa_star.add_disjunct(aa_star);

  // (b|bb)* = (0,1,{}) | (0,2,{})
  LinearSet b_star(0, 1);
  LinearSet bb_star(0, 2);
  SemiLinearSet b_or_bb_star;
  b_or_bb_star.add_disjunct(b_star);
  b_or_bb_star.add_disjunct(bb_star);

  auto result = SemiLinearOps::concat(a_or_aa_star, b_or_bb_star);
  std::cout << "  Result has " << result.disjuncts.size() << " disjuncts\n";
  std::cout << "  Result = " << result.to_string() << "\n";

  // Should accept all non-negative integers
  assert(result.contains(0));
  assert(result.contains(1));
  assert(result.contains(2));

  std::cout << "  ✓ Complex example test passed\n";
}

void test_optional() {
  std::cout << "Testing optional...\n";

  // (abc)? = {0} | {3}
  LinearSet abc(3, 0);
  SemiLinearSet abc_set(abc);

  auto result = SemiLinearOps::optional(abc_set);
  std::cout << "  (abc)? = " << result.to_string() << "\n";

  assert(result.contains(0));
  assert(result.contains(3));
  assert(!result.contains(1));
  assert(!result.contains(2));

  std::cout << "  ✓ Optional test passed\n";
}

int main() {
  std::cout << "=== Semi-Linear Operations Tests ===\n\n";

  test_concat();
  test_union();
  test_kleene_star();
  test_optional();
  test_complex_example();

  std::cout << "\n✅ All operation tests passed!\n";
  return 0;
}
