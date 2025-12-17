/**
 * @file Comment.cpp
 * @brief Implementation of human-readable comment generation
 */

#include "utils/Comment.h"
#include "dag.h"
#include "kind.h"
#include <sstream>

namespace REGSplit {

std::string Comment::toReadable(NodeRef node) {
  if (!node)
    return "";

  // Special case for top-level str.in_re
  using namespace SMTParser;
  if (node->getKind() == NODE_KIND::NT_STR_IN_REG &&
      node->getChildrenSize() >= 2) {
    std::string var = processExpr(node->getChild(0));
    std::string regex = processExpr(node->getChild(1));
    return var + " in " + regex;
  }

  return processExpr(node);
}

std::string Comment::processExpr(NodeRef node, const std::string &parent_op) {
  using namespace SMTParser;

  if (!node)
    return "";

  // Handle leaf nodes
  if (node->isLeaf()) {
    std::string name = node->getName();
    // String constants
    if (node->isCStr()) {
      // In regex context, strip quotes for readability
      if (parent_op.find("re.") == 0 || parent_op == "regex") {
        if (name.length() >= 2 && name[0] == '"' && name.back() == '"') {
          return name.substr(1, name.length() - 2);
        }
      }
      return name;
    }
    return name;
  }

  NODE_KIND kind = node->getKind();

  // Negation
  if (kind == NODE_KIND::NT_NOT && node->getChildrenSize() >= 1) {
    NodeRef child = node->getChild(0);
    // Special case: x not in R
    if (child->getKind() == NODE_KIND::NT_STR_IN_REG &&
        child->getChildrenSize() >= 2) {
      std::string var = processExpr(child->getChild(0));
      std::string regex = processExpr(child->getChild(1));
      return var + " not in " + regex;
    }
    return "not " + processExpr(child, "not");
  }

  // Boolean operators
  if (kind == NODE_KIND::NT_AND) {
    std::stringstream ss;
    for (size_t i = 0; i < node->getChildrenSize(); ++i) {
      if (i > 0)
        ss << " and ";
      std::string child_str = processExpr(node->getChild(i), "and");
      if (needsLogicalBrackets(node->getChild(i), "and")) {
        ss << "(" << child_str << ")";
      } else {
        ss << child_str;
      }
    }
    return ss.str();
  }

  if (kind == NODE_KIND::NT_OR) {
    std::stringstream ss;
    for (size_t i = 0; i < node->getChildrenSize(); ++i) {
      if (i > 0)
        ss << " or ";
      std::string child_str = processExpr(node->getChild(i), "or");
      if (needsLogicalBrackets(node->getChild(i), "or")) {
        ss << "(" << child_str << ")";
      } else {
        ss << child_str;
      }
    }
    return ss.str();
  }

  // Regex operators
  if (kind == NODE_KIND::NT_STR_IN_REG && node->getChildrenSize() >= 2) {
    std::string var = processExpr(node->getChild(0));
    std::string regex = processExpr(node->getChild(1));
    return var + " in " + regex;
  }

  if (kind == NODE_KIND::NT_STR_TO_REG && node->getChildrenSize() >= 1) {
    return processExpr(node->getChild(0), "regex");
  }

  if (kind == NODE_KIND::NT_REG_CONCAT && node->getChildrenSize() > 0) {
    std::stringstream ss;
    for (size_t i = 0; i < node->getChildrenSize(); ++i) {
      if (i > 0)
        ss << " + ";
      std::string child_str = processExpr(node->getChild(i), "re.++");
      if (needsBrackets(node->getChild(i), "re.++")) {
        ss << "[" << child_str << "]";
      } else {
        ss << child_str;
      }
    }
    std::string result = ss.str();
    return needsBrackets(node, parent_op) ? "[" + result + "]" : result;
  }

  if (kind == NODE_KIND::NT_REG_UNION && node->getChildrenSize() > 0) {
    std::stringstream ss;
    ss << "[";
    for (size_t i = 0; i < node->getChildrenSize(); ++i) {
      if (i > 0)
        ss << " | ";
      ss << processExpr(node->getChild(i), "re.union");
    }
    ss << "]";
    return ss.str();
  }

  if (kind == NODE_KIND::NT_REG_STAR && node->getChildrenSize() >= 1) {
    std::string inner = processExpr(node->getChild(0), "re.*");
    // If it's a simple literal or already has brackets, just append *
    if (!inner.empty() && (inner[0] == '[' || node->getChild(0)->getKind() ==
                                                  NODE_KIND::NT_STR_TO_REG)) {
      return inner + "*";
    }
    return "[" + inner + "]*";
  }

  if (kind == NODE_KIND::NT_REG_PLUS && node->getChildrenSize() >= 1) {
    std::string inner = processExpr(node->getChild(0), "re.+");
    // If it's a simple literal or already has brackets, just append +
    if (!inner.empty() && (inner[0] == '[' || node->getChild(0)->getKind() ==
                                                  NODE_KIND::NT_STR_TO_REG)) {
      return inner + "+";
    }
    return "[" + inner + "]+";
  }

  if (kind == NODE_KIND::NT_REG_RANGE && node->getChildrenSize() >= 2) {
    std::string start = node->getChild(0)->getName();
    std::string end = node->getChild(1)->getName();
    // Remove quotes if present
    if (!start.empty() && start[0] == '"')
      start = start.substr(1, start.length() - 2);
    if (!end.empty() && end[0] == '"')
      end = end.substr(1, end.length() - 2);
    return "[" + start + "-" + end + "]";
  }

  // String operations
  if (kind == NODE_KIND::NT_STR_CONCAT && node->getChildrenSize() > 0) {
    std::stringstream ss;
    ss << "[";
    for (size_t i = 0; i < node->getChildrenSize(); ++i) {
      if (i > 0)
        ss << " + ";
      ss << processExpr(node->getChild(i), "str.++");
    }
    ss << "]";
    return ss.str();
  }

  if (kind == NODE_KIND::NT_STR_LEN && node->getChildrenSize() >= 1) {
    return "len(" + processExpr(node->getChild(0)) + ")";
  }

  // Comparison operators
  if (kind == NODE_KIND::NT_EQ && node->getChildrenSize() >= 2) {
    return processExpr(node->getChild(0)) + " = " +
           processExpr(node->getChild(1));
  }

  if (kind == NODE_KIND::NT_LE && node->getChildrenSize() >= 2) {
    return processExpr(node->getChild(0)) +
           " <= " + processExpr(node->getChild(1));
  }

  if (kind == NODE_KIND::NT_LT && node->getChildrenSize() >= 2) {
    return processExpr(node->getChild(0)) + " < " +
           processExpr(node->getChild(1));
  }

  if (kind == NODE_KIND::NT_GE && node->getChildrenSize() >= 2) {
    return processExpr(node->getChild(0)) +
           " >= " + processExpr(node->getChild(1));
  }

  if (kind == NODE_KIND::NT_GT && node->getChildrenSize() >= 2) {
    return processExpr(node->getChild(0)) + " > " +
           processExpr(node->getChild(1));
  }

  // Arithmetic operators
  if (kind == NODE_KIND::NT_ADD && node->getChildrenSize() > 0) {
    std::stringstream ss;
    for (size_t i = 0; i < node->getChildrenSize(); ++i) {
      if (i > 0)
        ss << " + ";
      ss << processExpr(node->getChild(i), "+");
    }
    return ss.str();
  }

  if (kind == NODE_KIND::NT_SUB && node->getChildrenSize() > 0) {
    std::stringstream ss;
    for (size_t i = 0; i < node->getChildrenSize(); ++i) {
      if (i > 0)
        ss << " - ";
      ss << processExpr(node->getChild(i), "-");
    }
    return ss.str();
  }

  if (kind == NODE_KIND::NT_MUL && node->getChildrenSize() > 0) {
    std::stringstream ss;
    for (size_t i = 0; i < node->getChildrenSize(); ++i) {
      if (i > 0)
        ss << " * ";
      ss << processExpr(node->getChild(i), "*");
    }
    return ss.str();
  }

  if (kind == NODE_KIND::NT_DIV_INT && node->getChildrenSize() >= 2) {
    return processExpr(node->getChild(0)) + " / " +
           processExpr(node->getChild(1));
  }

  if (kind == NODE_KIND::NT_MOD && node->getChildrenSize() >= 2) {
    std::string left = processExpr(node->getChild(0));
    std::string right = processExpr(node->getChild(1));
    // Add parentheses if left side is complex
    if (node->getChild(0)->isInternal()) {
      return "(" + left + ") mod " + right;
    }
    return left + " mod " + right;
  }

  // Fallback: use SMT-LIB2 format
  return SMTParser::dumpSMTLIB2(node);
}

bool Comment::needsBrackets(NodeRef node, const std::string &parent_op) {
  if (!node || !node->isInternal())
    return false;

  using namespace SMTParser;
  NODE_KIND kind = node->getKind();

  if (parent_op == "re.++" && (kind == NODE_KIND::NT_REG_UNION)) {
    return true;
  }

  if (parent_op == "re.*" &&
      (kind == NODE_KIND::NT_REG_CONCAT || kind == NODE_KIND::NT_REG_UNION)) {
    return true;
  }

  if (parent_op == "re.union" && kind == NODE_KIND::NT_REG_CONCAT) {
    return true;
  }

  return false;
}

bool Comment::needsLogicalBrackets(NodeRef node, const std::string &parent_op) {
  if (!node || !node->isInternal())
    return false;

  using namespace SMTParser;
  NODE_KIND kind = node->getKind();

  if (parent_op == "and" && kind == NODE_KIND::NT_OR) {
    return true;
  }

  if (parent_op == "or" && kind == NODE_KIND::NT_AND) {
    return true;
  }

  return false;
}

} // namespace REGSplit
