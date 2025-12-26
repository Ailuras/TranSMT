/**
 * @file FrobeniusUtil.cpp
 * @brief Implementation of Frobenius number computation and exception sets
 */

#include "FrobeniusUtil.h"
#include <algorithm>
#include <numeric>
#include <vector>

namespace FrobeniusUtil {

int gcd(int a, int b) {
  a = std::abs(a);
  b = std::abs(b);
  while (b != 0) {
    int temp = b;
    b = a % b;
    a = temp;
  }
  return a;
}

int gcd_list(const std::vector<int>& nums) {
  if (nums.empty()) {
    return 1;
  }
  return std::accumulate(nums.begin(), nums.end(), nums[0],
                        [](int acc, int val) { return gcd(acc, val); });
}

int lcm(int a, int b) {
  if (a == 0 || b == 0) {
    return 0;
  }
  return std::abs(a * b) / gcd(a, b);
}

int frobenius_two(int a, int b) {
  return a * b - a - b;
}

std::set<int> compute_exceptions_two(int a, int b) {
  if (a <= 0 || b <= 0) {
    return {};
  }

  // Ensure gcd(a, b) == 1 for Frobenius theorem
  if (gcd(a, b) != 1) {
    // Not coprime, return empty (or could use DP method)
    return {};
  }

  int frobenius = frobenius_two(a, b);
  std::set<int> exceptions;

  // Check all numbers in [0, frobenius] for representability
  for (int n = 0; n <= frobenius; ++n) {
    bool representable = false;

    // Try all combinations k1*a + k2*b = n where k1, k2 >= 0
    for (int k1 = 0; k1 * a <= n; ++k1) {
      int remainder = n - k1 * a;
      if (remainder >= 0 && remainder % b == 0) {
        representable = true;
        break;
      }
    }

    if (!representable) {
      exceptions.insert(n);
    }
  }

  return exceptions;
}

std::set<int> compute_exceptions_multiple(const std::vector<int>& periods,
                                          int max_bound) {
  if (periods.empty() || max_bound < 0) {
    return {};
  }

  // Filter out zeros and negative periods
  std::vector<int> valid_periods;
  for (int p : periods) {
    if (p > 0) {
      valid_periods.push_back(p);
    }
  }

  if (valid_periods.empty()) {
    return {};
  }

  // CRITICAL: Reduce to coprime case first!
  // If gcd > 1, only multiples of gcd can be represented
  int g = gcd_list(valid_periods);
  if (g > 1) {
    // Reduce periods
    std::vector<int> reduced_periods;
    for (int p : valid_periods) {
      reduced_periods.push_back(p / g);
    }
    // Recursively compute exceptions for reduced case
    int reduced_bound = max_bound / g;
    auto reduced_exceptions = compute_exceptions_multiple(reduced_periods, reduced_bound);

    // Scale exceptions back
    std::set<int> scaled_exceptions;
    for (int e : reduced_exceptions) {
      scaled_exceptions.insert(e * g);
    }
    return scaled_exceptions;
  }

  // Now gcd = 1, proceed with standard DP
  // Dynamic programming: dp[i] = true if i can be represented
  std::vector<bool> dp(max_bound + 1, false);
  dp[0] = true;  // 0 can always be represented (empty combination)

  // Coin change DP
  for (int period : valid_periods) {
    for (int i = period; i <= max_bound; ++i) {
      if (dp[i - period]) {
        dp[i] = true;
      }
    }
  }

  // Collect non-representable numbers
  std::set<int> exceptions;
  for (int i = 0; i <= max_bound; ++i) {
    if (!dp[i]) {
      exceptions.insert(i);
    }
  }

  return exceptions;
}

int estimate_frobenius_bound(const std::vector<int>& periods) {
  if (periods.empty()) {
    return 0;
  }

  // Filter positive periods
  std::vector<int> valid_periods;
  for (int p : periods) {
    if (p > 0) {
      valid_periods.push_back(p);
    }
  }

  if (valid_periods.empty()) {
    return 0;
  }

  // Check if GCD is 1
  int g = gcd_list(valid_periods);
  if (g > 1) {
    // Reduce to coprime case: divide all periods by gcd
    std::vector<int> reduced_periods;
    for (int p : valid_periods) {
      reduced_periods.push_back(p / g);
    }
    // Recursively compute bound for reduced case, then scale back
    int reduced_bound = estimate_frobenius_bound(reduced_periods);
    return reduced_bound * g;
  }

  // Heuristic: use max^2 as conservative estimate
  int max_period = *std::max_element(valid_periods.begin(), valid_periods.end());

  // For two coprime numbers, Frobenius is ab - a - b
  // For multiple, use conservative estimate
  if (valid_periods.size() == 2) {
    return frobenius_two(valid_periods[0], valid_periods[1]);
  }

  // Conservative: max^2
  return max_period * max_period;
}

std::set<int> shift_exceptions(const std::set<int>& exceptions, int offset) {
  std::set<int> result;
  for (int e : exceptions) {
    result.insert(e + offset);
  }
  return result;
}

std::set<int> merge_exceptions(const std::set<int>& exc1,
                               const std::set<int>& exc2) {
  std::set<int> result = exc1;
  result.insert(exc2.begin(), exc2.end());
  return result;
}

} // namespace FrobeniusUtil
