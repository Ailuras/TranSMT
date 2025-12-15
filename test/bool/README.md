# Boolean Layer Test Suite

验证 REG-Split Boolean Processor 核心功能的测试套件。

## 运行测试

```bash
./test/bool/run_tests.sh
```

## 测试用例

### 1-7: 基础功能测试

[之前的测试保持不变...]

### 8. Tautology (`08_tautology.smt2`) ⚠️

**测试目标**：恒真公式 (A ∨ ¬A)  
**内容**：`(or (= (str.len x) 5) (not (= (str.len x) 5)))`  
**观察**：

- SMTParser 将 `(not (= ...))` 转换为 `(distinct ...)`
- 因此注册了 **2 个不同的 Atom**，而非同一 Atom 的正负极性
- 生成 1 个 clause（含 2 个 literal）
- **无法在布尔层识别为恒真**

**结论**：Tautology 检测需要理论层支持（Theory Solver 需要知道 `=` 和 `distinct` 互为否定）

---

### 9. Contradiction (`09_contradiction.smt2`) ⚠️

**测试目标**：矛盾公式 (A ∧ ¬A)  
**内容**：`(and (= (str.len x) 5) (not (= (str.len x) 5)))`  
**观察**：

- 同样因为 Parser 变换，注册了 2 个不同 Atom
- 生成 2 个 unit clause
- 两个都被传播，但**未检测到冲突**

**结论**：理论矛盾需要在 Theory Solver 层检测，布尔层只能检测结构矛盾

---

### 10. Unit Conflict (`10_unit_conflict.smt2`)

**测试目标**：通过 Unit Propagation 引发的冲突  
**内容**：`(and A (or (not A) B))`，其中 A 是 unit，传播后发现矛盾  
**预期**：

- 正常传播和处理

---

## 重要发现

### SMTParser 的行为

- `(not (= a b))` → `(distinct a b)` (不同的 Atom!)
- `(not (< a b))` → `(>= a b)` (不同的 Atom!)

这意味着：

1. ✅ **布尔层**：只处理 AND/OR/NOT 的**结构**，将 `(= ...)` 视为 opaque atom
2. ✅ **理论层**：负责理解 `=` vs `distinct` 的语义关系

### 分层职责

| 层次 | 职责 | 示例 |
|------|------|------|
| Boolean Layer | 检测**结构矛盾** | `(and A (not A))` where A is same atom pointer |
| Theory Layer | 检测**语义矛盾** | `(= x 5)` ∧ `(distinct x 5)` |

这是 CDCL(T) 架构的标准设计。

## 验证要点

✅ **Atom 去重**：相同表达式只注册一次  
✅ **CNF 转换**：AND/OR 正确处理  
✅ **Unit Propagation**：单元子句正确传播  
⚠️ **理论矛盾**：需要 Theory Solver（未来的 RegexProcessor/ArithProcessor）
