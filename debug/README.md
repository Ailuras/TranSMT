# Semi-Linear Set Demo

This demo implements **semi-linear set computation** for computing length constraints from regular expressions. It's a standalone prototype for the new `LengthProcessor` in REG-Split.

## 🎯 Purpose

Generate precise length constraints for string regex constraints to enable early conflict detection in SMT solving:

```smt2
(assert (str.in.re x (re.++ (re.* (str.to.re "ab")) (str.to.re "a"))))
```

Generates constraint:
```
len(x) >= 1 ∧ len(x) ≠ 2
```

## 📁 Files

| File | Description |
|------|-------------|
| `SemiLinearSet.h/cpp` | Data structures: `LinearSet(b,g,E)`, `SemiLinearSet` |
| `FrobeniusUtil.h/cpp` | GCD, Frobenius numbers, exception set computation |
| `SemiLinearOperations.h/cpp` | concat, union, star, plus, optional operations |
| `test_frobenius.cpp` | Unit tests for Frobenius utilities |
| `test_operations.cpp` | Unit tests for operations |
| `demo_main.cpp` | Comprehensive demonstration with examples |

## 🔧 Building

```bash
cd debug
mkdir build && cd build
cmake ..
make -j4
```

## 🚀 Running

```bash
# Run Frobenius tests
./test_frobenius

# Run operations tests
./test_operations

# Run full demo
./demo
```

## 📖 Theory

### Semi-Linear Sets

A **linear set** `(b, g, E)` represents:
```
{n : n ≥ b ∧ n ≡ b (mod g) ∧ n ∉ E}
```

Where:
- `b`: base (minimum value)
- `g`: period (0 = singleton)
- `E`: finite exception set

A **semi-linear set** is a union of linear sets (disjunctive normal form).

### Frobenius Numbers

For coprime `a, b`:
```
F(a,b) = ab - a - b
```

All integers `> F(a,b)` can be represented as `k₁·a + k₂·b` (k₁,k₂ ≥ 0).

Example: `F(3,5) = 7`
- Cannot represent: {1, 2, 4, 7}
- Can represent: {0, 3, 5, 6, 8, 9, 10, ...}

### Operations

| Operation | Formula | Example |
|-----------|---------|---------|
| **Concat** | `(b₁+b₂, gcd(g₁,g₂), E')` | `(ab)* · (bcd)*` → `(0, 1, {1})` |
| **Union** | Keep disjunctive | `(aa)* \| (aaa)*` → 2 disjuncts |
| **Star** | `(0, gcd(bases+periods), E')` | `(abc)*` → `(0, 3, {})` |
| **Plus** | `L · L*` | `(abc)+` → `(3, 3, {})` |
| **Optional** | `{0} ∪ L` | `(abc)?` → `{0, 3}` |

## 🔍 Key Examples

### Example 1: (ab)*(bcd)*a

```
(ab)* = (0, 2, {})       // {0, 2, 4, 6, ...}
(bcd)* = (0, 3, {})      // {0, 3, 6, 9, ...}
a = (1, 0)               // {1}

Step 1: (ab)* · (bcd)* = (0, gcd(2,3)=1, {1})  // {0, 2, 3, 4, 5, ...} \ {1}
Step 2: Result · a = (1, 1, {2})               // {1, 3, 4, 5, ...} \ {2}
```

**Generated constraint**: `len(x) ≥ 1 ∧ len(x) ≠ 2`

### Example 2: (aa)* | (aaa)*

```
(aa)* = (0, 2, {})       // {0, 2, 4, 6, 8, 10, ...}
(aaa)* = (0, 3, {})      // {0, 3, 6, 9, 12, ...}

Result: 2 disjuncts (NOT merged!)
```

**Critical**: If incorrectly merged to `gcd(2,3)=1`, would claim all lengths valid. But `{1, 5, 7, 11, 13, ...}` are NOT in the language!

**Generated constraint**: `(len(x) mod 2 = 0) ∨ (len(x) mod 3 = 0)`

## 📊 Performance

### Frobenius Bounds

| (a, b) | F(a,b) | \|Exceptions\| |
|--------|--------|----------------|
| (2, 3) | 1 | 1 |
| (3, 5) | 7 | 4 |
| (5, 7) | 23 | 12 |
| (13, 17) | 191 | 96 |

Formula: `|E| = (a-1)(b-1)/2`

### Complexity Control

- **Max disjuncts**: 16 (configurable)
- **Max exceptions**: 50 (configurable)
- **Frobenius bound**: Estimated using `max(periods)²`

## 🎓 Next Steps

1. ✅ Verify algorithm correctness with tests
2. ✅ Validate against known examples
3. 🔄 Migrate to production code (`src/theory/lemma/`)
4. 🔄 Integrate with SMTParser DAGNode traversal
5. 🔄 Generate SMT constraints from semi-linear sets

## 📚 References

- Parikh's Theorem: Language length sets are semi-linear
- Frobenius Problem: Coin problem in number theory
- [Catra (2024)](https://github.com/amandasystems/catra): Constraint-based Parikh images
- Z3str3, CVC4: Modern string solvers using length reasoning

## 👨‍💻 Author

Demo implementation for REG-Split length constraint generation.
Date: 2025-12-25
