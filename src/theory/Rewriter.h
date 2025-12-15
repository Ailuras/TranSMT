/**
 * @file Rewriter.h
 * @brief Normalizes SMT atoms into canonical form
 */

#ifndef REGSPLIT_THEORY_REWRITER_H
#define REGSPLIT_THEORY_REWRITER_H

#include "common/Types.h"

namespace REGSplit {

/**
 * @brief Rewrites SMT expressions to canonical form
 *
 * Purpose:
 * - Deduplication: semantically equivalent atoms get same hash
 * - Simplification: remove redundant structure
 *
 * Transformations:
 * - Regex: flatten concat/union, merge Kleene*, remove empty strings
 * - Arithmetic: normalize equality, collect terms
 */
class Rewriter {
public:
  /**
   * @brief Rewrite expression to canonical form
   * @param node The expression to rewrite
   * @return Rewritten expression (may be same if no changes)
   */
  static NodeRef rewrite(NodeRef node);

private:
  // Regex rewrites
  static NodeRef rewriteRegex(NodeRef node);
  static NodeRef
  flattenConcat(NodeRef node); // re.++ (re.++ a b) c → re.++ a b c
  static NodeRef
  flattenUnion(NodeRef node); // re.union (re.union a b) c → re.union a b c
  static NodeRef
  mergeKleeneStar(NodeRef node); // re.++ (re.* a) (re.* a) → re.* a
  static NodeRef removeEmptyStrings(NodeRef node); // re.++ "" a → a

  // Arithmetic rewrites
  static NodeRef rewriteArith(NodeRef node);
  static NodeRef
  normalizeInequality(NodeRef node); // normalize x + 3 <= 5 structure

  // Helpers
  static bool isEmptyString(NodeRef node);
  static bool isRegexOp(NodeRef node);
  static bool isArithOp(NodeRef node);
};

} // namespace REGSplit

#endif // REGSPLIT_THEORY_REWRITER_H
