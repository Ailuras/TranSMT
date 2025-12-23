/**
 * @file ParserWrapper.cpp
 * @brief Implementation of ParserWrapper class
 */

#include "utils/ParserWrapper.h"
#include "dag.h"
#include "kind.h"
#include "parser.h"
#include <unordered_set>

namespace REGSplit {

// =============================================================================
// Constructors and Destructor
// =============================================================================

ParserWrapper::ParserWrapper()
    : parser_(std::make_unique<SMTParser::Parser>()) {}

ParserWrapper::ParserWrapper(const std::string &filename)
    : parser_(std::make_unique<SMTParser::Parser>()) {
  parse(filename);
}

ParserWrapper::ParserWrapper(std::unique_ptr<SMTParser::Parser> parser)
    : parser_(std::move(parser)) {}

ParserWrapper::~ParserWrapper() = default;

// =============================================================================
// File Parsing
// =============================================================================

bool ParserWrapper::parse(const std::string &filename) {
  if (!parser_)
    return false;
  return parser_->parse(filename);
}

bool ParserWrapper::parseStr(const std::string &constraint) {
  if (!parser_)
    return false;
  return parser_->parseStr(constraint);
}

// =============================================================================
// 1. Variable Declaration
// =============================================================================

NodeRef ParserWrapper::declareStringVar(const std::string &name) {
  if (!parser_)
    return nullptr;
  return parser_->declareVar(name, parser_->mkStrSort());
}

NodeRef ParserWrapper::declareBoolVar(const std::string &name) {
  if (!parser_)
    return nullptr;
  return parser_->declareVar(name, parser_->mkBoolSort());
}

NodeRef ParserWrapper::declareIntVar(const std::string &name) {
  if (!parser_)
    return nullptr;
  return parser_->declareVar(name, parser_->mkIntSort());
}

NodeRef ParserWrapper::declareVar(const std::string &name,
                                  const std::string &sortStr) {
  if (!parser_)
    return nullptr;
  return parser_->declareVar(name, sortStr);
}

// =============================================================================
// 2. Constraint Node Generation
// =============================================================================

// 2.1 Boolean Constraints

NodeRef ParserWrapper::mkTrue() {
  if (!parser_)
    return nullptr;
  return parser_->mkTrue();
}

NodeRef ParserWrapper::mkFalse() {
  if (!parser_)
    return nullptr;
  return parser_->mkFalse();
}

NodeRef ParserWrapper::mkNot(NodeRef node) {
  if (!parser_ || !node)
    return nullptr;
  return parser_->mkNot(node);
}

NodeRef ParserWrapper::mkAnd(NodeRef l, NodeRef r) {
  if (!parser_ || !l || !r)
    return nullptr;
  return parser_->mkAnd(l, r);
}

NodeRef ParserWrapper::mkAnd(const std::vector<NodeRef> &nodes) {
  if (!parser_ || nodes.empty())
    return nullptr;
  if (nodes.size() == 1)
    return nodes[0];
  return parser_->mkAnd(nodes);
}

NodeRef ParserWrapper::mkOr(NodeRef l, NodeRef r) {
  if (!parser_ || !l || !r)
    return nullptr;
  return parser_->mkOr(l, r);
}

NodeRef ParserWrapper::mkOr(const std::vector<NodeRef> &nodes) {
  if (!parser_ || nodes.empty())
    return nullptr;
  if (nodes.size() == 1)
    return nodes[0];
  return parser_->mkOr(nodes);
}

NodeRef ParserWrapper::mkImplies(NodeRef l, NodeRef r) {
  if (!parser_ || !l || !r)
    return nullptr;
  return parser_->mkImplies(l, r);
}

NodeRef ParserWrapper::mkEq(NodeRef l, NodeRef r) {
  if (!parser_ || !l || !r)
    return nullptr;
  return parser_->mkEq(l, r);
}

NodeRef ParserWrapper::mkDistinct(NodeRef l, NodeRef r) {
  if (!parser_ || !l || !r)
    return nullptr;
  return parser_->mkDistinct(l, r);
}

NodeRef ParserWrapper::mkIte(NodeRef cond, NodeRef thenBranch,
                             NodeRef elseBranch) {
  if (!parser_ || !cond || !thenBranch || !elseBranch)
    return nullptr;
  return parser_->mkIte(cond, thenBranch, elseBranch);
}

// 2.2 Regex Constraints

NodeRef ParserWrapper::mkRegStar(NodeRef node) {
  if (!parser_ || !node)
    return nullptr;
  return parser_->mkRegStar(node);
}

NodeRef ParserWrapper::mkRegPlus(NodeRef node) {
  if (!parser_ || !node)
    return nullptr;
  return parser_->mkRegPlus(node);
}

NodeRef ParserWrapper::mkRegOpt(NodeRef node) {
  if (!parser_ || !node)
    return nullptr;
  return parser_->mkRegOpt(node);
}

NodeRef ParserWrapper::mkRegUnion(const std::vector<NodeRef> &nodes) {
  if (!parser_ || nodes.empty())
    return nullptr;
  if (nodes.size() == 1)
    return nodes[0];
  return parser_->mkRegUnion(nodes);
}

NodeRef ParserWrapper::mkRegConcat(const std::vector<NodeRef> &nodes) {
  if (!parser_ || nodes.empty())
    return nullptr;
  if (nodes.size() == 1)
    return nodes[0];
  return parser_->mkRegConcat(nodes);
}

NodeRef ParserWrapper::mkRegRange(NodeRef l, NodeRef r) {
  if (!parser_ || !l || !r)
    return nullptr;
  return parser_->mkRegRange(l, r);
}

NodeRef ParserWrapper::mkStrToReg(NodeRef strNode) {
  if (!parser_ || !strNode)
    return nullptr;
  return parser_->mkStrToReg(strNode);
}

NodeRef ParserWrapper::mkStrInReg(NodeRef strNode, NodeRef regNode) {
  if (!parser_ || !strNode || !regNode)
    return nullptr;
  return parser_->mkStrInReg(strNode, regNode);
}

NodeRef ParserWrapper::mkRegAll() {
  if (!parser_)
    return nullptr;
  return parser_->mkRegAll();
}

NodeRef ParserWrapper::mkRegNone() {
  if (!parser_)
    return nullptr;
  return parser_->mkRegNone();
}

NodeRef ParserWrapper::mkRegAllChar() {
  if (!parser_)
    return nullptr;
  return parser_->mkRegAllChar();
}

NodeRef ParserWrapper::mkRegComplement(NodeRef node) {
  if (!parser_ || !node)
    return nullptr;
  return parser_->mkRegComplement(node);
}

NodeRef ParserWrapper::mkRegInter(const std::vector<NodeRef> &nodes) {
  if (!parser_ || nodes.empty())
    return nullptr;
  if (nodes.size() == 1)
    return nodes[0];
  return parser_->mkRegInter(nodes);
}

// 2.3 String Constraints

NodeRef ParserWrapper::mkStrConcat(const std::vector<NodeRef> &nodes) {
  if (!parser_ || nodes.empty())
    return nullptr;
  if (nodes.size() == 1)
    return nodes[0];
  return parser_->mkStrConcat(nodes);
}

NodeRef ParserWrapper::mkStrLen(NodeRef node) {
  if (!parser_ || !node)
    return nullptr;
  return parser_->mkStrLen(node);
}

NodeRef ParserWrapper::mkConstStr(const std::string &s) {
  if (!parser_)
    return nullptr;
  return parser_->mkConstStr(s);
}

// 2.4 Arithmetic Constraints

NodeRef ParserWrapper::mkConstInt(int val) {
  if (!parser_)
    return nullptr;
  return parser_->mkConstInt(val);
}

NodeRef ParserWrapper::mkConstInt(const std::string &val) {
  if (!parser_)
    return nullptr;
  return parser_->mkConstInt(val);
}

NodeRef ParserWrapper::mkAdd(NodeRef l, NodeRef r) {
  if (!parser_ || !l || !r)
    return nullptr;
  return parser_->mkAdd(l, r);
}

NodeRef ParserWrapper::mkAdd(const std::vector<NodeRef> &nodes) {
  if (!parser_ || nodes.empty())
    return nullptr;
  if (nodes.size() == 1)
    return nodes[0];
  return parser_->mkAdd(nodes);
}

NodeRef ParserWrapper::mkSub(NodeRef l, NodeRef r) {
  if (!parser_ || !l || !r)
    return nullptr;
  return parser_->mkSub(l, r);
}

NodeRef ParserWrapper::mkMul(NodeRef l, NodeRef r) {
  if (!parser_ || !l || !r)
    return nullptr;
  return parser_->mkMul(l, r);
}

NodeRef ParserWrapper::mkMod(NodeRef l, NodeRef r) {
  if (!parser_ || !l || !r)
    return nullptr;
  return parser_->mkMod(l, r);
}

NodeRef ParserWrapper::mkGt(NodeRef l, NodeRef r) {
  if (!parser_ || !l || !r)
    return nullptr;
  return parser_->mkGt(l, r);
}

NodeRef ParserWrapper::mkGe(NodeRef l, NodeRef r) {
  if (!parser_ || !l || !r)
    return nullptr;
  return parser_->mkGe(l, r);
}

NodeRef ParserWrapper::mkLt(NodeRef l, NodeRef r) {
  if (!parser_ || !l || !r)
    return nullptr;
  return parser_->mkLt(l, r);
}

NodeRef ParserWrapper::mkLe(NodeRef l, NodeRef r) {
  if (!parser_ || !l || !r)
    return nullptr;
  return parser_->mkLe(l, r);
}

// 2.5 General Interface

NodeRef ParserWrapper::mkExpr(const std::string &exprStr) {
  if (!parser_)
    return nullptr;
  return parser_->mkExpr(exprStr);
}

NodeRef ParserWrapper::mkComparison(int kind, NodeRef left, NodeRef right) {
  if (!parser_ || !left || !right)
    return nullptr;

  using namespace SMTParser;

  // Determine the appropriate sort based on operands
  SortRef sort = SortManager::BOOL_SORT;

  return parser_->mkOper(sort, static_cast<NODE_KIND>(kind), left, right);
}

NodeRef ParserWrapper::mkArithOp(int kind, const std::vector<NodeRef> &nodes) {
  if (!parser_ || nodes.empty())
    return nullptr;

  if (nodes.size() == 1)
    return nodes[0];

  using namespace SMTParser;

  // Determine the appropriate sort (INT for arithmetic ops)
  SortRef sort = SortManager::getInt();

  return parser_->mkOper(sort, static_cast<NODE_KIND>(kind), nodes);
}

// =============================================================================
// 3. Assertion Interface
// =============================================================================

bool ParserWrapper::assertNode(NodeRef node) {
  if (!parser_ || !node)
    return false;
  return parser_->assert(node);
}

bool ParserWrapper::assertStr(const std::string &exprStr) {
  if (!parser_)
    return false;
  return parser_->assert(exprStr);
}

std::vector<NodeRef> ParserWrapper::getAssertions() const {
  if (!parser_)
    return {};
  return parser_->getAssertions();
}

void ParserWrapper::replaceAssertions(NodeRef node) {
  if (!parser_ || !node)
    return;
  parser_->assertions.clear();
  parser_->assertions.push_back(node);
}

void ParserWrapper::setAssertions(const std::vector<NodeRef> &assertions) {
  if (!parser_)
    return;
  parser_->assertions = assertions;
}

std::vector<NodeRef> ParserWrapper::collectAtoms() {
  if (!parser_)
    return {};

  std::unordered_set<NodeRef> atom_set;
  parser_->collectAtoms(parser_->getAssertions(), atom_set);

  // Convert set to vector
  return std::vector<NodeRef>(atom_set.begin(), atom_set.end());
}

NodeRef ParserWrapper::replaceAtoms(
    NodeRef expr, const std::unordered_map<NodeRef, NodeRef> &atom_map) {
  if (!parser_ || !expr || atom_map.empty())
    return expr;
  return parser_->replaceAtoms(
      expr, const_cast<std::unordered_map<NodeRef, NodeRef> &>(atom_map));
}

NodeRef ParserWrapper::replaceNodes(
    NodeRef expr, const std::unordered_map<NodeRef, NodeRef> &node_map) {
  if (!parser_ || !expr || node_map.empty())
    return expr;
  return parser_->replaceNodes(
      expr, const_cast<std::unordered_map<NodeRef, NodeRef> &>(node_map));
}

// =============================================================================
// 4. Node Inspection Interface
// =============================================================================

bool ParserWrapper::isVariable(NodeRef node) const {
  if (!node)
    return false;
  return node->isVar();
}

bool ParserWrapper::isConstant(NodeRef node) const {
  if (!node)
    return false;
  return node->isConst();
}

bool ParserWrapper::isAtom(NodeRef node) const {
  if (!node)
    return false;
  // An atom is a theory constraint (not a pure boolean connective)
  using namespace SMTParser;
  NODE_KIND kind = node->getKind();

  // Theory atoms include:
  // - Equality/inequality on non-bool types
  // - str.in_re
  // - Arithmetic comparisons
  // - String operations that return bool
  switch (kind) {
  case NODE_KIND::NT_EQ:
  case NODE_KIND::NT_DISTINCT:
  case NODE_KIND::NT_LE:
  case NODE_KIND::NT_LT:
  case NODE_KIND::NT_GE:
  case NODE_KIND::NT_GT:
  case NODE_KIND::NT_STR_IN_REG:
  case NODE_KIND::NT_STR_CONTAINS:
  case NODE_KIND::NT_STR_PREFIXOF:
  case NODE_KIND::NT_STR_SUFFIXOF:
    return true;
  default:
    return false;
  }
}

SortRef ParserWrapper::getSort(NodeRef node) const {
  if (!node)
    return nullptr;
  return node->getSort();
}

std::string ParserWrapper::getSortName(NodeRef node) const {
  if (!node)
    return "";
  auto sort = node->getSort();
  if (!sort)
    return "";
  return sort->toString();
}

std::string ParserWrapper::toString(NodeRef node) const {
  if (!node)
    return "";
  return SMTParser::dumpSMTLIB2(node);
}

std::string ParserWrapper::getNodeName(NodeRef node) const {
  if (!node)
    return "";
  return node->getName();
}

int ParserWrapper::getNodeKind(NodeRef node) const {
  if (!node)
    return -1;
  return static_cast<int>(node->getKind());
}

std::vector<NodeRef> ParserWrapper::getChildren(NodeRef node) const {
  if (!node)
    return {};
  std::vector<NodeRef> children;
  for (size_t i = 0; i < node->getChildrenSize(); ++i) {
    children.push_back(node->getChild(i));
  }
  return children;
}

size_t ParserWrapper::getChildrenCount(NodeRef node) const {
  if (!node)
    return 0;
  return node->getChildrenSize();
}

NodeRef ParserWrapper::getChild(NodeRef node, size_t index) const {
  if (!node || index >= node->getChildrenSize())
    return nullptr;
  return node->getChild(index);
}

// =============================================================================
// 5. Variable Query Interface
// =============================================================================

NodeRef ParserWrapper::getVariableByName(const std::string &name) {
  if (!parser_)
    return nullptr;
  if (!parser_->isDeclaredVariable(name))
    return nullptr;
  return parser_->getVariable(name);
}

bool ParserWrapper::isDeclaredVariable(const std::string &name) const {
  if (!parser_)
    return false;
  return parser_->isDeclaredVariable(name);
}

std::vector<NodeRef> ParserWrapper::getVariables() const {
  if (!parser_)
    return {};
  return parser_->getDeclaredVariables();
}

std::string ParserWrapper::getVariableName(NodeRef node) const {
  if (!node || !isVariable(node))
    return "";
  return node->getName();
}

std::string ParserWrapper::getVariableSortName(NodeRef node) const {
  if (!node || !isVariable(node))
    return "";
  return getSortName(node);
}

// =============================================================================
// 6. Other Utilities
// =============================================================================

SMTParser::Parser *ParserWrapper::getParser() { return parser_.get(); }

const SMTParser::Parser *ParserWrapper::getParser() const {
  return parser_.get();
}

bool ParserWrapper::isValid() const { return parser_ != nullptr; }

// =============================================================================
// 7. CNF Conversion and Mapping
// =============================================================================

NodeRef ParserWrapper::toCNF(NodeRef expr) {
  if (!parser_ || !expr)
    return nullptr;
  return parser_->toCNF(expr);
}

NodeRef ParserWrapper::toCNF(const std::vector<NodeRef> &exprs) {
  if (!parser_ || exprs.empty())
    return nullptr;
  return parser_->toCNF(exprs);
}

NodeRef ParserWrapper::toTseitinCNF(NodeRef expr,
                                    std::vector<NodeRef> &clauses) {
  if (!parser_ || !expr)
    return nullptr;
  return parser_->toTseitinCNF(expr, clauses);
}

NodeRef ParserWrapper::getCNFAtom(NodeRef bool_var) const {
  if (!parser_ || !bool_var)
    return nullptr;

  // Access cnf_atom_map: bool_var → atom
  // Note: Requires cnf_atom_map to be accessible (public or getter)
  auto it = parser_->cnf_atom_map.find(bool_var);
  return (it != parser_->cnf_atom_map.end()) ? it->second : nullptr;
}

NodeRef ParserWrapper::getCNFBoolVar(NodeRef atom) const {
  if (!parser_ || !atom)
    return nullptr;

  // Access cnf_bool_var_map: atom → bool_var
  auto it = parser_->cnf_bool_var_map.find(atom);
  return (it != parser_->cnf_bool_var_map.end()) ? it->second : nullptr;
}

bool ParserWrapper::isTseitinVar(NodeRef node) const {
  // A node is a Tseitin var if it's in cnf_atom_map
  return getCNFAtom(node) != nullptr;
}

std::vector<NodeRef> ParserWrapper::getCNFTheoryAtoms() const {
  std::vector<NodeRef> atoms;
  if (!parser_)
    return atoms;

  // Collect all theory atoms from cnf_atom_map
  for (const auto &[bool_var, atom] : parser_->cnf_atom_map) {
    atoms.push_back(atom);
  }

  return atoms;
}

bool ParserWrapper::isCNF(NodeRef expr) const {
  if (!parser_ || !expr)
    return false;
  return parser_->isCNF(expr);
}

// =============================================================================
// 7.2 CNF Modification (for incremental processing)
// =============================================================================

void ParserWrapper::updateCNFAtom(NodeRef bool_var, NodeRef new_atom) {
  if (parser_) {
    parser_->updateCNFAtom(bool_var, new_atom);
  }
}

void ParserWrapper::removeBoolVar(NodeRef bool_var) {
  if (parser_ && bool_var) {
    parser_->removeBoolVar(bool_var);
  }
}

const std::unordered_map<NodeRef, NodeRef> &
ParserWrapper::getCNFAtomMap() const {
  return parser_->cnf_atom_map;
}

// =============================================================================
// 8. Utility Methods for Internal Use
// =============================================================================

std::string ParserWrapper::dumpSMTLIB2(NodeRef node) const {
  if (!node)
    return "";
  return SMTParser::dumpSMTLIB2(node);
}

bool ParserWrapper::dumpToFile(const std::string &filename,
                               const std::string &logic) const {
  if (!parser_)
    return false;

  std::ofstream out(filename);
  if (!out) {
    return false;
  }

  // Header
  out << "; Generated by REG-Split\n";
  out << "(set-logic " << logic << ")\n\n";

  // Variable declarations
  auto vars = parser_->getDeclaredVariables();
  for (const auto &var : vars) {
    std::string name = var->getName();
    std::string sort = getSortName(var);
    out << "(declare-fun " << name << " () " << sort << ")\n";
  }
  out << "\n";

  // Assertions
  auto assertions = parser_->getAssertions();
  for (const auto &assertion : assertions) {
    out << "(assert " << SMTParser::dumpSMTLIB2(assertion) << ")\n";
  }

  out << "\n(check-sat)\n(exit)\n";
  out.close();
  return true;
}

std::vector<NodeRef> ParserWrapper::getDeclaredVariables() const {
  if (!parser_)
    return {};
  return parser_->getDeclaredVariables();
}

std::string ParserWrapper::dumpSMT2(const std::string &filename) const {
  if (!parser_)
    return "";
  return parser_->dumpSMT2(filename);
}

CharBitSet ParserWrapper::extractCharsFromRegex(NodeRef regex) {
  using namespace SMTParser;
  CharBitSet chars;

  if (!regex)
    return chars;

  NODE_KIND kind = regex->getKind();

  switch (kind) {
  case NODE_KIND::NT_REG_CONCAT:
  case NODE_KIND::NT_REG_UNION:
    for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
      chars |= extractCharsFromRegex(regex->getChild(i));
    }
    break;

  case NODE_KIND::NT_REG_STAR:
  case NODE_KIND::NT_REG_PLUS:
  case NODE_KIND::NT_REG_OPT:
    if (regex->getChildrenSize() > 0) {
      chars = extractCharsFromRegex(regex->getChild(0));
    }
    break;

  case NODE_KIND::NT_REG_RANGE:
    if (regex->getChildrenSize() >= 2) {
      NodeRef low = regex->getChild(0);
      NodeRef high = regex->getChild(1);

      if (low->isCStr() && high->isCStr() && !low->getName().empty() &&
          !high->getName().empty()) {
        char c1 = low->getName()[0];
        char c2 = high->getName()[0];
        for (char c = c1; c <= c2; ++c) {
          chars.set(c);
        }
      }
    }
    break;

  case NODE_KIND::NT_STR_TO_REG:
    if (regex->getChildrenSize() > 0) {
      NodeRef str = regex->getChild(0);
      if (str->isCStr()) {
        for (char c : str->getName()) {
          chars.set(c);
        }
      }
    }
    break;

  default:
    break;
  }

  return chars;
}

} // namespace REGSplit
