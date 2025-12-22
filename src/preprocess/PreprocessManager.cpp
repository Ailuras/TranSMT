/**
 * @file PreprocessManager.cpp
 * @brief Implementation of incremental three-phase preprocessing
 */

#include "preprocess/PreprocessManager.h"
#include "Context.h"
#include "dag.h"
#include "kind.h"
#include "preprocess/Rewriter.h"
#include "utils/Logger.h"
#include "utils/ParserWrapper.h"
#include <cstdlib>
#include <unordered_map>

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

std::vector<AtomInfo> PreprocessManager::process(int current_iteration) {
  LOG_INFO("=== Preprocessing Phase ===");

  // Ensure initialized
  if (!is_initialized_) {
    initialize();
  }

  current_iteration_ = current_iteration;
  ctx_.resetNewFlags();

  // Phase 1: Lemma Processing
  size_t lemmas_processed = processLemmas();
  LOG_INFO("Phase 1: Processed ", lemmas_processed, " lemmas");

  // Phase 2: Atom Processing
  // 2a: Apply simplifications from queue
  size_t simplifications_processed = processSimplifications();
  LOG_INFO("Phase 2: Processed ", simplifications_processed,
           " simplifications");
  // 2b: Rewrite new atoms (normalization)
  rewriteNewAtoms();

  // 2c: Deduplication
  deduplicateAtoms();

  // Phase 3: Framework Processing (SAT)
  if (!processSat()) {
    LOG_INFO("UNSAT detected in SAT processing");
    is_unsat_ = true;
    return {};
  }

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

  NodeRef cnf_node = ctx_.parser().toCNF(lemma);
  if (!cnf_node) {
    LOG_WARN("toCNF returned null for lemma");
    return;
  }

  if (cnf_node->isFalse()) {
    is_unsat_ = true;
    return;
  }

  ctx_.addCNFFromNode(cnf_node);
  syncBoolVarsFromParser();

  LOG_DEBUG("Lemma added to lightweight CNF");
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
    ctx_.registerBoolVar(bool_var, type, current_iteration_);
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
  int atom_index = pair.first;
  NodeRef new_atom = pair.second;

  if (atom_index <= 0 || !new_atom) {
    return;
  }

  // 找回对应的布尔变量 NodeRef
  NodeRef bool_var = ctx_.getBoolVarByIndex(atom_index);
  if (!bool_var)
    return;

  // Update the mapping in parser (this also updates cnf_atom_map)
  ctx_.parser().updateCNFAtom(bool_var, new_atom);

  LOG_DEBUG(
      "Applied simplification for bool_var: ", SMTParser::dumpSMTLIB2(bool_var),
      " -> new_atom: ", SMTParser::dumpSMTLIB2(new_atom));
}

void PreprocessManager::deduplicateAtoms() {
  // Phase 1: Build atom → bool_vars mapping
  auto atom_to_vars = buildAtomToVarsMap();

  // Phase 2: Process each group of duplicate bool_vars
  size_t total_removed = 0;
  std::unordered_map<int, int> global_replacement_map;

  for (const auto &[atom, vars] : atom_to_vars) {
    if (vars.size() <= 1)
      continue; // No duplicates

    LOG_DEBUG("Found ", vars.size(), " bool_vars for atom: ", atom->toString());

    // Check for status conflicts
    if (checkStatusConflict(vars)) {
      LOG_INFO("UNSAT: Status conflict detected during deduplication");
      is_unsat_ = true;
      return; // Early exit on conflict
    }

    // Select representative (min index)
    NodeRef representative = selectRepresentative(vars);
    if (!representative) {
      LOG_WARN("Failed to select representative for atom: ", atom->toString());
      continue;
    }

    // Remove non-representatives and build replacement map
    size_t removed =
        removeNonRepresentatives(representative, vars, global_replacement_map);
    total_removed += removed;

    if (removed > 0) {
      LOG_DEBUG("Selected representative: ", representative->toString(),
                " (removed ", removed, " duplicates)");
    }
  }

  // Phase 3: Update all CNF clauses with the replacement map
  if (total_removed > 0) {
    LOG_INFO("Deduplicated: removed ", total_removed, " duplicate bool_vars");
    ctx_.updateClausesWithReplacement(global_replacement_map);
  } else {
    LOG_DEBUG("No duplicates found in deduplication pass");
  }
}

// =============================================================================
// Deduplication Helper Functions
// =============================================================================

std::unordered_map<NodeRef, std::vector<NodeRef>>
PreprocessManager::buildAtomToVarsMap() {
  std::unordered_map<NodeRef, std::vector<NodeRef>> atom_to_vars;

  for (const auto &[bool_var, info] : ctx_.getBoolVarMap()) {
    if (bool_var->isNot())
      continue; // Skip negations

    // Get theory atom from parser
    NodeRef atom = ctx_.parser().getCNFAtom(bool_var);
    if (atom) {
      atom_to_vars[atom].push_back(bool_var);
    }
  }

  return atom_to_vars;
}

bool PreprocessManager::checkStatusConflict(const std::vector<NodeRef> &vars) {
  bool has_true = false;
  bool has_false = false;

  for (const auto &bool_var : vars) {
    const auto *info = ctx_.getAtomInfo(bool_var);
    if (!info)
      continue;

    if (info->status == SatStatus::TRUE) {
      has_true = true;
    } else if (info->status == SatStatus::FALSE) {
      has_false = true;
    }

    // Early exit if conflict detected
    if (has_true && has_false) {
      LOG_INFO("Status conflict detected for atom: ",
               ctx_.parser().getCNFAtom(vars[0])->toString());
      return true;
    }
  }

  return false;
}

NodeRef
PreprocessManager::selectRepresentative(const std::vector<NodeRef> &vars) {
  if (vars.empty())
    return nullptr;

  // Select the bool_var with minimum index
  NodeRef representative = vars[0];
  int min_index = INT_MAX;

  for (const auto &bool_var : vars) {
    const auto *info = ctx_.getAtomInfo(bool_var);
    if (info && info->index < min_index) {
      min_index = info->index;
      representative = bool_var;
    }
  }

  return representative;
}

size_t PreprocessManager::removeNonRepresentatives(
    NodeRef representative, const std::vector<NodeRef> &vars,
    std::unordered_map<int, int> &replacement_map) {

  if (vars.size() <= 1)
    return 0; // No removal needed

  const auto *rep_info = ctx_.getAtomInfo(representative);
  if (!rep_info)
    return 0;

  int rep_index = rep_info->index;
  size_t removed_count = 0;

  // Propagate known status to representative if it's UNKNOWN
  SatStatus known_status = SatStatus::UNKNOWN;
  for (const auto &bool_var : vars) {
    if (bool_var == representative)
      continue;

    const auto *info = ctx_.getAtomInfo(bool_var);
    if (!info)
      continue;

    if (info->status != SatStatus::UNKNOWN) {
      known_status = info->status;
      break; // Found a known status
    }
  }

  // If representative is UNKNOWN but we found a known status, propagate it
  if (rep_info->status == SatStatus::UNKNOWN &&
      known_status != SatStatus::UNKNOWN) {
    ctx_.updateBoolVarStatus(representative, known_status);
    LOG_DEBUG("Propagated status ", static_cast<int>(known_status),
              " to representative: ", representative->toString());
  }

  // Remove all non-representative bool_vars
  for (const auto &bool_var : vars) {
    if (bool_var == representative)
      continue;

    const auto *info = ctx_.getAtomInfo(bool_var);
    if (!info)
      continue;

    int old_index = info->index;

    // Build replacement map for clause updates
    replacement_map[old_index] = rep_index;

    // Remove from Context's index mapping (tombstone)
    ctx_.removeBoolVarIndex(bool_var);

    // Remove from parser's CNF mapping
    ctx_.parser().removeBoolVar(bool_var);

    ++removed_count;

    LOG_DEBUG("Removed duplicate bool_var[", old_index,
              "]: ", bool_var->toString(), " -> rep[", rep_index,
              "]: ", representative->toString());
  }

  return removed_count;
}

// =============================================================================
// Phase 3: Framework Processing
// =============================================================================

bool PreprocessManager::processSat() {
  CNF working = ctx_.getCNF(); // 轻量副本，内部就地化简

  // 注入已知真值为单位子句
  for (const auto &[_, info] : ctx_.getBoolVarMap()) {
    if (info.index <= 0)
      continue;
    if (info.status == SatStatus::TRUE) {
      working.clauses.push_back(Clause{info.index});
    } else if (info.status == SatStatus::FALSE) {
      working.clauses.push_back(Clause{-info.index});
    }
  }

  // 构造 AtomInfo 指针列表，便于就地更新 status
  std::vector<AtomInfo *> atom_ptrs;
  atom_ptrs.reserve(ctx_.getBoolVarMapMutable().size());
  for (auto &[_, info] : ctx_.getBoolVarMapMutable()) {
    atom_ptrs.push_back(&info);
  }

  LOG_INFO("Phase 3: Processing ", working.clauses.size(), " SAT clauses");

  bool sat = sat_processor_->process(working, atom_ptrs);
  if (sat) {
    ctx_.getCNFMutable() = std::move(working); // 保存化简后的 CNF
  }
  return sat;
}

// =============================================================================
// Finalize (Post-processing)
// =============================================================================

void PreprocessManager::finalize() {
  LOG_INFO("Finalizing: Converting SAT clauses back to SMT...");

  std::vector<NodeRef> smt_clauses;
  const CNF &cnf = ctx_.getCNF();

  for (const auto &clause : cnf.clauses) {
    std::vector<NodeRef> literals;
    literals.reserve(clause.size());

    for (int lit : clause) {
      int var = std::abs(lit);
      NodeRef atom = ctx_.getAtomByIndex(var);
      if (!atom)
        continue;
      NodeRef literal = (lit > 0) ? atom : ctx_.parser().mkNot(atom);
      literals.push_back(literal);
    }

    if (literals.empty())
      continue;
    NodeRef clause_node =
        (literals.size() == 1) ? literals[0] : ctx_.parser().mkOr(literals);
    smt_clauses.push_back(clause_node);
  }

  ctx_.parser().setAssertions(smt_clauses);
  LOG_INFO("Finalized: Set ", smt_clauses.size(), " assertions");
}

} // namespace REGSplit
