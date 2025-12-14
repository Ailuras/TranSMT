#pragma once

#include <iostream>
#include <string>
#include <sstream>

// Simple logger wrapper to mimic Python's logging levels and style.
// Future-proofed to be replaced by spdlog if available.

namespace regsplit {

enum class LogLevel {
    DEBUG0 = 10,
    DEBUG1 = 11,
    DEBUG2 = 12,
    DEBUG3 = 13,
    DEBUG4 = 14,
    INFO = 20,
    WARN = 30,
    ERROR = 40
};

class Logger {
public:
    static void setLevel(int level) {
        // Mapping CLI level 0-5 to internal LogLevel
        // Python logic: 0->10, 1->11, ... 5->15. Default 3 -> 13
        // If user passes raw int > 5, use it directly? 
        // Let's stick to the logic: if level <= 5, base is 10.
        if (level <= 5) {
            current_level_ = 10 + level;
        } else {
            current_level_ = level;
        }
    }

    static int getLevel() {
        return current_level_;
    }

    static bool isEnabled(int check_level) {
        // Python logging rule: log if level >= effective_level
        // But the user logic in python seemed inverted or custom? 
        // "lower number = noisier, only shown when level threshold is low"
        // Wait, Python's logging works: "Log if msg_level >= logger.level"
        // The user description said: "DEBUG0(10): trace-level churn".
        // Let's follow standard behavior: we only show messages if their priority is high enough.
        // Actually, looking at main Python code: `setup_logger(args.level)`
        // And usages: `logging.log(DEBUG2, ...)`
        // To see DEBUG0, valid level must be <= 10.
        return check_level >= current_level_;
    }

    template <typename... Args>
    static void log(int level, Args&&... args) {
        if (isEnabled(level)) {
            std::ostringstream oss;
            (oss << ... << std::forward<Args>(args));
            
            std::string prefix = getLevelPrefix(level);
            std::cout << prefix << oss.str() << std::endl;
        }
    }

    // Helper macros for convenience
    template <typename... Args> static void debug0(Args&&... args) { log(10, std::forward<Args>(args)...); }
    template <typename... Args> static void debug1(Args&&... args) { log(11, std::forward<Args>(args)...); }
    template <typename... Args> static void debug2(Args&&... args) { log(12, std::forward<Args>(args)...); }
    template <typename... Args> static void debug3(Args&&... args) { log(13, std::forward<Args>(args)...); }
    template <typename... Args> static void debug4(Args&&... args) { log(14, std::forward<Args>(args)...); }
    template <typename... Args> static void info(Args&&... args)   { log(20, std::forward<Args>(args)...); }
    template <typename... Args> static void warn(Args&&... args)   { log(30, std::forward<Args>(args)...); }
    template <typename... Args> static void error(Args&&... args)  { log(40, std::forward<Args>(args)...); }

private:
    static int current_level_;

    static std::string getLevelPrefix(int level) {
        // Matching format: [DEBUG4] filename:line func - msg
        // For simplicity now: [DEBUG{level-10}] if < 20
        if (level < 20) {
            return "[DEBUG" + std::to_string(level - 10) + "] ";
        } else if (level == 20) {
            return "[INFO] ";
        } else if (level == 30) {
            return "[WARN] ";
        } else {
            return "[ERROR] ";
        }
    }
};

// Define static member
inline int Logger::current_level_ = 13; // Default to DEBUG3

} // namespace regsplit

// Global macros for easier usage (optional)
#define LOG_D0(...) regsplit::Logger::debug0(__VA_ARGS__)
#define LOG_D1(...) regsplit::Logger::debug1(__VA_ARGS__)
#define LOG_D2(...) regsplit::Logger::debug2(__VA_ARGS__)
#define LOG_D3(...) regsplit::Logger::debug3(__VA_ARGS__)
#define LOG_D4(...) regsplit::Logger::debug4(__VA_ARGS__)
#define LOG_INFO(...) regsplit::Logger::info(__VA_ARGS__)
#define LOG_WARN(...) regsplit::Logger::warn(__VA_ARGS__)
#define LOG_ERROR(...) regsplit::Logger::error(__VA_ARGS__)
