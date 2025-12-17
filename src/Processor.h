/**
 * @file Processor.h
 * @brief Main processor header
 *
 * Two-phase processing loop:
 * 1. Preprocess: Atom collection, rewriting, CNF, SAT processing, rebuild
 * 2. Theory: Lemma generation and assertion
 */

#ifndef REGSPLIT_PROCESSOR_H
#define REGSPLIT_PROCESSOR_H

#include "Context.h"
#include "lemma/LemmaRegistry.h"
#include "preprocess/PreprocessManager.h"
#include <memory>
#include <string>
#include <vector>

namespace REGSplit {

/**
 * @brief Main class for processing SMT files
 *
 * Two-phase processing:
 * - Preprocess: atom collection, rewriting, CNF conversion, SAT processing
 * - Theory Process: lemma generation and direct assertion to formula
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

  // Unified preprocessor
  std::unique_ptr<PreprocessManager> preprocess_manager_;

  // Lemma generators via registry
  LemmaRegistry lemma_registry_;

  // ==========================================================================
  // Two-Phase Processing
  // ==========================================================================

  size_t theoryProcess(const std::vector<LitId> &true_atoms);

  // ==========================================================================
  // Helpers
  // ==========================================================================

  void initProcessors();
  void registerRegexAtoms();

  static constexpr int MAX_ITERATIONS = 4;
};

} // namespace REGSplit

#endif // REGSPLIT_PROCESSOR_H
