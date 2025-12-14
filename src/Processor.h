/**
 * @file Processor.h
 * @brief Main processor header
 */

#ifndef REGSPLIT_PROCESSOR_H
#define REGSPLIT_PROCESSOR_H

#include "InfoManager.h"
#include "bool/BoolProcessor.h"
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

  // Internal methods
  void generateLemmas();

  // Helper to run external solver if needed
  // bool checkSat();
};

} // namespace REGSplit

#endif // REGSPLIT_PROCESSOR_H
