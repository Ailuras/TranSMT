/**
 * @file PreprocessManager.cpp
 * @brief Implementation of incremental three-phase preprocessing
 */

#include "preprocess/PreprocessManager.h"
#include "Context.h"
#include "preprocess/Rewriter.h"
#include "utils/Logger.h"
#include "dag.h"
#include "kind.h"
#include "utils/ParserWrapper.h"

namespace REGSplit {

PreprocessManager::PreprocessManager(Context &ctx)
    : ctx_(ctx), sat_processor_(std::make_unique<SatProcessor>()) {}

// =============================================================================
// Initialization
// =============================================================================

void PreprocessManager::initialize() {
  if (is_initialized_) {
    return;
  }

  LOG_INFO("Initializing preprocessing...");

  // Push all original assertions to lemma queue
  auto assertions = ctx_.parser().getAssertions();
  for (const auto &assertion : assertions) {
    ctx_.pushLemma(assertion);
  }

  LOG_INFO("Pushed ", assertions.size(), " assertions to lemma queue");
  is_initialized_ = true;
}

// =============================================================================
// Main Process Loop
// =============================================================================

std::vector<AtomInfo> PreprocessManager::process() {
  LOG_INFO("=== Preprocessing Phase ===");

  // Ensure initialized
  if (!is_initialized_) {
    initialize();
  }

  ctx_.nextIteration();
  ctx_.resetNewFlags();

  // Phase 1: Lemma Processing
  size_t lemmas_processed = processLemmas();
  LOG_INFO("Phase 1: Processed ", lemmas_processed, " lemmas");

  // Phase 2: Atom Processing
  // 2a: Rewrite new atoms (normalization)
  rewriteNewAtoms();

  // 2b: Apply simplifications from queue
  size_t simplifications_processed = processSimplifications();
  LOG_INFO("Phase 2: Processed ", simplifications_processed,
           " simplifications");

  // 2c: Deduplication
  deduplicateAtoms();

  // Phase 3: Framework Processing (SAT)
  if (!processSat()) {
    LOG_INFO("UNSAT detected in SAT processing");
    is_unsat_ = true;
    return {};
  }

  // Update statuses from SAT
  updateStatusFromSat();

  // Build and return AtomInfos
  return ctx_.getAtomInfos();
}

bool PreprocessManager::queuesEmpty() const {
  return ctx_.isLemmaQueueEmpty() && ctx_.isSimplifyQueueEmpty();
}

// =============================================================================
// Phase 1: Lemma Processing
// =============================================================================

size_t PreprocessManager::processLemmas() {
  size_t count = 0;

  while (!ctx_.isLemmaQueueEmpty()) {
    NodeRef lemma = ctx_.popLemma();
    if (lemma) {
      processOneLemma(lemma);
      ++count;
    }
  }

  return count;
}

void PreprocessManager::processOneLemma(NodeRef lemma) {
  if (!lemma)
    return;

  // Convert to CNF
  NodeRef cnf = ctx_.parser().toCNF(lemma);
  if (!cnf) {
    LOG_WARN("toCNF returned null for lemma");
    return;
  }

  // Extract clauses from CNF (AND of clauses)
  std::vector<NodeRef> clauses;
  if (cnf->isAnd()) {
    for (size_t i = 0; i < cnf->getChildrenSize(); ++i) {
      clauses.push_back(cnf->getChild(i));
    }
  } else if (cnf->isTrue()) {
    // Trivially true, no clauses to add
    return;
  } else if (cnf->isFalse()) {
    // UNSAT
    is_unsat_ = true;
    return;
  } else {
    // Single clause
    clauses.push_back(cnf);
  }

  // Add clauses to InfoManager
  ctx_.addSatClauses(clauses);

  // Sync bool vars from parser's CNF maps
  syncBoolVarsFromParser();

  LOG_DEBUG("Lemma converted to ", clauses.size(), " clauses");
}

void PreprocessManager::syncBoolVarsFromParser() {
  // Get current CNF atom map from parser
  const auto &cnf_map = ctx_.parser().getCNFAtomMap();

  for (const auto &[bool_var, atom] : cnf_map) {
    // Skip negations (they share the same info)
    if (bool_var->isNot())
      continue;

    // Check if already registered
    if (ctx_.getAtomInfo(bool_var) != nullptr) {
      continue;
    }

    // Determine type: temp vars are auxiliary, others are theory atoms
    AtomType type =
        bool_var->isTempVar() ? AtomType::TSEITIN_VAR : AtomType::THEORY_ATOM;

    // Register new bool var (atom will be retrieved from parser when needed)
    ctx_.registerBoolVar(bool_var, type);
  }
}

// =============================================================================
// Phase 2: Atom Processing
// =============================================================================

void PreprocessManager::rewriteNewAtoms() {
  // Apply Rewriter to all new atoms for normalization
  size_t rewritten = 0;

  for (const auto &[bool_var, info] : ctx_.getBoolVarMap()) {
    // Only process new atoms
    if (!info.is_new)
      continue;

    // Skip pure Tseitin vars without atoms
    NodeRef atom = ctx_.parser().getCNFAtom(bool_var);
    if (!atom)
      continue;

    // Apply rewriter
    NodeRef rewritten_atom = Rewriter::rewrite(atom);

    // If atom changed, update it
    if (rewritten_atom != atom) {
      ctx_.parser().updateCNFAtom(bool_var, rewritten_atom);
      ++rewritten;
    }
  }

  if (rewritten > 0) {
    LOG_INFO("Rewriter: Normalized ", rewritten, " new atoms");
  }
}

size_t PreprocessManager::processSimplifications() {
  size_t count = 0;

  while (!ctx_.isSimplifyQueueEmpty()) {
    SimplifyPair pair = ctx_.popSimplifyPair();
    if (pair.first && pair.second) {
      applySimplification(pair);
      ++count;
    }
  }

  return count;
}

void PreprocessManager::applySimplification(const SimplifyPair &pair) {
  NodeRef bool_var = pair.first;
  NodeRef new_atom = pair.second;

  if (!bool_var || !new_atom) {
    return;
  }

  // Update the mapping in parser (this also updates cnf_atom_map)
  ctx_.parser().updateCNFAtom(bool_var, new_atom);

  LOG_DEBUG(
      "Applied simplification for bool_var: ", SMTParser::dumpSMTLIB2(bool_var),
      " -> new_atom: ", SMTParser::dumpSMTLIB2(new_atom));
}

void PreprocessManager::deduplicateAtoms() {
  // Build reverse map: atom -> list of bool vars
  std::unordered_map<NodeRef, std::vector<NodeRef>> atom_to_vars;

  for (const auto &[bool_var, info] : ctx_.getBoolVarMap()) {
    if (bool_var->isNot())
      continue; // Skip negations

    // Get atom from parser
    NodeRef atom = ctx_.parser().getCNFAtom(bool_var);
    if (atom) {
      atom_to_vars[atom].push_back(bool_var);
    }
  }

  // Merge duplicates
  size_t merged = 0;
  for (const auto &[atom, vars] : atom_to_vars) {
    if (vars.size() > 1) {
      // Keep first, merge others
      NodeRef keep = vars[0];
      for (size_t i = 1; i < vars.size(); ++i) {
        ctx_.parser().mergeBoolVars(keep, vars[i]);
        ++merged;
      }
    }
  }

  if (merged > 0) {
    LOG_INFO("Deduplicated: merged ", merged, " bool vars");

    // Update clauses with merged vars
    // Build replacement map: removed -> keep
    std::unordered_map<NodeRef, NodeRef> replacement;
    for (const auto &[atom, vars] : atom_to_vars) {
      if (vars.size() > 1) {
        for (size_t i = 1; i < vars.size(); ++i) {
          replacement[vars[i]] = vars[0];
          replacement[ctx_.parser().mkNot(vars[i])] =
              ctx_.parser().mkNot(vars[0]);
        }
      }
    }

    ctx_.updateClausesWithReplacement(replacement);
  }
}

// =============================================================================
// Phase 3: Framework Processing
// =============================================================================

bool PreprocessManager::processSat() {
  // Get all clauses from InfoManager
  const auto &sat_clauses = ctx_.getSatClauses();

  // Extract just the clause nodes
  std::vector<NodeRef> clauses;
  clauses.reserve(sat_clauses.size());
  for (const auto &sc : sat_clauses) {
    if (sc.clause) {
      clauses.push_back(sc.clause);
    }
  }

  LOG_INFO("Phase 3: Processing ", clauses.size(), " SAT clauses");

  if (clauses.empty()) {
    return true; // Trivially SAT
  }

  // Load into SAT processor
  sat_processor_->loadFormula(clauses);

  // Process (unit propagation, conflict detection)
  return sat_processor_->process();
}

void PreprocessManager::updateStatusFromSat() {
  const auto &assignment = sat_processor_->getAssignment();

  for (const auto &[var, value] : assignment) {
    SatStatus status = value ? SatStatus::TRUE : SatStatus::FALSE;
    ctx_.updateBoolVarStatus(var, status);
  }

  LOG_DEBUG("Updated ", assignment.size(), " bool var statuses from SAT");
}

// =============================================================================
// Finalize (Post-processing)
// =============================================================================

void PreprocessManager::finalize() {
  LOG_INFO("Finalizing: Converting SAT clauses back to SMT...");

  // Build replacement map: bool_var -> atom
  std::unordered_map<NodeRef, NodeRef> bool_to_atom;
  for (const auto &[bool_var, info] : ctx_.getBoolVarMap()) {
    NodeRef atom = ctx_.parser().getCNFAtom(bool_var);
    if (atom) {
      bool_to_atom[bool_var] = atom;
    }
  }

  // Convert each SAT clause back to SMT
  std::vector<NodeRef> smt_clauses;
  for (const auto &sat_clause : ctx_.getSatClauses()) {
    if (sat_clause.clause) {
      NodeRef smt = ctx_.parser().replaceAtoms(sat_clause.clause, bool_to_atom);
      smt_clauses.push_back(smt);
    }
  }

  // Update assertions
  ctx_.parser().setAssertions(smt_clauses);

  LOG_INFO("Finalized: Set ", smt_clauses.size(), " assertions");
}

} // namespace REGSplit
