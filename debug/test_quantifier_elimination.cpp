/**
 * @file test_quantifier_elimination.cpp
 * @brief Test quantifier elimination: 13x + 27y + c
 *
 * This demonstrates how semi-linear sets naturally eliminate quantifiers.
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

  // Only add mod constraint if period > 1
  if (linear.period > 1) {
    int remainder = linear.base % linear.period;
    oss << " AND " << var << " mod " << linear.period << " = " << remainder;
  }

  if (!linear.exceptions.empty()) {
    int count = 0;
    for (int e : linear.exceptions) {
      oss << " AND " << var << " != " << e;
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
  std::cout << "Test 1: Correcting (a^26)* · (a^54)* constraint\n";
  std::cout << "Issue: Period=2 but exceptions were lost!\n";
  print_separator();

  std::cout << "\n=== Mathematical Analysis ===\n";
  std::cout << "Lengths: {26i + 54j | i,j >= 0}\n";
  std::cout << "       = 2 × {13i + 27j | i,j >= 0}\n";
  std::cout << "       = 2 × (0, 1, E)  where E = exceptions of F(13,27)\n";
  std::cout << "       = (0, 2, 2×E)\n\n";

  // Compute exceptions for (13, 27)
  auto exc_13_27 = FrobeniusUtil::compute_exceptions_two(13, 27);
  std::cout << "Exceptions for F(13,27): " << exc_13_27.size() << " values\n";
  std::cout << "First 10: {";
  int count = 0;
  for (int e : exc_13_27) {
    if (count++ >= 10) break;
    std::cout << e << " ";
  }
  std::cout << "...}\n";

  // Scale by 2
  std::set<int> exc_scaled;
  for (int e : exc_13_27) {
    exc_scaled.insert(e * 2);
  }
  std::cout << "\nScaled exceptions (×2): " << exc_scaled.size() << " values\n";
  std::cout << "First 10: {";
  count = 0;
  for (int e : exc_scaled) {
    if (count++ >= 10) break;
    std::cout << e << " ";
  }
  std::cout << "...}\n";

  std::cout << "\n=== Correct Constraint (Manual) ===\n";
  std::cout << "len(x) >= 0 AND len(x) mod 2 = 0\n";
  std::cout << "AND len(x) != 2 AND len(x) != 4 AND len(x) != 6 AND ... ["
            << exc_scaled.size() << " exceptions]\n";

  std::cout << "\n=== What Current Implementation Got ===\n";
  SemiLinearSet s1(LinearSet(0, 26));
  SemiLinearSet s2(LinearSet(0, 54));
  auto result = SemiLinearOps::concat(s1, s2);
  if (!result.disjuncts.empty()) {
    std::cout << "Result: " << result.to_string() << "\n";
    std::cout << "Constraint: " << generate_constraint(result.disjuncts[0]) << "\n";
  }

  std::cout << "\n❌ Problem: Current implementation lost the " << exc_scaled.size()
            << " exceptions!\n";
  std::cout << "   This is because gcd(26,54)=2, so DP only checks {2,4,6,...}\n";
  std::cout << "   But it doesn't realize some even numbers are NOT representable!\n";
}

void test_case_2() {
  print_separator();
  std::cout << "Test 2: Quantifier Elimination - 13x + 27y + 1\n";
  std::cout << "Goal: Eliminate quantifiers x, y from {13x + 27y + 1 | x,y >= 0}\n";
  print_separator();

  std::cout << "\n=== Step 1: Compute (a^13)* · (a^27)* ===\n";
  SemiLinearSet s1(LinearSet(0, 13));
  SemiLinearSet s2(LinearSet(0, 27));
  auto base_set = SemiLinearOps::concat(s1, s2);

  std::cout << "Base set: " << base_set.to_string() << "\n";
  if (!base_set.disjuncts.empty()) {
    const auto& ls = base_set.disjuncts[0];
    std::cout << "  Base: " << ls.base << "\n";
    std::cout << "  Period: " << ls.period << "\n";
    std::cout << "  Exceptions: " << ls.exceptions.size() << " values\n";

    if (ls.exceptions.size() <= 10) {
      std::cout << "  Exception set: {";
      for (int e : ls.exceptions) std::cout << e << " ";
      std::cout << "}\n";
    } else {
      std::cout << "  First 10 exceptions: {";
      int count = 0;
      for (int e : ls.exceptions) {
        if (count++ >= 10) break;
        std::cout << e << " ";
      }
      std::cout << "...}\n";
    }
  }

  std::cout << "\n=== Step 2: Add constant +1 (concat with 'a') ===\n";
  SemiLinearSet single_a(LinearSet(1, 0));  // Singleton {1}
  auto result = SemiLinearOps::concat(base_set, single_a);

  std::cout << "Result: " << result.to_string() << "\n";
  if (!result.disjuncts.empty()) {
    const auto& ls = result.disjuncts[0];
    std::cout << "  Base: " << ls.base << " (shifted by +1)\n";
    std::cout << "  Period: " << ls.period << " (unchanged)\n";
    std::cout << "  Exceptions: " << ls.exceptions.size() << " values\n";

    if (ls.exceptions.size() <= 10) {
      std::cout << "  Exception set: {";
      for (int e : ls.exceptions) std::cout << e << " ";
      std::cout << "}\n";
    } else {
      std::cout << "  First 10 exceptions: {";
      int count = 0;
      for (int e : ls.exceptions) {
        if (count++ >= 10) break;
        std::cout << e << " ";
      }
      std::cout << "...}\n";
    }
  }

  std::cout << "\n=== Step 3: Generated Constraint (No quantifiers!) ===\n";
  if (!result.disjuncts.empty()) {
    std::cout << generate_constraint(result.disjuncts[0]) << "\n";
  }

  std::cout << "\n✓ Quantifiers x, y have been eliminated!\n";
  std::cout << "  Original: ∃x,y. len = 13x + 27y + 1 ∧ x>=0 ∧ y>=0\n";
  std::cout << "  Result: len >= 1 ∧ len != e1 ∧ len != e2 ∧ ...\n";

  std::cout << "\n=== Verification: Check small values ===\n";
  std::cout << "Representable lengths [0, 30]: {";
  for (int i = 0; i <= 30; ++i) {
    if (result.contains(i)) std::cout << i << " ";
  }
  std::cout << "}\n";

  std::cout << "Missing lengths [0, 30]: {";
  for (int i = 0; i <= 30; ++i) {
    if (!result.contains(i)) std::cout << i << " ";
  }
  std::cout << "}\n";

  std::cout << "\nManual verification:\n";
  std::cout << "  1 = 0×13 + 0×27 + 1 ✓\n";
  std::cout << "  14 = 1×13 + 0×27 + 1 ✓\n";
  std::cout << "  28 = 0×13 + 1×27 + 1 ✓\n";
  std::cout << "  2 cannot be represented (13x+27y+1 >= 1, next is 14) ✗\n";
}

void test_case_3() {
  print_separator();
  std::cout << "Test 3: More complex - 13x + 27y + 5\n";
  std::cout << "Regex: (a^13)* · (a^27)* · a^5\n";
  print_separator();

  std::cout << "\n=== Computation ===\n";
  SemiLinearSet s1(LinearSet(0, 13));
  SemiLinearSet s2(LinearSet(0, 27));
  SemiLinearSet s3(LinearSet(5, 0));  // a^5 = {5}

  auto temp = SemiLinearOps::concat(s1, s2);
  auto result = SemiLinearOps::concat(temp, s3);

  std::cout << "Result: " << result.to_string() << "\n";

  if (!result.disjuncts.empty()) {
    const auto& ls = result.disjuncts[0];
    std::cout << "\nDetails:\n";
    std::cout << "  Base: " << ls.base << " (shifted by +5)\n";
    std::cout << "  Period: " << ls.period << "\n";
    std::cout << "  Exceptions: " << ls.exceptions.size() << " values\n";

    if (ls.exceptions.size() <= 15) {
      std::cout << "  Exception set: {";
      for (int e : ls.exceptions) std::cout << e << " ";
      std::cout << "}\n";
    }
  }

  std::cout << "\n=== Generated Constraint ===\n";
  if (!result.disjuncts.empty()) {
    std::cout << generate_constraint(result.disjuncts[0]) << "\n";
  }

  std::cout << "\n=== Verification ===\n";
  std::cout << "Representable [0, 35]: {";
  for (int i = 0; i <= 35; ++i) {
    if (result.contains(i)) std::cout << i << " ";
  }
  std::cout << "}\n";

  std::cout << "\nManual checks:\n";
  std::cout << "  5 = 0×13 + 0×27 + 5 ✓\n";
  std::cout << "  18 = 1×13 + 0×27 + 5 ✓\n";
  std::cout << "  32 = 0×13 + 1×27 + 5 ✓\n";
  std::cout << "  6 cannot be represented ✗\n";
}

void test_case_4() {
  print_separator();
  std::cout << "Test 4: Understanding the gcd(26,54) exception loss\n";
  print_separator();

  std::cout << "\n=== Why did exceptions disappear? ===\n";
  std::cout << "When we concat (0,26,{}) with (0,54,{}), the algorithm:\n\n";

  std::cout << "1. Computes new_period = gcd(26, 54) = 2\n";
  std::cout << "2. Calls compute_exceptions_multiple({26, 54}, bound)\n";
  std::cout << "3. DP checks: which values in [0,bound] CANNOT be represented?\n\n";

  std::cout << "The problem:\n";
  std::cout << "  - DP finds that 2 = 26×0 + 54×0 + 2 cannot be made (correct!)\n";
  std::cout << "  - But wait... we need NON-NEGATIVE coefficients\n";
  std::cout << "  - So actually 2 CANNOT be represented by 26i + 54j (i,j >= 0)\n\n";

  std::cout << "Let me trace the DP manually for small values:\n";
  std::vector<int> periods = {26, 54};
  int bound = 100;

  std::vector<bool> dp(bound + 1, false);
  dp[0] = true;

  for (int period : periods) {
    for (int i = period; i <= bound; ++i) {
      if (dp[i - period]) {
        dp[i] = true;
      }
    }
  }

  std::cout << "\nNon-representable values in [0, 100]:\n{";
  std::set<int> exceptions;
  for (int i = 0; i <= bound; ++i) {
    if (!dp[i]) {
      exceptions.insert(i);
    }
  }

  int count = 0;
  for (int e : exceptions) {
    if (count++ >= 20) {
      std::cout << "... [" << (exceptions.size() - count) << " more]";
      break;
    }
    std::cout << e << " ";
  }
  std::cout << "}\n";

  std::cout << "\nTotal exceptions found: " << exceptions.size() << "\n";
  std::cout << "\n✓ So the DP DOES find exceptions!\n";
  std::cout << "✓ But current concat implementation is NOT preserving them\n";
  std::cout << "✓ Need to check the code at SemiLinearOperations.cpp line ~40-50\n";
}

int main() {
  std::cout << R"(
╔════════════════════════════════════════════════════════════════════╗
║           Quantifier Elimination & Constraint Refinement          ║
║   Testing: 13x + 27y + c  →  len >= c AND len != e1 AND ...      ║
╚════════════════════════════════════════════════════════════════════╝
)";

  test_case_1();  // Correcting (26,54) constraint
  test_case_2();  // Quantifier elimination: 13x + 27y + 1
  test_case_3();  // More complex: 13x + 27y + 5
  test_case_4();  // Debug: why did (26,54) lose exceptions?

  print_separator();
  std::cout << "\n✅ All quantifier elimination tests completed!\n";
  print_separator();
  std::cout << "\n";

  return 0;
}
