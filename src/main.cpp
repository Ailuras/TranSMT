/**
 * @file main.cpp
 * @brief Entry point for REG-Split C++
 */

#include "Processor.h"
#include "utils/Logger.h"
#include <cstring>
#include <iostream>
#include <string>

void printUsage(const char *prog) {
  std::cout << "Usage: " << prog
            << " <input.smt2> [output.smt2] [-l <level>]\n";
  std::cout << "\n";
  std::cout << "Options:\n";
  std::cout << "  input.smt2    Input SMT-LIB2 file\n";
  std::cout << "  output.smt2   Output file (optional, defaults to input)\n";
  std::cout << "  -l <level>    Log level: 0=DEBUG, 1=INFO, 2=WARN, 3=ERROR "
               "(default: 1)\n";
  std::cout << "  -h, --help    Show this help message\n";
}

int main(int argc, char **argv) {
  std::string input_file;
  std::string output_file;
  int log_level = 1; // INFO by default

  // Parse arguments
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "-h") == 0 ||
        std::strcmp(argv[i], "--help") == 0) {
      printUsage(argv[0]);
      return 0;
    }
    if (std::strcmp(argv[i], "-l") == 0 && i + 1 < argc) {
      log_level = std::atoi(argv[++i]);
      continue;
    }
    if (input_file.empty()) {
      input_file = argv[i];
    } else if (output_file.empty()) {
      output_file = argv[i];
    }
  }

  if (input_file.empty()) {
    std::cerr << "Error: No input file specified\n";
    printUsage(argv[0]);
    return 1;
  }

  // Set log level
  REGSplit::setLogLevel(log_level);

  // Process file
  try {
    REGSplit::Processor processor;
    if (processor.loadFile(input_file)) {
      processor.process();

      // Use input filename with .out suffix if no output specified
      std::string final_output =
          output_file.empty() ? input_file + ".out" : output_file;
      processor.writeOutput(final_output);
    }
  } catch (const std::exception &e) {
    std::cerr << "Error: " << e.what() << std::endl;
    return 1;
  }

  return 0;
}
