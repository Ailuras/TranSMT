/**
 * @file core/InfoManager.h
 * @brief Simplified data management for REG-Split
 *
 * Manages:
 * - New variable tracking (NodeRef-based)
 * - Lemma storage
 * - Variable character info (for future CharSimplifier)
 *
 * NOTE: LitId-based atom registration has been removed.
 * CNF mapping is now managed by ParserWrapper/SMTParser.
 */

#ifndef REGSPLIT_INFOMANAGER_H
#define REGSPLIT_INFOMANAGER_H

#include "dag.h"
#include "utils/CharBitSet.h"
#include "utils/Types.h"
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace REGSplit {

class ParserWrapper;

/**
 * @brief Lemma structure
 */
struct Lemma {
  LemmaId id;
  NodeRef formula;
  std::string type;
  std::string comment;
};

// VarInfo is defined in Types.h

/**
 * @brief Simplified InfoManager (NodeRef-based)
 *
 * No longer manages LitId mappings - that's handled by ParserWrapper.
 */
class InfoManager {
public:
  explicit InfoManager(ParserWrapper &parser);
  ~InfoManager() = default;

  // ==========================================================================
  // Parser Access
  // ==========================================================================

  ParserWrapper &getParser() { return parser_; }
  const ParserWrapper &getParser() const { return parser_; }

  // ==========================================================================
  // New Variable Tracking (NodeRef-based)
  // ==========================================================================

  /**
   * @brief Mark a variable/atom as new in this iteration
   */
  void markNew(NodeRef node);

  /**
   * @brief Check if a variable/atom is new
   */
  bool isNew(NodeRef node) const;

  /**
   * @brief Reset all new flags (call at iteration start)
   */
  void resetNewFlags();

  /**
   * @brief Get count of new atoms
   */
  size_t getNewCount() const { return new_atoms_.size(); }

  // ==========================================================================
  // Lemma Management
  // ==========================================================================

  /**
   * @brief Add a lemma
   */
  void addLemma(NodeRef lemma_expr, const std::string &type,
                const std::string &comment = "");

  /**
   * @brief Get all lemmas
   */
  const std::vector<Lemma> &getLemmas() const { return lemmas_; }

  /**
   * @brief Clear lemmas
   */
  void clearLemmas() { lemmas_.clear(); }

  // ==========================================================================
  // Variable Scanning
  // ==========================================================================

  void scanVariables();
  const std::vector<VarInfo> &getVariables() const { return variables_; }

  // ==========================================================================
  // Assertion Access (delegated to parser)
  // ==========================================================================

  std::vector<NodeRef> getAssertions() const;

  // ==========================================================================
  // Boolean Structure Check
  // ==========================================================================

  bool isBooleanStruct(NodeRef node) const;

private:
  ParserWrapper &parser_;

  // New atom tracking (NodeRef-based)
  std::set<NodeRef> new_atoms_;

  // Lemmas
  std::vector<Lemma> lemmas_;
  LemmaId next_lemma_id_ = 1;

  // Variable info
  std::vector<VarInfo> variables_;

  // Boolean check helper
  bool isBooleanOpKind(SMTParser::NODE_KIND kind) const;

public:
  // Static helper for character extraction (used by SubsumptionProcessor)
  static CharBitSet extractChars(NodeRef regex);
};

} // namespace REGSplit

#endif // REGSPLIT_INFOMANAGER_H
