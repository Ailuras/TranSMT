/**
 * @file test_extreme_cases.cpp
 * @brief Test extreme cases with large coprime numbers and their multiples
 */

#include "SemiLinearSet.h"
#include "SemiLinearOperations.h"
#include "FrobeniusUtil.h"
#include <iostream>
#include <sstream>
#include <cassert>
#include <vector>

void print_separator() {
  std::cout << "\n" << std::string(70, '=') << "\n";
}

std::string generate_constraint(const LinearSet& linear, const std::string& var = "len(x)") {
  std::ostringstream oss;
  oss << var << " >= " << linear.base;

  if (linear.period > 0) {
    int remainder = linear.base % linear.period;
    oss << " AND " << var << " mod " << linear.period << " = " << remainder;
  } else {
    oss << " AND " << var << " = " << linear.base;
  }

  if (!linear.exceptions.empty()) {
    oss << " AND ";
    int count = 0;
    for (int e : linear.exceptions) {
      if (count > 0) oss << " AND ";
      oss << var << " != " << e;
      count++;
      if (count >= 10) {
        oss << " AND ... [" << (linear.exceptions.size() - count) << " more exceptions]";
        break;
      }
    }
  }

  return oss.str();
}

void test_case_1() {
  print_separator();
  std::cout << "Test 1: (a^13)* concat (a^27)* - Coprime case\n";
  std::cout << "Expected: gcd(13,27)=1, large exception set\n";
  print_separator();

  // (a^13)* = (0, 13, {})
  SemiLinearSet s1(LinearSet(0, 13));

  // (a^27)* = (0, 27, {})
  SemiLinearSet s2(LinearSet(0, 27));

  // Theoretical analysis FIRST
  std::cout << "\n=== Theoretical Analysis ===\n";
  int gcd = FrobeniusUtil::gcd(13, 27);
  std::cout << "GCD(13, 27) = " << gcd << "\n";

  int frobenius = FrobeniusUtil::frobenius_two(13, 27);
  std::cout << "Frobenius number F(13,27) = " << frobenius << "\n";
  std::cout << "Formula: F(a,b) = ab - a - b = " << 13*27 - 13 - 27 << "\n";

  int expected_exceptions = (13 - 1) * (27 - 1) / 2;
  std::cout << "Expected exception count: (a-1)(b-1)/2 = " << expected_exceptions << "\n";

  auto theoretical_exc = FrobeniusUtil::compute_exceptions_two(13, 27);
  std::cout << "Actual computed exceptions: " << theoretical_exc.size() << "\n";

  if (theoretical_exc.size() <= 20) {
    std::cout << "Exception set: {";
    for (int e : theoretical_exc) std::cout << e << " ";
    std::cout << "}\n";
  } else {
    std::cout << "First 20 exceptions: {";
    int count = 0;
    for (int e : theoretical_exc) {
      if (count++ >= 20) break;
      std::cout << e << " ";
    }
    std::cout << "...}\n";

    std::cout << "Last 10 exceptions: {";
    auto it = theoretical_exc.rbegin();
    std::vector<int> last_10;
    for (int i = 0; i < 10 && it != theoretical_exc.rend(); ++i, ++it) {
      last_10.push_back(*it);
    }
    for (auto rit = last_10.rbegin(); rit != last_10.rend(); ++rit) {
      std::cout << *rit << " ";
    }
    std::cout << "}\n";
  }

  // Now perform concatenation
  std::cout << "\n=== Concatenation Result ===\n";
  auto result = SemiLinearOps::concat(s1, s2);

  std::cout << "Result representation: " << result.to_string() << "\n";

  if (!result.disjuncts.empty()) {
    const auto& first = result.disjuncts[0];
    std::cout << "\nDetails:\n";
    std::cout << "  Base: " << first.base << "\n";
    std::cout << "  Period: " << first.period << "\n";
    std::cout << "  Exception count: " << first.exceptions.size() << "\n";

    if (first.exceptions.size() <= 20) {
      std::cout << "  Exceptions: {";
      for (int e : first.exceptions) std::cout << e << " ";
      std::cout << "}\n";
    }
  }

  std::cout << "\n=== Generated Constraint ===\n";
  if (!result.disjuncts.empty()) {
    std::cout << generate_constraint(result.disjuncts[0]) << "\n";
  }

  std::cout << "\n📝 Key Observations:\n";
  std::cout << "   - F(13,27) = " << frobenius << " is the largest non-representable number\n";
  std::cout << "   - All integers > " << frobenius << " can be represented\n";
  std::cout << "   - Total exceptions: " << theoretical_exc.size() << "\n";
  std::cout << "   - Period = 1 means eventually all integers are covered\n";
}

void test_case_2() {
  print_separator();
  std::cout << "Test 2: (a^26)* concat (a^54)* - Non-coprime case (2x scaling)\n";
  std::cout << "Expected: gcd(26,54)=2, period=2, smaller exception set\n";
  print_separator();

  // (a^26)* = (0, 26, {})
  SemiLinearSet s1(LinearSet(0, 26));

  // (a^54)* = (0, 54, {})
  SemiLinearSet s2(LinearSet(0, 54));

  // Theoretical analysis FIRST
  std::cout << "\n=== Theoretical Analysis ===\n";
  int gcd = FrobeniusUtil::gcd(26, 54);
  std::cout << "GCD(26, 54) = " << gcd << "\n";

  // Reduce to coprime case
  int a_reduced = 26 / gcd;  // 13
  int b_reduced = 54 / gcd;  // 27
  std::cout << "Reduced to coprime: (" << a_reduced << ", " << b_reduced << ")\n";
  std::cout << "GCD(" << a_reduced << ", " << b_reduced << ") = "
            << FrobeniusUtil::gcd(a_reduced, b_reduced) << "\n";

  int frobenius_reduced = FrobeniusUtil::frobenius_two(a_reduced, b_reduced);
  std::cout << "Frobenius F(" << a_reduced << "," << b_reduced << ") = "
            << frobenius_reduced << "\n";

  int frobenius_scaled = frobenius_reduced * gcd;
  std::cout << "Scaled Frobenius F(26,54) = F(13,27) * 2 = " << frobenius_scaled << "\n";

  auto exc_reduced = FrobeniusUtil::compute_exceptions_two(a_reduced, b_reduced);
  std::cout << "Exceptions in reduced case: " << exc_reduced.size() << "\n";

  // Scale exceptions
  std::set<int> exc_scaled;
  for (int e : exc_reduced) {
    exc_scaled.insert(e * gcd);
  }
  std::cout << "Scaled exceptions (multiply by " << gcd << "): " << exc_scaled.size() << "\n";

  if (exc_scaled.size() <= 20) {
    std::cout << "Scaled exception set: {";
    for (int e : exc_scaled) std::cout << e << " ";
    std::cout << "}\n";
  } else {
    std::cout << "First 20 scaled exceptions: {";
    int count = 0;
    for (int e : exc_scaled) {
      if (count++ >= 20) break;
      std::cout << e << " ";
    }
    std::cout << "...}\n";
  }

  // Now perform concatenation
  std::cout << "\n=== Concatenation Result ===\n";
  auto result = SemiLinearOps::concat(s1, s2);

  std::cout << "Result representation: " << result.to_string() << "\n";

  if (!result.disjuncts.empty()) {
    const auto& first = result.disjuncts[0];
    std::cout << "\nDetails:\n";
    std::cout << "  Base: " << first.base << "\n";
    std::cout << "  Period: " << first.period << "\n";
    std::cout << "  Exception count: " << first.exceptions.size() << "\n";
  }

  std::cout << "\n=== Generated Constraint ===\n";
  if (!result.disjuncts.empty()) {
    std::cout << generate_constraint(result.disjuncts[0]) << "\n";
  }

  std::cout << "\n📝 Key Observations:\n";
  std::cout << "   - gcd(26,54) = " << gcd << " ≠ 1, so period is " << gcd << "\n";
  std::cout << "   - Only EVEN multiples of " << gcd << " are representable\n";
  std::cout << "   - Exception set scaled by factor of " << gcd << "\n";
  std::cout << "   - Constraint: len(x) mod 2 = 0 (only even lengths)\n";
  std::cout << "   - Plus " << exc_scaled.size() << " specific even exceptions\n";
}

void test_case_3() {
  print_separator();
  std::cout << "Test 3: When is the period computed?\n";
  std::cout << "Tracing through the concatenation algorithm\n";
  print_separator();

  std::cout << "\n=== Step-by-step trace for (a^13)* concat (a^27)* ===\n";

  std::cout << "\nStep 1: Input linear sets\n";
  std::cout << "  L1 = (base=0, period=13, exceptions={})\n";
  std::cout << "  L2 = (base=0, period=27, exceptions={})\n";

  std::cout << "\nStep 2: Compute new base\n";
  std::cout << "  new_base = L1.base + L2.base = 0 + 0 = 0\n";

  std::cout << "\nStep 3: Compute new period (THIS IS WHERE PERIOD IS COMPUTED)\n";
  std::cout << "  Collect all increments: {L1.base, L1.period, L2.base, L2.period}\n";
  std::cout << "                        = {0, 13, 0, 27}\n";
  std::cout << "  Remove zeros:        = {13, 27}\n";
  std::cout << "  new_period = gcd(13, 27) = " << FrobeniusUtil::gcd(13, 27) << "\n";
  std::cout << "  ⭐ PERIOD IS COMPUTED IMMEDIATELY via GCD!\n";

  std::cout << "\nStep 4: Estimate Frobenius bound\n";
  int bound = FrobeniusUtil::estimate_frobenius_bound({13, 27});
  std::cout << "  bound = estimate_frobenius_bound({13, 27})\n";
  std::cout << "  bound = " << bound << " (based on max(periods)^2 or similar heuristic)\n";

  std::cout << "\nStep 5: Compute exceptions via DP\n";
  std::cout << "  Call: compute_exceptions_multiple({13, 27}, bound=" << bound << ")\n";
  std::cout << "  This uses coin-change DP to find non-representable values\n";
  auto exc = FrobeniusUtil::compute_exceptions_multiple({13, 27}, bound);
  std::cout << "  Result: " << exc.size() << " exceptions found\n";

  std::cout << "\nStep 6: Return result\n";
  std::cout << "  LinearSet(base=0, period=1, exceptions={...})\n";

  std::cout << "\n=== Summary ===\n";
  std::cout << "✓ Period computed in Step 3 via GCD of all increments\n";
  std::cout << "✓ Exceptions computed in Step 5 via DP\n";
  std::cout << "✓ Both happen during concat_linear() function\n";
  std::cout << "✓ Time complexity: O(gcd) + O(bound * num_periods) for DP\n";
}

void test_case_4() {
  print_separator();
  std::cout << "Test 4: Compare theoretical vs actual for (a^26)* concat (a^54)*\n";
  print_separator();

  // Manual theoretical computation
  int gcd = FrobeniusUtil::gcd(26, 54);  // Should be 2
  int a_reduced = 13;
  int b_reduced = 27;

  std::cout << "\n=== Theoretical Computation ===\n";
  std::cout << "Step 1: Compute GCD(26, 54) = " << gcd << "\n";
  std::cout << "Step 2: Reduce to coprime: (26/" << gcd << ", 54/" << gcd
            << ") = (" << a_reduced << ", " << b_reduced << ")\n";

  auto exc_reduced = FrobeniusUtil::compute_exceptions_two(a_reduced, b_reduced);
  std::cout << "Step 3: Compute F(" << a_reduced << "," << b_reduced
            << ") exceptions: " << exc_reduced.size() << " values\n";

  std::set<int> exc_scaled;
  for (int e : exc_reduced) {
    exc_scaled.insert(e * gcd);
  }
  std::cout << "Step 4: Scale by " << gcd << ": " << exc_scaled.size() << " exceptions\n";
  std::cout << "  These exceptions are: {";
  int count = 0;
  for (int e : exc_scaled) {
    if (count++ >= 15) {
      std::cout << "...";
      break;
    }
    std::cout << e << " ";
  }
  std::cout << "}\n";

  std::cout << "\n=== Actual Computation ===\n";
  SemiLinearSet s1(LinearSet(0, 26));
  SemiLinearSet s2(LinearSet(0, 54));
  auto result = SemiLinearOps::concat(s1, s2);

  if (!result.disjuncts.empty()) {
    const auto& first = result.disjuncts[0];
    std::cout << "Result: (base=" << first.base
              << ", period=" << first.period
              << ", |exceptions|=" << first.exceptions.size() << ")\n";

    if (!first.exceptions.empty()) {
      std::cout << "  Actual exceptions: {";
      int c = 0;
      for (int e : first.exceptions) {
        if (c++ >= 15) {
          std::cout << "...";
          break;
        }
        std::cout << e << " ";
      }
      std::cout << "}\n";
    }

    std::cout << "\n=== Comparison ===\n";
    std::cout << "✓ Period matches: " << (first.period == gcd ? "YES" : "NO") << "\n";
    std::cout << "✓ Exception count: theoretical=" << exc_scaled.size()
              << ", actual=" << first.exceptions.size() << "\n";

    // Check if sets match
    bool sets_match = (first.exceptions == exc_scaled);
    std::cout << "✓ Exception sets match: " << (sets_match ? "YES" : "NO") << "\n";

    if (!sets_match && first.exceptions.size() == exc_scaled.size()) {
      std::cout << "  (Same size but different elements - investigating...)\n";

      // Find differences
      std::vector<int> in_theory_not_actual;
      std::vector<int> in_actual_not_theory;

      for (int e : exc_scaled) {
        if (first.exceptions.find(e) == first.exceptions.end()) {
          in_theory_not_actual.push_back(e);
        }
      }

      for (int e : first.exceptions) {
        if (exc_scaled.find(e) == exc_scaled.end()) {
          in_actual_not_theory.push_back(e);
        }
      }

      if (!in_theory_not_actual.empty()) {
        std::cout << "  In theory but not actual: {";
        for (int e : in_theory_not_actual) std::cout << e << " ";
        std::cout << "}\n";
      }

      if (!in_actual_not_theory.empty()) {
        std::cout << "  In actual but not theory: {";
        for (int e : in_actual_not_theory) std::cout << e << " ";
        std::cout << "}\n";
      }
    }
  }

  std::cout << "\n=== Final Constraint ===\n";
  if (!result.disjuncts.empty()) {
    std::cout << generate_constraint(result.disjuncts[0]) << "\n";
  }
}

int main() {
  std::cout << R"(
╔════════════════════════════════════════════════════════════════════╗
║              Extreme Cases: Large Coprime Numbers                 ║
║  Testing (a^13)* · (a^27)* and scaled version (a^26)* · (a^54)*  ║
╚════════════════════════════════════════════════════════════════════╝
)";

  test_case_1();  // (a^13)* · (a^27)* - coprime
  test_case_2();  // (a^26)* · (a^54)* - scaled version
  test_case_3();  // When is period computed?
  test_case_4();  // Theoretical vs actual comparison

  print_separator();
  std::cout << "\n✅ All extreme case tests completed!\n";
  print_separator();
  std::cout << "\n";

  return 0;
}
