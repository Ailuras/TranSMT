/**
 * @file Rewriter.cpp
 * @brief Implementation of expression rewriting/normalization
 */

#include "preprocess/Rewriter.h"
#include "utils/Logger.h"
#include "dag.h"
#include "kind.h"
#include <vector>

namespace REGSplit {

NodeRef Rewriter::rewrite(NodeRef node) {
  if (!node)
    return node;

  using namespace SMTParser;
  NODE_KIND kind = node->getKind();

  // Regex rewrites
  if (kind == NODE_KIND::NT_STR_IN_REG) {
    return rewriteRegex(node);
  }

  // Arithmetic rewrites
  if (kind == NODE_KIND::NT_EQ || kind == NODE_KIND::NT_LE ||
      kind == NODE_KIND::NT_LT || kind == NODE_KIND::NT_GE ||
      kind == NODE_KIND::NT_GT) {
    return rewriteArith(node);
  }

  return node;
}

NodeRef Rewriter::rewriteRegex(NodeRef node) {
  if (!node)
    return node;

  using namespace SMTParser;
  // For str.in_re, rewrite the regex part (child 1)
  if (node->getKind() != NODE_KIND::NT_STR_IN_REG ||
      node->getChildrenSize() < 2) {
    return node;
  }

  NodeRef var = node->getChild(0);
  NodeRef regex = node->getChild(1);

  // Recursively rewrite regex
  NodeRef rewritten_regex = flattenConcat(regex);
  rewritten_regex = flattenUnion(rewritten_regex);
  rewritten_regex = removeEmptyStrings(rewritten_regex);
  rewritten_regex = mergeKleeneStar(rewritten_regex);

  // If unchanged, return original
  if (rewritten_regex == regex) {
    return node;
  }

  // Create new str.in_re node
  return std::make_shared<DAGNode>(node->getSort(), NODE_KIND::NT_STR_IN_REG,
                                   "str.in_re",
                                   std::vector<NodeRef>{var, rewritten_regex});
}

NodeRef Rewriter::flattenConcat(NodeRef node) {
  if (!node || !node->isInternal())
    return node;

  using namespace SMTParser;
  NODE_KIND kind = node->getKind();

  if (kind != NODE_KIND::NT_REG_CONCAT) {
    // Recursively process children
    if (node->getChildrenSize() > 0) {
      std::vector<NodeRef> new_children;
      bool changed = false;
      for (size_t i = 0; i < node->getChildrenSize(); ++i) {
        NodeRef new_child = flattenConcat(node->getChild(i));
        new_children.push_back(new_child);
        if (new_child != node->getChild(i))
          changed = true;
      }
      if (changed) {
        return std::make_shared<DAGNode>(node->getSort(), kind, node->getName(),
                                         new_children);
      }
    }
    return node;
  }

  // Flatten re.++ (re.++ a b) c → re.++ a b c
  std::vector<NodeRef> flat_children;
  for (size_t i = 0; i < node->getChildrenSize(); ++i) {
    NodeRef child = flattenConcat(node->getChild(i));
    if (child->getKind() == NODE_KIND::NT_REG_CONCAT) {
      // Nested concat, flatten it
      for (size_t j = 0; j < child->getChildrenSize(); ++j) {
        flat_children.push_back(child->getChild(j));
      }
    } else {
      flat_children.push_back(child);
    }
  }

  if (flat_children.size() == 1) {
    return flat_children[0];
  }

  if (flat_children.size() == node->getChildrenSize()) {
    // No change
    return node;
  }

  return std::make_shared<DAGNode>(node->getSort(), NODE_KIND::NT_REG_CONCAT,
                                   "re.++", flat_children);
}

NodeRef Rewriter::flattenUnion(NodeRef node) {
  if (!node || !node->isInternal())
    return node;

  using namespace SMTParser;
  NODE_KIND kind = node->getKind();

  if (kind != NODE_KIND::NT_REG_UNION) {
    // Recursively process children
    if (node->getChildrenSize() > 0) {
      std::vector<NodeRef> new_children;
      bool changed = false;
      for (size_t i = 0; i < node->getChildrenSize(); ++i) {
        NodeRef new_child = flattenUnion(node->getChild(i));
        new_children.push_back(new_child);
        if (new_child != node->getChild(i))
          changed = true;
      }
      if (changed) {
        return std::make_shared<DAGNode>(node->getSort(), kind, node->getName(),
                                         new_children);
      }
    }
    return node;
  }

  // Flatten re.union (re.union a b) c → re.union a b c
  std::vector<NodeRef> flat_children;
  for (size_t i = 0; i < node->getChildrenSize(); ++i) {
    NodeRef child = flattenUnion(node->getChild(i));
    if (child->getKind() == NODE_KIND::NT_REG_UNION) {
      // Nested union, flatten it
      for (size_t j = 0; j < child->getChildrenSize(); ++j) {
        flat_children.push_back(child->getChild(j));
      }
    } else {
      flat_children.push_back(child);
    }
  }

  if (flat_children.size() == 1) {
    return flat_children[0];
  }

  if (flat_children.size() == node->getChildrenSize()) {
    // No change
    return node;
  }

  return std::make_shared<DAGNode>(node->getSort(), NODE_KIND::NT_REG_UNION,
                                   "re.union", flat_children);
}

NodeRef Rewriter::removeEmptyStrings(NodeRef node) {
  if (!node || !node->isInternal())
    return node;

  using namespace SMTParser;
  NODE_KIND kind = node->getKind();

  if (kind == NODE_KIND::NT_REG_CONCAT) {
    // Remove empty strings from concat
    std::vector<NodeRef> filtered;
    for (size_t i = 0; i < node->getChildrenSize(); ++i) {
      NodeRef child = removeEmptyStrings(node->getChild(i));
      if (!isEmptyString(child)) {
        filtered.push_back(child);
      }
    }

    if (filtered.empty()) {
      // All were empty, return str.to_re ""
      return std::make_shared<DAGNode>(
          node->getSort(), NODE_KIND::NT_STR_TO_REG, "str.to_re",
          std::vector<NodeRef>{std::make_shared<DAGNode>("")});
    }

    if (filtered.size() == 1) {
      return filtered[0];
    }

    if (filtered.size() == node->getChildrenSize()) {
      return node; // No change
    }

    return std::make_shared<DAGNode>(node->getSort(), NODE_KIND::NT_REG_CONCAT,
                                     "re.++", filtered);
  }

  // Recursively process children for other operators
  if (node->getChildrenSize() > 0) {
    std::vector<NodeRef> new_children;
    bool changed = false;
    for (size_t i = 0; i < node->getChildrenSize(); ++i) {
      NodeRef new_child = removeEmptyStrings(node->getChild(i));
      new_children.push_back(new_child);
      if (new_child != node->getChild(i))
        changed = true;
    }
    if (changed) {
      return std::make_shared<DAGNode>(node->getSort(), kind, node->getName(),
                                       new_children);
    }
  }

  return node;
}

NodeRef Rewriter::mergeKleeneStar(NodeRef node) {
  if (!node || !node->isInternal())
    return node;

  using namespace SMTParser;
  NODE_KIND kind = node->getKind();

  if (kind == NODE_KIND::NT_REG_CONCAT) {
    // Merge consecutive (re.* a) (re.* a) → (re.* a)
    std::vector<NodeRef> merged;
    for (size_t i = 0; i < node->getChildrenSize(); ++i) {
      NodeRef child = mergeKleeneStar(node->getChild(i));

      if (child->getKind() == NODE_KIND::NT_REG_STAR && !merged.empty() &&
          merged.back()->getKind() == NODE_KIND::NT_REG_STAR) {
        // Check if they have the same body by pointer comparison
        // Using pointer comparison since toString() only returns type name
        if (merged.back()->getChild(0) == child->getChild(0)) {
          // Same Kleene star body (same pointer), skip adding duplicate
          continue;
        }
      }
      merged.push_back(child);
    }

    if (merged.size() == 1) {
      return merged[0];
    }

    if (merged.size() == node->getChildrenSize()) {
      return node; // No change
    }

    return std::make_shared<DAGNode>(node->getSort(), NODE_KIND::NT_REG_CONCAT,
                                     "re.++", merged);
  }

  // Recursively process children
  if (node->getChildrenSize() > 0) {
    std::vector<NodeRef> new_children;
    bool changed = false;
    for (size_t i = 0; i < node->getChildrenSize(); ++i) {
      NodeRef new_child = mergeKleeneStar(node->getChild(i));
      new_children.push_back(new_child);
      if (new_child != node->getChild(i))
        changed = true;
    }
    if (changed) {
      return std::make_shared<DAGNode>(node->getSort(), kind, node->getName(),
                                       new_children);
    }
  }

  return node;
}

NodeRef Rewriter::rewriteArith(NodeRef node) {
  // For now, keep arithmetic as-is
  // Future: implement normalization like x + 3 <= 5 → x <= 2
  return node;
}

NodeRef Rewriter::normalizeInequality(NodeRef node) {
  // TODO: Implement arithmetic normalization
  return node;
}

bool Rewriter::isEmptyString(NodeRef node) {
  if (!node)
    return false;

  using namespace SMTParser;

  // Check for str.to_re ""
  if (node->getKind() == NODE_KIND::NT_STR_TO_REG &&
      node->getChildrenSize() > 0) {
    NodeRef child = node->getChild(0);
    return child->isCStr() && child->getName().empty();
  }

  // Check for direct empty string
  if (node->isCStr() && node->getName().empty()) {
    return true;
  }

  return false;
}

bool Rewriter::isRegexOp(NodeRef node) {
  if (!node)
    return false;

  using namespace SMTParser;
  NODE_KIND kind = node->getKind();

  return kind == NODE_KIND::NT_STR_IN_REG || kind == NODE_KIND::NT_REG_CONCAT ||
         kind == NODE_KIND::NT_REG_UNION || kind == NODE_KIND::NT_REG_STAR ||
         kind == NODE_KIND::NT_REG_PLUS || kind == NODE_KIND::NT_REG_RANGE ||
         kind == NODE_KIND::NT_STR_TO_REG;
}

bool Rewriter::isArithOp(NodeRef node) {
  if (!node)
    return false;

  using namespace SMTParser;
  NODE_KIND kind = node->getKind();

  return kind == NODE_KIND::NT_ADD || kind == NODE_KIND::NT_SUB ||
         kind == NODE_KIND::NT_MUL || kind == NODE_KIND::NT_DIV_INT ||
         kind == NODE_KIND::NT_MOD;
}

} // namespace REGSplit
