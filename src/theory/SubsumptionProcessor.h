/**
 * @file SubsumptionProcessor.h
 * @brief Detects subsumption relationships between regex constraints
 *
 * For Kleene star patterns: if R1* ⊆ R2*, then (x in R1*) → (x in R2*)
 * Generates implication lemmas: ¬lit1 ∨ lit2
 */

#ifndef REGSPLIT_THEORY_SUBSUMPTIONPROCESSOR_H
#define REGSPLIT_THEORY_SUBSUMPTIONPROCESSOR_H

#include "common/Types.h"
#include <set>
#include <vector>

namespace REGSplit {

class InfoManager;

/**
 * @brief Detects and generates subsumption lemmas between regex constraints
 */
class SubsumptionProcessor {
public:
  SubsumptionProcessor(InfoManager &info);
  ~SubsumptionProcessor() = default;

  /**
   * @brief Generate subsumption lemmas for all TRUE atoms
   * @param true_atoms Vector of atom IDs assigned TRUE
   * @return Number of lemmas generated
   */
  size_t generateLemmas(const std::vector<LitId> &true_atoms);

private:
  InfoManager &info_;
  size_t lemmas_generated_ = 0;

  /**
   * @brief Check if regex is of form (re.* (re.union ...)) - a Kleene star over
   * union
   */
  bool isUnionKleeneStar(NodeRef regex);

  /**
   * @brief Get characters from a union Kleene star pattern
   * @return Set of characters in the union
   */
  std::set<char> getUnionChars(NodeRef regex);

  /**
   * @brief Check containment between two union Kleene star patterns
   * @param regex1 First regex pattern
   * @param regex2 Second regex pattern
   * @return {contained, direction}: if direction is true, regex1 ⊆ regex2
   */
  std::pair<bool, bool> checkContainment(NodeRef regex1, NodeRef regex2);
};

} // namespace REGSplit

#endif // REGSPLIT_THEORY_SUBSUMPTIONPROCESSOR_H
