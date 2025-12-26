/**
 * @file test_three_periods.cpp
 * @brief Test three-period exception computation: {13, 27, 8}
 */

#include "SemiLinearSet.h"
#include "SemiLinearOperations.h"
#include "FrobeniusUtil.h"
#include <iostream>
#include <sstream>

void print_separator() {
  std::cout << "\n" << std::string(70, '=') << "\n";
}

std::string generate_constraint(const LinearSet& linear, const std::string& var = "len(x)") {
  std::ostringstream oss;
  oss << var << " >= " << linear.base;

  if (linear.period > 1) {
    int remainder = linear.base % linear.period;
    oss << " AND " << var << " mod " << linear.period << " = " << remainder;
  }

  if (!linear.exceptions.empty()) {
    int count = 0;
    for (int e : linear.exceptions) {
      oss << " AND " << var << " != " << e;
      count++;
      if (count >= 15) {
        oss << " AND ... [" << (linear.exceptions.size() - count) << " more exceptions]";
        break;
      }
    }
  }

  return oss.str();
}

void test_case_1() {
  print_separator();
  std::cout << "Test 1: (a^13)* · (a^27)* · (a^8)* - Three coprime periods\n";
  std::cout << "Analysis: gcd(13, 27, 8) = gcd(gcd(13,27), 8) = gcd(1, 8) = 1\n";
  print_separator();

  std::cout << "\n=== GCD Analysis ===\n";
  int gcd_13_27 = FrobeniusUtil::gcd(13, 27);
  std::cout << "gcd(13, 27) = " << gcd_13_27 << "\n";
  int gcd_all = FrobeniusUtil::gcd(gcd_13_27, 8);
  std::cout << "gcd(1, 8) = " << gcd_all << "\n";
  std::cout << "Result: gcd(13, 27, 8) = " << gcd_all << "\n\n";

  std::cout << "Since gcd = 1, eventually all integers can be represented.\n";
  std::cout << "But there are finite exceptions for small values.\n\n";

  // Compute via DP
  std::cout << "=== Computing exceptions via DP ===\n";
  std::vector<int> periods = {13, 27, 8};
  int bound = FrobeniusUtil::estimate_frobenius_bound(periods);
  std::cout << "Estimated Frobenius bound: " << bound << "\n";
  std::cout << "(For 3+ periods, no closed formula exists, using heuristic)\n\n";

  auto exceptions = FrobeniusUtil::compute_exceptions_multiple(periods, bound);
  std::cout << "Found " << exceptions.size() << " exceptions\n";

  if (exceptions.size() <= 30) {
    std::cout << "Exception set: {";
    for (int e : exceptions) std::cout << e << " ";
    std::cout << "}\n";
  } else {
    std::cout << "First 20 exceptions: {";
    int count = 0;
    for (int e : exceptions) {
      if (count++ >= 20) break;
      std::cout << e << " ";
    }
    std::cout << "...}\n";

    std::cout << "Last 10 exceptions: {";
    auto it = exceptions.rbegin();
    std::vector<int> last_10;
    for (int i = 0; i < 10 && it != exceptions.rend(); ++i, ++it) {
      last_10.push_back(*it);
    }
    for (auto rit = last_10.rbegin(); rit != last_10.rend(); ++rit) {
      std::cout << *rit << " ";
    }
    std::cout << "}\n";
  }

  // Now perform actual concatenation
  std::cout << "\n=== Actual Concatenation ===\n";
  SemiLinearSet s1(LinearSet(0, 13));
  SemiLinearSet s2(LinearSet(0, 27));
  SemiLinearSet s3(LinearSet(0, 8));

  auto temp = SemiLinearOps::concat(s1, s2);
  auto result = SemiLinearOps::concat(temp, s3);

  std::cout << "Result: " << result.to_string() << "\n";

  if (!result.disjuncts.empty()) {
    const auto& first = result.disjuncts[0];
    std::cout << "\nDetails:\n";
    std::cout << "  Base: " << first.base << "\n";
    std::cout << "  Period: " << first.period << "\n";
    std::cout << "  Exception count: " << first.exceptions.size() << "\n";

    if (first.exceptions.size() > 0 && first.exceptions.size() <= 30) {
      std::cout << "  Exceptions: {";
      for (int e : first.exceptions) std::cout << e << " ";
      std::cout << "}\n";
    }
  }

  std::cout << "\n=== Generated Constraint ===\n";
  if (!result.disjuncts.empty()) {
    std::cout << generate_constraint(result.disjuncts[0]) << "\n";
  }

  std::cout << "\n=== Verification [0, 50] ===\n";
  std::cout << "Representable: {";
  for (int i = 0; i <= 50; ++i) {
    if (result.contains(i)) std::cout << i << " ";
  }
  std::cout << "}\n";

  std::cout << "Missing: {";
  for (int i = 0; i <= 50; ++i) {
    if (!result.contains(i)) std::cout << i << " ";
  }
  std::cout << "}\n";

  std::cout << "\n📝 Key Insight:\n";
  std::cout << "   Adding 8 to {13, 27} dramatically reduces exceptions!\n";
  std::cout << "   - F(13,27) has 156 exceptions\n";
  std::cout << "   - Adding 8 to the set gives us MORE representability\n";
  std::cout << "   - Because 8 is small and coprime to gcd(13,27)=1\n";
}

void test_case_2() {
  print_separator();
  std::cout << "Test 2: (a^13)* · (a^27)* · (a^12)* - Non-coprime case\n";
  std::cout << "Analysis: gcd(13, 27, 12) = ?\n";
  print_separator();

  std::cout << "\n=== GCD Analysis ===\n";
  std::vector<int> periods = {13, 27, 12};
  int g = FrobeniusUtil::gcd_list(periods);
  std::cout << "gcd(13, 27, 12) = " << g << "\n";

  if (g == 1) {
    std::cout << "Coprime case: eventually all integers representable\n";
  } else {
    std::cout << "Non-coprime: only multiples of " << g << " can be represented\n";
  }

  std::cout << "\n=== Computing exceptions ===\n";
  int bound = FrobeniusUtil::estimate_frobenius_bound(periods);
  std::cout << "Estimated bound: " << bound << "\n";

  auto exceptions = FrobeniusUtil::compute_exceptions_multiple(periods, bound);
  std::cout << "Found " << exceptions.size() << " exceptions\n";

  if (exceptions.size() <= 30) {
    std::cout << "Exception set: {";
    for (int e : exceptions) std::cout << e << " ";
    std::cout << "}\n";
  } else {
    std::cout << "First 20: {";
    int count = 0;
    for (int e : exceptions) {
      if (count++ >= 20) break;
      std::cout << e << " ";
    }
    std::cout << "...}\n";
  }

  // Concatenation
  std::cout << "\n=== Concatenation Result ===\n";
  SemiLinearSet s1(LinearSet(0, 13));
  SemiLinearSet s2(LinearSet(0, 27));
  SemiLinearSet s3(LinearSet(0, 12));

  auto temp = SemiLinearOps::concat(s1, s2);
  auto result = SemiLinearOps::concat(temp, s3);

  if (!result.disjuncts.empty()) {
    const auto& first = result.disjuncts[0];
    std::cout << "Base: " << first.base << ", Period: " << first.period
              << ", Exceptions: " << first.exceptions.size() << "\n";
  }

  std::cout << "\n=== Constraint ===\n";
  if (!result.disjuncts.empty()) {
    std::cout << generate_constraint(result.disjuncts[0]) << "\n";
  }
}

void test_case_3() {
  print_separator();
  std::cout << "Test 3: (a^26)* · (a^54)* · (a^16)* - All even\n";
  std::cout << "Analysis: gcd(26, 54, 16) = 2\n";
  print_separator();

  std::cout << "\n=== GCD Analysis ===\n";
  std::vector<int> periods = {26, 54, 16};
  int g = FrobeniusUtil::gcd_list(periods);
  std::cout << "gcd(26, 54, 16) = " << g << "\n";

  std::cout << "Reduce to coprime: {";
  for (int p : periods) {
    std::cout << p/g << " ";
  }
  std::cout << "} = {13, 27, 8}\n";

  std::cout << "\n=== Theory ===\n";
  std::cout << "This is equivalent to Test 1, but scaled by 2\n";
  std::cout << "- Test 1 exceptions: E₁\n";
  std::cout << "- Test 3 exceptions: 2 × E₁\n";
  std::cout << "- Only EVEN lengths can be represented\n";

  // Get exceptions
  int bound = FrobeniusUtil::estimate_frobenius_bound(periods);
  auto exceptions = FrobeniusUtil::compute_exceptions_multiple(periods, bound);
  std::cout << "\nFound " << exceptions.size() << " exceptions (all even)\n";

  if (exceptions.size() <= 30) {
    std::cout << "Exceptions: {";
    for (int e : exceptions) std::cout << e << " ";
    std::cout << "}\n";
  } else {
    std::cout << "First 15: {";
    int count = 0;
    for (int e : exceptions) {
      if (count++ >= 15) break;
      std::cout << e << " ";
    }
    std::cout << "...}\n";
  }

  // Verify all are even
  bool all_even = true;
  for (int e : exceptions) {
    if (e % 2 != 0) {
      all_even = false;
      break;
    }
  }
  std::cout << "✓ All exceptions are even: " << (all_even ? "YES" : "NO") << "\n";

  // Concatenation
  SemiLinearSet s1(LinearSet(0, 26));
  SemiLinearSet s2(LinearSet(0, 54));
  SemiLinearSet s3(LinearSet(0, 16));

  auto temp = SemiLinearOps::concat(s1, s2);
  auto result = SemiLinearOps::concat(temp, s3);

  std::cout << "\n=== Result ===\n";
  if (!result.disjuncts.empty()) {
    const auto& first = result.disjuncts[0];
    std::cout << "Period: " << first.period << " (should be 2)\n";
    std::cout << "Exceptions: " << first.exceptions.size() << "\n";
  }
}

void test_case_4() {
  print_separator();
  std::cout << "Test 4: Comparison - How does adding 8 help?\n";
  print_separator();

  std::cout << "\n=== Case A: Just {13, 27} ===\n";
  auto exc_13_27 = FrobeniusUtil::compute_exceptions_two(13, 27);
  std::cout << "Exceptions: " << exc_13_27.size() << "\n";
  std::cout << "Frobenius: " << FrobeniusUtil::frobenius_two(13, 27) << "\n";

  std::cout << "\n=== Case B: Adding 8 → {13, 27, 8} ===\n";
  std::vector<int> periods_with_8 = {13, 27, 8};
  int bound = FrobeniusUtil::estimate_frobenius_bound(periods_with_8);
  auto exc_13_27_8 = FrobeniusUtil::compute_exceptions_multiple(periods_with_8, bound);
  std::cout << "Exceptions: " << exc_13_27_8.size() << "\n";
  std::cout << "Estimated bound: " << bound << "\n";

  std::cout << "\n=== Reduction Analysis ===\n";
  std::cout << "Exception count reduced by: "
            << exc_13_27.size() - exc_13_27_8.size() << "\n";
  std::cout << "Reduction rate: "
            << (100.0 * (exc_13_27.size() - exc_13_27_8.size()) / exc_13_27.size())
            << "%\n";

  std::cout << "\n📝 Explanation:\n";
  std::cout << "   Adding small coprime numbers (like 8) to the period set\n";
  std::cout << "   dramatically increases representability!\n";
  std::cout << "   - 8 is coprime to gcd(13,27) = 1\n";
  std::cout << "   - 8 is relatively small\n";
  std::cout << "   - 8 can 'fill gaps' that 13 and 27 cannot reach\n";

  // Show which exceptions were eliminated
  std::set<int> eliminated;
  for (int e : exc_13_27) {
    if (exc_13_27_8.find(e) == exc_13_27_8.end()) {
      eliminated.insert(e);
    }
  }

  if (!eliminated.empty() && eliminated.size() <= 30) {
    std::cout << "\n   Eliminated exceptions: {";
    int count = 0;
    for (int e : eliminated) {
      if (count++ >= 20) {
        std::cout << "...";
        break;
      }
      std::cout << e << " ";
    }
    std::cout << "}\n";
    std::cout << "   (These can now be represented by adding multiples of 8)\n";
  }
}

int main() {
  std::cout << R"(
╔════════════════════════════════════════════════════════════════════╗
║              Three-Period Exception Computation                   ║
║     Testing {13, 27, 8} and comparing with {13, 27}              ║
╚════════════════════════════════════════════════════════════════════╝
)";

  test_case_1();  // {13, 27, 8} - coprime
  test_case_2();  // {13, 27, 12} - mixed
  test_case_3();  // {26, 54, 16} - all even (reduced to test 1)
  test_case_4();  // Comparison: how adding 8 helps

  print_separator();
  std::cout << "\n✅ All three-period tests completed!\n";
  print_separator();
  std::cout << "\n";

  return 0;
}
