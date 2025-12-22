#ifndef REGSPLIT_PREPROCESS_SATPROCESSOR_H
#define REGSPLIT_PREPROCESS_SATPROCESSOR_H

#include "utils/Types.h"
#include <vector>

namespace REGSplit {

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
   * @brief 对 CNF 进行单元传播化简
   * @param cnf      轻量 CNF，函数内会原地删除已满足/已判假的文字
   * @param atoms    AtomInfo 指针列表，按 index 对应变量编号
   * @return true 若未检测到冲突；false 表示 UNSAT
   */
  bool process(CNF &cnf, const std::vector<AtomInfo *> &atoms);

private:
  static int maxVar(const CNF &cnf);
  static void seedAssignments(const std::vector<AtomInfo *> &atoms,
                              std::vector<int8_t> &assign);
  static void applyAssignmentsToAtoms(const std::vector<int8_t> &assign,
                                      const std::vector<AtomInfo *> &atoms);
};

} // namespace REGSplit

#endif // REGSPLIT_PREPROCESS_SATPROCESSOR_H
