/**
 * @file InfoManager.h
 * @brief Central management class using SMTParser directly
 */

#ifndef REGSPLIT_INFOMANAGER_H
#define REGSPLIT_INFOMANAGER_H

#include "common/Types.h"
#include "dag.h"
#include "parser.h"
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace REGSplit {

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
 * @brief Central management class for REG-Split
 *
 * Lightweight wrapper around SMTParser. Stores assertions and lemmas.
 * Provides helper methods for node type checking.
 */
class InfoManager {
public:
  explicit InfoManager(SMTParser::Parser &parser);
  ~InfoManager() = default;

  // Parser access
  SMTParser::Parser &getParser() { return parser_; }
  const SMTParser::Parser &getParser() const { return parser_; }

  // === Assertion/Clause Management ===

  /**
   * @brief Load assertions from parser
   */
  void loadAssertions();

  /**
   * @brief Get all original assertions
   */
  const std::vector<NodeRef> &getAssertions() const { return assertions_; }

  /**
   * @brief Check if a node is boolean structured (AND/OR/NOT/IMPLIES/etc)
   * as opposed to an atom (EQ/LE/STR_IN_RE/etc)
   */
  bool isBooleanStruct(NodeRef node) const;

  // === Lemma Management ===

  /**
   * @brief Add a lemma
   */
  void addLemma(NodeRef lemma_expr, const std::string &type,
                const std::string &comment = "");

  /**
   * @brief Get all lemmas
   */
  const std::vector<Lemma> &getLemmas() const { return lemmas_; }

  // === Variable Management (Delegated to Parser usually, but we keep track of
  // VarInfo) ===

  void loadscanVariables(); // Scan variables from parser
  const std::vector<VarInfo> &getVariables() const { return variables_; }

  // === Atom Management (Shared across all processors) ===

  /**
   * @brief Get or register an Atom and return its LitId
   * If the atom already exists, return its existing ID
   * Otherwise assign a new ID
   */
  LitId getOrRegisterAtom(NodeRef node);

  /**
   * @brief Get the Node corresponding to a LitId
   */
  NodeRef getAtom(LitId id) const;

  /**
   * @brief Replace an atom with a new node (for simplification)
   */
  void replaceAtom(LitId id, NodeRef new_node);

  /**
   * @brief Get total number of registered atoms
   */
  size_t getAtomCount() const { return id_to_atom_.size(); }

private:
  SMTParser::Parser &parser_;

  // Assertions and lemmas as raw DAGNodes
  std::vector<NodeRef> assertions_;
  std::vector<Lemma> lemmas_;

  // Variable info for REG-Split logic
  std::vector<VarInfo> variables_;

  // Atom ID management (shared global resource)
  std::unordered_map<size_t, LitId> atom_hash_to_id_;
  std::unordered_map<LitId, NodeRef> id_to_atom_;
  LitId next_atom_id_ = 1;

  // Helper
  bool isBooleanOpKind(SMTParser::NODE_KIND kind) const;
};

} // namespace REGSplit

#endif // REGSPLIT_DATA_INFOMANAGER_H
