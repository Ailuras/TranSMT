/**
 * @file Context.cpp
 * @brief Implementation of Context class
 */

#include "Context.h"
#include "utils/Logger.h"

namespace REGSplit {

Context::Context() : parser_(), info_(nullptr) {}

Context::~Context() = default;

bool Context::loadFile(const std::string &filename) {
  LOG_INFO("Loading file: ", filename);

  // Parse the file
  if (!parser_.parse(filename)) {
    LOG_ERROR("Failed to parse file: ", filename);
    return false;
  }

  // Initialize InfoManager with parser reference
  info_ = std::make_unique<InfoManager>(*parser_.getParser());

  LOG_INFO("Context initialized successfully");
  return true;
}

bool Context::isValid() const { return parser_.isValid() && info_ != nullptr; }

} // namespace REGSplit
