/**
 * @file ParserWrapper.h
 * @brief Wrapper class for external SMTParser interface
 *
 * Encapsulates the external SMTParser::Parser to provide a clean,
 * well-organized API for variable declaration, constraint generation,
 * assertion handling, and node inspection.
 */

#ifndef REGSPLIT_COMMON_PARSERWRAPPER_H
#define REGSPLIT_COMMON_PARSERWRAPPER_H

#include "utils/CharBitSet.h"
#include "utils/Types.h"
#include <memory>
#include <string>
#include <vector>

// Forward declaration - avoid including full parser.h in header
namespace SMTParser {
class Parser;
}

namespace REGSplit {

/**
 * @brief Wrapper class that encapsulates SMTParser::Parser
 *
 * Provides a clean interface for:
 * 1. Variable declaration (String, Bool, Int, etc.)
 * 2. Constraint node generation (Boolean, Regex, String, Arithmetic)
 * 3. Assertion handling
 * 4. Node inspection
 * 5. Variable query
 */
class ParserWrapper {
public:
  /**
   * @brief Default constructor - creates an empty parser
   */
  ParserWrapper();

  /**
   * @brief Constructor with file path - parses the file immediately
   */
  explicit ParserWrapper(const std::string &filename);

  /**
   * @brief Constructor with existing parser (takes ownership)
   */
  explicit ParserWrapper(std::unique_ptr<SMTParser::Parser> parser);

  ~ParserWrapper();

  // ==========================================================================
  // File Parsing
  // ==========================================================================

  /**
   * @brief Parse an SMT-LIB2 file
   * @return true on success
   */
  bool parse(const std::string &filename);

  /**
   * @brief Parse a constraint string
   * @return true on success
   */
  bool parseStr(const std::string &constraint);

  // ==========================================================================
  // 1. Variable Declaration (变量声明接口)
  // ==========================================================================

  /**
   * @brief Declare a String variable
   * @param name Variable name
   * @return Variable node
   */
  NodeRef declareStringVar(const std::string &name);

  /**
   * @brief Declare a Bool variable
   * @param name Variable name
   * @return Variable node
   */
  NodeRef declareBoolVar(const std::string &name);

  /**
   * @brief Declare an Int variable
   * @param name Variable name
   * @return Variable node
   */
  NodeRef declareIntVar(const std::string &name);

  /**
   * @brief Declare a variable with specified sort (general interface)
   * @param name Variable name
   * @param sortStr Sort string ("String", "Bool", "Int", etc.)
   * @return Variable node
   */
  NodeRef declareVar(const std::string &name, const std::string &sortStr);

  // ==========================================================================
  // 2. Constraint Node Generation (约束生成接口)
  // ==========================================================================

  // --------------------------------------------------------------------------
  // 2.1 Boolean Constraints (布尔约束)
  // --------------------------------------------------------------------------

  NodeRef mkTrue();
  NodeRef mkFalse();
  NodeRef mkNot(NodeRef node);
  NodeRef mkAnd(NodeRef l, NodeRef r);
  NodeRef mkAnd(const std::vector<NodeRef> &nodes);
  NodeRef mkOr(NodeRef l, NodeRef r);
  NodeRef mkOr(const std::vector<NodeRef> &nodes);
  NodeRef mkImplies(NodeRef l, NodeRef r);
  NodeRef mkEq(NodeRef l, NodeRef r);
  NodeRef mkDistinct(NodeRef l, NodeRef r);
  NodeRef mkIte(NodeRef cond, NodeRef thenBranch, NodeRef elseBranch);

  // --------------------------------------------------------------------------
  // 2.2 Regex Constraints (正则表达式约束)
  // --------------------------------------------------------------------------

  NodeRef mkRegStar(NodeRef node);                        // re.*
  NodeRef mkRegPlus(NodeRef node);                        // re.+
  NodeRef mkRegOpt(NodeRef node);                         // re.opt (?)
  NodeRef mkRegUnion(const std::vector<NodeRef> &nodes);  // re.union
  NodeRef mkRegConcat(const std::vector<NodeRef> &nodes); // re.++
  NodeRef mkRegRange(NodeRef l, NodeRef r);               // re.range
  NodeRef mkStrToReg(NodeRef strNode);                    // str.to_re
  NodeRef mkStrInReg(NodeRef strNode, NodeRef regNode);   // str.in_re
  NodeRef mkRegAll();                                     // re.all
  NodeRef mkRegNone();                                    // re.none
  NodeRef mkRegAllChar();                                 // re.allchar
  NodeRef mkRegComplement(NodeRef node);                  // re.complement
  NodeRef mkRegInter(const std::vector<NodeRef> &nodes);  // re.inter

  // --------------------------------------------------------------------------
  // 2.3 String Constraints (字符串约束)
  // --------------------------------------------------------------------------

  NodeRef mkStrConcat(const std::vector<NodeRef> &nodes); // str.++
  NodeRef mkStrLen(NodeRef node);                         // str.len
  NodeRef mkConstStr(const std::string &s);               // String constant

  // --------------------------------------------------------------------------
  // 2.4 Arithmetic Constraints (算术约束)
  // --------------------------------------------------------------------------

  NodeRef mkConstInt(int val);
  NodeRef mkConstInt(const std::string &val);
  NodeRef mkAdd(NodeRef l, NodeRef r);
  NodeRef mkAdd(const std::vector<NodeRef> &nodes);
  NodeRef mkSub(NodeRef l, NodeRef r);
  NodeRef mkMul(NodeRef l, NodeRef r);
  NodeRef mkMod(NodeRef l, NodeRef r);
  NodeRef mkGt(NodeRef l, NodeRef r); // >
  NodeRef mkGe(NodeRef l, NodeRef r); // >=
  NodeRef mkLt(NodeRef l, NodeRef r); // <
  NodeRef mkLe(NodeRef l, NodeRef r); // <=

  // --------------------------------------------------------------------------
  // 2.5 General Interface (通用接口)
  // --------------------------------------------------------------------------

  /**
   * @brief Create a node from an S-expression string
   * @param exprStr S-expression string (e.g., "(and a b)")
   * @return Parsed node
   */
  NodeRef mkExpr(const std::string &exprStr);

  /**
   * @brief Create a comparison node (=, <=, <, >=, >)
   * @param kind Comparison kind (NT_EQ, NT_LE, NT_LT, NT_GE, NT_GT)
   * @param left Left operand
   * @param right Right operand
   * @return Comparison node
   */
  NodeRef mkComparison(int kind, NodeRef left, NodeRef right);

  /**
   * @brief Create an arithmetic operation node (+, -, *, mod, etc.)
   * @param kind Operation kind (NT_ADD, NT_SUB, NT_MUL, etc.)
   * @param nodes Operands
   * @return Arithmetic operation node
   */
  NodeRef mkArithOp(int kind, const std::vector<NodeRef> &nodes);

  // ==========================================================================
  // 3. Assertion Interface (断言声明接口)
  // ==========================================================================

  /**
   * @brief Assert a node constraint
   * @param node Constraint node
   * @return true on success
   */
  bool assertNode(NodeRef node);

  /**
   * @brief Assert a constraint from string
   * @param exprStr S-expression string
   * @return true on success
   */
  bool assertStr(const std::string &exprStr);

  /**
   * @brief Get all assertions
   * @return Vector of assertion nodes
   */
  std::vector<NodeRef> getAssertions() const;

  /**
   * @brief Replace all assertions with a single node
   * @param node New assertion to replace all existing ones
   */
  void replaceAssertions(NodeRef node);

  /**
   * @brief Set all assertions (replaces existing ones)
   * @param assertions New assertion nodes
   */
  void setAssertions(const std::vector<NodeRef> &assertions);

  /**
   * @brief Collect all atoms from assertions
   * @return Vector of unique atoms
   */
  std::vector<NodeRef> collectAtoms();

  /**
   * @brief Replace atoms in an expression using a mapping
   * @param expr Expression to process
   * @param atom_map Map from old atoms to new atoms
   * @return New expression with atoms replaced (rebuilds parents as needed)
   *
   * This traverses expr recursively and replaces any atom found in atom_map
   * with its corresponding new value. Parent nodes are rebuilt to maintain
   * structural integrity.
   */
  NodeRef replaceAtoms(NodeRef expr,
                       const std::unordered_map<NodeRef, NodeRef> &atom_map);

  /**
   * @brief Replace nodes in an expression using a mapping
   * @param expr Expression to process
   * @param node_map Map from old nodes to new nodes
   * @return New expression with nodes replaced
   *
   * More general than replaceAtoms - works on any node type.
   */
  NodeRef replaceNodes(NodeRef expr,
                       const std::unordered_map<NodeRef, NodeRef> &node_map);

  // ==========================================================================
  // 4. Node Inspection Interface (节点检查接口)
  // ==========================================================================

  /**
   * @brief Check if node is a variable
   */
  bool isVariable(NodeRef node) const;

  /**
   * @brief Check if node is a constant (string/int/bool constant)
   */
  bool isConstant(NodeRef node) const;

  /**
   * @brief Check if node is a theory atom (e.g., str.in_re, =, <, etc.)
   */
  bool isAtom(NodeRef node) const;

  /**
   * @brief Get the sort of a node
   */
  SortRef getSort(NodeRef node) const;

  /**
   * @brief Get the sort name as string ("String", "Int", "Bool", "RegLan")
   */
  std::string getSortName(NodeRef node) const;

  /**
   * @brief Convert node to SMTLIB2 string representation
   */
  std::string toString(NodeRef node) const;

  /**
   * @brief Get node name (for variables/constants)
   */
  std::string getNodeName(NodeRef node) const;

  /**
   * @brief Get node kind (NT_AND, NT_OR, NT_STR_IN_REG, etc.)
   */
  int getNodeKind(NodeRef node) const;

  /**
   * @brief Get children of a node
   */
  std::vector<NodeRef> getChildren(NodeRef node) const;

  /**
   * @brief Get number of children
   */
  size_t getChildrenCount(NodeRef node) const;

  /**
   * @brief Get the i-th child of a node
   */
  NodeRef getChild(NodeRef node, size_t index) const;

  // ==========================================================================
  // 5. Variable Query Interface (变量查询接口)
  // ==========================================================================

  /**
   * @brief Get variable node by name
   * @return Variable node, or nullptr if not found
   */
  NodeRef getVariableByName(const std::string &name);

  /**
   * @brief Check if a variable is declared
   */
  bool isDeclaredVariable(const std::string &name) const;

  /**
   * @brief Get all declared variables
   */
  std::vector<NodeRef> getVariables() const;

  /**
   * @brief Get variable name from node
   */
  std::string getVariableName(NodeRef node) const;

  /**
   * @brief Get variable sort name
   */
  std::string getVariableSortName(NodeRef node) const;

  // ==========================================================================
  // 6. Other Utilities (其他实用接口)
  // ==========================================================================

  /**
   * @brief Get direct access to underlying parser (for advanced usage)
   */
  SMTParser::Parser *getParser();
  const SMTParser::Parser *getParser() const;

  /**
   * @brief Check if parser is valid (initialized)
   */
  bool isValid() const;

  // ==========================================================================
  // 7. CNF Conversion and Mapping (转化和映射接口)
  // ==========================================================================

  /**
   * @brief Convert expression to CNF using Tseitin transformation
   * @param expr Expression to convert
   * @return CNF formula (AND of clauses)
   */
  NodeRef toCNF(NodeRef expr);

  /**
   * @brief Convert multiple expressions to CNF
   * @param exprs Expressions to convert
   * @return CNF formula (conjunction of all)
   */
  NodeRef toCNF(const std::vector<NodeRef> &exprs);

  /**
   * @brief Convert expression to Tseitin CNF with clause list
   * @param expr Expression to convert
   * @param clauses Output parameter - list of clause nodes
   * @return CNF formula
   */
  NodeRef toTseitinCNF(NodeRef expr, std::vector<NodeRef> &clauses);

  /**
   * @brief Get the theory atom for a Tseitin boolean variable
   * @param bool_var Boolean variable from Tseitin transformation
   * @return Original theory atom, or nullptr if not a Tseitin var
   */
  NodeRef getCNFAtom(NodeRef bool_var) const;

  /**
   * @brief Get the boolean variable for a theory atom
   * @param atom Theory atom
   * @return Tseitin boolean variable, or nullptr if not in mapping
   */
  NodeRef getCNFBoolVar(NodeRef atom) const;

  /**
   * @brief Check if a node is a Tseitin-introduced boolean variable
   */
  bool isTseitinVar(NodeRef node) const;

  /**
   * @brief Get all theory atoms that have Tseitin mappings
   */
  std::vector<NodeRef> getCNFTheoryAtoms() const;

  /**
   * @brief Check if expression is already in CNF format
   */
  bool isCNF(NodeRef expr) const;

  // --------------------------------------------------------------------------
  // 7.2 CNF Modification (for incremental processing)
  // --------------------------------------------------------------------------

  /**
   * @brief Update the atom associated with a bool variable
   * @param bool_var The boolean variable (Tseitin var)
   * @param new_atom The new theory atom to associate
   */
  void updateCNFAtom(NodeRef bool_var, NodeRef new_atom);

  /**
   * @brief Remove a bool variable from CNF mapping
   * @param bool_var The boolean variable to remove
   *
   * Completely removes the bool_var from parser's cnf_atom_map.
   * Use this when deduplicating atoms to clean up non-representative bool vars.
   */
  void removeBoolVar(NodeRef bool_var);

  /**
   * @brief Get the CNF atom map (bool_var → atom)
   */
  const std::unordered_map<NodeRef, NodeRef> &getCNFAtomMap() const;

  // ==========================================================================
  // 8. Utility Methods for Internal Use
  // ==========================================================================

  /**
   * @brief Convert node to SMTLIB2 string representation (for output)
   * @param node Node to convert
   * @return SMTLIB2 string
   */
  std::string dumpSMTLIB2(NodeRef node) const;

  /**
   * @brief Dump complete SMT file (set-logic, declarations, assertions)
   * @param filename Output file path
   * @param logic Logic string (default: QF_SLIA)
   * @return true on success
   */
  bool dumpToFile(const std::string &filename,
                  const std::string &logic = "QF_SLIA") const;

  /**
   * @brief Get all declared variables (wrapper for
   * parser->getDeclaredVariables())
   * @return Vector of variable nodes
   */
  std::vector<NodeRef> getDeclaredVariables() const;

  /**
   * @brief Dump complete SMT file (wrapper for parser->dumpSMT2)
   * @param filename Output file path
   * @return Filename
   */
  std::string dumpSMT2(const std::string &filename) const;

  /**
   * @brief Extract character set from a regex node
   * @param regex Regex node to analyze
   * @return CharBitSet containing all characters in the regex
   *
   * This is a static helper that recursively analyzes regex structure
   * to extract all possible characters (from re.range, str.to_re, etc.)
   */
  static CharBitSet extractCharsFromRegex(NodeRef regex);

private:
  std::unique_ptr<SMTParser::Parser> parser_;
};

} // namespace REGSplit

#endif // REGSPLIT_COMMON_PARSERWRAPPER_H
