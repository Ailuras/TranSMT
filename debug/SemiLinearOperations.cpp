/**
 * @file SemiLinearOperations.cpp
 * @brief Implementation of semi-linear set operations
 */

#include "SemiLinearOperations.h"
#include "FrobeniusUtil.h"
#include <algorithm>

namespace SemiLinearOps {

LinearSet concat_linear(const LinearSet& l1, const LinearSet& l2) {
  // New base: b1 + b2
  int new_base = l1.base + l2.base;

  // New period: gcd(g1, g2)
  int new_period = FrobeniusUtil::gcd(l1.period, l2.period);

  // Compute new exceptions
  std::set<int> new_exceptions;

  // Case 1: Both are singletons
  if (l1.period == 0 && l2.period == 0) {
    return LinearSet(new_base, 0);  // Singleton
  }

  // Case 2: One or both have periods
  if (new_period > 0) {
    // Use Frobenius to compute exceptions
    std::vector<int> periods;
    if (l1.period > 0) periods.push_back(l1.period);
    if (l2.period > 0) periods.push_back(l2.period);

    if (!periods.empty()) {
      int bound = FrobeniusUtil::estimate_frobenius_bound(periods);

      // Compute which values in [new_base, new_base + bound] are NOT reachable
      // by combining L1 and L2 elements

      // Simplified: use Frobenius DP on periods
      std::set<int> base_exceptions =
          FrobeniusUtil::compute_exceptions_multiple(periods, bound);

      // Shift to new_base
      for (int exc : base_exceptions) {
        new_exceptions.insert(new_base + exc);
      }

      // Merge exceptions from l1 and l2 (shifted appropriately)
      for (int e1 : l1.exceptions) {
        for (int v2 = l2.base; v2 < l2.base + 100; v2 += (l2.period > 0 ? l2.period : 1)) {
          if (l2.contains(v2)) {
            new_exceptions.insert(e1 + v2);
          }
          if (l2.period == 0) break;
        }
      }

      for (int e2 : l2.exceptions) {
        for (int v1 = l1.base; v1 < l1.base + 100; v1 += (l1.period > 0 ? l1.period : 1)) {
          if (l1.contains(v1)) {
            new_exceptions.insert(v1 + e2);
          }
          if (l1.period == 0) break;
        }
      }
    }
  }

  return LinearSet(new_base, new_period, new_exceptions);
}

SemiLinearSet concat(const SemiLinearSet& s1, const SemiLinearSet& s2) {
  if (s1.disjuncts.empty() || s2.disjuncts.empty()) {
    return SemiLinearSet::empty();
  }

  SemiLinearSet result;

  // Cartesian product: concat each pair
  for (const auto& l1 : s1.disjuncts) {
    for (const auto& l2 : s2.disjuncts) {
      result.add_disjunct(concat_linear(l1, l2));
    }
  }

  return result;
}

SemiLinearSet union_sets(const SemiLinearSet& s1, const SemiLinearSet& s2) {
  SemiLinearSet result = s1;
  result.merge(s2);
  return result;
}

LinearSet kleene_star_linear(const LinearSet& inner) {
  // L* = {0} ∪ L ∪ L+L ∪ ...

  // Special case: if 0 is in L, then L* = L (idempotent)
  if (inner.contains(0)) {
    return inner;
  }

  // General case: L* has base 0
  // Period is gcd of all possible increments

  // If inner is singleton {b}, then L* = {0, b, 2b, 3b, ...}
  if (inner.period == 0) {
    return LinearSet(0, inner.base);
  }

  // If inner has period g, then L* has period gcd(inner.base, g)
  int new_period = FrobeniusUtil::gcd(inner.base, inner.period);

  // Exception set: use Frobenius on {inner.base, inner.period}
  std::vector<int> increments;
  if (inner.base > 0) increments.push_back(inner.base);
  if (inner.period > 0) increments.push_back(inner.period);

  std::set<int> new_exceptions;
  if (!increments.empty()) {
    int bound = FrobeniusUtil::estimate_frobenius_bound(increments);
    new_exceptions = FrobeniusUtil::compute_exceptions_multiple(increments, bound);
  }

  return LinearSet(0, new_period, new_exceptions);
}

SemiLinearSet kleene_star(const SemiLinearSet& s) {
  if (s.disjuncts.empty()) {
    return SemiLinearSet::singleton(0);  // ∅* = {ε} = {0}
  }

  // For disjunctive sets: (L1 | L2)* needs careful handling
  // Simplified: compute star of union by considering all increments

  // Collect all periods and bases
  std::vector<int> all_increments;
  for (const auto& disj : s.disjuncts) {
    if (disj.base > 0) all_increments.push_back(disj.base);
    if (disj.period > 0) all_increments.push_back(disj.period);
  }

  if (all_increments.empty()) {
    return SemiLinearSet::singleton(0);
  }

  int new_period = FrobeniusUtil::gcd_list(all_increments);

  // Compute exceptions
  int bound = FrobeniusUtil::estimate_frobenius_bound(all_increments);
  std::set<int> new_exceptions =
      FrobeniusUtil::compute_exceptions_multiple(all_increments, bound);

  LinearSet star_result(0, new_period, new_exceptions);
  return SemiLinearSet(star_result);
}

SemiLinearSet kleene_plus(const SemiLinearSet& s) {
  // L+ = L · L*
  SemiLinearSet star_result = kleene_star(s);
  return concat(s, star_result);
}

SemiLinearSet optional(const SemiLinearSet& s) {
  // L? = {0} ∪ L
  SemiLinearSet result = SemiLinearSet::singleton(0);
  result.merge(s);
  return result;
}

} // namespace SemiLinearOps
