/**
 * @file SubsumptionProcessor.h
 * @brief Detects subsumption relationships between regex constraints
 *
 * For Kleene star patterns: if R1* ⊆ R2*, then (x in R1*) → (x in R2*)
 * Generates implication lemmas: ¬lit1 ∨ lit2
 */

#ifndef REGSPLIT_LEMMA_SUBSUMPTIONPROCESSOR_H
#define REGSPLIT_LEMMA_SUBSUMPTIONPROCESSOR_H

#include "theory/lemma/LemmaGenerator.h"
#include <vector>

namespace REGSplit {

/**
 * @brief Detects and generates subsumption lemmas between regex constraints
 */
class SubsumptionProcessor : public LemmaGenerator {
public:
  explicit SubsumptionProcessor(Context &ctx);
  ~SubsumptionProcessor() override = default;

  // LemmaGenerator interface
  std::vector<NodeRef>
  generate(const std::vector<AtomResult> &atom_results) override;
  bool shouldProcess(const AtomResult &result) const override;

private:
  /**
   * @brief Check if regex is of form (re.* (re.union ...))
   */
  bool isUnionKleeneStar(NodeRef regex);
};

} // namespace REGSplit

#endif // REGSPLIT_LEMMA_SUBSUMPTIONPROCESSOR_H
