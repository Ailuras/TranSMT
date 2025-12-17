/**
 * @file CharSimplifier.h
 * @brief Simplifies regex constraints based on variable allowed characters
 */

#ifndef REGSPLIT_THEORY_CHARSIMPLIFIER_H
#define REGSPLIT_THEORY_CHARSIMPLIFIER_H

#include "utils/CharBitSet.h"
#include "utils/Types.h"
#include <vector>

namespace REGSplit {

class Context; // Forward declaration

/**
 * @brief Simplifies regex constraints based on computed allowed characters
 *
 * This module:
 * 1. Takes TRUE atoms from bool layer
 * 2. Updates variable allowed chars via intersection
 * 3. Simplifies single-var atoms by removing impossible chars from regex
 */
class CharSimplifier {
public:
  explicit CharSimplifier(Context &ctx);
  ~CharSimplifier() = default;

  /**
   * @brief Perform character-based simplification
   * @param atom_status_map Vector mapping atom ID -> status (true/false)
   * @return true if any simplification was made (formula changed)
   */
  bool simplify(const std::vector<bool> &atom_status_map);

  /**
   * @brief Get the number of atoms simplified in last run
   */
  size_t getSimplifiedCount() const { return simplified_count_; }

private:
  Context &ctx_;
  size_t simplified_count_ = 0;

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
