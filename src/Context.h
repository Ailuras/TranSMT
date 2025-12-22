/**
 * @file Context.h
 * @brief Unified context for REG-Split processing (merged with InfoManager)
 *
 * Context serves as the single entry point for all components,
 * managing both parser operations and all business data.
 */

#ifndef REGSPLIT_CONTEXT_H
#define REGSPLIT_CONTEXT_H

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
using LemmaId = unsigned int;
using VariableInfo = VarInfo; // Alias for compatibility

/**
 * @brief Lemma structure for explicit lemma tracking
 */
struct Lemma {
  NodeRef formula;
  std::string type;
};

/**
 * @brief Unified context for REG-Split (includes all data management)
 *
 * Combines:
 * - ParserWrapper: AST operations and node creation
 * - All business data (atoms, lemmas, clauses, queues)
 *
 * All processors should take Context& as their only initialization parameter.
 */
class Context {
public:
  /**
   * @brief Default constructor
   */
  Context();

  /**
   * @brief Destructor
   */
  ~Context();

  // ==========================================================================
  // File Operations
  // ==========================================================================

  /**
   * @brief Load and parse an SMT-LIB2 file
   * @param filename Path to the SMT file
   * @return true on success
   */
  bool loadFile(const std::string &filename);

  /**
   * @brief Check if context is valid (file loaded successfully)
   */
  bool isValid() const;

  // ==========================================================================
  // Parser Access
  // ==========================================================================

  /**
   * @brief Get Parser wrapper (for AST operations)
   */
  ParserWrapper &parser() { return parser_; }
  const ParserWrapper &parser() const { return parser_; }

  // ==========================================================================
  // Iteration Management
  // ==========================================================================

  int getCurrentIteration() const { return current_iteration_; }
  void nextIteration() { ++current_iteration_; }

  // ==========================================================================
  // CNF Management (轻量级 SAT 表示)
  // ==========================================================================

  int ensureAtomIndex(NodeRef bool_var);
  NodeRef getAtomByIndex(int index) const;
  NodeRef getBoolVarByIndex(int index) const;

  void addClauseFromNode(NodeRef clause);
  void addCNFFromNode(NodeRef cnf_expr);
  void addClause(const Clause &clause) { cnf_.clauses.push_back(clause); }
  const CNF &getCNF() const { return cnf_; }
  CNF &getCNFMutable() { return cnf_; }

  void updateClausesWithReplacement(
      const std::unordered_map<int, int> &replacement_map);

  // ==========================================================================
  // Boolean Variable Info Management
  // ==========================================================================

  void registerBoolVar(NodeRef bool_var, AtomType type);
  const AtomInfo *getAtomInfo(NodeRef bool_var) const;
  const AtomInfo *getAtomInfoByAtom(NodeRef atom) const;
  void updateBoolVarStatus(NodeRef bool_var, SatStatus status);
  void updateBoolVarStatusByIndex(int index, SatStatus status);
  void resetNewFlags();
  const std::unordered_map<NodeRef, AtomInfo> &getBoolVarMap() const {
    return bool_var_map_;
  }
  std::unordered_map<NodeRef, AtomInfo> &getBoolVarMapMutable() {
    return bool_var_map_;
  }
  std::vector<AtomInfo> getAtomInfos() const;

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
  // Legacy Lemma Storage (for compatibility)
  // ==========================================================================

  void addLemma(NodeRef lemma, const std::string &source);
  const std::vector<Lemma> &getLemmas() const { return lemmas_; }

  // ==========================================================================
  // Variable Information
  // ==========================================================================

  void addVariable(const VariableInfo &var);
  const std::vector<VariableInfo> &getVariables() const { return variables_; }

  // ==========================================================================
  // Static Helper Methods
  // ==========================================================================
  // (Moved to ParserWrapper::extractCharsFromRegex)

private:
  // Parser wrapper
  ParserWrapper parser_;

  // Iteration tracking
  int current_iteration_ = 0;

  // 轻量 CNF 存储
  CNF cnf_;

  // Boolean variable tracking (unified)
  std::unordered_map<NodeRef, AtomInfo> bool_var_map_;
  std::unordered_map<NodeRef, NodeRef> atom_to_bool_var_;

  // Processing queues
  std::queue<NodeRef> lemma_queue_;
  std::queue<SimplifyPair> simplify_queue_;

  // Legacy storage
  std::vector<Lemma> lemmas_;
  std::vector<VariableInfo> variables_;

  // 原子编号映射
  std::unordered_map<NodeRef, int> atom_to_index_;
  std::vector<NodeRef> index_to_atom_;     // index = position + 1 （理论原子）
  std::vector<NodeRef> index_to_bool_var_; // index -> 原布尔变量
};

} // namespace REGSplit

#endif // REGSPLIT_CONTEXT_H
