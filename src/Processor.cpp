/**
 * @file Processor.cpp
 * @brief Main processing implementation with two-phase architecture
 */

#include "Processor.h"
#include "utils/Comment.h"
#include "utils/Logger.h"
#include <fstream>
#include <sstream>

namespace REGSplit {

Processor::Processor() : ctx_(nullptr), preprocess_manager_(nullptr) {}

Processor::~Processor() = default;

bool Processor::loadFile(const std::string &input_file) {
  input_file_ = input_file;

  ctx_ = std::make_unique<Context>();

  LOG_INFO("Loading file: ", input_file);
  if (!ctx_->parser().parse(input_file)) {
    LOG_ERROR("Failed to parse file: ", input_file);
    return false;
  }

  LOG_INFO("Context initialized successfully");
  return true;
}

void Processor::initProcessors() {
  // Create unified preprocessor
  preprocess_manager_ = std::make_unique<PreprocessManager>(*ctx_);

  // Create theory manager (auto-registers simplifiers and lemma generators)
  theory_manager_ = std::make_unique<TheoryManager>(*ctx_);

  LOG_INFO("Registered ", theory_manager_->getSimplifierCount(),
           " simplifiers, ", theory_manager_->getLemmaGeneratorCount(),
           " lemma generators");
}

void Processor::process() {
  if (!ctx_)
    return;

  // Initialize data
  LOG_INFO("Loading data...");

  // Initialize processors
  initProcessors();

  // Initialize preprocessing (push original assertions to queue)
  preprocess_manager_->initialize();

  // ==========================================================================
  // Main CEGAR Loop
  // ==========================================================================
  for (int iteration = 0; iteration < MAX_ITERATIONS; ++iteration) {
    current_iteration_ = iteration;
    LOG_INFO("=== Iteration ", iteration + 1, " ===");

    // Preprocessing phase
    auto atom_results = preprocess_manager_->process(current_iteration_);

    debugPrintAtoms();
    debugPrintCNF();

    // Check if UNSAT detected
    if (preprocess_manager_->isUnsat()) {
      LOG_INFO("UNSAT detected");
      break;
    }

    // Theory phase: Process atom results through theory manager
    size_t lemma_count = theoryProcess(atom_results);

    // Fixpoint detection: stop if no new lemmas and queues empty
    if (lemma_count == 0 && preprocess_manager_->queuesEmpty()) {
      LOG_INFO("Fixpoint reached at iteration ", iteration + 1);
      break;
    }
  }

  // Post-processing: convert SAT clauses back to SMT
  preprocess_manager_->finalize();

  LOG_INFO("Processing complete");
}

// =============================================================================
// Phase 2: Theory Processing
// =============================================================================

size_t Processor::theoryProcess(const std::vector<AtomInfo> &atom_results) {
  LOG_DEBUG("Theory Processing Phase");

  // Run theory manager (lemma generators + simplifiers)
  auto lemmas = theory_manager_->process(atom_results);

  // Push lemmas to queue for next preprocessing iteration
  for (const auto &lemma : lemmas) {
    ctx_->pushLemma(lemma);
  }

  if (!lemmas.empty()) {
    LOG_INFO("Theory Phase: Generated ", lemmas.size(),
             " lemmas (pushed to queue)");
  }

  return lemmas.size();
}

// =============================================================================
// Output
// =============================================================================

void Processor::writeOutput(const std::string &output_file) {
  LOG_INFO("Writing output to: ", output_file);

  // Use SMTParser's native dumpSMT2 via wrapper
  ctx_->parser().dumpSMT2(output_file);

  LOG_INFO("Output written");
}

void Processor::debugPrintAtoms() const {
  if (!ctx_)
    return;

  LOG_INFO("=== Debug: Atoms (index -> expr) ===");
  for (const auto &indexed_info : ctx_->getIndexedAtomInfos()) {
    if (indexed_info.atom) {
      std::string readable = Comment::toReadable(indexed_info.atom);
      LOG_INFO("  [", indexed_info.index, "] ", readable);
    }
  }
}

void Processor::debugPrintCNF() const {
  if (!ctx_)
    return;
  const CNF &cnf = ctx_->getCNF();
  LOG_INFO("=== Debug: CNF (", cnf.clauses.size(), " clauses) ===");
  int cid = 0;
  for (const auto &clause : cnf.clauses) {
    std::ostringstream oss;
    for (size_t i = 0; i < clause.size(); ++i) {
      int lit = clause[i];
      int var = std::abs(lit);
      NodeRef atom = ctx_->getAtomByIndex(var);
      std::string readable = atom ? Comment::toReadable(atom) : "<null>";
      if (lit < 0)
        readable = "¬(" + readable + ")";
      if (i > 0)
        oss << " ∨ ";
      oss << readable;
    }
    LOG_INFO("  [", cid++, "] ", oss.str());
  }
}

} // namespace REGSplit
