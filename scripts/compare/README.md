# compare.py（报表对比）

对比两个 `aggregate.py` 生成的 Excel（默认 `Results` 工作表），以 `filename + category` 为键（忽略 `suite` 和 `path`），检查同一用例在两份报表中的 SAT/UNSAT 是否一致。

## 对比逻辑
- 仅处理两份报表中 `consistency` 为 `Consistent` 或 `Other` 的行。
- 从各求解器的 `<solver>_result` 列里提炼结果：如果同一行有 SAT 且没有 UNSAT，则视为 SAT；有 UNSAT 且没有 SAT，则视为 UNSAT；否则跳过该行（混合/缺失不参与对比）。
- 以 `filename + category` 为唯一键匹配两个表：
  - 双方都有可用结果且相同 → `Consistent`
  - 双方都有可用结果但不同 → `Conflict`
  - 只有一侧有可用结果 → `Missing`
- 输出列：`filename | suite | category | consistency | result_<A> | result_<B>`（<A>/<B> 取输入文件名 stem，空格替换为 `_`），不包含 `path`，方便比较不同目录下的同名用例。`suite` 为匹配到的行（优先取第一个表）的 suite 信息，仅作参考。

## 用法示例
```bash
# 生成对比结果，默认写入 charts/compare.xlsx，列名如 result_a → result_a.xlsx 的 stem
python3 scripts/compare/compare.py charts/a.xlsx charts/b.xlsx

# 自定义输出路径
python3 scripts/compare/compare.py charts/a.xlsx charts/b.xlsx --output charts/norn-compare.xlsx
```

## 参数
- `xlsx_a`：第一份报表（aggregate.py 生成）。
- `xlsx_b`：第二份报表。
- `--output`：输出对比结果的 Excel 路径，默认 `charts/compare.xlsx`。

## 输出
- 工作表 `Comparison`，包含 `filename | suite | category | consistency | result_<A> | result_<B>`（来自输入文件名 stem）。
- `consistency` 着色：相同为绿色（Consistent）、不同为红色（Conflict）、只有单边结果为灰色（Missing）。
