/**
 * @file LemmaGenerator.h
 * @brief Base class for all lemma generators
 *
 * Provides unified interface for lemma generation and utility methods
 * for creating CNF-friendly formulas (e.g., implications as disjunctions).
 */

#ifndef REGSPLIT_LEMMA_LEMMAGENERATOR_H
#define REGSPLIT_LEMMA_LEMMAGENERATOR_H

#include "utils/Types.h"
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace REGSplit {

class Context;

/**
 * @brief Base class for lemma generators
 *
 * Subclasses implement generate() to produce lemmas from true atoms.
 * Utility methods help create CNF-friendly formulas.
 */
class LemmaGenerator {
public:
  /**
   * @brief Constructor
   * @param ctx Reference to Context
   * @param name Name of the generator (for logging)
   */
  explicit LemmaGenerator(Context &ctx, const std::string &name);
  virtual ~LemmaGenerator() = default;

  // ==========================================================================
  // Core Interface (must implement)
  // ==========================================================================

  /**
   * @brief Generate lemmas for the given atom results
   * @param atom_results Vector of AtomInfo from preprocessing
   * @return Vector of generated lemma formulas
   */
  virtual std::vector<NodeRef>
  generate(const std::vector<AtomInfo> &atom_results) = 0;

  // ==========================================================================
  // Optional Overrides
  // ==========================================================================

  /**
   * @brief Check if a specific atom should be processed by this generator
   * @param result The AtomInfo with status and is_new flag
   * @return true if this generator should process the atom
   */
  virtual bool shouldProcess(const AtomInfo &result) const;

  // ==========================================================================
  // Accessors
  // ==========================================================================

  const std::string &getName() const { return name_; }
  size_t getLemmaCount() const { return lemma_count_; }
  size_t getProcessedCount() const { return processed_atoms_.size(); }

  /**
   * @brief Reset tracking state (e.g., for new solving iteration)
   */
  virtual void reset();

protected:
  Context &ctx_;
  std::string name_;
  size_t lemma_count_ = 0;

  // ==========================================================================
  // Processed Atoms Tracking
  // ==========================================================================

  /// Set of atom IDs that have been processed by this generator
  std::set<NodeRef> processed_atoms_;

  /**
   * @brief Mark an atom as processed
   * @param id Atom ID to mark
   */
  void markProcessed(NodeRef atom);

  /**
   * @brief Check if an atom has already been processed
   * @param id Atom ID to check
   * @return true if already processed
   */
  bool isProcessed(NodeRef atom) const;

  /**
   * @brief Get the theory atom from AtomInfo
   *
   * Helper method to retrieve atom via parser.getCNFAtom(info.bool_var)
   */
  NodeRef getAtom(const AtomInfo &info) const;

  // ==========================================================================
  // Utility Methods for Creating Formulas
  // ==========================================================================

  /**
   * @brief Create implication as disjunction: premise → conclusion becomes
   * ¬premise ∨ conclusion This is CNF-friendly and avoids having implications
   * treated as atoms.
   */
  NodeRef mkImplication(NodeRef premise, NodeRef conclusion);

  /**
   * @brief Create implication from atom IDs: ¬atom1 ∨ atom2
   */
  NodeRef mkImplication(LitId premise_id, LitId conclusion_id);

  /**
   * @brief Create OR of nodes
   */
  NodeRef mkOr(const std::vector<NodeRef> &nodes);

  /**
   * @brief Create AND of nodes
   */
  NodeRef mkAnd(const std::vector<NodeRef> &nodes);

  /**
   * @brief Create NOT of node
   */
  NodeRef mkNot(NodeRef node);

  /**
   * @brief Get atom node by ID
   */
  NodeRef getAtom(NodeRef atom) const;

  /**
   * @brief Check if node is str.in_re atom
   */
  bool isStrInRe(NodeRef node) const;
};

} // namespace REGSplit

#endif // REGSPLIT_LEMMA_LEMMAGENERATOR_H
