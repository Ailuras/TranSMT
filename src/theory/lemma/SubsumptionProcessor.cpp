/**
 * @file SubsumptionProcessor.cpp
 * @brief Implementation of regex subsumption detection
 */

#include "theory/lemma/SubsumptionProcessor.h"
#include "Context.h"
#include "core/InfoManager.h"
#include "dag.h"
#include "kind.h"
#include "utils/Logger.h"
#include <map>

namespace REGSplit {

SubsumptionProcessor::SubsumptionProcessor(Context &ctx)
    : LemmaGenerator(ctx, "Subsumption") {}

bool SubsumptionProcessor::shouldProcess(const AtomResult &result) const {
  NodeRef node = getAtom(result.id);
  return isStrInRe(node);
}

std::vector<NodeRef>
SubsumptionProcessor::generate(const std::vector<AtomResult> &atom_results) {
  std::vector<NodeRef> lemmas;
  lemma_count_ = 0;

  // Cache for character sets to avoid re-traversal
  std::map<NodeRef, CharBitSet> char_cache;

  auto getCachedChars = [&](NodeRef regex) -> CharBitSet {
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

  for (const auto &result : atom_results) {
    NodeRef node = getAtom(result.id);
    if (!node) {
      continue;
    }

    using namespace SMTParser;
    if (node->getKind() != NODE_KIND::NT_STR_IN_REG ||
        node->getChildrenSize() < 2) {
      continue;
    }

    NodeRef rhs = node->getChild(1);
    if (isUnionKleeneStar(rhs)) {
      kleene_atoms.emplace_back(result.id, rhs);
    }
  }

  // Pre-compute bitsets for all candidates
  std::vector<CharBitSet> atom_char_sets;
  atom_char_sets.reserve(kleene_atoms.size());
  for (const auto &pair : kleene_atoms) {
    atom_char_sets.push_back(getCachedChars(pair.second));
  }

  // Check pairwise containment
  for (size_t i = 0; i < kleene_atoms.size(); ++i) {
    for (size_t j = i + 1; j < kleene_atoms.size(); ++j) {

      const auto &chars1 = atom_char_sets[i];
      const auto &chars2 = atom_char_sets[j];

      bool subs1 = chars1.isSubsetOf(chars2);
      bool subs2 = chars2.isSubsetOf(chars1);

      if (subs1 && subs2) {
        continue; // Equal sets
      }

      if (subs1) {
        // chars1 ⊆ chars2 → atom1 → atom2
        // Lemma: ¬atom1 ∨ atom2 (using mkImplication)
        NodeRef lemma =
            mkImplication(kleene_atoms[i].first, kleene_atoms[j].first);
        if (lemma) {
          lemmas.push_back(lemma);
          lemma_count_++;
        }
      } else if (subs2) {
        // chars2 ⊆ chars1 → atom2 → atom1
        NodeRef lemma =
            mkImplication(kleene_atoms[j].first, kleene_atoms[i].first);
        if (lemma) {
          lemmas.push_back(lemma);
          lemma_count_++;
        }
      }
    }
  }

  return lemmas;
}

bool SubsumptionProcessor::isUnionKleeneStar(NodeRef regex) {
  if (!regex)
    return false;

  using namespace SMTParser;

  if (regex->getKind() != NODE_KIND::NT_REG_STAR)
    return false;

  if (regex->getChildrenSize() < 1)
    return false;

  NodeRef inner = regex->getChild(0);

  if (inner->getKind() == NODE_KIND::NT_REG_UNION) {
    return true;
  }

  if (inner->getKind() == NODE_KIND::NT_STR_TO_REG) {
    return true;
  }

  return false;
}

} // namespace REGSplit
