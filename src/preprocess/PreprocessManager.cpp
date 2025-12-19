/**
 * @file PreprocessManager.cpp
 * @brief Implementation of PreprocessManager (refactored for AtomRecord)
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
  collected_atom_ids_.clear();
  rewrite_map_.clear();
  is_unsat_ = false;
}

std::vector<AtomResult> PreprocessManager::process() {
  LOG_INFO("=== Preprocessing Phase ===");

  // Clear previous state
  reset();

  // Reset is_new flags for all atoms at iteration start
  ctx_.info().resetNewFlags();

  // Step 1: Collect atoms with rewrite-on-collect
  collectAtomsWithRewrite();

  // Step 1.5: Apply rewrite replacements to assertions
  applyRewrites();

  LOG_INFO("Collected ", collected_atom_ids_.size(), " new atoms (",
           ctx_.info().getAtomCount(), " total, ", rewrite_map_.size(),
           " rewritten)");

  // Step 2: Build CNF formula
  auto cnf_clauses = buildCnfFormula();
  LOG_INFO("Generated ", cnf_clauses.size(), " CNF clauses");

  // Step 3: SAT processing
  sat_processor_->loadFormula(cnf_clauses);
  bool consistent = sat_processor_->process();

  if (!consistent) {
    LOG_INFO("UNSAT detected during preprocessing");
    is_unsat_ = true;
    return {};
  }

  // Step 4: Rebuild assertions
  rebuildAssertions();

  // Step 5: Build atom results with SAT status
  return buildAtomResults();
}

void PreprocessManager::collectAtomsWithRewrite() {
  // Get all assertions from parser
  auto assertions = ctx_.parser().getAssertions();

  // Traverse and collect all atoms (rewrite-on-collect)
  for (const auto &assertion : assertions) {
    collectAtomsFromNode(assertion);
  }
}

// Helper function to recursively collect atoms with rewrite-on-collect
void PreprocessManager::collectAtomsFromNode(NodeRef node) {
  if (!node)
    return;

  using namespace SMTParser;
  NODE_KIND kind = node->getKind();

  // Check if this is a boolean operator
  if (kind == NODE_KIND::NT_AND || kind == NODE_KIND::NT_OR ||
      kind == NODE_KIND::NT_IMPLIES) {
    // Recurse into children
    for (size_t i = 0; i < node->getChildrenSize(); ++i) {
      collectAtomsFromNode(node->getChild(i));
    }
    return;
  }

  // Handle NOT: recurse into child
  if (kind == NODE_KIND::NT_NOT) {
    collectAtomsFromNode(node->getChild(0));
    return;
  }

  // Handle constants
  if (kind == NODE_KIND::NT_CONST_TRUE || kind == NODE_KIND::NT_CONST_FALSE) {
    return;
  }

  // This is an atom - collect and potentially rewrite
  NodeRef original = node;
  NodeRef rewritten = Rewriter::rewrite(node);

  // If rewrite changed the node, record the mapping
  if (rewritten != original) {
    rewrite_map_[original] = rewritten;
  }

  // Register the rewritten version
  auto [id, is_new] = ctx_.info().registerOrGetAtom(rewritten);

  // Track this atom ID for current iteration
  if (is_new) {
    collected_atom_ids_.push_back(id);
  }
}

void PreprocessManager::applyRewrites() {
  if (rewrite_map_.empty()) {
    return;
  }

  LOG_DEBUG("Applying ", rewrite_map_.size(), " rewrite replacements");

  // Get current assertions
  auto assertions = ctx_.parser().getAssertions();
  std::vector<NodeRef> new_assertions;
  new_assertions.reserve(assertions.size());

  // Apply rewrites to each assertion
  for (const auto &assertion : assertions) {
    NodeRef replaced = ctx_.parser().replaceAtoms(assertion, rewrite_map_);
    new_assertions.push_back(replaced);
  }

  // Update parser with rewritten assertions
  ctx_.parser().setAssertions(new_assertions);
}

std::vector<Clause> PreprocessManager::buildCnfFormula() {
  std::vector<Clause> all_clauses;

  // Get all assertions from parser
  auto assertions = ctx_.parser().getAssertions();

  // Convert each assertion to CNF
  for (const auto &assertion : assertions) {
    convertToCNF(assertion, all_clauses);
  }

  return all_clauses;
}

void PreprocessManager::convertToCNF(NodeRef node,
                                     std::vector<Clause> &out_clauses) {
  if (!node)
    return;

  using namespace SMTParser;
  NODE_KIND kind = node->getKind();

  // Constants
  if (kind == NODE_KIND::NT_CONST_TRUE) {
    return; // Tautology - skip
  }
  if (kind == NODE_KIND::NT_CONST_FALSE) {
    out_clauses.push_back(Clause{}); // Empty clause = UNSAT
    return;
  }

  // Conjunction (AND)
  if (kind == NODE_KIND::NT_AND) {
    for (size_t i = 0; i < node->getChildrenSize(); ++i) {
      convertToCNF(node->getChild(i), out_clauses);
    }
    return;
  }

  // Disjunction (OR)
  if (kind == NODE_KIND::NT_OR) {
    // Only convert if all children are literals or negations
    bool all_literals = true;
    for (size_t i = 0; i < node->getChildrenSize(); ++i) {
      auto child = node->getChild(i);
      if (!child->isLeaf() && child->getKind() != NODE_KIND::NT_NOT) {
        all_literals = false;
        break;
      }
    }

    if (all_literals) {
      Clause c;
      for (auto &child : node->getChildren()) {
        // Extract literal
        if (child->getKind() == NODE_KIND::NT_NOT) {
          NodeRef atom = child->getChildren()[0];
          NodeRef rewritten = Rewriter::rewrite(atom);
          auto [id, _] = ctx_.info().registerOrGetAtom(rewritten);
          c.push_back(-id);
        } else {
          NodeRef rewritten = Rewriter::rewrite(child);
          auto [id, _] = ctx_.info().registerOrGetAtom(rewritten);
          c.push_back(id);
        }
      }
      out_clauses.push_back(c);
      return;
    } else {
      // Complex OR - would need distribution or Tseitin
      // For now, treat as warning and fall through
      LOG_WARN(
          "Complex OR structure encountered, may not fully convert to CNF");
    }
  }

  // Fallback: Treat as Unit Clause (Atom)
  Clause unit;

  // Handle negated atom case
  if (kind == NODE_KIND::NT_NOT) {
    NodeRef atom = node->getChildren()[0];
    NodeRef rewritten = Rewriter::rewrite(atom);
    auto [id, _] = ctx_.info().registerOrGetAtom(rewritten);
    unit.push_back(-id);
  } else {
    NodeRef rewritten = Rewriter::rewrite(node);
    auto [id, _] = ctx_.info().registerOrGetAtom(rewritten);
    unit.push_back(id);
  }
  out_clauses.push_back(unit);
}

bool PreprocessManager::isBoolOperator(int kind) {
  using namespace SMTParser;
  return kind == static_cast<int>(NODE_KIND::NT_AND) ||
         kind == static_cast<int>(NODE_KIND::NT_OR) ||
         kind == static_cast<int>(NODE_KIND::NT_NOT) ||
         kind == static_cast<int>(NODE_KIND::NT_IMPLIES);
}

void PreprocessManager::rebuildAssertions() {
  // Get simplified clauses from SAT processor
  auto simplified_clauses = sat_processor_->getClauses();

  if (simplified_clauses.empty()) {
    // No clauses - formula is trivially SAT
    ctx_.parser().replaceAssertions(ctx_.parser().mkTrue());
    return;
  }

  // Convert clauses back to DAG nodes
  std::vector<NodeRef> clause_nodes;
  for (const auto &clause : simplified_clauses) {
    if (clause.empty()) {
      // Empty clause = UNSAT
      ctx_.parser().replaceAssertions(ctx_.parser().mkFalse());
      return;
    }

    std::vector<NodeRef> literals;
    for (LitId lit : clause) {
      LitId atom_id = (lit > 0) ? lit : -lit;
      NodeRef atom = ctx_.info().getAtom(atom_id);

      if (!atom) {
        LOG_WARN("Atom ID ", atom_id, " not found in InfoManager");
        continue;
      }

      if (lit < 0) {
        literals.push_back(ctx_.parser().mkNot(atom));
      } else {
        literals.push_back(atom);
      }
    }

    if (literals.size() == 1) {
      clause_nodes.push_back(literals[0]);
    } else {
      clause_nodes.push_back(ctx_.parser().mkOr(literals));
    }
  }

  // Build final AND node
  NodeRef final_formula;
  if (clause_nodes.size() == 1) {
    final_formula = clause_nodes[0];
  } else {
    final_formula = ctx_.parser().mkAnd(clause_nodes);
  }

  ctx_.parser().replaceAssertions(final_formula);
  LOG_INFO("Rebuilt assertions with ", clause_nodes.size(), " clauses");
}

std::vector<AtomResult> PreprocessManager::buildAtomResults() {
  std::vector<AtomResult> results;

  // Get SAT assignment
  auto assignment = sat_processor_->getAssignment();

  // Iterate through all atoms in InfoManager
  size_t atom_count = ctx_.info().getAtomCount();
  for (size_t i = 1; i < atom_count; ++i) { // Start from 1 (ID 0 is reserved)
    LitId atom_id = static_cast<LitId>(i);
    const auto &record = ctx_.info().getAtomRecord(atom_id);

    // Skip if this is an empty/invalid record
    if (!record.node) {
      continue;
    }

    AtomResult result;
    result.id = atom_id;
    result.is_new = record.is_new;

    // Determine SAT status from assignment
    auto it = assignment.find(atom_id);
    if (it != assignment.end()) {
      result.status = it->second ? SatStatus::TRUE : SatStatus::FALSE;
    } else {
      result.status = SatStatus::UNKNOWN;
    }

    results.push_back(result);
  }

  LOG_INFO("Built ", results.size(), " atom results");
  return results;
}

} // namespace REGSplit
