/**
 * @file CharSimplifier.h
 * @brief Simplifies regex constraints based on variable allowed characters
 */

#ifndef REGSPLIT_THEORY_CHARSIMPLIFIER_H
#define REGSPLIT_THEORY_CHARSIMPLIFIER_H

#include "theory/simplify/Simplifier.h"
#include "utils/CharBitSet.h"
#include "utils/Types.h"
#include <unordered_map>
#include <vector>

namespace REGSplit {

/**
 * @brief Simplifies regex constraints based on computed allowed characters
 *
 * This module:
 * 1. Takes TRUE atoms from theory layer
 * 2. Updates variable allowed chars via intersection
 * 3. Simplifies single-var atoms by removing impossible chars from regex
 * 4. Uses batch replaceAtoms() to apply simplifications
 */
class CharSimplifier : public Simplifier {
public:
  explicit CharSimplifier(Context &ctx);
  ~CharSimplifier() override = default;

  /**
   * @brief Perform character-based simplification
   * @param atom_results Vector of AtomResult from preprocessing
   *
   * Implements Simplifier interface. Collects simplifications and applies
   * batch replacement to parser assertions.
   */
  void simplify(const std::vector<AtomResult> &atom_results) override;

  /**
   * @brief Check if this simplifier should process the given atom
   */
  bool shouldProcess(const AtomResult &result) const override;

  /**
   * @brief Get the number of atoms simplified in last run
   */
  size_t getSimplifiedCount() const { return simplified_count_; }

private:
  size_t simplified_count_ = 0;
  std::unordered_map<NodeRef, NodeRef>
      simplify_map_; // old_atom → simplified_atom

  /**
   * @brief Remove characters not in allowed set from regex
   * @param regex The regex expression to simplify
   * @param allowed The set of allowed characters
   * @return Simplified regex (may be nullptr if becomes empty/impossible)
   */
  NodeRef removeTabuChars(NodeRef regex, const CharBitSet &allowed);

  /**
   * @brief Optimize a re.range based on allowed chars
   */
  NodeRef optimizeRange(char start, char end, const CharBitSet &allowed,
                        SortRef sort);

  /**
   * @brief Check if a string constant contains only allowed chars
   */
  bool isAllowed(const std::string &str, const CharBitSet &allowed);
};

} // namespace REGSplit

#endif // REGSPLIT_THEORY_CHARSIMPLIFIER_H
