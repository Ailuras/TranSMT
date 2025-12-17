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

#include "preprocess/CharSimplifier.h"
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
   * @return Vector of atom IDs that are assigned TRUE
   *         Empty vector if UNSAT detected
   */
  std::vector<LitId> process();

  /**
   * @brief Check if last processing detected UNSAT
   */
  bool isUnsat() const { return is_unsat_; }

  /**
   * @brief Get current atom count
   */
  size_t getAtomCount() const { return int_to_atom_.size(); }

  /**
   * @brief Get atom by ID
   */
  NodeRef getAtomById(LitId id) const;

private:
  Context &ctx_;
  std::unique_ptr<CharSimplifier> char_simplifier_;
  std::unique_ptr<SatProcessor> sat_processor_;

  // Atom ↔ Integer mapping
  std::unordered_map<NodeRef, LitId> atom_to_int_;
  std::vector<NodeRef> int_to_atom_; // Index 0 unused (IDs start from 1)

  // Processing state
  bool is_unsat_ = false;

  // Internal methods
  void reset();
  void collectAtoms();
  void collectAtomsFromNode(NodeRef node);
  void rewriteAtoms();
  LitId getOrCreateAtomId(NodeRef atom);
  std::vector<Clause> buildCnfFormula();
  void convertToCNF(NodeRef node, std::vector<Clause> &out_clauses);
  static bool isBoolOperator(int kind);
  void rebuildAssertions();
  std::vector<LitId> extractTrueAtoms();
};

} // namespace REGSplit

#endif // REGSPLIT_PREPROCESS_PREPROCESSMANAGER_H
