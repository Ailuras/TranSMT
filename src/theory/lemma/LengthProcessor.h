/**
 * @file LengthProcessor.h
 * @brief Generates length constraint lemmas for word equations and regex expressions
 *
 * Supports:
 * - Word equations: (= (str.++ x "a") (str.++ "b" y)) → len(x) + 1 = 1 + len(y)
 * - Fixed length regex: x in "abc" → len(x) = 3
 * - Regex with Kleene star: x in "ab" ++ [c]* → len(x) >= 2
 * - Modulo constraints: x in [ab]{2}* → len(x) mod 2 = 0 (conservative)
 */

#ifndef REGSPLIT_LEMMA_LENGTHPROCESSOR_H
#define REGSPLIT_LEMMA_LENGTHPROCESSOR_H

#include "theory/lemma/LemmaGenerator.h"
#include <string>
#include <vector>
#include <unordered_set>

namespace REGSplit {

/**
 * @brief Generates length constraints from word equations and regex expressions
 */
class LengthProcessor : public LemmaGenerator {
public:
  explicit LengthProcessor(Context &ctx);
  ~LengthProcessor() override = default;

  // LemmaGenerator interface
  std::vector<NodeRef> generate(const std::vector<AtomInfo> &atom_results) override;
  bool shouldProcess(const AtomInfo &result) const override;

private:
  /**
   * @brief Track processed atoms by index to avoid reprocessing
   */
  mutable std::unordered_set<int> processed_indices_;

  /**
   * @brief Process a single atom and generate length constraints
   * @param atom_info The atom to process
   * @return Vector of generated constraint nodes
   */
  std::vector<NodeRef> processAtom(const AtomInfo &atom_info);

  /**
   * @brief Process word equation and generate length constraint
   * @param eq_node The equality node (str.= lhs rhs)
   * @return Vector containing single constraint: len(lhs) = len(rhs)
   */
  std::vector<NodeRef> processWordEquation(NodeRef eq_node);

  /**
   * @brief Process regex constraint
   * @param str_in_re_node The str.in_re node
   * @return Vector of generated constraints
   */
  std::vector<NodeRef> processRegexConstraint(NodeRef str_in_re_node);

  /**
   * @brief Check if it's safe to generate modulo constraint for this regex
   * @param regex The regex pattern
   * @param base The base (GCD of repeating parts)
   * @return true if safe to generate modulo constraint
   */
  bool isSafeForModulo(NodeRef regex, int base) const;

  /**
   * @brief Check if regex contains union with conflicting bases
   * @param regex The regex pattern
   * @param target_base The base to check against
   * @return true if conflicting union found
   */
  bool hasConflictingUnion(NodeRef regex, int target_base) const;

  // String expression analysis
  NodeRef getStrLengthExpr(NodeRef str_expr);

  // Regex analysis
  int getBiasLengthExpr(NodeRef regex) const;
  int getBaseLengthExpr(NodeRef regex) const;
  std::vector<int> getBaseSet(NodeRef regex) const;
  bool hasKleeneStar(NodeRef regex) const;

  // Utilities
  static int gcd(int a, int b);
  static int gcdOfList(const std::vector<int> &nums);
  NodeRef simplifyArithmetic(NodeRef len_expr, int bias);
  NodeRef createStrLen(NodeRef var);
};

} // namespace REGSplit

#endif // REGSPLIT_LEMMA_LENGTHPROCESSOR_H
