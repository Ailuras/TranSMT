# Check Scripts

该目录包含用于检查和比较求解器结果的工具。

## check.py

该脚本用于在单个 SMT-LIB 文件上运行所有绑定的求解器，并比较它们的输出结果。

### 功能

- 支持多个求解器：z3、z3-noodler、cvc5、ostrich
- 自动根据系统平台选择对应的求解器脚本（macOS 使用 `solvers/macos/`，Linux 使用 `solvers/linux/`）
- 可设置每个求解器的超时时间
- 可选择运行特定的求解器子集
- 显示每个求解器的状态、运行时间和退出码
- 显示详细的输出信息或仅显示摘要
- 当不同求解器结果不一致时返回非零退出码

### 使用方法

基本用法：

```bash
python3 scripts/check/check.py <smt_file>
```

运行指定的求解器：

```bash
python3 scripts/check/check.py <smt_file> --solvers z3 cvc5
```

设置超时时间（秒）：

```bash
python3 scripts/check/check.py <smt_file> --timeout 600
```

仅显示摘要表格，不显示详细输出：

```bash
python3 scripts/check/check.py <smt_file> --no-details
```

### 参数说明

- `smt_file`: 要测试的 SMT-LIB v2 文件路径（必需）
- `--timeout <秒数>`: 每个求解器的超时时间，默认为 300 秒
- `--no-details`: 只打印摘要表格，不输出 stdout/stderr 详细信息
- `--solvers <求解器列表>`: 可选，指定要运行的求解器子集。可用选项：z3、z3-noodler、cvc5、ostrich。默认运行所有求解器

### 输出说明

脚本会输出一个摘要表格，显示每个求解器的：

- **Solver**: 求解器名称
- **Status**: 求解结果状态（sat/unsat/unknown/timeout/error/missing/permission/ok）
- **Time**: 运行时间
- **Exit**: 退出码

如果未使用 `--no-details` 选项，还会显示每个求解器的详细输出（stdout 和 stderr）。

### 平台支持

脚本会自动检测运行平台并选择对应的求解器脚本：

- **macOS** (darwin): 使用 `solvers/macos/{solver}/run.sh`
- **Linux**: 使用 `solvers/linux/{solver}/run.sh`

如果运行在不支持的平台上，脚本会显示明确的错误信息。

### 返回值

- `0`: 所有求解器结果一致（或无错误）
- `1`: 不同求解器给出了不同的结果状态
- `2`: 参数错误、文件不存在或求解器脚本未找到

### 示例

```bash
python3 scripts/check/check.py test/1.smt2

Solver       Status     Time     Exit
----------------------------------------
z3           sat        0.05s    0
z3-noodler   sat        0.03s    0
cvc5         sat        0.08s    0
ostrich      sat        0.12s    0
```

## check_all.py

该脚本对单个输入公式进行完整的模式转化与求解测试。它会自动生成 12 个临时转化后的公式（3 种模式 × 4 种求解器），然后让每个求解器分别求解其对应的 3 个模式变体。

### 功能

- 自动调用 `prepare.py` 的转化逻辑，为每个求解器和模式组合生成转化后的文件
- 支持 3 种模式：UF、RA、REC
- 支持 4 种求解器：z3、z3-noodler、cvc5、ostrich
- 每个求解器求解其对应的 3 个模式文件（共 12 次求解任务）
- 自动清理临时文件（可选择保留）
- 显示详细的结果矩阵（求解器 × 模式）
- 检测冲突的求解结果

### 使用方法

基本用法：

```bash
python3 scripts/check/check_all.py <smt_file>
```

设置超时时间：

```bash
python3 scripts/check/check_all.py <smt_file> --timeout 600
```

保留临时文件用于调试：

```bash
python3 scripts/check/check_all.py <smt_file> --keep-temp
```

仅显示摘要：

```bash
python3 scripts/check/check_all.py <smt_file> --no-details
```

### 参数说明

- `smt_file`: 要测试的 SMT-LIB v2 文件路径（必需）
- `--timeout <秒数>`: 每个求解器的超时时间，默认为 300 秒
- `--no-details`: 只打印摘要表格，不输出 stdout/stderr 详细信息
- `--no-color`: 禁用彩色输出
- `--keep-temp`: 执行后保留临时转化文件（默认自动清理）

### 输出说明

脚本会输出结果矩阵，显示每个求解器在各个模式下的求解结果：

```
Solver         Mode   Status       Time
----------------------------------------
z3             UF     sat          0.05s
               RA     sat          0.06s
               REC    sat          0.04s
----------------------------------------
z3-noodler     UF     sat          0.03s
               RA     sat          0.04s
               REC    sat          0.03s
----------------------------------------
cvc5           UF     sat          0.08s
               RA     sat          0.09s
               REC    sat          0.07s
----------------------------------------
ostrich        UF     sat          0.12s
               RA     sat          0.11s
               REC    sat          0.10s
----------------------------------------
```

状态说明：
- **sat**: 可满足
- **unsat**: 不可满足
- **unknown**: 未知
- **timeout**: 超时（运行时间超过设定的 timeout 值）
- **error**: 执行错误

### 工作流程

1. 读取输入的 SMT2 文件
2. 在临时目录中为每个（求解器，模式）组合生成转化后的文件
3. 每个求解器依次运行其 3 个模式的转化文件
4. 汇总并展示所有结果
5. 分析是否存在冲突的求解结果
6. 清理临时文件（除非使用 `--keep-temp`）

### 返回值

- `0`: 所有求解结果一致且有效
- `1`: 检测到冲突的求解结果或无有效结果
- `2`: 参数错误、文件不存在或求解器配置问题

### 示例

```bash
python3 scripts/check/check_all.py test/1.smt2

Preparing transformed files for all mode×solver combinations...
Temporary directory: /tmp/check_all_abc123/
Prepared 12 files.

Running solvers (each solver on its 3 mode variants)...

Solver         Mode   Status       Time
----------------------------------------
z3             UF     sat          0.05s
               RA     sat          0.06s
               REC    sat          0.04s
----------------------------------------
z3-noodler     UF     sat          0.03s
               RA     sat          0.04s
               REC    sat          0.03s
----------------------------------------
cvc5           UF     sat          0.08s
               RA     sat          0.09s
               REC    sat          0.07s
----------------------------------------
ostrich        UF     sat          0.12s
               RA     sat          0.11s
               REC    sat          0.10s
----------------------------------------

Cleaned up temporary directory.
```
