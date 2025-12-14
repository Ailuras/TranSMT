#pragma once

#include <string>
#include <vector>
#include <iostream>

namespace regsplit {

struct Config {
    std::string input_file;
    std::string output_file;
    int log_level = 3;
    bool tree_output = false;
    bool stats = false;
    bool no_expand_union = false;

    static Config parse(int argc, char* argv[]) {
        Config cfg;
        std::vector<std::string> args;
        for (int i = 1; i < argc; ++i) {
            args.push_back(std::string(argv[i]));
        }

        for (size_t i = 0; i < args.size(); ++i) {
            if (args[i] == "-l" || args[i] == "--level") {
                if (i + 1 < args.size()) {
                    cfg.log_level = std::stoi(args[++i]);
                }
            } else if (args[i] == "-t" || args[i] == "--tree") {
                cfg.tree_output = true;
            } else if (args[i] == "--stats") {
                cfg.stats = true;
            } else if (args[i] == "--no-expand-union") {
                cfg.no_expand_union = true;
            } else if (args[i][0] != '-') {
                if (cfg.input_file.empty()) {
                    cfg.input_file = args[i];
                } else if (cfg.output_file.empty()) {
                    cfg.output_file = args[i];
                }
            }
        }

        return cfg;
    }
};

} // namespace regsplit
