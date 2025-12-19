/**
 * @file PreprocessManager.h
 * @brief Unified preprocessing manager for two-phase architecture
 *
 * Manages the complete preprocessing pipeline:
 * 1. Atom collection from assertions
 * 2. Atom rewriting and simplification
 * 3. Integer mapping construction
 * 4. CNF conversion and SAT processing
 * 5. Formula rebuilding
 */

#ifndef REGSPLIT_PREPROCESS_PREPROCESSMANAGER_H
#define REGSPLIT_PREPROCESS_PREPROCESSMANAGER_H

#include "preprocess/SatProcessor.h"
#include "utils/Types.h"
#include <memory>
#include <unordered_map>
#include <vector>

namespace REGSplit {

class Context; // Forward declaration

/**
 * @brief Unified preprocessing manager
 *
 * Handles the entire preprocessing phase:
 * - Collects atoms from assertions
 * - Applies rewrites and simplification
 * - Converts to CNF
 * - Performs SAT-level processing
 * - Rebuilds simplified formula
 */
class PreprocessManager {
public:
  explicit PreprocessManager(Context &ctx);
  ~PreprocessManager() = default;

  /**
   * @brief Execute the complete preprocessing pipeline
   * @return Vector of AtomResult with SAT status and is_new flags
   *         Empty vector if UNSAT detected
   */
  std::vector<AtomResult> process();

  /**
   * @brief Check if last processing detected UNSAT
   */
  bool isUnsat() const { return is_unsat_; }

private:
  Context &ctx_;
  std::unique_ptr<SatProcessor> sat_processor_;

  // Processing state
  bool is_unsat_ = false;
  std::vector<LitId>
      collected_atom_ids_; // Atoms collected in current iteration
  std::unordered_map<NodeRef, NodeRef>
      rewrite_map_; // old_atom → rewritten_atom

  // Internal methods
  void reset();
  void collectAtomsWithRewrite();
  void collectAtomsFromNode(NodeRef node);
  void applyRewrites(); // Apply batch replacement to assertions
  std::vector<Clause> buildCnfFormula();
  void convertToCNF(NodeRef node, std::vector<Clause> &out_clauses);
  static bool isBoolOperator(int kind);
  void rebuildAssertions();
  std::vector<AtomResult> buildAtomResults();
};

} // namespace REGSplit

#endif // REGSPLIT_PREPROCESS_PREPROCESSMANAGER_H
