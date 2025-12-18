/**
 * @file LengthProcessor.h
 * @brief Generates length constraint lemmas for regex expressions
 *
 * For a constraint x in R where R = "abc" ++ (de)* ++ "f"
 * generates: len(x) >= 4 AND (len(x) - 4) mod 2 == 0
 */

#ifndef REGSPLIT_LEMMA_LENGTHPROCESSOR_H
#define REGSPLIT_LEMMA_LENGTHPROCESSOR_H

#include "theory/lemma/LemmaGenerator.h"
#include <string>
#include <vector>

namespace REGSplit {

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
class LengthProcessor : public LemmaGenerator {
public:
  explicit LengthProcessor(Context &ctx);
  ~LengthProcessor() override = default;

  // LemmaGenerator interface
  std::vector<NodeRef> generate(const std::vector<AtomResult> &atom_results) override;
  bool shouldProcess(const AtomResult &result) const override;

  /**
   * @brief Get length constraints for a single str.in_re expression
   */
  std::vector<LengthConstraint> getLengthConstraints(NodeRef node);

private:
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

#endif // REGSPLIT_LEMMA_LENGTHPROCESSOR_H
