/**
 * @file Processor.h
 * @brief Main processor header
 */

#ifndef REGSPLIT_PROCESSOR_H
#define REGSPLIT_PROCESSOR_H

#include "InfoManager.h"
#include "bool/BoolProcessor.h"
#include "theory/CharSimplifier.h"
#include "theory/LengthProcessor.h"
#include "theory/RegexInfo.h"
#include "theory/SplitProcessor.h"
#include "theory/SubsumptionProcessor.h"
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

  // Components
  std::unique_ptr<SMTParser::Parser> parser_;
  std::unique_ptr<InfoManager> info_;
  std::unique_ptr<BoolProcessor> bool_processor_;
  std::unique_ptr<RegexInfo> regex_info_;
  std::unique_ptr<CharSimplifier> char_simplifier_;
  std::unique_ptr<SplitProcessor> split_generator_;
  std::unique_ptr<LengthProcessor> length_processor_;
  std::unique_ptr<SubsumptionProcessor> subsumption_processor_;

  // Internal methods
  void generateLemmas();
  void registerRegexAtoms(); // Register regex atoms and collect char info

  static constexpr int MAX_ITERATIONS = 4;

  // Helper to run external solver if needed
  // bool checkSat();
};

} // namespace REGSplit

#endif // REGSPLIT_PROCESSOR_H
