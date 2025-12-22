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
  // SAT Clauses Management
  // ==========================================================================

  void addSatClause(NodeRef clause);
  void addSatClauses(const std::vector<NodeRef> &clauses);
  const std::vector<SatClause> &getSatClauses() const { return sat_clauses_; }
  void updateClausesWithReplacement(
      const std::unordered_map<NodeRef, NodeRef> &replacement_map);

  // ==========================================================================
  // Boolean Variable Info Management
  // ==========================================================================

  void registerBoolVar(NodeRef bool_var, AtomType type);
  const AtomInfo *getAtomInfo(NodeRef bool_var) const;
  const AtomInfo *getAtomInfoByAtom(NodeRef atom) const;
  void updateBoolVarStatus(NodeRef bool_var, SatStatus status);
  void resetNewFlags();
  const std::unordered_map<NodeRef, AtomInfo> &getBoolVarMap() const {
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

  void pushSimplifyPair(NodeRef bool_var, NodeRef new_atom);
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
  void scanVariables();

  // ==========================================================================
  // Static Helper Methods
  // ==========================================================================
  // (Moved to ParserWrapper::extractCharsFromRegex)

private:
  // Parser wrapper
  ParserWrapper parser_;

  // Iteration tracking
  int current_iteration_ = 0;

  // SAT clauses storage
  std::vector<SatClause> sat_clauses_;

  // Boolean variable tracking (unified)
  std::unordered_map<NodeRef, AtomInfo> bool_var_map_;
  std::unordered_map<NodeRef, NodeRef> atom_to_bool_var_;

  // Processing queues
  std::queue<NodeRef> lemma_queue_;
  std::queue<SimplifyPair> simplify_queue_;

  // Legacy storage
  std::vector<Lemma> lemmas_;
  std::vector<VariableInfo> variables_;
};

} // namespace REGSplit

#endif // REGSPLIT_CONTEXT_H
