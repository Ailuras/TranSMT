/**
 * @file SubsumptionProcessor.cpp
 * @brief Implementation of regex subsumption detection
 */

#include "lemma/SubsumptionProcessor.h"
#include "Context.h"
#include "utils/Logger.h"
#include "dag.h"
#include "kind.h"
#include <map>

namespace REGSplit {

SubsumptionProcessor::SubsumptionProcessor(Context &ctx) : ctx_(ctx) {}

size_t
SubsumptionProcessor::generateLemmas(const std::vector<LitId> &true_atoms) {
  LOG_DEBUG("SubsumptionProcessor::generateLemmas START");
  lemmas_generated_ = 0;

  // Cache for character sets to avoid re-traversal
  // Map Regex Node Pointer -> CharBitSet
  // Using node pointer valid here since DAG nodes are shared pointers
  std::map<NodeRef, CharBitSet> char_cache;

  auto getCachedChars = [&](NodeRef regex) -> CharBitSet {
    // For re.*(A), we want chars of A.
    // If regex is the * node, get child 0 first.
    using namespace SMTParser;
    NodeRef target = regex;
    if (regex->getKind() == NODE_KIND::NT_REG_STAR &&
        regex->getChildrenSize() > 0) {
      target = regex->getChild(0);
    }

    auto it = char_cache.find(target);
    if (it != char_cache.end()) {
      return it->second;
    }
    CharBitSet chars = InfoManager::extractChars(target);
    char_cache[target] = chars;
    return chars;
  };

  // Collect all atoms that are Kleene star over union
  std::vector<std::pair<LitId, NodeRef>> kleene_atoms;

  LOG_DEBUG("SubsumptionProcessor: Checking ", true_atoms.size(), " atoms");
  for (LitId atom_id : true_atoms) {
    NodeRef node = ctx_.info().getAtom(atom_id);
    if (!node) {
      continue;
    }

    using namespace SMTParser;
    if (node->getKind() != NODE_KIND::NT_STR_IN_REG ||
        node->getChildrenSize() < 2) {
      continue;
    }

    NodeRef rhs = node->getChild(1);
    // Optimized check using simple kind check
    if (isUnionKleeneStar(rhs)) {
      kleene_atoms.emplace_back(atom_id, rhs);
    }
  }

  LOG_DEBUG("SubsumptionProcessor: Found ", kleene_atoms.size(),
            " Kleene atoms");

  // Check pairwise containment
  // Optimize: Pre-compute bitsets for all candidates
  std::vector<CharBitSet> atom_char_sets;
  atom_char_sets.reserve(kleene_atoms.size());
  for (const auto &pair : kleene_atoms) {
    atom_char_sets.push_back(getCachedChars(pair.second));
  }

  for (size_t i = 0; i < kleene_atoms.size(); ++i) {
    for (size_t j = i + 1; j < kleene_atoms.size(); ++j) {

      const auto &chars1 = atom_char_sets[i];
      const auto &chars2 = atom_char_sets[j];

      // Quick subset check using bitwise operations
      bool subs1 = chars1.isSubsetOf(chars2);
      bool subs2 = chars2.isSubsetOf(chars1);

      if (subs1 && subs2) {
        // Equal sets, no strict containment implies duplication not necessarily
        // subsumption
        continue;
      }

      if (subs1) {
        // chars1 subset chars2 -> regex1 subset regex2
        // Implication: atom1 -> atom2
        // Lemma: not atom1 or atom2
        generateSubsumptionLemma(kleene_atoms[i].first, kleene_atoms[j].first);
      } else if (subs2) {
        // chars2 subset chars1 -> regex2 subset regex1
        // Implication: atom2 -> atom1
        generateSubsumptionLemma(kleene_atoms[j].first, kleene_atoms[i].first);
      }
    }
  }

  if (lemmas_generated_ > 0) {
    LOG_INFO("SubsumptionProcessor: Generated ", lemmas_generated_,
             " subsumption lemmas");
  }

  LOG_DEBUG("SubsumptionProcessor::generateLemmas END");
  return lemmas_generated_;
}

void SubsumptionProcessor::generateSubsumptionLemma(LitId smaller_id,
                                                    LitId larger_id) {
  using namespace SMTParser;

  NodeRef smaller_lit = ctx_.info().getAtom(smaller_id);
  NodeRef larger_lit = ctx_.info().getAtom(larger_id);

  if (smaller_lit && larger_lit) {
    auto bool_sort = smaller_lit->getSort();
    NodeRef not_smaller = std::make_shared<DAGNode>(
        bool_sort, NODE_KIND::NT_NOT, "not", std::vector<NodeRef>{smaller_lit});

    NodeRef implication = std::make_shared<DAGNode>(
        bool_sort, NODE_KIND::NT_OR, "or",
        std::vector<NodeRef>{not_smaller, larger_lit});

    ctx_.info().addLemma(implication, "subsumption", "Kleene star containment");
    lemmas_generated_++;
  }
}

// Helper to safely check if node is a string constant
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

  // Only accept re.union or str.to_re (degenerate case)
  // Do NOT accept re.range, re.++, etc. as they use different semantics
  if (inner->getKind() == NODE_KIND::NT_REG_UNION) {
    return true;
  }

  // Also accept single str.to_re inside star (degenerate case)
  if (inner->getKind() == NODE_KIND::NT_STR_TO_REG) {
    return true;
  }

  return false;
}

// Removed legacy getUnionChars and checkContainment as they are replaced by
// CharBitSet logic

} // namespace REGSplit
