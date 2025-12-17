/**
 * @file Context.h
 * @brief Unified context for REG-Split processing
 *
 * Context serves as the single entry point for all components,
 * following the pattern used in major SMT solvers like CVC5 and Z3.
 */

#ifndef REGSPLIT_CONTEXT_H
#define REGSPLIT_CONTEXT_H

#include "core/InfoManager.h"
#include "core/ParserWrapper.h"
#include <memory>
#include <string>

namespace REGSplit {

/**
 * @brief Unified context for REG-Split
 *
 * Holds:
 * - ParserWrapper: AST operations and node creation
 * - InfoManager: Business data (atoms, lemmas, variables, char info)
 *
 * All processors should take Context& as their only initialization parameter.
 */
class Context {
public:
  /**
   * @brief Default constructor
   */
  Context();

  /**
   * @brief Destructor
   */
  ~Context();

  // ==========================================================================
  // File Operations
  // ==========================================================================

  /**
   * @brief Load and parse an SMT-LIB2 file
   * @param filename Path to the SMT file
   * @return true on success
   */
  bool loadFile(const std::string &filename);

  // ==========================================================================
  // Component Accessors
  // ==========================================================================

  /**
   * @brief Get Parser wrapper (for AST operations)
   */
  ParserWrapper &parser() { return parser_; }
  const ParserWrapper &parser() const { return parser_; }

  /**
   * @brief Get Info manager (for business data)
   */
  InfoManager &info() { return *info_; }
  const InfoManager &info() const { return *info_; }

  // ==========================================================================
  // Convenience Methods
  // ==========================================================================

  /**
   * @brief Check if context is valid (file loaded successfully)
   */
  bool isValid() const;

private:
  ParserWrapper parser_;
  std::unique_ptr<InfoManager> info_;
};

} // namespace REGSplit

#endif // REGSPLIT_CONTEXT_H
