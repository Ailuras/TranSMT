/**
 * @file LengthProcessor.cpp
 * @brief Implementation of length constraint generation using Parser factory
 * methods
 */

#include "theory/lemma/LengthProcessor.h"
#include "dag.h"
#include "Context.h"
#include "dag.h"
#include "utils/Logger.h"
#include "dag.h"
#include <sstream>
#include "dag.h"

namespace REGSplit {

std::string LengthConstraint::toSMTLIB2() const {
  std::ostringstream oss;
  oss << "(" << op << " " << SMTParser::dumpSMTLIB2(left_expr) << " "
      << right_val << ")";
  return oss.str();
}

LengthProcessor::LengthProcessor(Context &ctx)
    : LemmaGenerator(ctx, "Length") {}

bool LengthProcessor::shouldProcess(const AtomInfo &result) const {
  NodeRef node = getAtom(result);
  return isStrInRe(node);
}

std::vector<NodeRef>
LengthProcessor::generate(const std::vector<AtomInfo> &atom_results) {
  std::vector<NodeRef> lemmas;
  lemma_count_ = 0;

  using namespace SMTParser;

  for (const auto &result : atom_results) {
    NodeRef node = getAtom(result);
    if (!node || !shouldProcess(result)) {
      continue;
    }
    auto constraints = getLengthConstraints(node);

    for (const auto &constraint : constraints) {
      if (!constraint.left_expr)
        continue;

      // Build proper Boolean constraint: (op left_expr right_val)
      NodeRef right_node =
          ctx_.parser().mkConstInt(std::stoi(constraint.right_val));
      NODE_KIND cmp_kind;
      if (constraint.op == "=") {
        cmp_kind = NODE_KIND::NT_EQ;
      } else if (constraint.op == ">=") {
        cmp_kind = NODE_KIND::NT_GE;
      } else if (constraint.op == "<=") {
        cmp_kind = NODE_KIND::NT_LE;
      } else {
        continue; // Unknown operator
      }

      NodeRef bool_constraint = ctx_.parser().mkComparison(
          static_cast<int>(cmp_kind), constraint.left_expr, right_node);

      lemmas.push_back(bool_constraint);
      lemma_count_++;
    }
  }

  return lemmas;
}

std::vector<LengthConstraint>
LengthProcessor::getLengthConstraints(NodeRef node) {
  std::vector<LengthConstraint> result;

  using namespace SMTParser;

  // Only process str.in_re atoms
  if (!node || node->getKind() != NODE_KIND::NT_STR_IN_REG ||
      node->getChildrenSize() < 2) {
    return result;
  }

  NodeRef lhs = node->getChild(0);
  NodeRef rhs = node->getChild(1);

  if (!lhs || !rhs) {
    return result;
  }

  // Get length expression for LHS
  NodeRef str_len_expr = getStrLengthExpr(lhs);
  if (!str_len_expr) {
    return result;
  }

  // Get bias (fixed parts length)
  int bias = getBiasLengthExpr(rhs);
  if (bias < 0) {
    return result;
  }

  // Get base (GCD of repeating parts)
  int base = getBaseLengthExpr(rhs);
  if (base < 0) {
    return result;
  }

  // Simplify: len(x) - bias
  NodeRef simplified = simplifyArithmetic(str_len_expr, bias);
  if (!simplified) {
    return result;
  }

  // Case 1: base == 0 AND no Kleene star means only fixed parts, length must
  // equal bias If there's a Kleene star, we can't generate equality constraint
  if (base == 0 && !hasKleeneStar(rhs)) {
    LengthConstraint eq_constraint;
    eq_constraint.op = "=";
    eq_constraint.left_expr = simplified;
    eq_constraint.right_val = "0";
    result.push_back(eq_constraint);
    return result;
  }

  // Case 2: Add >= 0 constraint
  LengthConstraint ge_constraint;
  ge_constraint.op = ">=";
  ge_constraint.left_expr = simplified;
  ge_constraint.right_val = "0";
  result.push_back(ge_constraint);

  // Case 3: Modulo constraints disabled due to soundness issues
  // When multiple regex constraints apply to the same string, they may generate
  // conflicting modulo constraints (e.g., len≡0 mod 2 and len≡1 mod 2)
  // This makes the formula unsat even though the original regex constraints are
  // sat
  // TODO: Research safer length approximation techniques
  /*
  if (base > 1) {
    // Create mod node with explicit "mod" name (SMTParser uses "%" which is
    // wrong)
    NodeRef base_node = ctx_.parser().mkConstInt(base);
    NodeRef mod_expr = std::make_shared<DAGNode>(
        SortManager::INT_SORT, NODE_KIND::NT_MOD, "mod",
        std::vector<NodeRef>{simplified, base_node});

    LengthConstraint mod_constraint;
    mod_constraint.op = "=";
    mod_constraint.left_expr = mod_expr;
    mod_constraint.right_val = "0";
    result.push_back(mod_constraint);
  }
  */

  return result;
}

// Helper to safely check if node is a string constant
// Guards against null sort which would crash isCStr()
static bool isSafeStringConstant(NodeRef node) {
  if (!node)
    return false;
  auto sort = node->getSort();
  if (!sort)
    return false;
  return node->isCStr();
}

// Helper to safely check if node is a string variable
// Guards against null sort which would crash isVStr()
static bool isSafeStringVar(NodeRef node) {
  if (!node)
    return false;
  auto sort = node->getSort();
  if (!sort)
    return false;
  return node->isVStr();
}

NodeRef LengthProcessor::getStrLengthExpr(NodeRef str_expr) {
  using namespace SMTParser;

  if (!str_expr)
    return nullptr;

  // String constant: return its length as proper integer constant
  if (isSafeStringConstant(str_expr)) {
    int len = 0;
    for (char c : str_expr->getName()) {
      if (c != '"')
        len++;
    }
    // Use Parser factory method for integer constant
    return ctx_.parser().mkConstInt(len);
  }

  // String variable: return str.len(var)
  if (isSafeStringVar(str_expr)) {
    return createStrLen(str_expr);
  }

  // str.++: sum of children lengths
  if (str_expr->getKind() == NODE_KIND::NT_STR_CONCAT) {
    std::vector<NodeRef> length_parts;

    for (size_t i = 0; i < str_expr->getChildrenSize(); ++i) {
      NodeRef child = str_expr->getChild(i);
      NodeRef child_len = getStrLengthExpr(child);
      if (!child_len)
        return nullptr;
      length_parts.push_back(child_len);
    }

    if (length_parts.empty()) {
      return nullptr;
    }

    if (length_parts.size() == 1) {
      return length_parts[0];
    }

    // Use Parser factory method for addition
    return ctx_.parser().mkArithOp(static_cast<int>(NODE_KIND::NT_ADD),
                                   length_parts);
  }

  return nullptr;
}

int LengthProcessor::getBiasLengthExpr(NodeRef regex) {
  using namespace SMTParser;

  if (!regex)
    return 0;

  // String constant in str.to_re
  if (regex->getKind() == NODE_KIND::NT_STR_TO_REG &&
      regex->getChildrenSize() > 0) {
    NodeRef child = regex->getChild(0);
    if (isSafeStringConstant(child)) {
      int len = 0;
      for (char c : child->getName()) {
        if (c != '"')
          len++;
      }
      return len;
    }
    return -1;
  }

  // re.range matches exactly 1 character
  if (regex->getKind() == NODE_KIND::NT_REG_RANGE) {
    return 1;
  }

  // re.* contributes 0 to bias
  if (regex->getKind() == NODE_KIND::NT_REG_STAR) {
    return 0;
  }

  // re.+ contributes the length of one iteration
  if (regex->getKind() == NODE_KIND::NT_REG_PLUS) {
    if (regex->getChildrenSize() == 0)
      return -1;
    return getBiasLengthExpr(regex->getChild(0));
  }

  // re.++: sum of all children's bias
  if (regex->getKind() == NODE_KIND::NT_REG_CONCAT) {
    int total = 0;
    for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
      int child_bias = getBiasLengthExpr(regex->getChild(i));
      if (child_bias < 0)
        return -1;
      total += child_bias;
    }
    return total;
  }

  // re.union: all branches must have same bias
  if (regex->getKind() == NODE_KIND::NT_REG_UNION) {
    if (regex->getChildrenSize() == 0)
      return 0;

    int first_bias = getBiasLengthExpr(regex->getChild(0));
    if (first_bias < 0)
      return -1;

    for (size_t i = 1; i < regex->getChildrenSize(); ++i) {
      int child_bias = getBiasLengthExpr(regex->getChild(i));
      if (child_bias != first_bias) {
        return -1;
      }
    }
    return first_bias;
  }

  // Unsupported pattern - return -1 to skip constraint generation
  return -1;
}

int LengthProcessor::getBaseLengthExpr(NodeRef regex) {
  std::vector<int> base_set = getBaseSet(regex);
  if (base_set.empty()) {
    return 0;
  }
  return gcdOfList(base_set);
}

std::vector<int> LengthProcessor::getBaseSet(NodeRef regex) {
  std::vector<int> result;

  using namespace SMTParser;

  if (!regex)
    return result;

  // re.* or re.+ contributes the inner length
  if (regex->getKind() == NODE_KIND::NT_REG_STAR ||
      regex->getKind() == NODE_KIND::NT_REG_PLUS) {
    if (regex->getChildrenSize() == 0)
      return result;
    int inner_bias = getBiasLengthExpr(regex->getChild(0));
    if (inner_bias > 0) {
      result.push_back(inner_bias);
    }
    return result;
  }

  // re.++: collect from all children
  if (regex->getKind() == NODE_KIND::NT_REG_CONCAT) {
    for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
      auto child_set = getBaseSet(regex->getChild(i));
      result.insert(result.end(), child_set.begin(), child_set.end());
    }
    return result;
  }

  // re.union: collect from all branches
  if (regex->getKind() == NODE_KIND::NT_REG_UNION) {
    for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
      auto child_set = getBaseSet(regex->getChild(i));
      result.insert(result.end(), child_set.begin(), child_set.end());
    }
    return result;
  }

  return result;
}

int LengthProcessor::gcd(int a, int b) {
  while (b != 0) {
    int t = b;
    b = a % b;
    a = t;
  }
  return a;
}

int LengthProcessor::gcdOfList(const std::vector<int> &nums) {
  if (nums.empty())
    return 1;
  int result = nums[0];
  for (size_t i = 1; i < nums.size(); ++i) {
    result = gcd(result, nums[i]);
    if (result == 1)
      break;
  }
  return result;
}

NodeRef LengthProcessor::simplifyArithmetic(NodeRef len_expr, int bias) {
  using namespace SMTParser;

  if (bias == 0) {
    return len_expr;
  }

  // Use Parser factory methods for proper node creation
  NodeRef bias_node = ctx_.parser().mkConstInt(bias);
  return ctx_.parser().mkArithOp(static_cast<int>(NODE_KIND::NT_SUB),
                                 std::vector<NodeRef>{len_expr, bias_node});
}

NodeRef LengthProcessor::createStrLen(NodeRef var) {
  using namespace SMTParser;
  // Use Parser factory method for str.len operation
  return ctx_.parser().mkStrLen(var);
}

bool LengthProcessor::hasKleeneStar(NodeRef regex) {
  using namespace SMTParser;

  if (!regex)
    return false;

  NODE_KIND kind = regex->getKind();

  // Direct Kleene star or plus
  if (kind == NODE_KIND::NT_REG_STAR || kind == NODE_KIND::NT_REG_PLUS) {
    return true;
  }

  // Recursively check children
  for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
    if (hasKleeneStar(regex->getChild(i))) {
      return true;
    }
  }

  return false;
}

} // namespace REGSplit
