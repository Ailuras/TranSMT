/**
 * @file demo_main.cpp
 * @brief Main demonstration program for semi-linear set computation
 *
 * Demonstrates computing length constraints for various regex patterns.
 */

#include "SemiLinearSet.h"
#include "SemiLinearOperations.h"
#include "FrobeniusUtil.h"
#include <iostream>
#include <iomanip>

void print_header(const std::string& title) {
  std::cout << "\n" << std::string(60, '=') << "\n";
  std::cout << "  " << title << "\n";
  std::cout << std::string(60, '=') << "\n";
}

void print_membership_test(const SemiLinearSet& s, int max_val = 20) {
  std::cout << "  Membership test for lengths [0, " << max_val << "]:\n  {";
  for (int i = 0; i <= max_val; ++i) {
    if (s.contains(i)) {
      std::cout << i;
      if (i < max_val) std::cout << ", ";
    }
  }
  std::cout << "}\n";
}

void demo_basic_patterns() {
  print_header("Demo 1: Basic Patterns");

  // Example 1: Fixed string "abc"
  std::cout << "\n1. Fixed string \"abc\" (length 3):\n";
  LinearSet abc(3, 0);
  SemiLinearSet result1(abc);
  std::cout << "  Result: " << result1.to_string() << "\n";
  print_membership_test(result1, 10);

  // Example 2: (ab)* - even lengths
  std::cout << "\n2. (ab)* - even lengths:\n";
  LinearSet ab_star(0, 2);
  SemiLinearSet result2(ab_star);
  std::cout << "  Result: " << result2.to_string() << "\n";
  print_membership_test(result2, 10);

  // Example 3: (abc)* - multiples of 3
  std::cout << "\n3. (abc)* - multiples of 3:\n";
  LinearSet abc_single(3, 0);
  auto result3 = SemiLinearOps::kleene_star_linear(abc_single);
  std::cout << "  Result: " << SemiLinearSet(result3).to_string() << "\n";
  print_membership_test(SemiLinearSet(result3), 15);
}

void demo_concatenation() {
  print_header("Demo 2: Concatenation");

  // Example: (ab)* · (bcd)* · a
  std::cout << "\nComputing (ab)* · (bcd)* · a:\n";

  LinearSet ab_star(0, 2);
  std::cout << "  (ab)* = " << ab_star.to_string() << "\n";

  LinearSet bcd_star(0, 3);
  std::cout << "  (bcd)* = " << bcd_star.to_string() << "\n";

  LinearSet a_single(1, 0);
  std::cout << "  a = " << a_single.to_string() << "\n";

  auto step1 = SemiLinearOps::concat_linear(ab_star, bcd_star);
  std::cout << "\n  Step 1: (ab)* · (bcd)* = " << step1.to_string() << "\n";
  std::cout << "  Period: gcd(2,3) = " << step1.period << "\n";
  std::cout << "  Frobenius bound: " << FrobeniusUtil::frobenius_two(2, 3) << "\n";

  auto final_result = SemiLinearOps::concat_linear(step1, a_single);
  std::cout << "\n  Step 2: Result · a = " << final_result.to_string() << "\n";

  SemiLinearSet result_set(final_result);
  print_membership_test(result_set, 15);

  std::cout << "\n  Key observation: length 2 is missing!\n";
  std::cout << "  This generates constraint: len(x) >= 1 AND len(x) != 2\n";
}

void demo_union() {
  print_header("Demo 3: Union (Critical for Correctness)");

  // Example: (aa)* | (aaa)*
  std::cout << "\nComputing (aa)* | (aaa)*:\n";

  LinearSet aa_star(0, 2);
  std::cout << "  (aa)* = " << aa_star.to_string();
  std::cout << " → {0, 2, 4, 6, 8, ...}\n";

  LinearSet aaa_star(0, 3);
  std::cout << "  (aaa)* = " << aaa_star.to_string();
  std::cout << " → {0, 3, 6, 9, 12, ...}\n";

  SemiLinearSet s1(aa_star);
  SemiLinearSet s2(aaa_star);
  auto result = SemiLinearOps::union_sets(s1, s2);

  std::cout << "\n  Result: " << result.to_string() << "\n";
  std::cout << "  Number of disjuncts: " << result.disjuncts.size() << "\n";

  print_membership_test(result, 15);

  std::cout << "\n  ⚠️  IMPORTANT: Union must remain disjunctive!\n";
  std::cout << "  If we incorrectly merged to gcd(2,3)=1, we'd claim all lengths OK.\n";
  std::cout << "  But actually: 1, 5, 7, 11, 13 are NOT in the language!\n";
}

void demo_kleene_star() {
  print_header("Demo 4: Kleene Star");

  // Example 1: Simple (abc)*
  std::cout << "\n1. (abc)*:\n";
  LinearSet abc(3, 0);
  auto result1 = SemiLinearOps::kleene_star_linear(abc);
  std::cout << "  Input: " << abc.to_string() << "\n";
  std::cout << "  Result: " << SemiLinearSet(result1).to_string() << "\n";
  print_membership_test(SemiLinearSet(result1), 15);

  // Example 2: Complex ((ab)|(bcd))*
  std::cout << "\n2. ((ab)|(bcd))*:\n";
  LinearSet ab(2, 0);
  LinearSet bcd(3, 0);
  SemiLinearSet ab_or_bcd;
  ab_or_bcd.add_disjunct(ab);
  ab_or_bcd.add_disjunct(bcd);

  std::cout << "  Input: " << ab_or_bcd.to_string() << "\n";

  auto result2 = SemiLinearOps::kleene_star(ab_or_bcd);
  std::cout << "  Result: " << result2.to_string() << "\n";
  std::cout << "  Period: gcd(2,3) = " << result2.disjuncts[0].period << "\n";

  print_membership_test(result2, 15);
}

void demo_real_world_example() {
  print_header("Demo 5: Real-World SMT Example");

  // Simulate: x in (a{2,4})(b|bb)*c
  // Which is: (aa|aaa|aaaa) · (b|bb)* · c

  std::cout << "\nPattern: x in (a{2,4})(b|bb)*c\n";
  std::cout << "Expanded: (aa|aaa|aaaa) · (b|bb)* · c\n\n";

  // Part 1: (aa|aaa|aaaa)
  SemiLinearSet part1;
  part1.add_disjunct(LinearSet(2, 0));  // aa
  part1.add_disjunct(LinearSet(3, 0));  // aaa
  part1.add_disjunct(LinearSet(4, 0));  // aaaa
  std::cout << "  Part 1: " << part1.to_string() << "\n";

  // Part 2: (b|bb)* = (b)* | (bb)*
  SemiLinearSet part2;
  part2.add_disjunct(LinearSet(0, 1));  // b* → all lengths
  part2.add_disjunct(LinearSet(0, 2));  // (bb)* → even lengths
  std::cout << "  Part 2: " << part2.to_string() << "\n";

  // Part 3: c
  SemiLinearSet part3(LinearSet(1, 0));
  std::cout << "  Part 3: " << part3.to_string() << "\n";

  // Compute: part1 · part2 · c
  auto temp = SemiLinearOps::concat(part1, part2);
  std::cout << "\n  After part1 · part2: " << temp.disjuncts.size()
            << " disjuncts\n";

  auto final_result = SemiLinearOps::concat(temp, part3);
  final_result.simplify(8, 20);  // Limit complexity

  std::cout << "  Final result: " << final_result.disjuncts.size()
            << " disjuncts\n";

  std::cout << "\n  Sample disjunct: " << final_result.disjuncts[0].to_string() << "\n";

  print_membership_test(final_result, 20);

  std::cout << "\n  Generated constraint (for first disjunct):\n";
  auto& first = final_result.disjuncts[0];
  std::cout << "    len(x) >= " << first.base;
  if (first.period > 0) {
    std::cout << " AND len(x) mod " << first.period << " = "
              << (first.base % first.period);
  }
  if (!first.exceptions.empty()) {
    std::cout << " AND len(x) NOT IN {";
    int count = 0;
    for (int e : first.exceptions) {
      if (count++ > 5) {
        std::cout << "...";
        break;
      }
      std::cout << e;
      if (count <= 5 && e != *first.exceptions.rbegin()) std::cout << ", ";
    }
    std::cout << "}";
  }
  std::cout << "\n";
}

void demo_performance_insights() {
  print_header("Demo 6: Performance Insights");

  std::cout << "\nFrobenius numbers for common coprime pairs:\n";
  std::vector<std::pair<int,int>> coprime_pairs = {
    {2, 3}, {3, 5}, {5, 7}, {7, 11}, {11, 13}
  };

  for (auto [a, b] : coprime_pairs) {
    int f = FrobeniusUtil::frobenius_two(a, b);
    auto exc = FrobeniusUtil::compute_exceptions_two(a, b);
    std::cout << "  F(" << std::setw(2) << a << "," << std::setw(2) << b
              << ") = " << std::setw(4) << f
              << ",  |exceptions| = " << std::setw(3) << exc.size() << "\n";
  }

  std::cout << "\nKey insight: Exception set size = (a-1)(b-1)/2\n";
  std::cout << "For (13, 17): F = " << FrobeniusUtil::frobenius_two(13, 17)
            << ", |E| = " << (13-1)*(17-1)/2 << "\n";

  std::cout << "\nComplexity control strategies:\n";
  std::cout << "  1. Limit disjuncts: max 16 branches\n";
  std::cout << "  2. Limit exceptions: max 50 elements\n";
  std::cout << "  3. Truncate at Frobenius bound\n";
}

int main() {
  std::cout << R"(
╔════════════════════════════════════════════════════════════╗
║   Semi-Linear Set Demo: Length Constraint Generation      ║
║   For String Constraint Solving via Parikh Images         ║
╚════════════════════════════════════════════════════════════╝
)";

  demo_basic_patterns();
  demo_concatenation();
  demo_union();
  demo_kleene_star();
  demo_real_world_example();
  demo_performance_insights();

  std::cout << "\n" << std::string(60, '=') << "\n";
  std::cout << "✅ Demo completed successfully!\n";
  std::cout << std::string(60, '=') << "\n\n";

  return 0;
}
