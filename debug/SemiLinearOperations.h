/**
 * @file SemiLinearOperations.h
 * @brief Operations on semi-linear sets (concat, union, star, etc.)
 *
 * Implements algebraic operations for computing length sets of regular expressions:
 *   - concat: (ab)*(bcd)* → length set concatenation
 *   - union: (a|aa)* → disjunctive union
 *   - star: (abc)* → Kleene closure
 *   - plus: (abc)+ → positive closure
 *   - optional: (abc)? → optional
 */

#ifndef SEMILINEAROPERATIONS_H
#define SEMILINEAROPERATIONS_H

#include "SemiLinearSet.h"

namespace SemiLinearOps {

/**
 * @brief Concatenate two linear sets
 *
 * L1 = (b1, g1, E1), L2 = (b2, g2, E2)
 * Result: (b1+b2, gcd(g1,g2), E')
 *
 * Exception set E' is computed using Frobenius theorem when gcd(g1,g2)=1.
 *
 * @param l1 First linear set
 * @param l2 Second linear set
 * @return Concatenated linear set
 */
LinearSet concat_linear(const LinearSet& l1, const LinearSet& l2);

/**
 * @brief Concatenate two semi-linear sets
 *
 * Computes cartesian product: for each pair (L1i, L2j), compute concat_linear.
 *
 * @param s1 First semi-linear set
 * @param s2 Second semi-linear set
 * @return Concatenated semi-linear set
 */
SemiLinearSet concat(const SemiLinearSet& s1, const SemiLinearSet& s2);

/**
 * @brief Union of two semi-linear sets
 *
 * Simply merges disjuncts: L1 ∪ L2 = {L1's disjuncts} ∪ {L2's disjuncts}
 * IMPORTANT: Must keep as disjunction, do NOT merge!
 *
 * @param s1 First semi-linear set
 * @param s2 Second semi-linear set
 * @return Union as disjunctive semi-linear set
 */
SemiLinearSet union_sets(const SemiLinearSet& s1, const SemiLinearSet& s2);

/**
 * @brief Kleene star of a linear set
 *
 * L* = {0} ∪ L ∪ L+L ∪ L+L+L ∪ ...
 *
 * For L = (b, g, E):
 *   - If 0 ∈ L, then L* = L (idempotent)
 *   - Otherwise, L* has base 0 and period = gcd(all possible increments)
 *
 * @param inner Linear set to apply Kleene star
 * @return Kleene closure as linear set
 */
LinearSet kleene_star_linear(const LinearSet& inner);

/**
 * @brief Kleene star of a semi-linear set
 *
 * For disjunctive sets, we need to consider all combinations.
 * Simplified approach: compute star of each disjunct and union.
 *
 * @param s Semi-linear set
 * @return Kleene closure
 */
SemiLinearSet kleene_star(const SemiLinearSet& s);

/**
 * @brief Positive closure (L+)
 *
 * L+ = L · L*
 *
 * @param s Semi-linear set
 * @return Positive closure
 */
SemiLinearSet kleene_plus(const SemiLinearSet& s);

/**
 * @brief Optional (L?)
 *
 * L? = {0} ∪ L
 *
 * @param s Semi-linear set
 * @return Optional set
 */
SemiLinearSet optional(const SemiLinearSet& s);

} // namespace SemiLinearOps

#endif // SEMILINEAROPERATIONS_H
