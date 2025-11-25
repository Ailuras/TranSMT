# 求解器结果分析工具集

## 概述

- `aggregate.py`：聚合 Converted 求解器日志为 Excel 报告
- `aggregate_split.py`：聚合 Split 求解器日志为 Excel 报告
- `compare.py`：对比两个 Split 版本的结果变化
- `collect.py`：从报告中按一致性类型收集用例

## aggregate.py（日志聚合）

### 特性
- 输入灵活：读取日志内 `SOLVER:`，可扫描 `results/` 或传入任意文件/目录
- 结果标准化：`SAT/UNSAT/UNKNOWN/TIMEOUT/ERROR`（`TIMEOUT` 由 `TIMEOUT: <sec>s` 与 `DURATION_SEC` 判断）
- 元数据推导：由转换路径推导 `mode/type/subcategory` 与 `original_file`
- 报表友好：结果着色、自动列宽（常数+系数）

### 用法
```bash
# 扫描 results/ 下所有 .log（推荐）
python3 scripts/report/aggregate.py

# 指定文件或目录（递归查找 .log，可混合）
python3 scripts/report/aggregate.py logs/a.log logs_dir/ other/*.log

# 自定义输出与编码
python3 scripts/report/aggregate.py --output charts/result.xlsx --encoding utf-8
```

### 输出
- Results 工作表：
  - 基础列：`original_file | mode | type | subcategory | consistency`
  - 每求解器：`<solver>_result | <solver>_time | <solver>_path | <solver>_output`
  - 着色：`SAT` 绿、`UNSAT` 红、`UNKNOWN` 黄、`TIMEOUT` 浅绿灰、`ERROR` 灰
- Statistics 工作表：Overall、Consistency、By Mode、By Type 的计数与时间统计（含 `TIMEOUT`）

一致性分类：
- Consistent：全为 SAT 或全为 UNSAT
- Conflict：同时出现 SAT 与 UNSAT
- Hard：仅包含 `UNKNOWN/TIMEOUT/ERROR`
- Error：全为非标准结果（不在 `SAT/UNSAT/UNKNOWN/TIMEOUT` 内）
- Other：其他混合

日志区块示例：
```
Solver: z3-seq
File: benchmarks/Converted/z3-seq/RA/Strings/sub/example.smt2
Status: SUCCESS
Timeout: 60s
Duration_sec: 1.23
Exit_code: 0
-----------------------------------------------------------
sat
```

## aggregate_split.py（Split日志聚合）

### 特性
- 专为 Split 版本设计：所有求解器处理同一份例子（无 mode 变体）
- 自动提取元数据：从路径推导 `type` 与 `subcategory`（如 `benchmarks/SplitSMT/Auto/easy/...`）
- 简化列结构：每求解器仅 `<solver>_result | <solver>_time | <solver>_output`（无 `_path` 列）
- 完整统计：按 Type、Subcategory 分组统计

### 用法
```bash
# 扫描 results/split/ 下所有 .log（推荐）
python3 scripts/report/aggregate_split.py results/split/

# 指定具体求解器目录
python3 scripts/report/aggregate_split.py results/split/z3-split/ results/split/cvc5-split/

# 自定义输出
python3 scripts/report/aggregate_split.py results/split/ --output charts/result-split.xlsx
```

### 输出
- Results 工作表：
  - 基础列：`file | original | type | subcategory | consistency`
  - 每求解器：`<solver>_result | <solver>_time | <solver>_output`
  - 着色：同 `aggregate.py`
- Statistics 工作表：
  - Overall Statistics：总体统计
  - Result Consistency Analysis：一致性分类统计
  - Detailed Consistency Breakdown：每类一致性的 Type/Subcategory 分布
  - Statistics by Type：按类型分组统计
  - Statistics by Subcategory：按子类别分组统计

路径解析与映射示例：
```
Split 文件:    benchmarks/SplitSMT/Auto/easy/example.smt2
                              ↓    ↓
                            type  subcategory
原始文件:      benchmarks/Original/Auto/easy/example.smt2
```

注意：原始文件路径通过将路径中的 `SplitSMT` 替换为 `Original` 生成

## compare.py（版本对比）

对比两个 Split 版本的求解结果，分析求解器结果的变化情况。

### 特性
- 自动匹配两个版本的共同文件
- 为每个求解器生成变化描述（如 `SAT -> UNSAT`）
- 智能分类整体变化情况
- 生成详细的统计分析

### 用法
```bash
# 基本用法
python3 scripts/report/compare.py charts/result-split-old.xlsx charts/result-split.xlsx

# 指定输出文件
python3 scripts/report/compare.py old.xlsx new.xlsx --output charts/comparison.xlsx
```

### 输出
- Comparison 工作表：
  - 基础列：`file | original | type | subcategory | consistency`
  - 每求解器：`<solver>_change`（变化描述）
- Statistics 工作表：
  - Overall Change Statistics：每个求解器的详细变化统计
  - Overall Consistency Analysis：整体变化分类统计
  - Detailed Consistency Breakdown：按 Type/Subcategory 分组的详细信息

### 变化分类

**单个求解器变化：**
- `SAT -> SAT` / `UNSAT -> UNSAT` 等：结果保持一致
- `ERROR/TIMEOUT/UNKNOWN -> SAT/UNSAT`：改进
- `SAT/UNSAT -> ERROR/TIMEOUT/UNKNOWN`：退化
- `SAT <-> UNSAT`：冲突

**整体一致性分类：**
- **Consistent**：所有求解器结果都保持不变
- **Improve**：有求解器从 ERROR/TIMEOUT/UNKNOWN 变成 SAT/UNSAT
- **Decline**：有求解器从 SAT/UNSAT 变成 ERROR/TIMEOUT/UNKNOWN
- **Conflict**：任意求解器出现 SAT ↔ UNSAT 变化（**关键问题**）
- **Other**：其他混合情况（如同时有 Improve 和 Decline）

### 结果示例
```
Summary:
  Consistent: 981   # 结果完全一致
  Improve: 179      # 有改进
  Decline: 41       # 有退化
  Conflict: 5       # 有冲突（需重点关注）
  Other: 144        # 混合情况
```

