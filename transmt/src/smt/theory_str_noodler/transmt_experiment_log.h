#pragma once

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <string>

namespace smt::noodler {
// Diagnostic runs only. Each solver process must have a distinct output file.
inline void transmt_experiment_log(const char* event, std::string details) {
    const char* path = std::getenv("TRANSMT_EXPERIMENT_LOG");
    if (path == nullptr || *path == '\0') return;
    for (char& c : details) if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    auto now = std::chrono::steady_clock::now().time_since_epoch();
    std::ofstream out(path, std::ios::app);
    out << std::chrono::duration_cast<std::chrono::microseconds>(now).count()
        << '\t' << event << '\t' << details << '\n';
}
}
