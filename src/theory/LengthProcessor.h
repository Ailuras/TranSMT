/**
 * @file LengthProcessor.h
 * @brief Generates length constraint lemmas for regex expressions
 *
 * For a constraint x in R where R = "abc" ++ (de)* ++ "f"
 * generates: len(x) >= 4 AND (len(x) - 4) mod 2 == 0
 */

#ifndef REGSPLIT_THEORY_LENGTHPROCESSOR_H
#define REGSPLIT_THEORY_LENGTHPROCESSOR_H

#include "common/Types.h"
#include "parser.h"
#include <string>
#include <vector>

namespace REGSplit {

class InfoManager;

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
 *
 * Uses SMTParser's factory methods for proper node creation
 */
class LengthProcessor {
public:
  /**
   * @brief Constructor
   * @param info Reference to InfoManager
   * @param parser Reference to SMTParser for node factory methods
   */
  LengthProcessor(InfoManager &info, SMTParser::Parser &parser);
  ~LengthProcessor() = default;

  /**
   * @brief Generate length constraint lemmas for all TRUE atoms
   * @param true_atoms Vector of atom IDs assigned TRUE
   * @return Number of lemmas generated
   */
  size_t generateLemmas(const std::vector<LitId> &true_atoms);

  /**
   * @brief Get length constraints for a single str.in_re expression
   * @return Vector of length constraints, or empty if not applicable
   */
  std::vector<LengthConstraint> getLengthConstraints(NodeRef node);

private:
  InfoManager &info_;
  SMTParser::Parser &parser_;
  size_t lemmas_generated_ = 0;

  /**
   * @brief Compute length expression for LHS string expression
   * e.g., str.++ x "ab" y -> (+ (str.len x) 2 (str.len y))
   * @return NodeRef representing length expression, or nullptr
   */
  NodeRef getStrLengthExpr(NodeRef str_expr);

  /**
   * @brief Compute bias (fixed length parts) from regex
   * e.g., re.++ (str.to_re "ab") (re.* R) (str.to_re "c") -> 3
   * @return Bias as integer, or -1 if cannot compute
   */
  int getBiasLengthExpr(NodeRef regex);

  /**
   * @brief Compute base (GCD of repeating parts lengths) from regex
   * e.g., re.++ (re.* "ab") (re.* "cde") -> gcd(2,3) = 1
   * @return Base as integer, or -1 if cannot compute
   */
  int getBaseLengthExpr(NodeRef regex);

  /**
   * @brief Get the set of repeating lengths for GCD calculation
   */
  std::vector<int> getBaseSet(NodeRef regex);

  /**
   * @brief Check if regex contains any Kleene star (re.* or re.+)
   */
  bool hasKleeneStar(NodeRef regex);

  /**
   * @brief Compute GCD of a list of integers
   */
  static int gcd(int a, int b);
  static int gcdOfList(const std::vector<int> &nums);

  /**
   * @brief Create simplified arithmetic expression: len_expr - bias
   */
  NodeRef simplifyArithmetic(NodeRef len_expr, int bias);

  /**
   * @brief Create a str.len node for a variable
   */
  NodeRef createStrLen(NodeRef var);
};

} // namespace REGSplit

#endif // REGSPLIT_THEORY_LENGTHPROCESSOR_H
