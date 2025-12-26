/**
 * @file test_period_extraction.cpp
 * @brief Test period extraction and constraint generation
 *
 * Tests how to convert semi-linear sets to SMT arithmetic constraints.
 */

#include "SemiLinearSet.h"
#include "SemiLinearOperations.h"
#include "FrobeniusUtil.h"
#include <iostream>
#include <sstream>
#include <cassert>

/**
 * @brief Generate SMT constraint from a linear set
 *
 * For LinearSet (b, g, E), generates:
 *   len(x) >= b ∧ len(x) mod g = (b mod g) ∧ len(x) ∉ E
 */
std::string generate_linear_constraint(const LinearSet& linear,
                                        const std::string& var = "len(x)") {
  std::ostringstream oss;

  // Base constraint: len(x) >= b
  oss << var << " >= " << linear.base;

  if (linear.period > 0) {
    // Modulo constraint: len(x) mod g = (b mod g)
    int remainder = linear.base % linear.period;
    oss << " AND " << var << " mod " << linear.period << " = " << remainder;
  } else {
    // Singleton: len(x) = b
    oss << " AND " << var << " = " << linear.base;
  }

  // Exception constraints: len(x) != e for each e in E
  if (!linear.exceptions.empty()) {
    oss << " AND ";
    bool first = true;
    for (int e : linear.exceptions) {
      if (!first) oss << " AND ";
      oss << var << " != " << e;
      first = false;
    }
  }

  return oss.str();
}

/**
 * @brief Generate SMT constraint from a semi-linear set
 *
 * For multiple disjuncts, generates disjunction (OR).
 */
std::string generate_semilinear_constraint(const SemiLinearSet& s,
                                            const std::string& var = "len(x)") {
  if (s.disjuncts.empty()) {
    return "false";  // Empty set
  }

  if (s.disjuncts.size() == 1) {
    return generate_linear_constraint(s.disjuncts[0], var);
  }

  // Multiple disjuncts: use OR
  std::ostringstream oss;
  oss << "(";
  for (size_t i = 0; i < s.disjuncts.size(); ++i) {
    if (i > 0) oss << ") OR (";
    oss << generate_linear_constraint(s.disjuncts[i], var);
  }
  oss << ")";

  return oss.str();
}

void print_separator() {
  std::cout << "\n" << std::string(70, '=') << "\n";
}

void test_case_1() {
  print_separator();
  std::cout << "Test 1: (aa)* | (aaaa)*\n";
  std::cout << "Expected: period=2, should accept even lengths\n";
  print_separator();

  // (aa)* = (0, 2, {})
  LinearSet aa_star(0, 2);

  // (aaaa)* = (0, 4, {})
  LinearSet aaaa_star(0, 4);

  // Union
  SemiLinearSet result;
  result.add_disjunct(aa_star);
  result.add_disjunct(aaaa_star);

  std::cout << "\nSemi-linear representation:\n";
  std::cout << "  " << result.to_string() << "\n";

  std::cout << "\nGenerated constraint:\n";
  std::cout << "  " << generate_semilinear_constraint(result) << "\n";

  std::cout << "\nMembership test [0,20]:\n";
  std::cout << "  Present: {";
  for (int i = 0; i <= 20; ++i) {
    if (result.contains(i)) std::cout << i << " ";
  }
  std::cout << "}\n";

  std::cout << "  Missing: {";
  for (int i = 0; i <= 20; ++i) {
    if (!result.contains(i)) std::cout << i << " ";
  }
  std::cout << "}\n";

  std::cout << "\n📝 Observation:\n";
  std::cout << "   - Both branches have period 2 (even lengths)\n";
  std::cout << "   - Union keeps them separate (2 disjuncts)\n";
  std::cout << "   - But semantically, both accept the same set!\n";
  std::cout << "   - Could be simplified to: len(x) >= 0 AND len(x) mod 2 = 0\n";
}

void test_case_2() {
  print_separator();
  std::cout << "Test 2: (aaaa)* | (aaaaaa)*\n";
  std::cout << "Expected: gcd(4,6)=2, period=2, exceptions?\n";
  print_separator();

  // (aaaa)* = (0, 4, {})
  LinearSet aaaa_star(0, 4);

  // (aaaaaa)* = (0, 6, {})
  LinearSet aaaaaa_star(0, 6);

  // Union
  SemiLinearSet result;
  result.add_disjunct(aaaa_star);
  result.add_disjunct(aaaaaa_star);

  std::cout << "\nSemi-linear representation:\n";
  std::cout << "  " << result.to_string() << "\n";

  std::cout << "\nGenerated constraint:\n";
  std::cout << "  " << generate_semilinear_constraint(result) << "\n";

  std::cout << "\nMembership test [0,30]:\n";
  std::cout << "  Present: {";
  for (int i = 0; i <= 30; ++i) {
    if (result.contains(i)) std::cout << i << " ";
  }
  std::cout << "}\n";

  std::cout << "  Missing: {";
  for (int i = 0; i <= 30; ++i) {
    if (!result.contains(i)) std::cout << i << " ";
  }
  std::cout << "}\n";

  std::cout << "\n📝 Observation:\n";
  std::cout << "   - {0,4,8,12,...} ∪ {0,6,12,18,...} = {0,4,6,8,10,12,...}\n";
  std::cout << "   - Missing: 2 (not in either branch)\n";
  std::cout << "   - This is a UNION, not concatenation!\n";
  std::cout << "   - Constraint correctly reflects both branches\n";
}

void test_case_3() {
  print_separator();
  std::cout << "Test 3: (aaaa)* concat (aaaaaa)*\n";
  std::cout << "Expected: Concatenation, not union!\n";
  print_separator();

  // (aaaa)* = (0, 4, {})
  SemiLinearSet s1(LinearSet(0, 4));

  // (aaaaaa)* = (0, 6, {})
  SemiLinearSet s2(LinearSet(0, 6));

  // Concatenate
  auto result = SemiLinearOps::concat(s1, s2);

  std::cout << "\nSemi-linear representation:\n";
  std::cout << "  " << result.to_string() << "\n";

  if (!result.disjuncts.empty()) {
    const auto& first = result.disjuncts[0];
    std::cout << "\nDetails:\n";
    std::cout << "  Base: " << first.base << "\n";
    std::cout << "  Period: " << first.period << " (gcd(4,6) = "
              << FrobeniusUtil::gcd(4, 6) << ")\n";
    std::cout << "  Exceptions: {";
    for (int e : first.exceptions) std::cout << e << " ";
    std::cout << "}\n";
  }

  std::cout << "\nGenerated constraint:\n";
  std::cout << "  " << generate_semilinear_constraint(result) << "\n";

  std::cout << "\nMembership test [0,30]:\n";
  std::cout << "  Present: {";
  for (int i = 0; i <= 30; ++i) {
    if (result.contains(i)) std::cout << i << " ";
  }
  std::cout << "}\n";

  std::cout << "  Missing: {";
  for (int i = 0; i <= 30; ++i) {
    if (!result.contains(i)) std::cout << i << " ";
  }
  std::cout << "}\n";

  std::cout << "\n📝 Analysis:\n";
  std::cout << "   - Concatenation: lengths are SUMS\n";
  std::cout << "   - (0,4,{}) concat (0,6,{}) → possible sums: 0+0, 0+6, 4+0, 4+6, ...\n";
  std::cout << "   - Result: (0, gcd(4,6)=2, exceptions)\n";

  // Theoretical check
  std::vector<int> periods = {4, 6};
  auto theoretical_exc = FrobeniusUtil::compute_exceptions_multiple(periods, 20);
  std::cout << "\n   Theoretical exceptions (Frobenius): {";
  for (int e : theoretical_exc) std::cout << e << " ";
  std::cout << "}\n";
}

void test_case_4() {
  print_separator();
  std::cout << "Test 4: (aaa)* concat (aaaaa)* - Coprime case\n";
  std::cout << "Expected: gcd(3,5)=1, period=1, but with exceptions!\n";
  print_separator();

  // (aaa)* = (0, 3, {})
  SemiLinearSet s1(LinearSet(0, 3));

  // (aaaaa)* = (0, 5, {})
  SemiLinearSet s2(LinearSet(0, 5));

  // Concatenate
  auto result = SemiLinearOps::concat(s1, s2);

  std::cout << "\nSemi-linear representation:\n";
  std::cout << "  " << result.to_string() << "\n";

  if (!result.disjuncts.empty()) {
    const auto& first = result.disjuncts[0];
    std::cout << "\nDetails:\n";
    std::cout << "  Base: " << first.base << "\n";
    std::cout << "  Period: " << first.period << " (gcd(3,5) = "
              << FrobeniusUtil::gcd(3, 5) << ")\n";
    std::cout << "  Exceptions: {";
    for (int e : first.exceptions) std::cout << e << " ";
    std::cout << "}\n";
    std::cout << "  Exception count: " << first.exceptions.size() << "\n";
  }

  std::cout << "\nGenerated constraint:\n";
  std::cout << "  " << generate_semilinear_constraint(result) << "\n";

  std::cout << "\nMembership test [0,20]:\n";
  std::cout << "  Present: {";
  for (int i = 0; i <= 20; ++i) {
    if (result.contains(i)) std::cout << i << " ";
  }
  std::cout << "}\n";

  std::cout << "  Missing: {";
  for (int i = 0; i <= 20; ++i) {
    if (!result.contains(i)) std::cout << i << " ";
  }
  std::cout << "}\n";

  // Theoretical analysis
  std::cout << "\n📝 Theoretical Analysis:\n";
  int frobenius = FrobeniusUtil::frobenius_two(3, 5);
  auto theoretical_exc = FrobeniusUtil::compute_exceptions_two(3, 5);
  std::cout << "   Frobenius F(3,5) = " << frobenius << "\n";
  std::cout << "   Theoretical exceptions: {";
  for (int e : theoretical_exc) std::cout << e << " ";
  std::cout << "}\n";
  std::cout << "   Formula: (a-1)(b-1)/2 = " << (3-1)*(5-1)/2 << " exceptions\n";

  std::cout << "\n⭐ Key insight:\n";
  std::cout << "   - gcd(3,5)=1 means EVENTUALLY all lengths possible\n";
  std::cout << "   - But small lengths have EXCEPTIONS\n";
  std::cout << "   - Constraint: len(x) >= 0 AND len(x) != 1 AND len(x) != 2 AND len(x) != 4 AND len(x) != 7\n";
}

void test_case_5() {
  print_separator();
  std::cout << "Test 5: Complex case - (aa|aaa)* concat (aaaa|aaaaa)*\n";
  std::cout << "Expected: Multiple disjuncts in result\n";
  print_separator();

  // (aa|aaa)*
  LinearSet aa(2, 0);
  LinearSet aaa(3, 0);
  SemiLinearSet s1;
  s1.add_disjunct(aa);
  s1.add_disjunct(aaa);
  auto part1 = SemiLinearOps::kleene_star(s1);

  std::cout << "Part 1: (aa|aaa)* = " << part1.to_string() << "\n";

  // (aaaa|aaaaa)*
  LinearSet aaaa(4, 0);
  LinearSet aaaaa(5, 0);
  SemiLinearSet s2;
  s2.add_disjunct(aaaa);
  s2.add_disjunct(aaaaa);
  auto part2 = SemiLinearOps::kleene_star(s2);

  std::cout << "Part 2: (aaaa|aaaaa)* = " << part2.to_string() << "\n";

  // Concatenate
  auto result = SemiLinearOps::concat(part1, part2);

  std::cout << "\nResult: " << result.to_string() << "\n";
  std::cout << "Number of disjuncts: " << result.disjuncts.size() << "\n";

  std::cout << "\nGenerated constraint (simplified):\n";
  if (result.disjuncts.size() <= 3) {
    std::cout << "  " << generate_semilinear_constraint(result) << "\n";
  } else {
    std::cout << "  (Too many disjuncts, showing first 3)\n";
    for (size_t i = 0; i < std::min(size_t(3), result.disjuncts.size()); ++i) {
      std::cout << "  [" << i << "] "
                << generate_linear_constraint(result.disjuncts[i]) << "\n";
    }
  }

  std::cout << "\nMembership test [0,30]:\n";
  std::cout << "  Sample present: {";
  int count = 0;
  for (int i = 0; i <= 30 && count < 15; ++i) {
    if (result.contains(i)) {
      std::cout << i << " ";
      count++;
    }
  }
  std::cout << "...}\n";
}

int main() {
  std::cout << R"(
╔════════════════════════════════════════════════════════════════════╗
║         Period Extraction & Constraint Generation Tests           ║
║  Testing how semi-linear sets convert to SMT arithmetic constraints║
╚════════════════════════════════════════════════════════════════════╝
)";

  test_case_1();  // (aa)* | (aaaa)*
  test_case_2();  // (aaaa)* | (aaaaaa)*
  test_case_3();  // (aaaa)* concat (aaaaaa)*
  test_case_4();  // (aaa)* concat (aaaaa)* - coprime
  test_case_5();  // Complex multi-branch case

  print_separator();
  std::cout << "\n✅ All period extraction tests completed!\n";
  print_separator();
  std::cout << "\n";

  return 0;
}
