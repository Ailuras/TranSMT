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

// SAT result
enum class SatResult {
  SAT,    // SAT
  UNSAT,  // UNSAT
  UNKNOWN // UNKNOWN
};

// =============================================================================
// Incremental CNF Data Structures
// =============================================================================

// ID types for internal solver logic
using LitId = int32_t; // Positive = positive polarity, negative = negated
using ClauseId = uint32_t;
using LemmaId = uint32_t;

// 轻量级 SAT/CNF 表示：变量用正整数编号，文字用有符号整数表示极性
using Lit = int;                 // ±var_id，var_id 从 1 开始
using Clause = std::vector<Lit>; // 子句：文字的或

struct CNF {
  std::vector<Clause> clauses; // 合取范式：子句的与
  void clear() { clauses.clear(); }
  bool empty() const { return clauses.empty(); }
};

/**
 * @brief Atom metadata with unified index management
 *
 * UNIFIED ARCHITECTURE:
 * - index: SAT variable number (primary key, immutable once assigned)
 * - atom: Theory atom for THEORY_ATOM, nullptr for TSEITIN_VAR
 * - Both theory atoms and auxiliary variables stored in same vector
 * - Index access is unified: atom_infos_[idx].index == idx (always)
 */
struct AtomInfo {
  int index;        // SAT variable index (primary key, 1-based)
  NodeRef atom;     // Theory atom (nullptr for auxiliary vars or tombstone)
  AtomType type;    // THEORY_ATOM or TSEITIN_VAR
  SatStatus status; // TRUE / FALSE / UNKNOWN
  int iteration;    // CEGAR iteration when created

  // Default constructor
  AtomInfo()
      : index(0), atom(nullptr), type(AtomType::THEORY_ATOM),
        status(SatStatus::UNKNOWN), iteration(0) {}

  // Constructor with all parameters
  AtomInfo(int idx, NodeRef a, AtomType t, int iter)
      : index(idx), atom(a), type(t), status(SatStatus::UNKNOWN),
        iteration(iter) {}

  // Check if this entry is deleted (tombstone)
  bool isTombstone() const { return index == 0; }
};

/**
 * @brief Simplification pair for atom replacement
 *
 * First: atom index (CNF 编号，1-based)
 * Second: new_atom (the new atom to associate with this bool_var)
 */
using SimplifyPair = std::pair<int, NodeRef>;

// =============================================================================
// Other Types
// =============================================================================

// Variable information
// Variable information for declarations
struct VarInfo {
  std::string name;
  std::string sort; // "Bool", "String", "Int", etc.
  std::set<char> allowed_chars;

  // Constructor for generic variables
  VarInfo(const std::string &n, const std::string &s) : name(n), sort(s) {
    // Only initialize allowed_chars for String variables if needed
    // Logic for allowed_chars can be populated separately by domain theory
    if (sort == "String") {
      // Default: allow all printable ASCII for now
      // This will be refined by character deduction logic
      for (char c = 32; c < 127; ++c) {
        allowed_chars.insert(c);
      }
    }
  }

  // Equality for set/map
  bool operator==(const VarInfo &other) const {
    return name == other.name && sort == other.sort;
  }
};

// Constants
constexpr LitId FALSE_LIT_ID = 0;
constexpr LitId TRUE_LIT_ID = 1;

} // namespace REGSplit

#endif // REGSPLIT_COMMON_TYPES_H
