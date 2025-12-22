/**
 * @file PreprocessManager.h
 * @brief Unified preprocessing manager using DAGNode-based CNF
 *
 * Manages the complete preprocessing pipeline:
 * 1. Atom collection from assertions
 * 2. Atom rewriting (via Rewriter)
 * 3. Tseitin CNF conversion (via ParserWrapper)
 * 4. SAT processing (via SatProcessor)
 * 5. Building AtomResults from CNF mappings
 */

#ifndef REGSPLIT_PREPROCESS_PREPROCESSMANAGER_H
#define REGSPLIT_PREPROCESS_PREPROCESSMANAGER_H

#include "preprocess/SatProcessor.h"
#include "utils/Types.h"
#include <memory>
#include <set>
#include <unordered_map>
#include <vector>

namespace REGSplit {

class Context;

/**
 * @brief Unified preprocessing manager (DAGNode-based)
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
  std::set<NodeRef> collected_atoms_; // Theory atoms collected this iteration
  std::unordered_map<NodeRef, NodeRef> rewrite_map_; // old → rewritten

  // Internal methods
  void reset();

  // Step 1: Collect theory atoms from assertions
  void collectAtoms();
  void collectAtomsFromNode(NodeRef node);
  bool isTheoryAtom(NodeRef node) const;

  // Step 2: Apply rewrites to assertions
  void applyRewrites();

  // Step 3: Convert to Tseitin CNF and process with SAT
  bool processCNF();

  // Step 4: Build AtomResults from CNF mappings
  std::vector<AtomResult> buildAtomResults();
};

} // namespace REGSplit

#endif // REGSPLIT_PREPROCESS_PREPROCESSMANAGER_H
