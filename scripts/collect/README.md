# collect.py（用例收集）

基于 `scripts/report/aggregate.py` 生成的 Excel（`Results` 工作表），按一致性或指定求解器的结果筛选用例，并复制对应的 `path + filename`。去掉了体积/数量/展平等附加功能，保持精简。

求解器表达式支持：
- AND：`+`、`&`、`&&`、`and`
- OR：`,`、`||`、`|`、`or`
推荐用 `+` 表示 AND、`,` 表示 OR，可避免 shell 对 `&`/`||` 的特殊处理。

## 用法示例
```bash
# 收集一致性为 Other 的用例
python3 scripts/collect/collect.py charts/result.xlsx --consistency Other

# 收集 z3 和 cvc5 都是 TIMEOUT 的用例（AND 可用 + 或 &）
python3 scripts/collect/collect.py charts/Norn.xlsx --result TIMEOUT --solvers z3+cvc5

# 收集 z3 或 cvc5 任一为 TIMEOUT 的用例（OR 可用 , 或 ||）
python3 scripts/collect/collect.py charts/result.xlsx --result TIMEOUT --solvers z3,cvc5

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
- `--dry-run`：仅打印将要复制的文件，不执行复制。

## 依赖
```bash
pip install openpyxl
```
