# collect.py（用例收集）

基于 `scripts/report/aggregate.py` 生成的 Excel（`Results` 工作表），按一致性或指定求解器的结果筛选用例，并复制对应的 `path + filename`。支持保持原目录结构或展平并重命名，支持复制前清空输出目录。

求解器表达式支持：
- AND：`+`、`&`、`&&`、`and`
- OR：`,`、`||`、`|`、`or`
推荐用 `+` 表示 AND、`,` 表示 OR，可避免 shell 对 `&`/`||` 的特殊处理。

## 用法示例
```bash
# 收集一致性为 Other 的用例（保持原目录结构）
python3 scripts/collect/collect.py charts/result.xlsx --consistency Other

# 收集 z3 和 cvc5 都是 TIMEOUT 的用例（AND 可用 + 或 &）
python3 scripts/collect/collect.py charts/Norn.xlsx --result TIMEOUT --solvers z3+cvc5

# 收集 z3 或 cvc5 任一为 TIMEOUT 的用例（OR 可用 , 或 ||）
python3 scripts/collect/collect.py charts/result.xlsx --result TIMEOUT --solvers z3,cvc5

# 展平并重命名：复制到同一目录下，文件名变为 suite+category+filename
python3 scripts/collect/collect.py charts/result.xlsx --consistency Other --flatten --output /tmp/collected

# 清空输出目录后再复制
python3 scripts/collect/collect.py charts/result.xlsx --consistency Other --clear-output --output /tmp/collected

# 仅预览（不复制）
python3 scripts/collect/collect.py charts/result.xlsx --result TIMEOUT --solvers z3 --dry-run
```

## 参数与规则
- `xlsx_file`：`aggregate.py` 生成的 Excel（默认读取 `Results` 工作表）。
- `--consistency`：按一致性筛选（如 `Consistent`、`Conflict`、`Hard`、`Error`、`Other`），缺省则不过滤。
- `--result`：目标求解结果（如 `TIMEOUT`、`UNKNOWN`、`SAT`、`UNSAT` 等）。
- `--solvers`：求解器表达式，使用 `&` 表示“都满足”，`||` 表示“满足其一”。
  - 例：`z3&cvc5` → z3 和 cvc5 结果都等于 `--result`
  - 例：`z3||cvc5` → z3 或 cvc5 任一结果等于 `--result`
  - 若提供 `--solvers` 但未给 `--result`，默认按 `TIMEOUT` 过滤。
- `--output`：输出目录前缀（默认命令执行的当前目录）。
- `--flatten`：不保持目录结构，文件名重命名为 `suite+category+filename`。
- `--clear-output`：复制前清空输出目录（默认不清空，直接覆盖同名文件）。
- `--dry-run`：仅打印将要复制的文件，不执行复制。

## collect_compare.py（对比表收集）

针对 `scripts/compare/compare.py` 生成的 `compare.xlsx`（`Comparison` 工作表），收集 `consistency` 为 `Conflict` 的用例。支持两种模式：
- **收集模式**（默认）：将冲突用例复制到指定输出目录。
- **筛选模式**（`--filter`）：在原始文件夹中删除未出现在表格中的例子。

### 用法示例
```bash
# 收集冲突用例（保持目录结构，默认使用 path_1）
python3 scripts/collect/collect_compare.py charts/compare.xlsx --output /tmp/conflicts

# 使用第二份报表的路径，展平并重命名
python3 scripts/collect/collect_compare.py charts/compare.xlsx --source-index 2 --flatten --output /tmp/conflicts

# 复制前清空输出目录
python3 scripts/collect/collect_compare.py charts/compare.xlsx --clear-output --output /tmp/conflicts

# 筛选模式：在原始文件夹中删除未出现在表格中的例子
python3 scripts/collect/collect_compare.py charts/compare.xlsx --filter --output test/norn

# 筛选模式：使用 path_2 列确定要保留的例子
python3 scripts/collect/collect_compare.py charts/compare.xlsx --filter --output test/norn --source-index 2

# 筛选模式：仅预览将要删除的文件
python3 scripts/collect/collect_compare.py charts/compare.xlsx --filter --output test/norn --dry-run
```

### 参数
- `xlsx_file`：`compare.py` 生成的对比表（`Comparison` 工作表）。
- `--source-index`：选择使用哪一列路径，`1` 或 `2`（默认 `1`），对应 `Comparison` 表中第一/第二个 `path_*` 列（顺序与 compare 输入文件一致）。在筛选模式下，用于确定要保留的例子。
- `--output`：输出目录（默认当前工作目录）。使用 `--filter` 时，此参数为用于筛选的路径（必需）。
- `--filter`：筛选模式，在原始文件夹中删除未出现在表格中的例子。使用此参数后，`--output` 的含义变为筛选路径。
- `--flatten`：不保持目录结构，文件名重命名为 `suite+category+filename`（筛选模式下无效）。
- `--clear-output`：复制前清空输出目录（默认不清空，直接覆盖，筛选模式下无效）。
- `--dry-run`：仅打印将要执行的操作，不实际执行。复制模式下显示将要复制的文件，筛选模式下显示将要删除的文件。

## 依赖
```bash
pip install openpyxl
```
