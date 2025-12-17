/**
 * @file Processor.cpp
 * @brief Main processor implementation with three-phase processing
 */

#include "Processor.h"
#include "lemma/LengthProcessor.h"
#include "lemma/SplitProcessor.h"
#include "lemma/SubsumptionProcessor.h"
#include "utils/Comment.h"
#include "utils/Logger.h"
#include <fstream>
#include <iostream>

namespace REGSplit {

Processor::Processor() = default;
Processor::~Processor() = default;

bool Processor::loadFile(const std::string &input_file) {
  input_file_ = input_file;
  LOG_INFO("Parsing file: ", input_file);

  try {
    ctx_ = std::make_unique<Context>();
    if (!ctx_->loadFile(input_file)) {
      LOG_ERROR("Failed to load file");
      return false;
    }
    LOG_INFO("Parse successful");
    return true;
  } catch (const std::exception &e) {
    LOG_ERROR("Parse error: ", e.what());
    return false;
  }
}

void Processor::initProcessors() {
  // Boolean and preprocess processors
  bool_processor_ = std::make_unique<BoolProcessor>(*ctx_);
  char_simplifier_ = std::make_unique<CharSimplifier>(*ctx_);

  // Register lemma generators
  lemma_registry_.registerGenerator(std::make_unique<SplitProcessor>(*ctx_));
  lemma_registry_.registerGenerator(std::make_unique<LengthProcessor>(*ctx_));
  lemma_registry_.registerGenerator(
      std::make_unique<SubsumptionProcessor>(*ctx_));

  LOG_INFO("Registered ", lemma_registry_.size(), " lemma generators");
}

void Processor::process() {
  if (!ctx_ || !ctx_->isValid())
    return;

  // Initialize data
  LOG_INFO("Loading data...");
  ctx_->info().loadscanVariables();
  ctx_->info().loadAssertions();

  // Initialize processors
  initProcessors();

  // Initial boolean processing to build CNF structure
  LOG_INFO("Building CNF structure...");
  bool_processor_->process(ctx_->info().getAssertions());

  // Register regex atoms for character analysis
  registerRegexAtoms();

  // ==========================================================================
  // Main Processing Loop
  // ==========================================================================
  for (int iteration = 0; iteration < MAX_ITERATIONS; ++iteration) {
    LOG_INFO("=== Iteration ", iteration + 1, " ===");

    // Phase 1: Preprocessing (atom rewriting, simplification)
    bool preprocess_changed = preprocess();

    // Phase 2: Boolean processing (propagation, true literal identification)
    bool consistent = boolProcess();
    if (!consistent) {
      LOG_INFO("UNSAT detected");
      writeOutput("unsat");
      return;
    }

    // Check for fixpoint
    if (!preprocess_changed) {
      LOG_INFO("Fixpoint reached at iteration ", iteration + 1);
      break;
    }
  }

  // Sync simplified formula back to parser
  bool_processor_->syncToParser();

  // Phase 3: Theory processing (lemma generation)
  LOG_INFO("=== Theory Processing ===");
  updateTrueAtoms();
  size_t lemma_count = theoryProcess();
  LOG_INFO("Generated ", lemma_count, " lemmas total");

  LOG_INFO("Processing complete");
  writeOutput("unknown");
}

// =============================================================================
// Phase 1: Preprocessing
// =============================================================================

bool Processor::preprocess() {
  LOG_DEBUG("Phase 1: Preprocessing");

  // Character-based simplification using current atom status
  bool changed = char_simplifier_->simplify(atom_status_vec_);

  if (changed) {
    LOG_INFO("Simplified ", char_simplifier_->getSimplifiedCount(), " atoms");
  }

  return changed;
}

// =============================================================================
// Phase 2: Boolean Processing
// =============================================================================

bool Processor::boolProcess() {
  LOG_DEBUG("Phase 2: Boolean Processing");

  // Propagate and check consistency
  bool consistent = bool_processor_->propagate();
  if (!consistent) {
    return false;
  }

  // Update atom status vector for next iteration
  auto atom_status = bool_processor_->getAtomStatusMap();
  size_t max_atom_id = ctx_->info().getAtomCount();
  atom_status_vec_.assign(max_atom_id + 2, false);

  for (const auto &[lit, status] : atom_status) {
    if (status == BoolProcessor::AtomStatus::TRUE) {
      if (static_cast<size_t>(lit) < atom_status_vec_.size()) {
        atom_status_vec_[lit] = true;
      }
    }
  }

  return true;
}

// =============================================================================
// Phase 3: Theory Processing
// =============================================================================

size_t Processor::theoryProcess() {
  LOG_DEBUG("Phase 3: Theory Processing");

  // Run all registered lemma generators
  auto lemmas = lemma_registry_.runAll(true_atoms_);

  // Add all lemmas to InfoManager
  for (auto &lemma : lemmas) {
    ctx_->info().addLemma(lemma, "theory");
  }

  return lemmas.size();
}

// =============================================================================
// Helpers
// =============================================================================

void Processor::registerRegexAtoms() {
  for (size_t i = 0; i < ctx_->info().getAtomCount(); ++i) {
    LitId atom_id = static_cast<LitId>(i + 1);
    NodeRef node = ctx_->info().getAtom(atom_id);
    if (node) {
      ctx_->info().registerRegexAtom(atom_id, node);
    }
  }
}

void Processor::updateTrueAtoms() {
  true_atoms_.clear();
  auto atom_status = bool_processor_->getAtomStatusMap();
  for (const auto &[lit, status] : atom_status) {
    if (status == BoolProcessor::AtomStatus::TRUE) {
      true_atoms_.push_back(lit);
    }
  }
  LOG_INFO("Identified ", true_atoms_.size(),
           " true atoms for theory processing");
}

void Processor::writeOutput(const std::string &output_file) {
  LOG_INFO("Writing output to: ", output_file);

  std::ofstream out(output_file);
  if (!out) {
    LOG_ERROR("Cannot open output file: ", output_file);
    return;
  }

  out << "; Generated by REG-Split C++\n";
  out << "(set-logic QF_SLIA)\n\n";

  for (const auto &var : ctx_->info().getVariables()) {
    out << "(declare-fun " << var.name << " () " << var.sort << ")\n";
  }
  out << "\n";

  for (const auto &assert : ctx_->parser().getAssertions()) {
    out << "; " << Comment::toReadable(assert) << "\n";
    out << "(assert " << SMTParser::dumpSMTLIB2(assert) << ")\n";
  }

  for (const auto &lemma : ctx_->info().getLemmas()) {
    if (!lemma.comment.empty()) {
      out << "; " << lemma.comment << "\n";
    }
    out << "; " << Comment::toReadable(lemma.formula) << "\n";
    out << "(assert " << SMTParser::dumpSMTLIB2(lemma.formula) << ")\n";
  }

  out << "\n(check-sat)\n(exit)\n";
  out.close();

  LOG_INFO("Output written");
}

} // namespace REGSplit
