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

// SAT status for atoms after preprocessing
enum class SatStatus {
  TRUE,   // Atom is assigned true
  FALSE,  // Atom is assigned false
  UNKNOWN // Atom is unassigned
};

// Atom type classification
enum class AtomType {
  THEORY_ATOM, // Normal theory atom (str.in_re, =, <, etc.)
  TSEITIN_VAR  // Boolean variable introduced by Tseitin transformation
};

// Result from preprocessing for each atom
struct AtomResult {
  NodeRef atom;     // The atom node itself (theory atom or Tseitin bool var)
  SatStatus status; // SAT assignment status
  bool is_new;      // True if this is a newly registered atom
  AtomType type;    // Type of atom (theory or Tseitin)
};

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
constexpr LitId FALSE_LIT_ID =
    0; // Reserved, usually avoid using 0 in SAT solvers if possible, but
       // keeping for compatibility
constexpr LitId TRUE_LIT_ID = 1;

} // namespace REGSplit

#endif // REGSPLIT_COMMON_TYPES_H
