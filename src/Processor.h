/**
 * @file Processor.h
 * @brief Main processor header
 */

#ifndef REGSPLIT_PROCESSOR_H
#define REGSPLIT_PROCESSOR_H

#include "Context.h"
#include "bool/BoolProcessor.h"
#include "lemma/CharSimplifier.h"
#include "lemma/LengthProcessor.h"
#include "lemma/SplitProcessor.h"
#include "lemma/SubsumptionProcessor.h"
#include <memory>
#include <string>

namespace REGSplit {

/**
 * @brief Main class for processing SMT files
 */
class Processor {
public:
  Processor();
  ~Processor();

  /**
   * @brief Load and parse the input SMT file
   * @return true on success, false on failure
   */
  bool loadFile(const std::string &input_file);

  /**
   * @brief Execute the processing pipeline
   */
  void process();

  /**
   * @brief Write output SMT file
   */
  void writeOutput(const std::string &output_file);

private:
  std::string input_file_;

  // Unified context
  std::unique_ptr<Context> ctx_;

  // Processors (initialized after context)
  std::unique_ptr<BoolProcessor> bool_processor_;
  std::unique_ptr<CharSimplifier> char_simplifier_;
  std::unique_ptr<SplitProcessor> split_generator_;
  std::unique_ptr<LengthProcessor> length_processor_;
  std::unique_ptr<SubsumptionProcessor> subsumption_processor_;

  // Internal methods
  size_t generateLemmas(const std::vector<LitId> &true_atoms);
  void registerRegexAtoms();

  static constexpr int MAX_ITERATIONS = 4;
};

} // namespace REGSplit

#endif // REGSPLIT_PROCESSOR_H
