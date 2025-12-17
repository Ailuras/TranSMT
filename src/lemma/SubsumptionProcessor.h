/**
 * @file SubsumptionProcessor.h
 * @brief Detects subsumption relationships between regex constraints
 *
 * For Kleene star patterns: if R1* ⊆ R2*, then (x in R1*) → (x in R2*)
 * Generates implication lemmas: ¬lit1 ∨ lit2
 */

#ifndef REGSPLIT_THEORY_SUBSUMPTIONPROCESSOR_H
#define REGSPLIT_THEORY_SUBSUMPTIONPROCESSOR_H

#include "utils/Types.h"
#include <vector>

namespace REGSplit {

class Context; // Forward declaration

/**
 * @brief Detects and generates subsumption lemmas between regex constraints
 */
class SubsumptionProcessor {
public:
  explicit SubsumptionProcessor(Context &ctx);
  ~SubsumptionProcessor() = default;

  /**
   * @brief Generate subsumption lemmas for all TRUE atoms
   * @param true_atoms Vector of atom IDs assigned TRUE
   * @return Number of lemmas generated
   */
  size_t generateLemmas(const std::vector<LitId> &true_atoms);

private:
  Context &ctx_;
  size_t lemmas_generated_ = 0;

  /**
   * @brief Check if regex is of form (re.* (re.union ...))
   */
  bool isUnionKleeneStar(NodeRef regex);

  void generateSubsumptionLemma(LitId smaller_id, LitId larger_id);
};

} // namespace REGSplit

#endif // REGSPLIT_THEORY_SUBSUMPTIONPROCESSOR_H
