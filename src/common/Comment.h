/**
 * @file Comment.h
 * @brief Converts SMT expressions to human-readable format
 */

#ifndef REGSPLIT_THEORY_COMMENT_H
#define REGSPLIT_THEORY_COMMENT_H

#include "common/Types.h"
#include <string>

namespace REGSplit {

/**
 * @brief Generates human-readable comments for SMT expressions
 *
 * Converts SMT-LIB2 DAGNode expressions to readable format:
 * - Regex: (str.in_re x (re.* (str.to_re "a"))) → "x in [a]*"
 * - Equality: (= (str.len x) 5) → "len(x) = 5"
 * - Arithmetic: (<= a (+ b 3)) → "a <= b + 3"
 */
class Comment {
public:
  /**
   * @brief Convert expression to human-readable string
   * @param node The DAGNode to convert
   * @return Human-readable string representation
   */
  static std::string toReadable(NodeRef node);

private:
  // Helper for recursive conversion
  static std::string processExpr(NodeRef node,
                                 const std::string &parent_op = "");

  // Type-specific converters
  static std::string regexToStr(NodeRef node, const std::string &parent_op);
  static std::string equalityToStr(NodeRef node);
  static std::string arithToStr(NodeRef node, const std::string &parent_op);

  // Check if expression needs brackets based on parent
  static bool needsBrackets(NodeRef node, const std::string &parent_op);
  static bool needsLogicalBrackets(NodeRef node, const std::string &parent_op);
};

} // namespace REGSplit

#endif // REGSPLIT_THEORY_COMMENT_H
