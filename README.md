# REG-Split (C++ Version)

High-performance SMT preprocessor for string constraints, migrated from Python to C++.

## Overview

REG-Split parses SMT2 files with string regex constraints and generates "splitting lemmas" to assist SMT solvers. The C++ implementation aims for high performance, strict type safety, and better memory management suitable for large-scale benchmarks.

## Build & Run

### Prerequisites

* C++17 compliant compiler (GCC 7+, Clang 6+, MSVC 2017+)
* CMake 3.10+
* Make (optional, or use CMake directly)

### Building

The project includes a `Makefile` wrapper for convenience:

```bash
# Build the project (creates ./build directory)
make

# Run verification test (parses a sample benchmark)
make test

# Clean build artifacts
make clean
```

Alternatively, standard CMake workflow:

```bash
mkdir build && cd build
cmake ..
make
```

### Usage

```bash
./build/bin/regsplit <input.smt2> [output.smt2] [options]
```

**Options:**

* `-l, --level <0-5>`: Set logging verbosity (0=Noisy, 5=Silent). Default 3.
* `--stats`: Print formula statistics.
* `-t, --tree`: Enable tree-style output format.

## Architecture

The project is organized into three main layers: **Utils**, **Core**, and **Lemma Generation**.

```mermaid
graph TD
    classDef core fill:#e1f5fe,stroke:#01579b,stroke-width:2px;
    classDef lemma fill:#fff3e0,stroke:#ff6f00,stroke-width:2px;
    classDef util fill:#e8f5e9,stroke:#2e7d32,stroke-width:2px;

    %% Entry Point
    Main(main.cpp)

    %% Utils Layer
    subgraph Utils [Utils Layer]
        Config[Config.h]:::util
        Logger[Logger.h]:::util
        Parser[Parser.h]:::util
    end

    %% Core Layer
    subgraph Core [Core Layer]
        Expr[Expression.h - AST]:::core
        Types[Types.h]:::core
        subgraph Info [State Management]
            InfoMgr[InfoManager]:::core
            Data[SMTVar / SMTClause / SMTLit]:::core
        end
    end

    %% Lemma Layer
    subgraph Lemma [Lemma Generation Layer]
        LemmaGen[LemmaGenerator]:::lemma
        Arith[ArithmeticLemma]:::lemma
        String[StringLemma*]:::lemma
        Regex[RegexLogic*]:::lemma
    end

    %% Dependencies
    Main --> Config
    Main --> Logger
    Main --> Parser
    Main --> InfoMgr

    Parser --> Expr
    InfoMgr --> Expr
    InfoMgr --> Data
    
    LemmaGen --> InfoMgr
    Arith --> LemmaGen
    String --> LemmaGen
    Regex --> String
    
    Arith -.-> Expr
    
    %% Note
    legend["(*) Pending Implementation"]:::util
```

## Directory Structure

* `src/core/`: Core data structures (AST, Symbol Table).
* `src/lemma/`: Business logic for lemma generation (Arithmetic, String splits).
* `src/utils/`: Infrastructure (Parser, Logging, CLI).
