/**
 * @file PreprocessManager.h
 * @brief Incremental preprocessing manager with three-phase processing
 *
 * New Architecture:
 * 1. Lemma Processing - Pop lemmas from queue, convert to CNF
 * 2. Atom Processing - Handle simplifications and deduplication
 * 3. Framework Processing - SAT simplification on clauses
 */

#ifndef REGSPLIT_PREPROCESS_PREPROCESSMANAGER_H
#define REGSPLIT_PREPROCESS_PREPROCESSMANAGER_H
#include "Context.h"
#include "preprocess/SatProcessor.h"
#include "utils/TseitinEncoder.h"
#include "utils/Types.h"
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace REGSplit {

class Context;

/**
 * @brief Incremental preprocessing manager (three-phase architecture)
 */
class PreprocessManager {
public:
  explicit PreprocessManager(Context &ctx);
  ~PreprocessManager() = default;

  /**
   * @brief Initialize preprocessing with original assertions
   *
   * Pushes all original assertions to the lemma queue and prepares
   * data structures for incremental processing.
   */
  void initialize();

  /**
   * @brief Execute one iteration of preprocessing
   *
   * Processes all pending lemmas and simplifications:
   * 1. Lemma Processing - Convert lemmas to CNF, register bool vars
   * 2. Atom Processing - Apply simplifications, deduplicate atoms
   * 3. Framework Processing - Run SatProcessor on all clauses
   *
   * @param current_iteration The current CEGAR iteration number
   * @return Vector of AtomInfo for theory processors
   */
  std::vector<AtomInfo> process(int current_iteration);

  /**
   * @brief Check if UNSAT was detected
   */
  bool isUnsat() const { return is_unsat_; }

  /**
   * @brief Check if both queues are empty (fixpoint check)
   */
  bool queuesEmpty() const;

  /**
   * @brief Post-process: Convert SAT clauses back to SMT and update assertions
   */
  void finalize();

private:
  Context &ctx_;
  std::unique_ptr<SatProcessor> sat_processor_;

  // State
  bool is_unsat_ = false;
  bool is_initialized_ = false;
  int current_iteration_ = 0; // Passed from Processor

  // ==========================================================================
  // Phase 1: Lemma Processing
  // ==========================================================================

  /**
   * @brief Process all pending lemmas from queue
   * @return Number of lemmas processed
   */
  size_t processLemmas();

  /**
   * @brief Convert a single lemma to CNF and register with InfoManager
   */
  void processOneLemma(NodeRef lemma);

  /**
   * @brief Register bool vars from CNF atom map with InfoManager
   */
  void syncBoolVarsFromParser();

  // ==========================================================================
  // Phase 2: Atom Processing
  // ==========================================================================

  /**
   * @brief Rewrite all new atoms using Rewriter (normalization)
   */
  void rewriteNewAtoms();

  /**
   * @brief Process all pending simplifications from queue
   * @return Number of simplifications processed
   */
  size_t processSimplifications();

  /**
   * @brief Apply a single simplification pair
   */
  void applySimplification(const SimplifyPair &pair);

  /**
   * @brief Deduplicate atoms that have become equivalent
   */
  void deduplicateAtoms();

  // ==========================================================================
  // Phase 3: Framework Processing
  // ==========================================================================

  /**
   * @brief Run SAT processor on all clauses
   * @return true if consistent, false if UNSAT detected
   */
  bool processSat();

  /**
   * @brief Update BoolVarInfo statuses from SAT assignments
   */
  void updateFromSatAssignments();

  /**
   * @brief Simplify regex atoms (character classes, etc.)
   */
  void simplifyRegexAtoms();

  // ==========================================================================
  // Deduplication Helper Functions
  // ==========================================================================

  /**
   * @brief Build mapping from theory atoms to their bool_vars
   * @return Map of atom → vector of bool_vars
   */
  std::unordered_map<NodeRef, std::vector<NodeRef>> buildAtomToVarsMap();

  /**
   * @brief Check for status conflicts within a group of bool_vars
   * @param vars Vector of bool_vars pointing to the same atom
   * @return true if conflict detected (both TRUE and FALSE present)
   */
  bool checkStatusConflict(const std::vector<NodeRef> &vars);

  /**
   * @brief Select representative bool_var from a group
   * @param vars Vector of bool_vars pointing to the same atom
   * @return The bool_var with minimum index
   */
  NodeRef selectRepresentative(const std::vector<NodeRef> &vars);

  /**
   * @brief Remove non-representative bool_vars and build replacement map
   * @param representative The chosen representative bool_var
   * @param vars All bool_vars in the group
   * @param replacement_map Output: old_index → new_index mapping
   * @return Number of bool_vars removed
   */
  size_t
  removeNonRepresentatives(NodeRef representative,
                           const std::vector<NodeRef> &vars,
                           std::unordered_map<int, int> &replacement_map);
};

} // namespace REGSplit

#endif // REGSPLIT_PREPROCESS_PREPROCESSMANAGER_H
