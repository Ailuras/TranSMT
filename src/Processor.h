/**
 * @file Processor.h
 * @brief Main processor header
 *
 * Main processing loop with three phases:
 * 1. Preprocess: Atom recognition, rewriting, simplification
 * 2. Boolean: CNF conversion, propagation, true literal identification
 * 3. Theory: Lemma generation via LemmaRegistry
 */

#ifndef REGSPLIT_PROCESSOR_H
#define REGSPLIT_PROCESSOR_H

#include "Context.h"
#include "bool/BoolProcessor.h"
#include "lemma/LemmaRegistry.h"
#include "preprocess/CharSimplifier.h"
#include <memory>
#include <string>
#include <vector>

namespace REGSplit {

/**
 * @brief Main class for processing SMT files
 *
 * Three-phase processing:
 * - Preprocess: atom recognition, rewriting, character simplification
 * - Bool Process: CNF conversion, propagation, true literal identification
 * - Theory Process: lemma generation via registry
 */
class Processor {
public:
  Processor();
  ~Processor();

  bool loadFile(const std::string &input_file);
  void process();
  void writeOutput(const std::string &output_file);

private:
  std::string input_file_;
  std::unique_ptr<Context> ctx_;

  // Processors
  std::unique_ptr<BoolProcessor> bool_processor_;
  std::unique_ptr<CharSimplifier> char_simplifier_;

  // Lemma generators via registry
  LemmaRegistry lemma_registry_;

  // Current iteration state
  std::vector<LitId> true_atoms_;
  std::vector<bool> atom_status_vec_;

  // ==========================================================================
  // Three-Phase Processing
  // ==========================================================================

  bool preprocess();
  bool boolProcess();
  size_t theoryProcess();

  // ==========================================================================
  // Helpers
  // ==========================================================================

  void initProcessors();
  void registerRegexAtoms();
  void updateTrueAtoms();

  static constexpr int MAX_ITERATIONS = 4;
};

} // namespace REGSplit

#endif // REGSPLIT_PROCESSOR_H
