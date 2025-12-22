/**
 * @file Types.h
 * @brief Basic type definitions for REG-Split
 */

#ifndef REGSPLIT_COMMON_TYPES_H
#define REGSPLIT_COMMON_TYPES_H

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

// Forward declarations from SMTParser
namespace SMTParser {
class DAGNode;
class Sort;
class Parser;
} // namespace SMTParser

namespace REGSplit {

// Type aliases for SMTParser integration
using NodeRef = std::shared_ptr<SMTParser::DAGNode>;
using SortRef = std::shared_ptr<SMTParser::Sort>;

// ID types for internal solver logic
using LitId = int32_t; // Positive = positive polarity, negative = negated
using ClauseId = uint32_t;
using LemmaId = uint32_t;

// Clause is a disjunction of literals (integers for solver)
using Clause = std::vector<LitId>;

// =============================================================================
// SAT/CNF Types
// =============================================================================

// SAT status for atoms after preprocessing
enum class SatStatus {
  TRUE,   // Atom is assigned true
  FALSE,  // Atom is assigned false
  UNKNOWN // Atom is unassigned
};

// Atom type classification
enum class AtomType {
  THEORY_ATOM, // Normal theory atom (str.in_re, =, <, etc.)
  TSEITIN_VAR  // Auxiliary variable introduced by Tseitin transformation
};

// =============================================================================
// Incremental CNF Data Structures
// =============================================================================

/**
 * @brief CNF clause with metadata
 */
struct SatClause {
  NodeRef clause; // CNF clause (OR of literals)
  int iteration;  // Iteration when this clause was added

  SatClause() : clause(nullptr), iteration(0) {}
  SatClause(NodeRef c, int iter) : clause(c), iteration(iter) {}
};

/**
 * @brief Atom tracking info (unified structure)
 *
 * Tracks bool var status. To get the theory atom, use:
 *   parser.getCNFAtom(bool_var)
 */
struct AtomInfo {
  NodeRef bool_var; // Tseitin variable (temp_N) or the atom itself
  AtomType type;    // THEORY_ATOM or TSEITIN_VAR
  SatStatus status; // TRUE/FALSE/UNKNOWN from SAT processing
  int iteration;    // First seen iteration
  bool is_new;      // New in current iteration

  AtomInfo()
      : bool_var(nullptr), type(AtomType::THEORY_ATOM),
        status(SatStatus::UNKNOWN), iteration(0), is_new(true) {}

  AtomInfo(NodeRef bv, AtomType t, int iter)
      : bool_var(bv), type(t), status(SatStatus::UNKNOWN), iteration(iter),
        is_new(true) {}
};

/**
 * @brief Simplification pair for atom replacement
 *
 * First: bool_var (identifies which AtomInfo to update)
 * Second: new_atom (the new atom to associate with this bool_var)
 */
using SimplifyPair = std::pair<NodeRef, NodeRef>;

// =============================================================================
// Other Types
// =============================================================================

// SAT result
enum class SatResult { SAT, UNSAT, UNKNOWN };

// Variable information
struct VarInfo {
  std::string name;
  std::string sort;
  std::set<char> allowed_chars;

  VarInfo(const std::string &n, const std::string &s) : name(n), sort(s) {
    // Default: allow all printable ASCII
    for (char c = 32; c < 127; ++c) {
      allowed_chars.insert(c);
    }
  }
};

// Constants
constexpr LitId FALSE_LIT_ID = 0;
constexpr LitId TRUE_LIT_ID = 1;

} // namespace REGSplit

#endif // REGSPLIT_COMMON_TYPES_H
