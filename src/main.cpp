#include "utils/Logger.h"
#include "utils/Config.h"
#include "core/InfoManager.h"
#include <fstream>
#include <sstream>

int main(int argc, char* argv[]) {
    auto config = regsplit::Config::parse(argc, argv);
    regsplit::Logger::setLevel(config.log_level);

    if (config.input_file.empty()) {
        LOG_INFO("Usage: regsplit <input_file> [output_file] [-l level]");
        return 1;
    }
    
    regsplit::InfoManager info_manager;

    std::ifstream t(config.input_file);
    if (!t.is_open()) {
        LOG_ERROR("Could not read file: ", config.input_file);
        return 1;
    }

    std::string line;
    // SMT2 parsing logic in Python was processing line-by-line using `Parser.tokenize(line)`.
    // However, as discovered, my Parser handles strings properly only if they don't contain spaces?
    // Or if they are on one line.
    // For now, let's feed line-by-line to InfoManager::process_line.
    
    // Note: Python's `process_line` logic is roughly:
    // read line -> tokenize -> parse (if tokens form complete expr) -> handle.
    // My C++ InfoManager::process_line implementation currently parses the line as a full expression.
    // This assumes commands do not span multiple lines.
    // For benchmarks/QF_S/02_track_4.smt2, commands are usually one per line or simple enough.
    // Let's test this assumption.
    
    while (std::getline(t, line)) {
        info_manager.process_line(line);
    }
    
    LOG_INFO("Parsing Complete.");
    LOG_INFO("Vars found: ", info_manager.vars.size());
    LOG_INFO("Clauses found: ", info_manager.clauses.size());
    LOG_INFO("Literals extracted: ", info_manager.literals.size());
    
    if (!info_manager.vars.empty()) {
        LOG_D3("Last Var: ", info_manager.vars.back().name);
    }
    if (!info_manager.literals.empty()) {
        LOG_D3("Last Lit Type: ", info_manager.literals.back().type);
    }

    return 0;
}
