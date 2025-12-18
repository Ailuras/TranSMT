/**
 * @file core/InfoManager.h
 * @brief Central data management for REG-Split
 *
 * This class manages:
 * - Assertions and lemmas
 * - Atom registration and lookup
 * - Variable information
 * - Regex atom info and character constraints (merged from RegexInfo)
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

class ParserWrapper; // Forward declaration

/**
 * @brief Lemma structure
 */
struct Lemma {
  LemmaId id;
  NodeRef formula;
  std::string type;
  std::string comment;
};

/**
 * @brief Atom record with lifecycle tracking
 */
struct AtomRecord {
  LitId id;          // SAT layer ID (permanent, monotonic)
  NodeRef node;      // Original node
  NodeRef rewritten; // Canonical rewritten form
  bool is_new;       // True if registered in current iteration
};

/**
 * @brief Information about a regex atom (str.in_re constraint)
 * Merged from RegexInfo
 */
struct AtomInfo {
  LitId atom_id = 0;
  std::set<std::string> vars;  // Variables in LHS
  CharBitSet possible_chars;   // Characters possible in RHS regex
  bool single_var = false;     // True if LHS contains exactly one variable
  std::string single_var_name; // Name of single variable (if single_var)
};

/**
 * @brief Information about a string variable's allowed characters
 * Merged from RegexInfo
 */
struct VarCharInfo {
  std::string var_name;
  bool is_universal = true; // True if allowed_chars is "all chars"
  CharBitSet
      allowed_chars; // Allowed characters (meaningful only if !is_universal)
  std::vector<LitId> atoms;            // All atoms containing this variable
  std::vector<LitId> single_var_atoms; // Atoms where this is the only variable
};

/**
 * @brief Central data management for REG-Split
 *
 * Manages atoms, lemmas, variables, and character constraints.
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
  // Assertion/Clause Management
  // ==========================================================================

  /**
   * @brief Load assertions from parser
   */
  void loadAssertions();

  /**
   * @brief Get all original assertions
   */
  std::vector<NodeRef> getAssertions() const;

  /**
   * @brief Check if a node is boolean structured (AND/OR/NOT/IMPLIES/etc)
   * as opposed to an atom (EQ/LE/STR_IN_RE/etc)
   */
  bool isBooleanStruct(NodeRef node) const;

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

  // ==========================================================================
  // Variable Management
  // ==========================================================================

  void loadscanVariables();
  const std::vector<VarInfo> &getVariables() const { return variables_; }

  // ==========================================================================
  // Atom Management (Shared across all processors)
  // ==========================================================================

  /**
   * @brief Register or get an Atom based on its rewritten form
   * @param rewritten_node Canonical/rewritten node
   * @return {LitId, is_new} - ID and whether this is a new atom
   */
  std::pair<LitId, bool> registerOrGetAtom(NodeRef rewritten_node);

  /**
   * @brief Get the AtomRecord for a given LitId
   */
  const AtomRecord &getAtomRecord(LitId id) const;

  /**
   * @brief Get the rewritten node for a given LitId
   */
  NodeRef getAtom(LitId id) const;

  /**
   * @brief Reset all is_new flags (call at iteration start)
   */
  void resetNewFlags();

  /**
   * @brief Get total number of registered atoms
   */
  size_t getAtomCount() const { return atoms_.size(); }

  // ==========================================================================
  // Regex Atom Info (Merged from RegexInfo)
  // ==========================================================================

  /**
   * @brief Register a regex atom (str.in_re) and collect variable/character
   * info
   * @param id The atom's LitId
   * @param node The atom node (must be str.in_re)
   */
  void registerRegexAtom(LitId id, NodeRef node);

  /**
   * @brief Get information about a registered regex atom
   */
  const AtomInfo *getAtomInfo(LitId id) const;

  /**
   * @brief Get variable character info
   */
  VarCharInfo *getVarInfo(const std::string &var_name);
  const VarCharInfo *getVarInfo(const std::string &var_name) const;

  /**
   * @brief Update variable allowed chars based on TRUE atoms
   * Computes intersection of possible chars from all TRUE atoms
   * @param atom_status_map Vector of boolean status for each atom ID
   */
  void updateVarCharsFromTrueAtoms(const std::vector<bool> &atom_status_map);

  /**
   * @brief Get the computed allowed chars for a variable
   * @return nullopt if universal (not yet constrained), otherwise the char set
   */
  std::optional<CharBitSet>
  getVarAllowedChars(const std::string &var_name) const;

  /**
   * @brief Clear regex atom information
   */
  void clearRegexInfo();

  /**
   * @brief Helper to iterate over actual characters in a regex tree
   * @return CharBitSet containing all characters that can appear
   */
  static CharBitSet extractChars(NodeRef regex);

  // Debug
  void printRegexStatus() const;

private:
  ParserWrapper &parser_;

  // Lemmas (assertions stored in parser, no copy needed)
  std::vector<Lemma> lemmas_;

  // Variable info
  std::vector<VarInfo> variables_;

  // Atom ID management (refactored for AtomRecord)
  std::vector<AtomRecord> atoms_; // Indexed by LitId (atoms_[0] unused)
  std::unordered_map<NodeRef, LitId> rewritten_to_id_; // Canonical node → ID
  LitId next_atom_id_ = 1;

  // Regex atom info (merged from RegexInfo)
  std::unordered_map<LitId, AtomInfo> regex_atom_info_;
  std::unordered_map<std::string, VarCharInfo> var_char_info_;

  // Helpers
  bool isBooleanOpKind(SMTParser::NODE_KIND kind) const;
  std::set<std::string> extractVars(NodeRef lhs);
  bool isStringVariable(NodeRef node) const;
};

} // namespace REGSplit

#endif // REGSPLIT_INFOMANAGER_H
