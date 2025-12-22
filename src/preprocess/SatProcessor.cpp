/**
 * @file SatProcessor.cpp
 * @brief 轻量级 CNF 单元传播实现
 */

#include "preprocess/SatProcessor.h"
#include <cstdlib>
#include <queue>

namespace REGSplit {

// 计算 CNF 中最大的变量编号
int SatProcessor::maxVar(const CNF &cnf) {
  int m = 0;
  for (const auto &clause : cnf.clauses) {
    for (int lit : clause) {
      int v = std::abs(lit);
      if (v > m)
        m = v;
    }
  }
  return m;
}

// 用已有 AtomInfo.status 预置赋值
void SatProcessor::seedAssignments(const std::vector<AtomInfo *> &atoms,
                                   std::vector<int8_t> &assign) {
  for (auto *info : atoms) {
    if (!info || info->index <= 0)
      continue;
    switch (info->status) {
    case SatStatus::TRUE:
      assign[info->index] = 1;
      break;
    case SatStatus::FALSE:
      assign[info->index] = -1;
      break;
    default:
      break;
    }
  }
}

// 将求得的赋值回写 AtomInfo.status
void SatProcessor::applyAssignmentsToAtoms(const std::vector<int8_t> &assign,
                                           const std::vector<AtomInfo *> &atoms) {
  for (auto *info : atoms) {
    if (!info || info->index <= 0)
      continue;
    int8_t v = assign[info->index];
    if (v == 1)
      info->status = SatStatus::TRUE;
    else if (v == -1)
      info->status = SatStatus::FALSE;
  }
}

bool SatProcessor::process(CNF &cnf, const std::vector<AtomInfo *> &atoms) {
  int max_var = std::max(maxVar(cnf), 0);
  std::vector<int8_t> assign(static_cast<size_t>(max_var + 1), 0); // 0=U,1=T,-1=F
  std::queue<int> unit_queue;

  seedAssignments(atoms, assign);

  auto enqueue_unit = [&](int lit) {
    int var = std::abs(lit);
    int8_t val = (lit > 0) ? 1 : -1;
    if (assign[var] == 0) {
      assign[var] = val;
      unit_queue.push(lit);
    } else if (assign[var] != val) {
      return false; // 冲突
    }
    return true;
  };

  // 初始单位子句
  for (const auto &clause : cnf.clauses) {
    if (clause.size() == 1) {
      if (!enqueue_unit(clause[0]))
        return false;
    }
  }

  bool changed = true;
  while (changed) {
    changed = false;

    // 传播现有队列
    while (!unit_queue.empty()) {
      unit_queue.pop(); // 赋值已记录，实际传播在下面遍历子句时完成
    }

    std::vector<Clause> new_clauses;
    new_clauses.reserve(cnf.clauses.size());

    for (const auto &clause : cnf.clauses) {
      bool satisfied = false;
      Clause trimmed;

      for (int lit : clause) {
        int var = std::abs(lit);
        int8_t val =
            (var < static_cast<int>(assign.size())) ? assign[var] : 0;

        if (val == 0) {
          trimmed.push_back(lit); // 未赋值，保留
        } else if ((val == 1 && lit > 0) || (val == -1 && lit < 0)) {
          satisfied = true; // 子句已满足，忽略剩余文字
          break;
        } else {
          // val 与 lit 极性相反，丢弃该文字
        }
      }

      if (satisfied) {
        continue; // 丢弃已满足子句
      }

      if (trimmed.empty()) {
        return false; // 产生空子句 → UNSAT
      }

      if (trimmed.size() == 1) {
        if (!enqueue_unit(trimmed[0]))
          return false;
        changed = true;
      }

      new_clauses.push_back(std::move(trimmed));
    }

    cnf.clauses.swap(new_clauses);
  }

  applyAssignmentsToAtoms(assign, atoms);
  return true;
}

} // namespace REGSplit
