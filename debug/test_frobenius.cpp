/**
 * @file test_frobenius.cpp
 * @brief Test cases for Frobenius utilities
 */

#include "FrobeniusUtil.h"
#include <iostream>
#include <cassert>

void test_gcd() {
  std::cout << "Testing GCD...\n";
  assert(FrobeniusUtil::gcd(12, 8) == 4);
  assert(FrobeniusUtil::gcd(3, 5) == 1);
  assert(FrobeniusUtil::gcd(0, 5) == 5);
  assert(FrobeniusUtil::gcd(7, 7) == 7);
  std::cout << "  ✓ GCD tests passed\n";
}

void test_frobenius_two() {
  std::cout << "Testing Frobenius number for two coprime integers...\n";

  // F(3, 5) = 3*5 - 3 - 5 = 7
  assert(FrobeniusUtil::frobenius_two(3, 5) == 7);

  // F(2, 3) = 2*3 - 2 - 3 = 1
  assert(FrobeniusUtil::frobenius_two(2, 3) == 1);

  std::cout << "  ✓ Frobenius number tests passed\n";
}

void test_exceptions_two() {
  std::cout << "Testing exception sets for two coprime integers...\n";

  // Test (3, 5): cannot represent {1, 2, 4, 7}
  auto exc_3_5 = FrobeniusUtil::compute_exceptions_two(3, 5);
  std::set<int> expected_3_5 = {1, 2, 4, 7};
  assert(exc_3_5 == expected_3_5);
  std::cout << "  (3,5) exceptions: {";
  for (int e : exc_3_5) std::cout << e << " ";
  std::cout << "}\n";

  // Test (2, 3): cannot represent {1}
  auto exc_2_3 = FrobeniusUtil::compute_exceptions_two(2, 3);
  std::set<int> expected_2_3 = {1};
  assert(exc_2_3 == expected_2_3);
  std::cout << "  (2,3) exceptions: {";
  for (int e : exc_2_3) std::cout << e << " ";
  std::cout << "}\n";

  // Test (13, 17): larger example
  auto exc_13_17 = FrobeniusUtil::compute_exceptions_two(13, 17);
  int frobenius_13_17 = FrobeniusUtil::frobenius_two(13, 17);
  std::cout << "  (13,17) Frobenius number: " << frobenius_13_17 << "\n";
  std::cout << "  (13,17) exception count: " << exc_13_17.size() << "\n";

  std::cout << "  ✓ Exception set tests passed\n";
}

void test_exceptions_multiple() {
  std::cout << "Testing exception sets for multiple periods (DP)...\n";

  // Test {2, 3}: gcd=1, can represent all but {1}
  auto exc_2_3 = FrobeniusUtil::compute_exceptions_multiple({2, 3}, 10);
  std::set<int> expected = {1};
  assert(exc_2_3 == expected);
  std::cout << "  {2,3} exceptions up to 10: {";
  for (int e : exc_2_3) std::cout << e << " ";
  std::cout << "}\n";

  // Test {2, 3, 5}: gcd=1, Frobenius bound estimate
  int bound = FrobeniusUtil::estimate_frobenius_bound({2, 3, 5});
  auto exc_2_3_5 = FrobeniusUtil::compute_exceptions_multiple({2, 3, 5}, bound);
  std::cout << "  {2,3,5} bound: " << bound << ", exception count: "
            << exc_2_3_5.size() << "\n";
  std::cout << "  {2,3,5} exceptions: {";
  for (int e : exc_2_3_5) std::cout << e << " ";
  std::cout << "}\n";

  std::cout << "  ✓ Multiple period tests passed\n";
}

int main() {
  std::cout << "=== Frobenius Utility Tests ===\n\n";

  test_gcd();
  test_frobenius_two();
  test_exceptions_two();
  test_exceptions_multiple();

  std::cout << "\n✅ All Frobenius tests passed!\n";
  return 0;
}
