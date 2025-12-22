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

// 轻量级 SAT/CNF 表示：变量用正整数编号，文字用有符号整数表示极性
using Lit = int;                  // ±var_id，var_id 从 1 开始
using Clause = std::vector<Lit>;  // 子句：文字的或

struct CNF {
  std::vector<Clause> clauses; // 合取范式：子句的与
  void clear() { clauses.clear(); }
  bool empty() const { return clauses.empty(); }
};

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
 * @brief Atom tracking info (unified structure)
 *
 * Tracks bool var status. To get the theory atom, use:
 *   parser.getCNFAtom(bool_var)
 */
struct AtomInfo {
  NodeRef bool_var; // Tseitin variable (temp_N) or the atom itself
  int index;        // 轻量 CNF 编号（1-based），0 表示尚未注册
  AtomType type;    // THEORY_ATOM or TSEITIN_VAR
  SatStatus status; // TRUE/FALSE/UNKNOWN from SAT processing
  int iteration;    // First seen iteration
  bool is_new;      // New in current iteration

  AtomInfo()
      : bool_var(nullptr), index(0), type(AtomType::THEORY_ATOM),
        status(SatStatus::UNKNOWN), iteration(0), is_new(true) {}

  AtomInfo(NodeRef bv, AtomType t, int iter)
      : bool_var(bv), index(0), type(t), status(SatStatus::UNKNOWN),
        iteration(iter),
        is_new(true) {}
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
