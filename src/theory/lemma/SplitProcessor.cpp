/**
 * @file SplitProcessor.cpp
 * @brief Implementation of split lemma generation
 */

#include "theory/lemma/SplitProcessor.h"
#include "Context.h"
#include "dag.h"
#include "kind.h"
#include "utils/Logger.h"

namespace REGSplit {

SplitProcessor::SplitProcessor(Context &ctx) : LemmaGenerator(ctx, "Split") {}

bool SplitProcessor::shouldProcess(const AtomResult &result) const {
  NodeRef node = getAtom(result.id);
  return isStrInRe(node);
}

void SplitProcessor::addPendingLemma(NodeRef lemma) {
  if (lemma) {
    pending_lemmas_.push_back(lemma);
    lemma_count_++;
  }
}

// === Safeguard Function Implementations ===

bool SplitProcessor::isOriginalVariable(const std::string &var_name) {
  // Temporary variables have patterns like: x_left_0, x_l1, x_right_2, x_r3
  // Original variables don't contain these patterns
  if (var_name.find("_left_") != std::string::npos ||
      var_name.find("_right_") != std::string::npos ||
      var_name.find("_l") != std::string::npos ||
      var_name.find("_r") != std::string::npos) {
    return false;
  }
  return true;
}

int SplitProcessor::getSplitDepth(const std::string &var_name) {
  auto it = split_depth_.find(var_name);
  if (it == split_depth_.end()) {
    return 0;
  }
  return it->second;
}

void SplitProcessor::incrementSplitDepth(const std::string &var_name) {
  split_depth_[var_name]++;
  LOG_DEBUG("SplitProcessor: Variable '", var_name, "' split depth now ",
            split_depth_[var_name]);
}

bool SplitProcessor::canSplit(const std::string &var_name) {
  // Only allow splitting of original variables
  if (!isOriginalVariable(var_name)) {
    LOG_DEBUG("SplitProcessor: Skipping split - '", var_name,
              "' is a temporary variable");
    return false;
  }

  // Check depth limit
  int depth = getSplitDepth(var_name);
  if (depth >= MAX_SPLIT_DEPTH) {
    LOG_DEBUG("SplitProcessor: Skipping split - '", var_name,
              "' has reached max depth ", MAX_SPLIT_DEPTH);
    return false;
  }

  return true;
}

// Helper to safely check if node is a string variable
static bool isSafeStringVar(NodeRef node) {
  if (!node)
    return false;
  auto sort = node->getSort();
  if (!sort)
    return false;
  return node->isVStr();
}

std::vector<NodeRef>
SplitProcessor::generate(const std::vector<AtomResult> &atom_results) {
  pending_lemmas_.clear();
  lemma_count_ = 0;

  for (const auto &result : atom_results) {
    NodeRef node = getAtom(result.id);
    if (!node || !shouldProcess(result))
      continue;

    processAtom(result.id, node);
  }

  return pending_lemmas_;
}

bool SplitProcessor::processAtom(LitId atom_id, NodeRef node) {
  using namespace SMTParser;

  // Only process str.in_re atoms
  if (node->getKind() != NODE_KIND::NT_STR_IN_REG ||
      node->getChildrenSize() < 2) {
    return false;
  }

  NodeRef lhs = node->getChild(0);
  NodeRef rhs = node->getChild(1);

  // Handle top-level re.union dispatch
  if (rhs->getKind() == NODE_KIND::NT_REG_UNION) {
    return handleUnionDispatch(lhs, rhs);
  }

  // Try edge case: constant prefix/suffix handling
  if (handleConstantPrefix(lhs, rhs)) {
    LOG_DEBUG("SplitProcessor: Handled constant prefix/suffix for atom ",
              atom_id);
    return true;
  }

  // Try edge case: detect conflicts
  if (detectConflict(lhs, rhs)) {
    LOG_DEBUG("SplitProcessor: Detected conflict for atom ", atom_id);
    return true;
  }

  // Try to split the constraint using unique chars
  auto splits = splitConstraint(lhs, rhs);
  if (splits.empty()) {
    return false;
  }

  // Generate lemmas for each split
  for (const auto &[left_constraint, right_constraint] : splits) {
    // Add as lemmas: original => (left AND right)
    addPendingLemma(left_constraint);
    addPendingLemma(right_constraint);
    lemma_count_ += 2;
    LOG_DEBUG("SplitProcessor: Generated split lemma for atom ", atom_id);
  }

  return true;
}

bool SplitProcessor::handleUnionDispatch(NodeRef lhs, NodeRef rhs_union) {
  using namespace SMTParser;

  // For (x in R1 | R2), recursively process each branch
  // and combine results with OR
  bool generated = false;

  for (size_t i = 0; i < rhs_union->getChildrenSize(); ++i) {
    NodeRef branch = rhs_union->getChild(i);
    auto splits = splitConstraint(lhs, branch);

    if (!splits.empty()) {
      for (const auto &[left, right] : splits) {
        addPendingLemma(left);
        addPendingLemma(right);
        lemma_count_ += 2;
        generated = true;
      }
    }
  }

  return generated;
}

std::vector<std::pair<NodeRef, NodeRef>>
SplitProcessor::splitConstraint(NodeRef lhs, NodeRef rhs) {
  std::vector<std::pair<NodeRef, NodeRef>> result;

  using namespace SMTParser;

  // Safeguard: Check if LHS variable(s) can be split
  // Extract variable name from LHS
  std::string var_name;
  if (isSafeStringVar(lhs)) {
    // Single variable
    var_name = lhs->getName();
  } else if (lhs->getKind() == NODE_KIND::NT_STR_CONCAT) {
    // For str.++ expressions, check each child for variables
    // Use first variable found as constraint
    for (size_t i = 0; i < lhs->getChildrenSize(); ++i) {
      NodeRef child = lhs->getChild(i);
      if (isSafeStringVar(child)) {
        var_name = child->getName();
        break;
      }
    }
  }

  // If we found a variable, check if splitting is allowed
  if (!var_name.empty() && !canSplit(var_name)) {
    LOG_DEBUG("SplitProcessor: Split blocked for variable '", var_name, "'");
    return result; // Empty result = no split
  }

  // Find unique characters in LHS
  CharBitSet unique_chars = getUniqueChars(lhs);
  if (unique_chars.none()) {
    return result; // No split possible
  }

  // Try each unique char as split point
  bool split_found = false;
  unique_chars.forEach([&](char c) {
    if (split_found)
      return; // Only need one split point

    // Find position in LHS
    int lhs_idx = getUniqueCharIndex(lhs, c);
    if (lhs_idx < 0)
      return;

    // Find corresponding position in RHS
    auto rhs_idx = getRegexSplitPoint(rhs, c);
    if (!rhs_idx)
      return; // Can't determine unique position in regex

    // Split both sides
    auto [lhs_left, lhs_right] = splitConcat(lhs, lhs_idx);
    auto [rhs_left, rhs_right] = splitConcat(rhs, *rhs_idx);

    if (!lhs_left || !lhs_right || !rhs_left || !rhs_right)
      return;

    // Create new constraints
    NodeRef left_constraint = std::make_shared<DAGNode>(
        nullptr, NODE_KIND::NT_STR_IN_REG, "str.in_re",
        std::vector<NodeRef>{lhs_left, rhs_left});

    NodeRef right_constraint = std::make_shared<DAGNode>(
        nullptr, NODE_KIND::NT_STR_IN_REG, "str.in_re",
        std::vector<NodeRef>{lhs_right, rhs_right});

    result.emplace_back(left_constraint, right_constraint);

    // Increment split depth for this variable to track further splits
    if (!var_name.empty()) {
      incrementSplitDepth(var_name);
    }
    split_found = true;
  });

  return result;
}

// Optimized Parikh Image using stack array
// Returns false if too many chars to count comfortably (overflow protection not
// critical for boolean unique check)
bool SplitProcessor::fillsParikhImage(NodeRef expr, int counts[256]) {
  if (!expr)
    return true;

  using namespace SMTParser;

  // String constant
  if (expr->isCStr()) {
    for (char c : expr->getName()) {
      if (c != '"') { // Skip quotes
        counts[static_cast<unsigned char>(c)]++;
      }
    }
    return true;
  }

  // str.++ - recurse into children
  if (expr->getKind() == NODE_KIND::NT_STR_CONCAT) {
    for (size_t i = 0; i < expr->getChildrenSize(); ++i) {
      if (!fillsParikhImage(expr->getChild(i), counts))
        return false;
    }
    return true;
  }

  return true;
}

CharBitSet SplitProcessor::getUniqueChars(NodeRef lhs) {
  CharBitSet result;

  // Use simple int array optimization instead of map
  int counts[256] = {0};

  if (fillsParikhImage(lhs, counts)) {
    for (int i = 0; i < 256; ++i) {
      if (counts[i] == 1) {
        result.set(static_cast<char>(i));
      }
    }
  }

  return result;
}

int SplitProcessor::getUniqueCharIndex(NodeRef concat_expr, char c) {
  using namespace SMTParser;

  // If it's a str.++ expression
  if (concat_expr->getKind() == NODE_KIND::NT_STR_CONCAT) {
    for (size_t i = 0; i < concat_expr->getChildrenSize(); ++i) {
      NodeRef child = concat_expr->getChild(i);
      if (child->isCStr()) {
        std::string str = child->getName();
        // Remove quotes and check if this is the single char
        for (char ch : str) {
          if (ch != '"' && ch == c) {
            return static_cast<int>(i);
          }
        }
      }
    }
  }

  return -1;
}

std::optional<int> SplitProcessor::getRegexSplitPoint(NodeRef regex, char c) {
  using namespace SMTParser;

  // For re.++ expression, find where char must appear
  if (regex->getKind() != NODE_KIND::NT_REG_CONCAT) {
    // Not a concat, can't split
    return std::nullopt;
  }

  int found_idx = -1;
  int count = 0;

  for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
    NodeRef child = regex->getChild(i);

    // Check if this part is exactly the character (str.to_re "c")
    if (child->getKind() == NODE_KIND::NT_STR_TO_REG &&
        child->getChildrenSize() > 0) {
      NodeRef str_child = child->getChild(0);
      if (str_child->isCStr()) {
        std::string str = str_child->getName();
        // Check if it's exactly this char (with quotes)
        for (char ch : str) {
          if (ch != '"' && ch == c) {
            found_idx = static_cast<int>(i);
            count++;
          }
        }
      }
    }

    // Also check if char appears in other parts (would make split ambiguous)
    if (charAppearsInRegex(child, c) &&
        child->getKind() != NODE_KIND::NT_STR_TO_REG) {
      // Char might appear in Kleene star or other non-fixed position
      count += 2; // Make it > 1 to invalidate
    }
  }

  // Only return if char appears exactly once in a fixed position
  if (count == 1 && found_idx >= 0) {
    return found_idx;
  }

  return std::nullopt;
}

bool SplitProcessor::charAppearsInRegex(NodeRef regex, char c) {
  if (!regex)
    return false;

  using namespace SMTParser;

  // Use RegexInfo's extractChars logic
  if (regex->isCStr()) {
    for (char ch : regex->getName()) {
      if (ch != '"' && ch == c)
        return true;
    }
    return false;
  }

  if (regex->getKind() == NODE_KIND::NT_STR_TO_REG &&
      regex->getChildrenSize() > 0) {
    return charAppearsInRegex(regex->getChild(0), c);
  }

  if (regex->getKind() == NODE_KIND::NT_REG_RANGE &&
      regex->getChildrenSize() >= 2) {
    std::string start_str = regex->getChild(0)->getName();
    std::string end_str = regex->getChild(1)->getName();
    char start = start_str.empty() ? 0 : start_str[0];
    char end = end_str.empty() ? 0 : end_str[0];
    if (start == '"')
      start = start_str.size() > 1 ? start_str[1] : 0;
    if (end == '"')
      end = end_str.size() > 1 ? end_str[1] : 0;
    return c >= start && c <= end;
  }

  // Recurse into children
  for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
    if (charAppearsInRegex(regex->getChild(i), c))
      return true;
  }

  return false;
}

std::pair<NodeRef, NodeRef> SplitProcessor::splitConcat(NodeRef concat,
                                                        int index) {
  using namespace SMTParser;

  NODE_KIND kind = concat->getKind();

  // Handle str.++ for LHS
  if (kind == NODE_KIND::NT_STR_CONCAT) {
    std::vector<NodeRef> left_parts, right_parts;

    for (size_t i = 0; i < concat->getChildrenSize(); ++i) {
      if (static_cast<int>(i) < index) {
        left_parts.push_back(concat->getChild(i));
      } else if (static_cast<int>(i) > index) {
        right_parts.push_back(concat->getChild(i));
      }
      // Skip the split point itself (the unique char)
    }

    NodeRef left = nullptr, right = nullptr;

    if (left_parts.empty()) {
      // Empty string
      left = std::make_shared<DAGNode>("");
    } else if (left_parts.size() == 1) {
      left = left_parts[0];
    } else {
      left = std::make_shared<DAGNode>(SortManager::STR_SORT,
                                       NODE_KIND::NT_STR_CONCAT, "str.++",
                                       left_parts);
    }

    if (right_parts.empty()) {
      right = std::make_shared<DAGNode>("");
    } else if (right_parts.size() == 1) {
      right = right_parts[0];
    } else {
      right = std::make_shared<DAGNode>(SortManager::STR_SORT,
                                        NODE_KIND::NT_STR_CONCAT, "str.++",
                                        right_parts);
    }

    return {left, right};
  }

  // Handle re.++ for RHS
  if (kind == NODE_KIND::NT_REG_CONCAT) {
    std::vector<NodeRef> left_parts, right_parts;

    for (size_t i = 0; i < concat->getChildrenSize(); ++i) {
      if (static_cast<int>(i) < index) {
        left_parts.push_back(concat->getChild(i));
      } else if (static_cast<int>(i) > index) {
        right_parts.push_back(concat->getChild(i));
      }
    }

    NodeRef left = nullptr, right = nullptr;

    auto empty_regex = std::make_shared<DAGNode>(
        SortManager::REG_SORT, NODE_KIND::NT_STR_TO_REG, "str.to_re",
        std::vector<NodeRef>{std::make_shared<DAGNode>("")});

    if (left_parts.empty()) {
      left = empty_regex;
    } else if (left_parts.size() == 1) {
      left = left_parts[0];
    } else {
      left = std::make_shared<DAGNode>(
          SortManager::REG_SORT, NODE_KIND::NT_REG_CONCAT, "re.++", left_parts);
    }

    if (right_parts.empty()) {
      right = empty_regex;
    } else if (right_parts.size() == 1) {
      right = right_parts[0];
    } else {
      right = std::make_shared<DAGNode>(SortManager::REG_SORT,
                                        NODE_KIND::NT_REG_CONCAT, "re.++",
                                        right_parts);
    }

    return {left, right};
  }

  return {nullptr, nullptr};
}

// === Edge Case Implementations ===

bool SplitProcessor::handleConstantPrefix(NodeRef lhs, NodeRef rhs) {
  using namespace SMTParser;

  // Check if LHS is a str.++ with constant at start or end
  if (lhs->getKind() != NODE_KIND::NT_STR_CONCAT ||
      lhs->getChildrenSize() < 2) {
    return false;
  }

  if (rhs->getKind() != NODE_KIND::NT_REG_CONCAT ||
      rhs->getChildrenSize() < 2) {
    return false;
  }

  NodeRef first_child = lhs->getChild(0);
  NodeRef last_child = lhs->getChild(lhs->getChildrenSize() - 1);

  bool has_prefix = first_child->isCStr();
  bool has_suffix = last_child->isCStr();

  if (!has_prefix && !has_suffix) {
    return false; // No constant at start or end
  }

  // Handle prefix case: "abc" ++ x in R
  // Find where "abc" must match in R, then strip and recurse
  if (has_prefix) {
    std::string prefix = first_child->getName();
    // Remove quotes
    std::string clean_prefix;
    for (char c : prefix) {
      if (c != '"')
        clean_prefix += c;
    }

    if (clean_prefix.empty()) {
      // Empty prefix, skip this child and continue
      return false;
    }

    // Check if RHS starts with matching constant
    NodeRef rhs_first = rhs->getChild(0);
    if (rhs_first->getKind() == NODE_KIND::NT_STR_TO_REG &&
        rhs_first->getChildrenSize() > 0) {
      NodeRef rhs_str = rhs_first->getChild(0);
      if (rhs_str->isCStr()) {
        std::string rhs_prefix;
        for (char c : rhs_str->getName()) {
          if (c != '"')
            rhs_prefix += c;
        }

        if (rhs_prefix == clean_prefix) {
          // Prefixes match, can split off prefix
          // Generate: rest_lhs in rest_rhs
          std::vector<NodeRef> rest_lhs_parts;
          for (size_t i = 1; i < lhs->getChildrenSize(); ++i) {
            rest_lhs_parts.push_back(lhs->getChild(i));
          }

          std::vector<NodeRef> rest_rhs_parts;
          for (size_t i = 1; i < rhs->getChildrenSize(); ++i) {
            rest_rhs_parts.push_back(rhs->getChild(i));
          }

          NodeRef new_lhs =
              rest_lhs_parts.size() == 1
                  ? rest_lhs_parts[0]
                  : std::make_shared<DAGNode>(SortManager::STR_SORT,
                                              NODE_KIND::NT_STR_CONCAT,
                                              "str.++", rest_lhs_parts);
          NodeRef new_rhs =
              rest_rhs_parts.size() == 1
                  ? rest_rhs_parts[0]
                  : std::make_shared<DAGNode>(SortManager::REG_SORT,
                                              NODE_KIND::NT_REG_CONCAT, "re.++",
                                              rest_rhs_parts);

          NodeRef simplified = std::make_shared<DAGNode>(
              SortManager::BOOL_SORT, NODE_KIND::NT_STR_IN_REG, "str.in_re",
              std::vector<NodeRef>{new_lhs, new_rhs});

          addPendingLemma(simplified);
          lemma_count_++;
          LOG_DEBUG("SplitProcessor: Stripped prefix '", clean_prefix, "'");
          return true;
        } else if (!rhs_prefix.empty() && rhs_prefix != clean_prefix) {
          // Prefixes don't match - this is a conflict
          return detectConflict(lhs, rhs);
        }
      }
    }
  }

  // Handle suffix case similarly (symmetric to prefix)
  if (has_suffix) {
    std::string suffix = last_child->getName();
    std::string clean_suffix;
    for (char c : suffix) {
      if (c != '"')
        clean_suffix += c;
    }

    if (clean_suffix.empty()) {
      return false;
    }

    // Check if RHS ends with matching constant
    NodeRef rhs_last = rhs->getChild(rhs->getChildrenSize() - 1);
    if (rhs_last->getKind() == NODE_KIND::NT_STR_TO_REG &&
        rhs_last->getChildrenSize() > 0) {
      NodeRef rhs_str = rhs_last->getChild(0);
      if (rhs_str->isCStr()) {
        std::string rhs_suffix;
        for (char c : rhs_str->getName()) {
          if (c != '"')
            rhs_suffix += c;
        }

        if (rhs_suffix == clean_suffix) {
          // Suffixes match, can split off suffix
          std::vector<NodeRef> rest_lhs_parts;
          for (size_t i = 0; i < lhs->getChildrenSize() - 1; ++i) {
            rest_lhs_parts.push_back(lhs->getChild(i));
          }

          std::vector<NodeRef> rest_rhs_parts;
          for (size_t i = 0; i < rhs->getChildrenSize() - 1; ++i) {
            rest_rhs_parts.push_back(rhs->getChild(i));
          }

          NodeRef new_lhs =
              rest_lhs_parts.size() == 1
                  ? rest_lhs_parts[0]
                  : std::make_shared<DAGNode>(SortManager::STR_SORT,
                                              NODE_KIND::NT_STR_CONCAT,
                                              "str.++", rest_lhs_parts);
          NodeRef new_rhs =
              rest_rhs_parts.size() == 1
                  ? rest_rhs_parts[0]
                  : std::make_shared<DAGNode>(SortManager::REG_SORT,
                                              NODE_KIND::NT_REG_CONCAT, "re.++",
                                              rest_rhs_parts);

          NodeRef simplified = std::make_shared<DAGNode>(
              SortManager::BOOL_SORT, NODE_KIND::NT_STR_IN_REG, "str.in_re",
              std::vector<NodeRef>{new_lhs, new_rhs});

          addPendingLemma(simplified);
          lemma_count_++;
          LOG_DEBUG("SplitProcessor: Stripped suffix '", clean_suffix, "'");
          return true;
        }
      }
    }
  }

  return false;
}

bool SplitProcessor::detectConflict(NodeRef lhs, NodeRef rhs) {
  using namespace SMTParser;

  // Detect case where LHS has a constant that cannot appear in RHS
  int counts[256] = {0};
  if (!fillsParikhImage(lhs, counts))
    return false;

  for (int i = 0; i < 256; ++i) {
    if (counts[i] > 0) {
      char c = static_cast<char>(i);
      if (!charAppearsInRegex(rhs, c)) {
        // LHS has char that can't appear in RHS - conflict!
        LOG_DEBUG("SplitProcessor: Conflict detected - char '", c,
                  "' in LHS but not in RHS");

        // Generate false lemma
        auto false_node = std::make_shared<DAGNode>("false");
        ctx_.info().addLemma(false_node, "conflict",
                             "Character mismatch conflict");
        lemma_count_++;
        return true;
      }
    }
  }

  return false;
}

// === Advanced Helper Function Implementations ===

bool SplitProcessor::canBeEmpty(NodeRef regex) {
  if (!regex)
    return true;

  using namespace SMTParser;
  NODE_KIND kind = regex->getKind();

  // str.to_re "" can be empty
  if (kind == NODE_KIND::NT_STR_TO_REG && regex->getChildrenSize() > 0) {
    NodeRef child = regex->getChild(0);
    if (child->isCStr()) {
      std::string str = child->getName();
      // Check if empty (just quotes)
      for (char c : str) {
        if (c != '"')
          return false;
      }
      return true;
    }
    return false;
  }

  // re.* can always be empty
  if (kind == NODE_KIND::NT_REG_STAR) {
    return true;
  }

  // re.+ cannot be empty (needs at least one match)
  if (kind == NODE_KIND::NT_REG_PLUS) {
    return false;
  }

  // re.++ is empty iff all children can be empty
  if (kind == NODE_KIND::NT_REG_CONCAT) {
    for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
      if (!canBeEmpty(regex->getChild(i)))
        return false;
    }
    return true;
  }

  // re.union is empty iff any child can be empty
  if (kind == NODE_KIND::NT_REG_UNION) {
    for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
      if (canBeEmpty(regex->getChild(i)))
        return true;
    }
    return false;
  }

  return false;
}

bool SplitProcessor::isDirectMatch(NodeRef regex, char c) {
  if (!regex)
    return false;

  using namespace SMTParser;

  // Check str.to_re "c"
  if (regex->getKind() == NODE_KIND::NT_STR_TO_REG &&
      regex->getChildrenSize() > 0) {
    NodeRef child = regex->getChild(0);
    if (child->isCStr()) {
      std::string str = child->getName();
      // Should be exactly one char (plus quotes)
      int char_count = 0;
      char found_char = 0;
      for (char ch : str) {
        if (ch != '"') {
          char_count++;
          found_char = ch;
        }
      }
      return char_count == 1 && found_char == c;
    }
  }

  return false;
}

bool SplitProcessor::isMustMatch(NodeRef regex, char c) {
  if (!regex)
    return false;

  using namespace SMTParser;
  NODE_KIND kind = regex->getKind();

  // Direct match
  if (isDirectMatch(regex, c)) {
    return true;
  }

  // String constant containing char
  if (regex->isCStr()) {
    for (char ch : regex->getName()) {
      if (ch != '"' && ch == c)
        return true;
    }
    return false;
  }

  // str.to_re "abc" - check if c in string
  if (kind == NODE_KIND::NT_STR_TO_REG && regex->getChildrenSize() > 0) {
    NodeRef child = regex->getChild(0);
    if (child->isCStr()) {
      for (char ch : child->getName()) {
        if (ch != '"' && ch == c)
          return true;
      }
    }
    return false;
  }

  // re.* and re.+ - char is optional (can match 0 times for *, and there might
  // be other options for +)
  if (kind == NODE_KIND::NT_REG_STAR || kind == NODE_KIND::NT_REG_PLUS) {
    return false;
  }

  // re.union - char must appear in ALL branches
  if (kind == NODE_KIND::NT_REG_UNION) {
    for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
      if (!isMustMatch(regex->getChild(i), c))
        return false;
    }
    return regex->getChildrenSize() > 0;
  }

  // re.++ - char must appear in ANY child
  if (kind == NODE_KIND::NT_REG_CONCAT) {
    for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
      if (isMustMatch(regex->getChild(i), c))
        return true;
    }
    return false;
  }

  return false;
}

std::vector<int> SplitProcessor::findCharIndices(NodeRef regex, char c) {
  std::vector<int> result;
  if (!regex)
    return result;

  using namespace SMTParser;

  if (regex->getKind() != NODE_KIND::NT_REG_CONCAT)
    return result;

  for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
    if (charAppearsInRegex(regex->getChild(i), c)) {
      result.push_back(static_cast<int>(i));
    }
  }

  return result;
}

std::vector<int> SplitProcessor::findMustAppearIndices(NodeRef regex, char c) {
  std::vector<int> indices = findCharIndices(regex, c);
  if (indices.empty())
    return indices;

  // If only one index, that's the must-appear position
  if (indices.size() == 1)
    return indices;

  // Filter to only positions where char MUST appear
  std::vector<int> must_indices;
  for (int idx : indices) {
    NodeRef child = regex->getChild(static_cast<size_t>(idx));
    if (isMustMatch(child, c)) {
      must_indices.push_back(idx);
    }
  }

  return must_indices;
}

NodeRef SplitProcessor::reversePattern(NodeRef expr) {
  if (!expr)
    return nullptr;

  using namespace SMTParser;
  NODE_KIND kind = expr->getKind();

  // String constant - reverse the chars
  if (expr->isCStr()) {
    std::string str = expr->getName();
    std::string reversed;
    bool in_quotes = false;
    std::string inner;
    for (char c : str) {
      if (c == '"') {
        in_quotes = !in_quotes;
        if (!in_quotes) {
          std::reverse(inner.begin(), inner.end());
          reversed = "\"" + inner + "\"";
        }
      } else if (in_quotes) {
        inner += c;
      }
    }
    return std::make_shared<DAGNode>(reversed);
  }

  // str.to_re - reverse the inner string
  if (kind == NODE_KIND::NT_STR_TO_REG && expr->getChildrenSize() > 0) {
    NodeRef reversed_inner = reversePattern(expr->getChild(0));
    return std::make_shared<DAGNode>(nullptr, kind, "str.to_re",
                                     std::vector<NodeRef>{reversed_inner});
  }

  // str.++ or re.++ - reverse order of children and reverse each child
  if (kind == NODE_KIND::NT_STR_CONCAT || kind == NODE_KIND::NT_REG_CONCAT) {
    std::vector<NodeRef> reversed_children;
    for (size_t i = expr->getChildrenSize(); i > 0; --i) {
      reversed_children.push_back(reversePattern(expr->getChild(i - 1)));
    }
    std::string name = kind == NODE_KIND::NT_STR_CONCAT ? "str.++" : "re.++";
    return std::make_shared<DAGNode>(nullptr, kind, name, reversed_children);
  }

  // re.* and re.+ - reverse the body
  if (kind == NODE_KIND::NT_REG_STAR || kind == NODE_KIND::NT_REG_PLUS) {
    NodeRef reversed_body = reversePattern(expr->getChild(0));
    std::string name = kind == NODE_KIND::NT_REG_STAR ? "re.*" : "re.+";
    return std::make_shared<DAGNode>(nullptr, kind, name,
                                     std::vector<NodeRef>{reversed_body});
  }

  // re.union - reverse each branch
  if (kind == NODE_KIND::NT_REG_UNION) {
    std::vector<NodeRef> reversed_children;
    for (size_t i = 0; i < expr->getChildrenSize(); ++i) {
      reversed_children.push_back(reversePattern(expr->getChild(i)));
    }
    return std::make_shared<DAGNode>(nullptr, kind, "re.union",
                                     reversed_children);
  }

  // re.range - keep as is
  if (kind == NODE_KIND::NT_REG_RANGE) {
    return expr;
  }

  // Default: return as-is
  return expr;
}

std::vector<NodeRef> SplitProcessor::removeMatchedConstant(NodeRef lhs,
                                                           NodeRef rhs,
                                                           int constant_idx) {
  std::vector<NodeRef> result;

  using namespace SMTParser;

  if (lhs->getKind() != NODE_KIND::NT_STR_CONCAT ||
      rhs->getKind() != NODE_KIND::NT_REG_CONCAT) {
    return result;
  }

  // Check if parts before constant_idx can all be empty
  for (int i = 0; i < constant_idx; ++i) {
    if (!canBeEmpty(rhs->getChild(static_cast<size_t>(i)))) {
      return result; // Can't remove - prefix not optional
    }
  }

  // Build new LHS (skip first element which is the constant)
  std::vector<NodeRef> new_lhs_parts;
  for (size_t i = 1; i < lhs->getChildrenSize(); ++i) {
    new_lhs_parts.push_back(lhs->getChild(i));
  }

  // Build new RHS (skip up to and including constant_idx)
  std::vector<NodeRef> new_rhs_parts;
  for (size_t i = static_cast<size_t>(constant_idx) + 1;
       i < rhs->getChildrenSize(); ++i) {
    new_rhs_parts.push_back(rhs->getChild(i));
  }

  // Create new constraint
  NodeRef new_lhs = new_lhs_parts.size() == 1
                        ? new_lhs_parts[0]
                        : std::make_shared<DAGNode>(SortManager::STR_SORT,
                                                    NODE_KIND::NT_STR_CONCAT,
                                                    "str.++", new_lhs_parts);

  NodeRef new_rhs =
      new_rhs_parts.empty()
          ? std::make_shared<DAGNode>(
                SortManager::REG_SORT, NODE_KIND::NT_STR_TO_REG, "str.to_re",
                std::vector<NodeRef>{std::make_shared<DAGNode>("")})
          : (new_rhs_parts.size() == 1
                 ? new_rhs_parts[0]
                 : std::make_shared<DAGNode>(SortManager::REG_SORT,
                                             NODE_KIND::NT_REG_CONCAT, "re.++",
                                             new_rhs_parts));

  NodeRef new_constraint = std::make_shared<DAGNode>(
      SortManager::BOOL_SORT, NODE_KIND::NT_STR_IN_REG, "str.in_re",
      std::vector<NodeRef>{new_lhs, new_rhs});

  result.push_back(new_constraint);
  return result;
}

} // namespace REGSplit
