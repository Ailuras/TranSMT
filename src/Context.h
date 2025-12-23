/**
 * @file Context.h
 * @brief Unified context for REG-Split processing
 *
 * NEW ARCHITECTURE: Direct atom ↔ index mapping (no bool_var layer)
 */

#ifndef REGSPLIT_CONTEXT_H
#define REGSPLIT_CONTEXT_H

#include "preprocess/Rewriter.h" // For atom canonicalization
#include "utils/CharBitSet.h"
#include "utils/ParserWrapper.h"
#include "utils/Types.h"
#include <memory>
#include <queue>
#include <string>
#include <unordered_map>
#include <vector>

namespace REGSplit {

// Forward declarations
using VariableInfo = VarInfo; // Alias for compatibility

/**
 * @brief Unified context for REG-Split (includes all data management)
 *
 * NEW ARCHITECTURE (refactored):
 * - Direct atom ↔ index mapping (removed bool_var intermediate layer)
 * - O(1) bidirectional lookup via atom_to_index_ + atom_infos_
 * - Tombstone deletion for removed atoms
 */
class Context {
public:
  Context();
  ~Context();

  // ==========================================================================
  // Parser Access
  // ==========================================================================

  ParserWrapper &parser() { return parser_; }
  const ParserWrapper &parser() const { return parser_; }

  // ==========================================================================
  // CNF Management
  // ==========================================================================

  void addClauseFromNode(NodeRef clause);
  void addCNFFromNode(NodeRef cnf_expr);
  void addClause(const Clause &clause) { cnf_.clauses.push_back(clause); }
  const CNF &getCNF() const { return cnf_; }
  CNF &getCNFMutable() { return cnf_; }

  void updateClausesWithReplacement(
      const std::unordered_map<int, int> &replacement_map);

  // ==========================================================================
  // Atom-Index Mapping (NEW ARCHITECTURE)
  // ==========================================================================

  /**
   * @brief Get or create SAT index for a theory atom
   * @return SAT variable index (1-based), or 0 if atom is null
   */
  int getOrCreateAtomIndex(NodeRef atom, AtomType type, int iteration);

  /**
   * @brief Allocate an auxiliary variable (e.g., Tseitin)
   */
  int allocateAuxiliaryVar(AtomType type, int iteration);

  /**
   * @brief Get mutable AtomInfo by index (for updates)
   */
  AtomInfo *getAtomInfoByIndexMutable(int index);

  /**
   * @brief Reverse lookup: get index by atom
   * @return index if found, 0 otherwise
   */
  int getIndexByAtom(NodeRef atom) const;

  /**
   * @brief Remove atom from atom_to_index_ map
   */
  void removeAtomFromMap(NodeRef atom);

  /**
   * @brief Update atom in map (remove old, add new)
   */
  void updateAtomInMap(NodeRef old_atom, NodeRef new_atom, int index);

  /**
   * @brief Replace all occurrences of from_idx with to_idx in CNF
   */
  void replaceIndexInCNF(int from_idx, int to_idx);

  /**
   * @brief Get maximum allocated index
   */
  int getMaxIndex() const { return next_index_ - 1; }

  /**
   * @brief Get AtomInfo by atom (for theory atoms only)
   */
  const AtomInfo *getAtomInfo(NodeRef atom) const;
  AtomInfo *getAtomInfoMutable(NodeRef atom);

  /**
   * @brief Get AtomInfo by SAT index
   */
  const AtomInfo *getAtomInfoByIndex(int index) const;

  /**
   * @brief Get atom by SAT index
   */
  NodeRef getAtomByIndex(int index) const;

  /**
   * @brief Update atom status
   */
  void setAtomStatus(NodeRef atom, SatStatus status);
  void setAtomStatusByIndex(int index, SatStatus status);

  /**
   * @brief Remove atom (tombstone deletion)
   */
  void removeAtom(NodeRef atom);

  /**
   * @brief Get all valid atoms
   */
  std::vector<AtomInfo> getAtomInfos() const;

  /**
   * @brief Check if index is valid
   */
  bool isValidIndex(int index) const;

  /**
   * @brief Helper for iteration with index
   */
  struct IndexedAtomInfo {
    int index;
    NodeRef atom;
    AtomType type;
    SatStatus status;
    int iteration;
  };
  std::vector<IndexedAtomInfo> getIndexedAtomInfos() const;

  /**
   * @brief Legacy compatibility (will be removed)
   */
  int ensureAtomIndex(NodeRef atom);
  void updateBoolVarStatusByIndex(int index, SatStatus status);

  // ==========================================================================
  // Lemma Queue
  // ==========================================================================

  void pushLemma(NodeRef lemma);
  NodeRef popLemma();
  bool isLemmaQueueEmpty() const { return lemma_queue_.empty(); }
  size_t getLemmaQueueSize() const { return lemma_queue_.size(); }

  // ==========================================================================
  // Simplification Queue
  // ==========================================================================

  void pushSimplifyPair(int atom_index, NodeRef new_atom);
  SimplifyPair popSimplifyPair();
  bool isSimplifyQueueEmpty() const { return simplify_queue_.empty(); }

  // ==========================================================================
  // Variable Information
  // ==========================================================================

  void addVariable(const VariableInfo &var);
  const std::vector<VariableInfo> &getVariables() const { return variables_; }

  // Variable character set management
  VarInfo *getVarInfoByNode(NodeRef var);
  const VarInfo *getVarInfoByNode(NodeRef var) const;
  void updateVarAllowedChars(NodeRef var, const std::set<char> &chars);
  void intersectVarAllowedChars(NodeRef var, const std::set<char> &chars);

private:
  // Parser wrapper
  ParserWrapper parser_;

  // CNF storage
  CNF cnf_;

  // ==========================================================================
  // NEW ARCHITECTURE: Direct atom ↔ index mapping
  // ==========================================================================

  // Core bidirectional mappings
  std::unordered_map<NodeRef, int> atom_to_index_; // atom → SAT index (O(1))
  std::vector<AtomInfo> atom_infos_;               // index → AtomInfo (O(1))
  int next_index_ = 1;        // SAT variable allocation (1-based)
  int current_iteration_ = 0; // Current CEGAR iteration

  // Processing queues
  std::queue<NodeRef> lemma_queue_;
  std::queue<SimplifyPair> simplify_queue_;

  // Legacy storage
  std::vector<VariableInfo> variables_;
};

} // namespace REGSplit

#endif // REGSPLIT_CONTEXT_H
