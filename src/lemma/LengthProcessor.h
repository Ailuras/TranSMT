/**
 * @file LengthProcessor.h
 * @brief Generates length constraint lemmas for regex expressions
 *
 * For a constraint x in R where R = "abc" ++ (de)* ++ "f"
 * generates: len(x) >= 4 AND (len(x) - 4) mod 2 == 0
 */

#ifndef REGSPLIT_THEORY_LENGTHPROCESSOR_H
#define REGSPLIT_THEORY_LENGTHPROCESSOR_H

#include "utils/Types.h"
#include <string>
#include <vector>

namespace REGSplit {

class Context; // Forward declaration

/**
 * @brief Represents a length constraint expression
 */
struct LengthConstraint {
  std::string op;        // ">=" or "="
  NodeRef left_expr;     // len(x) - bias or (len(x) - bias) mod base
  std::string right_val; // "0" typically

  std::string toSMTLIB2() const;
};

/**
 * @brief Generates length constraints from regex expressions
 */
class LengthProcessor {
public:
  explicit LengthProcessor(Context &ctx);
  ~LengthProcessor() = default;

  /**
   * @brief Generate length constraint lemmas for all TRUE atoms
   * @param true_atoms Vector of atom IDs assigned TRUE
   * @return Number of lemmas generated
   */
  size_t generateLemmas(const std::vector<LitId> &true_atoms);

  /**
   * @brief Get length constraints for a single str.in_re expression
   */
  std::vector<LengthConstraint> getLengthConstraints(NodeRef node);

private:
  Context &ctx_;
  size_t lemmas_generated_ = 0;

  NodeRef getStrLengthExpr(NodeRef str_expr);
  int getBiasLengthExpr(NodeRef regex);
  int getBaseLengthExpr(NodeRef regex);
  std::vector<int> getBaseSet(NodeRef regex);
  bool hasKleeneStar(NodeRef regex);

  static int gcd(int a, int b);
  static int gcdOfList(const std::vector<int> &nums);

  NodeRef simplifyArithmetic(NodeRef len_expr, int bias);
  NodeRef createStrLen(NodeRef var);
};

} // namespace REGSplit

#endif // REGSPLIT_THEORY_LENGTHPROCESSOR_H
