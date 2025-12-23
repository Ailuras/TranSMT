# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

REG-Split is a high-performance C++ SMT preprocessor for string constraints. It parses SMT2 files containing string regex constraints and generates "splitting lemmas" to assist SMT solvers. Migrated from Python to C++17 for performance, type safety, and better memory management.

**Language**: C++17
**Build System**: CMake 3.10+
**Key Dependencies**: GMP, MPFR, SMTParser (in `external/SMTParser/`)

## Essential Commands

### Build
```bash
# Full build
mkdir build && cd build
cmake ..
make -j4

# Or use convenience wrapper
make
```

**Note**: On macOS, ensure GMP and MPFR are installed via Homebrew (`brew install gmp mpfr`). CMake automatically searches Homebrew paths.

### Test
```bash
./test/run_tests.sh
```
Tests are categorized in `test/` (simplify/char, bool, theory, split). Test runner outputs colored results and stores logs in `test/output/`.

### Run
```bash
./build/REG-Split <input.smt2> [output.smt2] [-l <level>]
```
**Options:**
- `-l, --level <0-5>`: Logging verbosity (0=DEBUG/Noisy, 3=Default, 5=Silent)

## High-Level Architecture

### Two-Phase Processing Pipeline

```
Input SMT2 → Parser → [Preprocess Phase] → [Theory Phase] → Output SMT2
                             ↓                    ↓
                   Lemma → Simplify → SAT    Lemma Gen → Simplify
```

**Phase 1 - Preprocessing** (`src/preprocess/`):
- Three-stage pipeline orchestrated by `PreprocessManager`:
  1. **Lemma Processing**: Convert queued formulas to CNF using `TseitinEncoder`
  2. **Simplification**: Apply atom simplifications, deduplicate equivalent atoms
  3. **SAT Processing**: Run `SatProcessor` (unit propagation, pure literal elimination)

**Phase 2 - Theory** (`src/theory/`):
- Theory-aware lemma generation and simplification
- `TheoryManager` orchestrates simplifiers and lemma generators via registry pattern
- Lemma generators: `LengthProcessor`, `SplitProcessor` (MAX_SPLIT_DEPTH=2), `SubsumptionProcessor`
- Simplifiers: `CharSimplifier` (collects allowed chars, removes disallowed patterns)

**CEGAR Loop**: Iterates between preprocessing and theory phases up to `MAX_ITERATIONS=4` until fixed-point (empty queues) is reached.

### Unified Context Architecture

**Context** (`src/Context.h/.cpp`) is the central state manager with:
- **Direct atom↔index mapping**:
  - `atom_to_index_`: HashMap for O(1) atom → index lookup
  - `atom_infos_`: Vector for O(1) index → AtomInfo lookup
  - Recently refactored to remove intermediate `bool_var` layer
- **Tombstone deletion**: Removed atoms marked with `nullptr` in `atom_infos_`
- **Queue-based processing**:
  - `lemma_queue_`: Pending formulas for CNF conversion
  - `simplify_queue_`: `(atom_index, new_atom)` pairs for atom replacement
- **Variable tracking**: `var_infos_` stores variable metadata (name, sort, allowed_chars)
- **CNF storage**: `cnf_` contains all generated clauses

### Plugin Architecture

**Simplifiers** (`src/theory/simplify/`):
- Base class: `Simplifier` with virtual `process(AtomInfo&)` method
- Registry: `SimplifierRegistry` auto-discovers and executes all registered simplifiers
- Optional `shouldProcess()` filter per atom type

**Lemma Generators** (`src/theory/lemma/`):
- Base class: `LemmaGenerator` with virtual `process(AtomInfo&)` method
- Registry: `LemmaRegistry` manages lemma generator lifecycle
- Tracking to avoid re-processing atoms across CEGAR iterations

## Key Components

### Core Orchestration
- **[Processor.h/.cpp](src/Processor.h)**: Main pipeline orchestrator, entry point for processing loop
- **[Context.h/.cpp](src/Context.h)**: Central state management, atom/CNF/variable storage
- **[main.cpp](src/main.cpp)**: CLI argument parsing, file I/O, exception handling

### Preprocessing (`src/preprocess/`)
- **[PreprocessManager](src/preprocess/PreprocessManager.h)**: Three-phase orchestrator (Lemma → Simplify → SAT)
- **[Rewriter](src/preprocess/Rewriter.h)**: Expression normalization (flattens concat/union, removes empty strings, merges Kleene stars)
- **[SatProcessor](src/preprocess/SatProcessor.h)**: Lightweight CNF SAT processor with unit propagation to fixed-point

### Theory (`src/theory/`)
- **[TheoryManager](src/theory/TheoryManager.h)**: Orchestrates simplifiers and lemma generators
- **[CharSimplifier](src/theory/simplify/CharSimplifier.h)**: Character-based regex simplification
- **[LengthProcessor](src/theory/lemma/LengthProcessor.h)**: Generates length constraint lemmas (bias/GCD analysis)
- **[SplitProcessor](src/theory/lemma/SplitProcessor.h)**: Identifies split points in `str.++` expressions (MAX_SPLIT_DEPTH=2)
- **[SubsumptionProcessor](src/theory/lemma/SubsumptionProcessor.h)**: Detects Kleene star containment (e.g., `[a]* ⊆ [a|b]*`)

### Utilities (`src/utils/`)
- **[Types.h](src/utils/Types.h)**: Core type definitions (`AtomInfo`, `VarInfo`, `CNF`, `Clause`, `Lit`, `SatStatus`, `AtomType`)
- **[ParserWrapper](src/utils/ParserWrapper.h)**: Clean API wrapping SMTParser for variable declaration, constraint generation, file parsing
- **[TseitinEncoder](src/utils/TseitinEncoder.h)**: CNF conversion via Tseitin transformation for complex formulas
- **[Logger.h](src/utils/Logger.h)**: Logging infrastructure with levels 0-5
- **[Comment](src/utils/Comment.h)**: Converts DAGNode to human-readable format
- **[CharBitSet](src/utils/CharBitSet.h)**: Efficient character set representation using bitsets

## Important Implementation Patterns

### Direct Atom-Index Mapping (Recent Refactoring)
The codebase recently removed the intermediate `bool_var` layer. Atoms now map directly to SAT variable indices:
- Each atom gets an immutable SAT variable index (1-based) upon creation
- `atom_to_index_`: O(1) lookup from atom NodeRef to index
- `atom_infos_[index]`: O(1) lookup from index to AtomInfo
- Tombstone deletion: Removed atoms have `atom_infos_[index].atom = nullptr`
- This simplifies Context logic and improves performance

### CNF Structure
```cpp
using Lit = int;           // ±var_id (positive = positive literal, negative = negated)
using Clause = std::vector<Lit>;
struct CNF { std::vector<Clause> clauses; };
```

### Atom Information
```cpp
struct AtomInfo {
  int index;              // SAT variable (1-based, primary key)
  NodeRef atom;           // Theory atom (nullptr for auxiliary vars or tombstones)
  AtomType type;          // THEORY_ATOM or TSEITIN_VAR
  SatStatus status;       // TRUE / FALSE / UNKNOWN
  int iteration;          // CEGAR iteration when created
};
```

### Simplification Queue
```cpp
using SimplifyPair = std::pair<int, NodeRef>;  // (atom_index, new_atom)
```
Atoms are replaced by pushing `(old_index, new_atom)` to `simplify_queue_`. `PreprocessManager` processes these in the Simplification stage.

### Logging Pattern
Use `Logger::log(level, message)` with levels:
- 0: DEBUG (very verbose)
- 1: INFO (detailed)
- 2: WARN
- 3: NORMAL (default)
- 4: ERROR
- 5: SILENT

### SMTParser API Usage
Use `ParserWrapper` instead of directly calling SMTParser:
```cpp
// Create constraints
NodeRef eq_constraint = parser_wrapper.mkEq(lhs, rhs);
NodeRef str_in_re = parser_wrapper.mkStrInRe(var, regex);

// Factory methods for common operations
NodeRef concat = parser_wrapper.mkConcat({str1, str2});
NodeRef int_const = parser_wrapper.mkConstInt(42);
```

## External Dependencies

### SMTParser Library
- Located in `external/SMTParser/`
- Parses SMT-LIB2 format into DAGNode representation
- Compiled as static library `smtparser` linked into REG-Split executable
- Key classes: `Parser`, `DAGNode`, `Sort`

### GMP and MPFR
- Required for arbitrary precision arithmetic in SMTParser
- Auto-detected by CMake from Homebrew paths on macOS

## Processing Flow Example

1. **Parse**: `main.cpp` loads SMT2 file via `ParserWrapper`
2. **Initialize**: `Processor::initialize()` sets up Context, pushes original assertions to `lemma_queue_`
3. **CEGAR Loop** (up to MAX_ITERATIONS=4):
   - **Preprocess**: `PreprocessManager` executes Lemma → Simplify → SAT pipeline
   - **Theory**: `TheoryManager` runs lemma generators and simplifiers
   - **Check**: If queues empty, break loop
4. **Output**: `Processor::writeOutput()` generates processed SMT2 file

## Common Development Scenarios

### Adding a New Lemma Generator
1. Create class inheriting from `LemmaGenerator` in `src/theory/lemma/`
2. Implement `process(const AtomInfo& atom_info)` to generate lemmas
3. Optional: Override `shouldProcess(const AtomInfo&)` to filter atoms
4. Add to CMakeLists.txt
5. Register in `LemmaRegistry` constructor

### Adding a New Simplifier
1. Create class inheriting from `Simplifier` in `src/theory/simplify/`
2. Implement `process(AtomInfo& atom_info)` to apply simplifications
3. Push `(atom_index, new_atom)` to `context.simplify_queue_` for replacements
4. Add to CMakeLists.txt
5. Register in `SimplifierRegistry` constructor

### Debugging Tips
- Use `-l 0` for maximum logging verbosity
- Check `test/output/` for test logs after running `./test/run_tests.sh`
- Use `Comment::nodeToString(node)` to print human-readable DAGNode representation
- Enable compile_commands.json with `CMAKE_EXPORT_COMPILE_COMMANDS` for IDE integration

## Build Configuration

**CMakeLists.txt** key points:
- C++17 standard required
- Compiler warnings enabled (`-Wall -Wextra` for GCC/Clang)
- Binary output to `build/` directory
- Automatic Homebrew path detection on macOS
- SMTParser built as static library before linking to REG-Split

## Recent Development History

- Recent refactoring removed `bool_var` intermediate layer for direct atom-index mapping
- Introduced plugin architecture with Simplifier/Lemma registries
- Migrated from Python to C++ for performance
- Current focus: Stability and performance optimization
