/**
 * @file SplitLemmaGenerator.h
 * @brief Generates split lemmas based on unique character split points
 */

#ifndef REGSPLIT_THEORY_SPLITLEMMAGENERATOR_H
#define REGSPLIT_THEORY_SPLITLEMMAGENERATOR_H

#include "common/Types.h"
#include "theory/RegexInfo.h"
#include <map>
#include <optional>
#include <set>
#include <vector>

namespace REGSplit {

class InfoManager;

/**
 * @brief Generates split lemmas for regex constraints
 *
 * For a constraint like: x ++ "a" ++ y in R1 ++ "a" ++ R2
 * where "a" is unique, generates: (x in R1) AND (y in R2)
 */
class SplitLemmaGenerator {
public:
  SplitLemmaGenerator(RegexInfo &regex_info, InfoManager &info);
  ~SplitLemmaGenerator() = default;

  /**
   * @brief Generate split lemmas for all TRUE atoms
   * @param true_atoms Vector of atom IDs assigned TRUE
   * @return Number of lemmas generated
   */
  size_t generateLemmas(const std::vector<LitId> &true_atoms);

private:
  RegexInfo &regex_info_;
  InfoManager &info_;
  size_t lemmas_generated_ = 0;

  // === Core Functions ===

  /**
   * @brief Process a single regex atom and generate lemmas
   * @return true if lemmas were generated
   */
  bool processAtom(LitId atom_id, NodeRef node);

  /**
   * @brief Handle top-level re.union by distributing to each branch
   */
  bool handleUnionDispatch(NodeRef lhs, NodeRef rhs_union);

  /**
   * @brief Core split logic for a single constraint
   * @param lhs Left side expression (string or concat)
   * @param rhs Right side regex
   * @return Generated split constraints, or empty if no split possible
   */
  std::vector<std::pair<NodeRef, NodeRef>> splitConstraint(NodeRef lhs,
                                                           NodeRef rhs);

  // === Helper Functions ===

  /**
   * @brief Get Parikh image (character counts) from string expression
   */
  std::map<char, int> getParikhImage(NodeRef expr);

  /**
   * @brief Find unique characters (those appearing exactly once)
   */
  std::set<char> getUniqueChars(NodeRef lhs);

  /**
   * @brief Find index of unique char in a str.++ expression
   * @return Index, or -1 if not found
   */
  int getUniqueCharIndex(NodeRef concat_expr, char c);

  /**
   * @brief Find split point index in regex where char must appear
   * @return Index, or nullopt if char can appear at multiple points
   */
  std::optional<int> getRegexSplitPoint(NodeRef regex, char c);

  /**
   * @brief Check if char appears in regex expression
   */
  bool charAppearsInRegex(NodeRef regex, char c);

  /**
   * @brief Split a concat expression at given index
   * @return (left_part, right_part)
   */
  std::pair<NodeRef, NodeRef> splitConcat(NodeRef concat, int index);

  // === Edge Case Functions ===

  /**
   * @brief Handle case where LHS starts/ends with constant
   */
  bool handleConstantPrefix(NodeRef lhs, NodeRef rhs);

  /**
   * @brief Detect conflict where split is impossible (generates false lemma)
   */
  bool detectConflict(NodeRef lhs, NodeRef rhs);

  // === Advanced Helper Functions ===

  /**
   * @brief Check if regex can match empty string
   */
  bool canBeEmpty(NodeRef regex);

  /**
   * @brief Check if char must appear (cannot be skipped) in regex
   */
  bool isMustMatch(NodeRef regex, char c);

  /**
   * @brief Check if regex is exactly str.to_re "c"
   */
  bool isDirectMatch(NodeRef regex, char c);

  /**
   * @brief Find all indices where char appears in re.++ children
   */
  std::vector<int> findCharIndices(NodeRef regex, char c);

  /**
   * @brief Find indices where char *must* appear (can't be skipped)
   */
  std::vector<int> findMustAppearIndices(NodeRef regex, char c);

  /**
   * @brief Reverse a str.++ or re.++ expression
   */
  NodeRef reversePattern(NodeRef expr);

  /**
   * @brief Create constraint after stripping matched prefix
   */
  std::vector<NodeRef> removeMatchedConstant(NodeRef lhs, NodeRef rhs,
                                             int constant_idx);
};

} // namespace REGSplit

#endif // REGSPLIT_THEORY_SPLITLEMMAGENERATOR_H
