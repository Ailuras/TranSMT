/**
 * @file CharSimplifier.h
 * @brief Simplifies regex constraints based on variable allowed characters
 */

#ifndef REGSPLIT_THEORY_CHARSIMPLIFIER_H
#define REGSPLIT_THEORY_CHARSIMPLIFIER_H

#include "common/Types.h"
#include "theory/RegexInfo.h"
#include <set>
#include <unordered_map>

namespace REGSplit {

class InfoManager;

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
  CharSimplifier(RegexInfo &regex_info, InfoManager &info);
  ~CharSimplifier() = default;

  /**
   * @brief Perform character-based simplification
   * @param atom_status Map of atom ID -> true/false from bool layer
   * @return true if any simplification was made (formula changed)
   */
  bool simplify(const std::unordered_map<LitId, bool> &atom_status);

  /**
   * @brief Get the number of atoms simplified in last run
   */
  size_t getSimplifiedCount() const { return simplified_count_; }

private:
  RegexInfo &regex_info_;
  InfoManager &info_;
  size_t simplified_count_ = 0;

  /**
   * @brief Remove characters not in allowed set from regex
   * @param regex The regex expression to simplify
   * @param allowed The set of allowed characters
   * @return Simplified regex (may be nullptr if becomes empty/impossible)
   */
  NodeRef removeTabuChars(NodeRef regex, const std::set<char> &allowed);

  /**
   * @brief Optimize a re.range based on allowed chars
   * @param sort The sort to use for created nodes
   */
  NodeRef optimizeRange(char start, char end, const std::set<char> &allowed,
                        SortRef sort);

  /**
   * @brief Check if a string constant contains only allowed chars
   */
  bool isAllowed(const std::string &str, const std::set<char> &allowed);
};

} // namespace REGSplit

#endif // REGSPLIT_THEORY_CHARSIMPLIFIER_H
