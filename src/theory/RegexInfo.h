/**
 * @file RegexInfo.h
 * @brief Manages atom-variable mappings and character collection for regex
 * constraints
 */

#ifndef REGSPLIT_THEORY_REGEXINFO_H
#define REGSPLIT_THEORY_REGEXINFO_H

#include "common/Types.h"
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace REGSplit {

/**
 * @brief Information about a regex atom (str.in_re constraint)
 */
struct AtomInfo {
  LitId atom_id = 0;
  NodeRef node;                  // The atom node
  std::set<std::string> vars;    // Variables in LHS
  std::set<char> possible_chars; // Characters possible in RHS regex
  bool single_var = false;       // True if LHS contains exactly one variable
  std::string single_var_name;   // Name of single variable (if single_var)
};

/**
 * @brief Information about a string variable's allowed characters
 */
struct VarCharInfo {
  std::string var_name;
  bool is_universal =
      true; // True if allowed_chars is "all chars" (initial state)
  std::set<char>
      allowed_chars; // Allowed characters (meaningful only if !is_universal)
  std::vector<LitId> atoms;            // All atoms containing this variable
  std::vector<LitId> single_var_atoms; // Atoms where this is the only variable
};

/**
 * @brief Manages regex constraint information for character-based
 * simplification
 */
class RegexInfo {
public:
  RegexInfo() = default;
  ~RegexInfo() = default;

  /**
   * @brief Register a regex atom (str.in_re) and collect variable/character
   * info
   * @param id The atom's LitId
   * @param node The atom node (must be str.in_re)
   */
  void registerAtom(LitId id, NodeRef node);

  /**
   * @brief Get information about a registered atom
   */
  const AtomInfo *getAtomInfo(LitId id) const;

  /**
   * @brief Get variable character info
   */
  VarCharInfo *getVarInfo(const std::string &var_name);
  const VarCharInfo *getVarInfo(const std::string &var_name) const;

  /**
   * @brief Update variable allowed chars based on TRUE atoms from bool layer
   * Computes intersection of possible chars from all TRUE atoms containing the
   * variable
   * @param true_atoms List of atom IDs that are assigned TRUE
   */
  void updateVarCharsFromTrueAtoms(const std::vector<LitId> &true_atoms);

  /**
   * @brief Get the computed allowed chars for a variable
   * @return nullopt if universal (not yet constrained), otherwise the char set
   */
  std::optional<std::set<char>>
  getVarAllowedChars(const std::string &var_name) const;

  /**
   * @brief Clear all collected information
   */
  void clear();

  // Debug
  void printStatus() const;

private:
  std::unordered_map<LitId, AtomInfo> atom_info_;
  std::unordered_map<std::string, VarCharInfo> var_info_;

  // Extract possible characters from a regex expression
  std::set<char> extractChars(NodeRef regex);

  // Extract variable names from LHS expression
  std::set<std::string> extractVars(NodeRef lhs);

  // Check if a node is a string variable
  bool isStringVariable(NodeRef node) const;
};

} // namespace REGSplit

#endif // REGSPLIT_THEORY_REGEXINFO_H
