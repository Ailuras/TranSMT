/**
 * @file SubsumptionProcessor.cpp
 * @brief Implementation of regex subsumption detection
 */

#include "theory/SubsumptionProcessor.h"
#include "InfoManager.h"
#include "common/Logger.h"
#include "dag.h"
#include "kind.h"

namespace REGSplit {

SubsumptionProcessor::SubsumptionProcessor(InfoManager &info) : info_(info) {}

size_t
SubsumptionProcessor::generateLemmas(const std::vector<LitId> &true_atoms) {
  lemmas_generated_ = 0;

  // Collect all atoms that are Kleene star over union
  std::vector<std::pair<LitId, NodeRef>> kleene_atoms;

  for (LitId atom_id : true_atoms) {
    NodeRef node = info_.getAtom(atom_id);
    if (!node)
      continue;

    using namespace SMTParser;
    if (node->getKind() != NODE_KIND::NT_STR_IN_REG ||
        node->getChildrenSize() < 2) {
      continue;
    }

    NodeRef rhs = node->getChild(1);
    if (isUnionKleeneStar(rhs)) {
      kleene_atoms.emplace_back(atom_id, rhs);
    }
  }

  // Check pairwise containment
  for (size_t i = 0; i < kleene_atoms.size(); ++i) {
    for (size_t j = i + 1; j < kleene_atoms.size(); ++j) {
      auto [contained, direction] =
          checkContainment(kleene_atoms[i].second, kleene_atoms[j].second);

      if (contained) {
        LitId smaller_id, larger_id;
        if (direction) {
          // kleene_atoms[i] ⊆ kleene_atoms[j]
          smaller_id = kleene_atoms[i].first;
          larger_id = kleene_atoms[j].first;
        } else {
          // kleene_atoms[j] ⊆ kleene_atoms[i]
          smaller_id = kleene_atoms[j].first;
          larger_id = kleene_atoms[i].first;
        }

        // Generate implication: if x in R_smaller, then x in R_larger
        // As clause: ¬(x in R_smaller) ∨ (x in R_larger)
        using namespace SMTParser;
        NodeRef smaller_lit = info_.getAtom(smaller_id);
        NodeRef larger_lit = info_.getAtom(larger_id);

        if (smaller_lit && larger_lit) {
          // Create: (or (not smaller_lit) larger_lit)
          NodeRef not_smaller =
              std::make_shared<DAGNode>(nullptr, NODE_KIND::NT_NOT, "not",
                                        std::vector<NodeRef>{smaller_lit});

          NodeRef implication = std::make_shared<DAGNode>(
              nullptr, NODE_KIND::NT_OR, "or",
              std::vector<NodeRef>{not_smaller, larger_lit});

          info_.addLemma(implication, "subsumption", "Kleene star containment");
          lemmas_generated_++;

          LOG_DEBUG(
              "SubsumptionProcessor: Generated subsumption lemma for atoms ",
              smaller_id, " -> ", larger_id);
        }
      }
    }
  }

  if (lemmas_generated_ > 0) {
    LOG_INFO("SubsumptionProcessor: Generated ", lemmas_generated_,
             " subsumption lemmas");
  }

  return lemmas_generated_;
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

bool SubsumptionProcessor::isUnionKleeneStar(NodeRef regex) {
  if (!regex)
    return false;

  using namespace SMTParser;

  // Check for re.* pattern
  if (regex->getKind() != NODE_KIND::NT_REG_STAR)
    return false;

  if (regex->getChildrenSize() < 1)
    return false;

  NodeRef inner = regex->getChild(0);

  // Check if inner is re.union
  if (inner->getKind() == NODE_KIND::NT_REG_UNION) {
    return true;
  }

  // Also accept single str.to_re inside star (degenerate case)
  if (inner->getKind() == NODE_KIND::NT_STR_TO_REG) {
    return true;
  }

  return false;
}

std::set<char> SubsumptionProcessor::getUnionChars(NodeRef regex) {
  std::set<char> result;

  if (!regex)
    return result;

  using namespace SMTParser;

  // For re.* pattern, get inner
  if (regex->getKind() == NODE_KIND::NT_REG_STAR &&
      regex->getChildrenSize() > 0) {
    regex = regex->getChild(0);
  }

  // For re.union, collect chars from each branch
  if (regex->getKind() == NODE_KIND::NT_REG_UNION) {
    for (size_t i = 0; i < regex->getChildrenSize(); ++i) {
      NodeRef child = regex->getChild(i);

      // Expect str.to_re "c" pattern
      if (child->getKind() == NODE_KIND::NT_STR_TO_REG &&
          child->getChildrenSize() > 0) {
        NodeRef str_child = child->getChild(0);
        if (isSafeStringConstant(str_child)) {
          for (char c : str_child->getName()) {
            if (c != '"') {
              result.insert(c);
            }
          }
        }
      }
    }
    return result;
  }

  // For single str.to_re
  if (regex->getKind() == NODE_KIND::NT_STR_TO_REG &&
      regex->getChildrenSize() > 0) {
    NodeRef str_child = regex->getChild(0);
    if (isSafeStringConstant(str_child)) {
      for (char c : str_child->getName()) {
        if (c != '"') {
          result.insert(c);
        }
      }
    }
    return result;
  }

  return result;
}

std::pair<bool, bool> SubsumptionProcessor::checkContainment(NodeRef regex1,
                                                             NodeRef regex2) {

  std::set<char> chars1 = getUnionChars(regex1);
  std::set<char> chars2 = getUnionChars(regex2);

  if (chars1.empty() || chars2.empty()) {
    return {false, false};
  }

  // Check if chars1 ⊆ chars2
  bool chars1_subset_of_chars2 = true;
  for (char c : chars1) {
    if (chars2.find(c) == chars2.end()) {
      chars1_subset_of_chars2 = false;
      break;
    }
  }

  // Check if chars2 ⊆ chars1
  bool chars2_subset_of_chars1 = true;
  for (char c : chars2) {
    if (chars1.find(c) == chars1.end()) {
      chars2_subset_of_chars1 = false;
      break;
    }
  }

  // If sets are equal, no strict containment
  if (chars1_subset_of_chars2 && chars2_subset_of_chars1) {
    return {false, false};
  }

  // If chars1 ⊂ chars2 (strictly), then regex1* ⊆ regex2*
  if (chars1_subset_of_chars2 && !chars2_subset_of_chars1) {
    return {true, true}; // regex1 ⊆ regex2
  }

  // If chars2 ⊂ chars1 (strictly), then regex2* ⊆ regex1*
  if (chars2_subset_of_chars1 && !chars1_subset_of_chars2) {
    return {true, false}; // regex2 ⊆ regex1
  }

  return {false, false};
}

} // namespace REGSplit
