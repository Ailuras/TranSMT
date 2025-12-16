# REG-Split (C++ Version)

High-performance SMT preprocessor for string constraints, migrated from Python to C++.

## Overview

REG-Split parses SMT2 files with string regex constraints and generates "splitting lemmas" to assist SMT solvers. The C++ implementation aims for high performance, strict type safety, and better memory management suitable for large-scale benchmarks.

## Build & Run

### Prerequisites

* C++17 compliant compiler (GCC 7+, Clang 6+, MSVC 2017+)
* CMake 3.10+
* GMP and MPFR libraries
* Make (optional)

### Building

```bash
# Build the project
mkdir build && cd build
cmake ..
make -j4

# Or use make wrapper
make
```

### Usage

```bash
./build/REG-Split <input.smt2> [output.smt2] [options]
```

**Options:**

* `-l, --level <0-5>`: Set logging verbosity (0=Noisy, 5=Silent). Default 3.

### Testing

```bash
# Run all tests
./test/run_tests.sh
```

---

## Architecture

### Module Structure

```
src/
├── common/          # Utility modules
│   ├── Logger.h     # Logging infrastructure
│   ├── Types.h      # Type definitions (NodeRef, LitId, etc.)
│   ├── Comment.*    # Human-readable comment generation
│   └── Rewriter.*   # Expression rewriting/normalization
│
├── bool/            # Boolean/CNF processing
│   └── BoolProcessor.*   # CNF conversion, unit propagation, DPLL
│
├── theory/          # Theory lemma generation
│   ├── RegexInfo.*          # Regex metadata extraction (chars, pattern info)
│   ├── CharSimplifier.*     # Character-based regex simplification
│   ├── SplitProcessor.*     # Split point lemmas (unique char splitting)
│   ├── LengthProcessor.*    # Length constraint lemmas (bias/base GCD)
│   └── SubsumptionProcessor.*  # Kleene star containment detection
│
├── Processor.*      # Main processing pipeline orchestration
├── InfoManager.*    # Central state management (atoms, lemmas, variables)
└── main.cpp         # Entry point
```

### Data Flow

```
Input SMT2 → Parser → InfoManager → BoolProcessor → [Theory Processors] → Output SMT2
                                          ↓
                           ┌──────────────┼──────────────┐
                           ↓              ↓              ↓
                    CharSimplifier  SplitProcessor  LengthProcessor
                                                         ↓
                                               SubsumptionProcessor
```

---

## Implemented Features

### 1. Boolean Processing (`bool/BoolProcessor`)

- CNF conversion from arbitrary formulas
* Unit propagation and pure literal elimination
* Atom deduplication and status tracking
* Parser synchronization

### 2. Character Simplification (`theory/CharSimplifier`)

- Collects allowed characters from regex constraints
* Removes disallowed characters from patterns
* Rewrites simplified regex back to atoms

### 3. Split Lemma Generation (`theory/SplitProcessor`)

- Identifies unique characters in `str.++` expressions
* Splits constraints at unique character points
* **Safeguards:**
  * `MAX_SPLIT_DEPTH = 2` prevents infinite splitting
  * Only original variables split (temp vars like `x_left_1` blocked)
  * Tracks split depth per variable

### 4. Length Constraint Lemmas (`theory/LengthProcessor`)

- Computes bias (fixed length parts) from regex
* Computes base (GCD of repeating parts)
* Generates: `len(x) - bias >= 0` and `(len(x) - bias) mod base == 0`
* Uses Parser factory methods (mkConstInt, mkOper)

### 5. Subsumption Detection (`theory/SubsumptionProcessor`)

- Detects Kleene star containment: `[a]* ⊆ [a|b]*`
* Generates implication lemmas: `¬(x in R1) ∨ (x in R2)`

### 6. Utilities (`common/`)

- **Comment**: Converts DAGNode to human-readable format
* **Rewriter**: Flattens concat/union, removes empty strings, merges Kleene stars

---

## Test Suite

Located in `test/` directory, organized by category:

| Category | Tests | Description |
|----------|-------|-------------|
| `bool/`  | 17    | CNF, propagation, tautology, contradiction |
| `theory/`| 5     | Comments, rewriter, char simplify, length, subsumption |
| `split/` | 2     | Split lemma generation |

Run: `./test/run_tests.sh`

---

## Known Issues

* Some complex regex patterns (e.g., `re.range`) may cause crashes in certain code paths
* Character simplification can sometimes merge distinct patterns unexpectedly

---

## Python Reference

The original Python implementation is in `python/REG-Split.py`. Key classes:
* `InfoManager`: Manages literals, clauses, variables
* `LemmaGenerator`: Generates splitting lemmas
* `RegexProcessor`: Regex analysis and manipulation

---

## Future Work

* [ ] Complete variable equation generation (`get_equal_expr`)
* [ ] Improve regex range handling
* [ ] Add benchmarking infrastructure
* [ ] Performance optimization for large formulas
