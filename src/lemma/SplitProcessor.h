/**
 * @file SplitProcessor.h
 * @brief Generates split lemmas based on unique character split points
 */

#ifndef REGSPLIT_THEORY_SPLITPROCESSOR_H
#define REGSPLIT_THEORY_SPLITPROCESSOR_H

#include "utils/CharBitSet.h"
#include "utils/Types.h"
#include <map>
#include <optional>
#include <vector>

namespace REGSplit {

class Context; // Forward declaration

/**
 * @brief Generates split lemmas for regex constraints
 *
 * For a constraint like: x ++ "a" ++ y in R1 ++ "a" ++ R2
 * where "a" is unique, generates: (x in R1) AND (y in R2)
 */
class SplitProcessor {
public:
  explicit SplitProcessor(Context &ctx);
  ~SplitProcessor() = default;

  /**
   * @brief Generate split lemmas for all TRUE atoms
   * @param true_atoms Vector of atom IDs assigned TRUE
   * @return Number of lemmas generated
   */
  size_t generateLemmas(const std::vector<LitId> &true_atoms);

private:
  Context &ctx_;
  size_t lemmas_generated_ = 0;

  // Split depth tracking to prevent infinite splitting
  std::map<std::string, int> split_depth_;
  static constexpr int MAX_SPLIT_DEPTH = 2;

  // === Safeguard Functions ===
  bool isOriginalVariable(const std::string &var_name);
  int getSplitDepth(const std::string &var_name);
  void incrementSplitDepth(const std::string &var_name);
  bool canSplit(const std::string &var_name);

  // === Core Functions ===
  bool processAtom(LitId atom_id, NodeRef node);
  bool handleUnionDispatch(NodeRef lhs, NodeRef rhs_union);
  std::vector<std::pair<NodeRef, NodeRef>> splitConstraint(NodeRef lhs,
                                                           NodeRef rhs);

  // === Helper Functions ===
  bool fillsParikhImage(NodeRef expr, int counts[256]);
  CharBitSet getUniqueChars(NodeRef lhs);
  int getUniqueCharIndex(NodeRef concat_expr, char c);
  std::optional<int> getRegexSplitPoint(NodeRef regex, char c);
  bool charAppearsInRegex(NodeRef regex, char c);
  std::pair<NodeRef, NodeRef> splitConcat(NodeRef concat, int index);

  // === Edge Case Functions ===
  bool handleConstantPrefix(NodeRef lhs, NodeRef rhs);
  bool detectConflict(NodeRef lhs, NodeRef rhs);

  // === Advanced Helper Functions ===
  bool canBeEmpty(NodeRef regex);
  bool isMustMatch(NodeRef regex, char c);
  bool isDirectMatch(NodeRef regex, char c);
  std::vector<int> findCharIndices(NodeRef regex, char c);
  std::vector<int> findMustAppearIndices(NodeRef regex, char c);
  NodeRef reversePattern(NodeRef expr);
  std::vector<NodeRef> removeMatchedConstant(NodeRef lhs, NodeRef rhs,
                                             int constant_idx);
};

} // namespace REGSplit

#endif // REGSPLIT_THEORY_SPLITPROCESSOR_H
