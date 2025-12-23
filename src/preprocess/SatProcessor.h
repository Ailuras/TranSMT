#ifndef REGSPLIT_PREPROCESS_SATPROCESSOR_H
#define REGSPLIT_PREPROCESS_SATPROCESSOR_H

#include "utils/Types.h"
#include <vector>

namespace REGSplit {

class Context; // Forward declaration

/**
 * @brief 轻量级 CNF SAT 预处理器：单元传播至不动点
 *
 * 输入输出均为整数 CNF，变量用正整数编号，文字用正负号表示极性。
 * 会就地精简 CNF，并将确定的布尔赋值写回 AtomInfo.status。
 */
class SatProcessor {
public:
  SatProcessor() = default;
  ~SatProcessor() = default;

  /**
   * @brief Process Context's CNF with unit propagation
   * @param ctx Context reference (CNF and AtomInfos modified in-place)
   * @return true if SAT, false if UNSAT
   */
  bool process(Context &ctx);

private:
  static int maxVar(const CNF &cnf);
  static void seedAssignments(const std::vector<AtomInfo *> &atoms,
                              std::vector<int8_t> &assign);
  static void applyAssignmentsToAtoms(const std::vector<int8_t> &assign,
                                      const std::vector<AtomInfo *> &atoms);
};

} // namespace REGSplit

#endif // REGSPLIT_PREPROCESS_SATPROCESSOR_H
