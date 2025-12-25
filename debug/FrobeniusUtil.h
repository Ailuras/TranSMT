/**
 * @file FrobeniusUtil.h
 * @brief Utilities for computing Frobenius numbers and exception sets
 *
 * The Frobenius number F(a,b) for two coprime integers a,b is:
 *   F(a,b) = ab - a - b
 * All integers > F(a,b) can be represented as non-negative combinations of a and b.
 * The numbers in [0, F(a,b)] that cannot be represented form the exception set.
 */

#ifndef FROBENIUSUTIL_H
#define FROBENIUSUTIL_H

#include <set>
#include <vector>

namespace FrobeniusUtil {

/**
 * @brief Compute GCD of two integers using Euclidean algorithm
 */
int gcd(int a, int b);

/**
 * @brief Compute GCD of a list of integers
 */
int gcd_list(const std::vector<int>& nums);

/**
 * @brief Compute LCM of two integers
 */
int lcm(int a, int b);

/**
 * @brief Compute Frobenius number for two coprime integers
 * @pre gcd(a, b) == 1
 * @return F(a,b) = ab - a - b
 */
int frobenius_two(int a, int b);

/**
 * @brief Compute exception set for two coprime periods
 *
 * Returns all non-negative integers in [0, F(a,b)] that cannot be
 * represented as non-negative combinations k1*a + k2*b.
 *
 * @param a First period (must be > 0)
 * @param b Second period (must be > 0)
 * @pre gcd(a, b) == 1
 * @return Set of non-representable numbers
 *
 * Example: compute_exceptions_two(3, 5) = {1, 2, 4, 7}
 */
std::set<int> compute_exceptions_two(int a, int b);

/**
 * @brief Compute exception set for multiple periods using dynamic programming
 *
 * Uses coin change DP to find all numbers in [0, max_bound] that cannot
 * be represented as non-negative combinations of the given periods.
 *
 * @param periods List of periods (all must be > 0)
 * @param max_bound Upper bound for search
 * @return Set of non-representable numbers in [0, max_bound]
 *
 * Example: compute_exceptions_multiple({2, 3}, 10) = {1}
 */
std::set<int> compute_exceptions_multiple(const std::vector<int>& periods,
                                          int max_bound);

/**
 * @brief Estimate Frobenius bound for multiple periods
 *
 * Uses heuristic: max(periods)^2
 * This is conservative but ensures we don't miss exceptions.
 *
 * @param periods List of periods
 * @return Estimated upper bound for exceptions
 */
int estimate_frobenius_bound(const std::vector<int>& periods);

/**
 * @brief Shift exception set by an offset
 * @param exceptions Original exception set
 * @param offset Amount to shift
 * @return New set where each element e becomes e + offset
 */
std::set<int> shift_exceptions(const std::set<int>& exceptions, int offset);

/**
 * @brief Merge two exception sets (union)
 */
std::set<int> merge_exceptions(const std::set<int>& exc1,
                               const std::set<int>& exc2);

} // namespace FrobeniusUtil

#endif // FROBENIUSUTIL_H
