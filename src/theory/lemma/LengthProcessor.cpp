/**
 * @file LengthProcessor.cpp
 * @brief Implementation of length constraint generation
 */

#include "theory/lemma/LengthProcessor.h"
#include "Context.h"
#include "utils/Logger.h"
#include "dag.h"

namespace REGSplit {

LengthProcessor::LengthProcessor(Context &ctx)
    : LemmaGenerator(ctx, "Length") {}

bool LengthProcessor::shouldProcess(const AtomInfo &result) const {
  // Skip if already processed by index
  if (processed_indices_.count(result.index) > 0) {
    return false;
  }

  NodeRef node = getAtom(result);
  if (!node) {
    return false;
  }

  using namespace SMTParser;
  NODE_KIND kind = node->getKind();

  // Process word equations (string equality)
  if (kind == NODE_KIND::NT_EQ) {
    // Check if it's a string equation (not integer/bool)
    if (node->getChildrenSize() >= 2) {
      NodeRef lhs = node->getChild(0);
      if (lhs && lhs->getSort() && lhs->getSort()->isStr()) {
        return true;  // String equation
      }
    }
    return false;
  }

  // Process regex constraints
  if (kind == NODE_KIND::NT_STR_IN_REG) {
    return true;
  }

  return false;
}

std::vector<NodeRef>
LengthProcessor::generate(const std::vector<AtomInfo> &atom_results) {
  std::vector<NodeRef> lemmas;
  lemma_count_ = 0;

  for (const auto &result : atom_results) {
    if (!shouldProcess(result)) {
      continue;
    }

    // Process atom and collect constraints
    auto constraints = processAtom(result);
    lemmas.insert(lemmas.end(), constraints.begin(), constraints.end());
    lemma_count_ += constraints.size();

    // Mark as processed
    processed_indices_.insert(result.index);
  }

  return lemmas;
}

std::vector<NodeRef>
LengthProcessor::processAtom(const AtomInfo &atom_info) {
  NodeRef atom = getAtom(atom_info);
  if (!atom) {
    return {};
  }

  using namespace SMTParser;
  NODE_KIND kind = atom->getKind();

  // Case 1: Word equation
  if (kind == NODE_KIND::NT_EQ) {
    return processWordEquation(atom);
  }

  // Case 2-4: Regex constraint
  if (kind == NODE_KIND::NT_STR_IN_REG) {
    return processRegexConstraint(atom);
  }

  return {};
}

std::vector<NodeRef>
LengthProcessor::processWordEquation(NodeRef eq_node) {
  using namespace SMTParser;

  if (!eq_node || eq_node->getChildrenSize() < 2) {
    return {};
  }

  NodeRef lhs = eq_node->getChild(0);
  NodeRef rhs = eq_node->getChild(1);

  if (!lhs || !rhs) {
    return {};
  }

  // Get length expressions for both sides
  NodeRef lhs_len = getStrLengthExpr(lhs);
  NodeRef rhs_len = getStrLengthExpr(rhs);

  if (!lhs_len || !rhs_len) {
    return {};
  }

  // Generate: len(lhs) = len(rhs)
  NodeRef constraint = ctx_.parser().mkEq(lhs_len, rhs_len);

  LOG_DEBUG("LengthProcessor: Word equation constraint generated");

  return {constraint};
}

std::vector<NodeRef>
LengthProcessor::processRegexConstraint(NodeRef str_in_re_node) {
  using namespace SMTParser;

  if (!str_in_re_node ||
      str_in_re_node->getKind() != NODE_KIND::NT_STR_IN_REG ||
      str_in_re_node->getChildrenSize() < 2) {
    return {};
  }

  NodeRef str_expr = str_in_re_node->getChild(0);
  NodeRef regex = str_in_re_node->getChild(1);

  if (!str_expr || !regex) {
    return {};
  }

  // Get length expression for string
  NodeRef len_expr = getStrLengthExpr(str_expr);
  if (!len_expr) {
    return {};
  }

  // Analyze regex pattern
  int bias = getBiasLengthExpr(regex);
  int base = getBaseLengthExpr(regex);

  // Case 4: Cannot determine bias (union with different branch lengths)
  if (bias < 0 || base < 0) {
    return {};  // Skip - cannot generate meaningful constraints
  }

  // Simplify: len(x) - bias
  NodeRef simplified = simplifyArithmetic(len_expr, bias);
  if (!simplified) {
    return {};
  }

  std::vector<NodeRef> constraints;

  // Case 2: Fixed length (no Kleene star)
  if (base == 0 && !hasKleeneStar(regex)) {
    // Generate: len(x) - bias = 0  =>  len(x) = bias
    NodeRef eq_constraint = ctx_.parser().mkEq(
        simplified, ctx_.parser().mkConstInt(0));
    constraints.push_back(eq_constraint);
    LOG_DEBUG("LengthProcessor: Fixed length constraint (=)");
    return constraints;
  }

  // Case 3: Has Kleene star or repeating pattern
  // Only generate >= constraint if bias > 0 (avoid trivial len(x) >= 0)
  if (bias > 0) {
    // Generate: len(x) - bias >= 0  =>  len(x) >= bias
    NodeRef ge_constraint = ctx_.parser().mkGe(
        simplified, ctx_.parser().mkConstInt(0));
    constraints.push_back(ge_constraint);
    LOG_DEBUG("LengthProcessor: Lower bound constraint (>=)");
  }

  // Case 3b/3c: Modulo constraint (conservative enablement)
  if (base > 1 && isSafeForModulo(regex, base)) {
    NodeRef mod_expr = ctx_.parser().mkMod(
        simplified, ctx_.parser().mkConstInt(base));
    NodeRef mod_constraint = ctx_.parser().mkEq(
        mod_expr, ctx_.parser().mkConstInt(0));
    constraints.push_back(mod_constraint);
    LOG_DEBUG("LengthProcessor: Modulo constraint (mod ", base, ")");
  }

  return constraints;
}

bool LengthProcessor::isSafeForModulo(NodeRef regex, int base) const {
  if (base <= 1) {
    return false;
  }

  // Check if regex contains union with conflicting bases
  return !hasConflictingUnion(regex, base);
}

bool LengthProcessor::hasConflictingUnion(NodeRef regex, int target_base) const {
  if (!regex) {
    return false;
  }

  using namespace SMTParser;
  NODE_KIND kind = regex->getKind();

  // Check if this is a union with conflicting bases
  if (kind == NODE_KIND::NT_REG_UNION) {
    // Check if all branches have compatible base
    for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
      int branch_base = getBaseLengthExpr(regex->getChild(i));
      // Conflict if branch has different base (and not 0)
      if (branch_base > 0 && branch_base != target_base) {
        return true;  // Conflicting base found
      }
    }
  }

  // Recursively check children
  for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
    if (hasConflictingUnion(regex->getChild(i), target_base)) {
      return true;
    }
  }

  return false;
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

int LengthProcessor::getBiasLengthExpr(NodeRef regex) const {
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

int LengthProcessor::getBaseLengthExpr(NodeRef regex) const {
  std::vector<int> base_set = getBaseSet(regex);

  if (base_set.empty()) {
    return 0;
  }
  int gcd_result = gcdOfList(base_set);
  return gcd_result;
}

std::vector<int> LengthProcessor::getBaseSet(NodeRef regex) const {
  std::vector<int> result;

  using namespace SMTParser;

  if (!regex)
    return result;

  NODE_KIND kind = regex->getKind();
  size_t num_children = regex->getChildrenSize();

  // re.* or re.+ contributes the inner length
  if (kind == NODE_KIND::NT_REG_STAR ||
      kind == NODE_KIND::NT_REG_PLUS) {
    if (num_children == 0)
      return result;

    // First, recursively collect bases from the inner regex
    auto child_bases = getBaseSet(regex->getChild(0));
    if (!child_bases.empty()) {
      result.insert(result.end(), child_bases.begin(), child_bases.end());
      return result;
    }

    // If child has no Kleene stars, use its bias as the base
    int inner_bias = getBiasLengthExpr(regex->getChild(0));
    if (inner_bias > 0) {
      result.push_back(inner_bias);
    }
    return result;
  }

  // re.++: collect from all children
  if (kind == NODE_KIND::NT_REG_CONCAT) {
    for (size_t i = 0; i < num_children; ++i) {
      auto child_set = getBaseSet(regex->getChild(i));
      result.insert(result.end(), child_set.begin(), child_set.end());
    }
    return result;
  }

  // re.union: collect from all branches
  if (kind == NODE_KIND::NT_REG_UNION) {
    for (size_t i = 0; i < num_children; ++i) {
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

bool LengthProcessor::hasKleeneStar(NodeRef regex) const {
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
