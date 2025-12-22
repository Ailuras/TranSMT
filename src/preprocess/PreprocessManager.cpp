/**
 * @file PreprocessManager.cpp
 * @brief Implementation of DAGNode-based preprocessing workflow
 */

#include "preprocess/PreprocessManager.h"
#include "Context.h"
#include "dag.h"
#include "kind.h"
#include "preprocess/Rewriter.h"
#include "utils/Logger.h"

namespace REGSplit {

PreprocessManager::PreprocessManager(Context &ctx)
    : ctx_(ctx), sat_processor_(std::make_unique<SatProcessor>()) {}

void PreprocessManager::reset() {
  collected_atoms_.clear();
  rewrite_map_.clear();
  is_unsat_ = false;
}

std::vector<AtomResult> PreprocessManager::process() {
  LOG_INFO("=== Preprocessing Phase (DAGNode) ===");

  reset();
  ctx_.info().resetNewFlags();

  // Step 1: Collect theory atoms from all assertions
  collectAtoms();
  LOG_INFO("Collected ", collected_atoms_.size(), " theory atoms");

  // Step 2: Apply rewrites to assertions (if any pending rewrites)
  applyRewrites();

  // Step 3: Convert to Tseitin CNF and run SAT processing
  if (!processCNF()) {
    LOG_INFO("UNSAT detected during CNF processing");
    is_unsat_ = true;
    return {};
  }

  // Step 4: Build AtomResults from collected atoms
  return buildAtomResults();
}

// ============================================================================
// Step 1: Collect theory atoms
// ============================================================================

void PreprocessManager::collectAtoms() {
  auto assertions = ctx_.parser().getAssertions();
  for (const auto &assertion : assertions) {
    collectAtomsFromNode(assertion);
  }
}

void PreprocessManager::collectAtomsFromNode(NodeRef node) {
  if (!node)
    return;

  // If this is a theory atom, collect it
  if (isTheoryAtom(node)) {
    if (collected_atoms_.find(node) == collected_atoms_.end()) {
      collected_atoms_.insert(node);
      // Register with InfoManager as new atom
    }
    return; // Don't recurse into theory atom children
  }

  // Recurse into boolean structure
  for (size_t i = 0; i < node->getChildrenSize(); ++i) {
    collectAtomsFromNode(node->getChild(i));
  }
}

bool PreprocessManager::isTheoryAtom(NodeRef node) const {
  if (!node)
    return false;

  using namespace SMTParser;
  NODE_KIND kind = node->getKind();

  // Theory atoms: str.in_re, =, <, <=, >, >=, str.prefixof, etc.
  switch (kind) {
  case NODE_KIND::NT_STR_IN_REG:
  case NODE_KIND::NT_EQ: // Fixed: was NT_EQUAL
  case NODE_KIND::NT_LT: // Fixed: was NT_LT
  case NODE_KIND::NT_LE: // Fixed: was NT_LE
  case NODE_KIND::NT_GT: // Fixed: was NT_GT
  case NODE_KIND::NT_GE: // Fixed: was NT_GE
  case NODE_KIND::NT_STR_PREFIXOF:
  case NODE_KIND::NT_STR_SUFFIXOF:
  case NODE_KIND::NT_STR_CONTAINS:
    return true;
  default:
    return false;
  }
}

// ============================================================================
// Step 2: Apply rewrites
// ============================================================================

void PreprocessManager::applyRewrites() {
  if (rewrite_map_.empty()) {
    return; // No rewrites to apply
  }

  auto assertions = ctx_.parser().getAssertions();
  std::vector<NodeRef> new_assertions;
  new_assertions.reserve(assertions.size());

  for (const auto &assertion : assertions) {
    NodeRef replaced = ctx_.parser().replaceAtoms(assertion, rewrite_map_);
    new_assertions.push_back(replaced);
  }

  ctx_.parser().setAssertions(new_assertions);
  LOG_INFO("Applied ", rewrite_map_.size(), " rewrites");
  rewrite_map_.clear();
}

// ============================================================================
// Step 3: CNF Processing
// ============================================================================

bool PreprocessManager::processCNF() {
  // Get all assertions
  auto assertions = ctx_.parser().getAssertions();
  if (assertions.empty()) {
    return true; // Empty = trivially SAT
  }

  // Convert to CNF using toCNF which properly initializes cnf_map
  // toCNF takes a vector of assertions and returns an AND of clauses
  NodeRef cnf_formula = ctx_.parser().toCNF(assertions);

  if (!cnf_formula) {
    LOG_INFO("CNF conversion returned null");
    return true;
  }

  // Extract clauses from the CNF formula (which is an AND of OR clauses)
  std::vector<NodeRef> clauses;
  if (cnf_formula->isAnd()) {
    for (size_t i = 0; i < cnf_formula->getChildrenSize(); ++i) {
      clauses.push_back(cnf_formula->getChild(i));
    }
  } else {
    // Single clause
    clauses.push_back(cnf_formula);
  }

  LOG_INFO("Generated ", clauses.size(), " CNF clauses");

  // Load into SAT processor
  sat_processor_->loadFormula(clauses);

  // Process (unit propagation, conflict detection)
  bool consistent = sat_processor_->process();

  return consistent;
}

// ============================================================================
// Step 4: Build AtomResults
// ============================================================================

std::vector<AtomResult> PreprocessManager::buildAtomResults() {
  std::vector<AtomResult> results;
  results.reserve(collected_atoms_.size());

  // Get SAT assignment from processor
  const auto &assignment = sat_processor_->getAssignment();

  // Get CNF mappings from parser

  for (const auto &atom : collected_atoms_) {
    AtomResult result;
    result.atom = atom;
    result.type = AtomType::THEORY_ATOM;
    result.is_new = true; // TODO: Check InfoManager for actual new status

    // Determine SAT status
    // First check if atom itself is in assignment
    auto it = assignment.find(atom);
    if (it != assignment.end()) {
      result.status = it->second ? SatStatus::TRUE : SatStatus::FALSE;
    } else {
      // Check if there's a Tseitin variable for this atom
      NodeRef tseitin_var = ctx_.parser().getCNFBoolVar(atom);
      if (tseitin_var) {
        auto tseitin_it = assignment.find(tseitin_var);
        if (tseitin_it != assignment.end()) {
          result.status =
              tseitin_it->second ? SatStatus::TRUE : SatStatus::FALSE;
        } else {
          result.status = SatStatus::UNKNOWN;
        }
      } else {
        result.status = SatStatus::UNKNOWN;
      }
    }

    results.push_back(result);
  }

  LOG_INFO("Built ", results.size(), " atom results");
  return results;
}

} // namespace REGSplit
