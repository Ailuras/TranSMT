/**
 * @file Logger.h
 * @brief Simple logging utility for REG-Split
 */

#ifndef REGSPLIT_COMMON_LOGGER_H
#define REGSPLIT_COMMON_LOGGER_H

#include <iostream>
#include <sstream>
#include <string>

namespace REGSplit {

enum class LogLevel { DEBUG = 0, INFO = 1, WARN = 2, ERROR = 3, NONE = 4 };

class Logger {
public:
  static Logger &instance() {
    static Logger logger;
    return logger;
  }

  void setLevel(LogLevel level) { level_ = level; }
  LogLevel getLevel() const { return level_; }

  void setColorEnabled(bool enabled) { color_enabled_ = enabled; }
  bool isColorEnabled() const { return color_enabled_; }

  template <typename... Args>
  void log(LogLevel level, const char *file, int line, const char *func,
           Args &&...args) {
    if (level < level_)
      return;

    (void)func; // Currently unused, but kept for potential future use

    std::ostringstream oss;

    // Level with color and fixed width
    if (color_enabled_) {
      oss << levelColor(level) << "[" << levelName(level) << "]" << colorReset()
          << " ";
    } else {
      oss << "[" << levelName(level) << "] ";
    }

    // Message content
    (oss << ... << std::forward<Args>(args));

    // Source location (dimmed, inline for all levels when DEBUG mode is active)
    if (level_ == LogLevel::DEBUG) {
      if (color_enabled_) {
        oss << " " << colorDim() << "(" << getBasename(file) << ":" << line
            << ")" << colorReset();
      } else {
        oss << " (" << getBasename(file) << ":" << line << ")";
      }
    }
    oss << "\n";

    std::cerr << oss.str();
  }

private:
  Logger() : level_(LogLevel::INFO), color_enabled_(true) {}
  Logger(const Logger &) = delete;
  Logger &operator=(const Logger &) = delete;

  LogLevel level_;
  bool color_enabled_;

  static const char *levelName(LogLevel level) {
    switch (level) {
    case LogLevel::DEBUG:
      return "DEBUG";
    case LogLevel::INFO:
      return " INFO"; // Space for alignment
    case LogLevel::WARN:
      return " WARN"; // Space for alignment
    case LogLevel::ERROR:
      return "ERROR";
    default:
      return "UNKNOWN";
    }
  }

  static const char *levelColor(LogLevel level) {
    switch (level) {
    case LogLevel::DEBUG:
      return "\033[36m"; // Cyan
    case LogLevel::INFO:
      return "\033[32m"; // Green
    case LogLevel::WARN:
      return "\033[33m"; // Yellow
    case LogLevel::ERROR:
      return "\033[31;1m"; // Bold Red
    default:
      return "";
    }
  }

  static const char *colorReset() { return "\033[0m"; }

  static const char *colorDim() { return "\033[2m"; }

  static std::string getBasename(const char *path) {
    std::string p(path);
    auto pos = p.find_last_of("/\\");
    return pos == std::string::npos ? p : p.substr(pos + 1);
  }
};

// Convenience macros
#define LOG_DEBUG(...)                                                         \
  REGSplit::Logger::instance().log(REGSplit::LogLevel::DEBUG, __FILE__,        \
                                   __LINE__, __func__, __VA_ARGS__)
#define LOG_INFO(...)                                                          \
  REGSplit::Logger::instance().log(REGSplit::LogLevel::INFO, __FILE__,         \
                                   __LINE__, __func__, __VA_ARGS__)
#define LOG_WARN(...)                                                          \
  REGSplit::Logger::instance().log(REGSplit::LogLevel::WARN, __FILE__,         \
                                   __LINE__, __func__, __VA_ARGS__)
#define LOG_ERROR(...)                                                         \
  REGSplit::Logger::instance().log(REGSplit::LogLevel::ERROR, __FILE__,        \
                                   __LINE__, __func__, __VA_ARGS__)

inline void setLogLevel(LogLevel level) { Logger::instance().setLevel(level); }

inline void setLogLevel(int level) {
  if (level <= 0) {
    Logger::instance().setLevel(LogLevel::DEBUG);
  } else if (level == 1) {
    Logger::instance().setLevel(LogLevel::INFO);
  } else if (level == 2) {
    Logger::instance().setLevel(LogLevel::WARN);
  } else if (level == 3) {
    Logger::instance().setLevel(LogLevel::ERROR);
  } else {
    Logger::instance().setLevel(LogLevel::NONE);
  }
}

} // namespace REGSplit

#endif // REGSPLIT_COMMON_LOGGER_H
