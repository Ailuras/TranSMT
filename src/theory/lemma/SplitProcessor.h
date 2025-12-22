/**
 * @file SplitProcessor.h
 * @brief Generates split lemmas based on unique character split points
 */

#ifndef REGSPLIT_LEMMA_SPLITPROCESSOR_H
#define REGSPLIT_LEMMA_SPLITPROCESSOR_H

#include "theory/lemma/LemmaGenerator.h"
#include "utils/CharBitSet.h"
#include <map>
#include <optional>
#include <vector>

namespace REGSplit {

/**
 * @brief Generates split lemmas for regex constraints
 *
 * For a constraint like: x ++ "a" ++ y in R1 ++ "a" ++ R2
 * where "a" is unique, generates: (x in R1) AND (y in R2)
 */
class SplitProcessor : public LemmaGenerator {
public:
  explicit SplitProcessor(Context &ctx);
  ~SplitProcessor() override = default;

  // LemmaGenerator interface
  std::vector<NodeRef>
  generate(const std::vector<AtomResult> &atom_results) override;
  bool shouldProcess(const AtomResult &result) const override;

private:
  // Split depth tracking to prevent infinite splitting
  std::map<std::string, int> split_depth_;
  static constexpr int MAX_SPLIT_DEPTH = 2;

  // Internal lemma collection (used during generate())
  std::vector<NodeRef> pending_lemmas_;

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

  // Helper to add lemma to pending list
  void addPendingLemma(NodeRef lemma);
};

} // namespace REGSplit

#endif // REGSPLIT_LEMMA_SPLITPROCESSOR_H
