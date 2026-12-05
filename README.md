# TranSMT

**TranSMT: Joint Semantic Reasoning for String Transformation Constraints**
*(Accepted to AAAI-27 Main Technical Track)*

Rui Han, Jiangnan Li, Ziheng Wang, Fuqi Jia, Feifei Ma, and Jian Zhang

TranSMT is an SMT string solver extension built on [Z3-Noodler](https://github.com/VeriFIT/z3-noodler) that performs joint semantic reasoning across active string transformations inside DPLL(*T*). It combines atom-level identities and guarded summaries, path-level homomorphism equalities, bounded SAT witness search, and a bounded-order factor-flow abstraction for UNSAT refutation under a guarded semantic contract.

## Repository Contents

| Path | Contents |
|---|---|
| `transmt/` | TranSMT C++ source tree (based on Z3-Noodler 4.16.0) and CMake build files |
| `benchmarks/` | Complete 2,854-formula evaluation corpus (`SMTLIB-String` and `SplitSMT`) with `MANIFEST.tsv` |
| `scripts/` | Solver wrappers, experiment runners, validation/audit scripts, and `verify_artifact.py` |
| `solvers/` | Fetch and build instructions for exact baseline revisions (Z3, cvc5, OSTRICH, Z3-Noodler) |
| `experiment-results/` | Per-formula results, ablations, soundness validation, normalized controls, and additional sensitivity/audit data |
| `CHECKSUMS.sha256` | SHA-256 checksums covering all tracked repository files |

## 1. Verify Packaged Data and Audits

Python 3.9+ with the standard library is sufficient (no compilation or downloads needed):

```bash
python3 scripts/verify_artifact.py
```

The verifier checks:
1. SHA-256 checksums in `CHECKSUMS.sha256` for all tracked files;
2. all 2,854 benchmark formulas against `benchmarks/MANIFEST.tsv`;
3. exact outcome populations and summaries across all 5 main solvers and 6 ablations;
4. consistency between per-formula tables and `04-final-analysis/`;
5. all 200 known-satisfiable PCP checks, 276 replayed TranSMT-only verdicts, and 254 exported order-four QF_LIA factor-flow queries;
6. compatibility-normalized cvc5 (14) and OSTRICH (24) SplitSMT control runs;
7. additional Camera-Ready studies in `07-additional-experiments/`.

## 2. Build TranSMT

Requires a C++20-capable compiler, CMake, Python 3, Git, POSIX threads, and GMP. Mata v1.32.33 is pinned in `transmt/CMakeLists.txt` and fetched automatically by CMake if not installed.

```bash
cmake -S transmt -B transmt/build -DCMAKE_BUILD_TYPE=Release
cmake --build transmt/build --parallel
```

The resulting binary is `transmt/build/z3`. Upstream provenance and licenses are preserved in `transmt/UPSTREAM`, `transmt/LICENSE.md`, and `transmt/LICENSE_Z3.txt`.

## 3. Smoke Test

```bash
scripts/solvers/transmt.sh   --profile full   benchmarks/SMTLIB-String/replace-all/QF_S/20250403-pcp-string/pcp-3-3-random/pcp_instance_0.smt2   120
```

Expected result: `unsat`. Inspect profile flags without running the solver:

```bash
scripts/solvers/transmt.sh --profile no-path --print-profile
```

## 4. Re-run Main Comparison and Ablations

Fetch exact baseline revisions (Z3 5.0.0, cvc5 1.3.5.dev, OSTRICH 2.0.1, Z3-Noodler 4.16.0):

```bash
./solvers/fetch-baselines.sh
```

See `solvers/README.md` for baseline build commands. Preview commands without invoking solvers:

```bash
python3 -m scripts run end-to-end --dry-run --limit 1 --skip-xlsx
python3 -m scripts suite --dry-run --limit 1 --skip-xlsx
```

Run the main comparison and six ablations (1,200 s wall-clock limit per formula):

```bash
python3 -m scripts run end-to-end --runs-root runs --timeout 1200 --jobs-per-configuration 10 --skip-xlsx
python3 -m scripts suite --runs-root runs --timeout 1200 --jobs-per-experiment 10 --skip-xlsx
```

### Ablation & Sensitivity Controls

- `no-local` sets `smt.str.transmt.local=false`, disabling guarded local-lemma generation while retaining exact fixed-point and duplicate rewrites in `seq_rewriter.cpp` across all variants.
- `no-pcp` corresponds to `no-factor/parikh` in the paper (disabling both Parikh balance and factor-flow abstractions).
- Optional experimental controls (read only when `TRANSMT_EXPERIMENT_ENABLE=1`; unset preserves default behavior) support witness-ordering and factor-order sensitivity studies (`TRANSMT_EXPERIMENT_WITNESS_ORDER`, `TRANSMT_EXPERIMENT_WITNESS_SEED`, `TRANSMT_EXPERIMENT_PCP_ORDER`).

## 5. Independent Soundness and Audit Scripts

```bash
# Check factor-flow specification independently of the C++ solver
python3 scripts/validation/check_factor_flow_spec.py flow --samples 20000
python3 scripts/validation/check_factor_flow_spec.py output   --manifest experiment-results/03-soundness-validation/known-sat-pcp/manifest.tsv

# Reconstruct all 254 exported order-four PCP QF_LIA encodings from source tiles
python3 scripts/validation/audit_factor_flow_serialization.py

# Recompute VBS coverage (raw and compatibility-normalized)
python3 scripts/validation/analyze_vbs.py

# Audit WebApp 255/340 syntactic selection against the CAV 2026 Zenodo artifact (requires network)
python3 scripts/validation/verify_webapp_selection.py
```

## Main Results Summary

| Solver | SAT | Mean SAT (s) | UNSAT | Mean UNSAT (s) | Total Solved |
|---|---:|---:|---:|---:|---:|
| Z3 (5.0.0) | 134 | 458.54 | 234 | 24.78 | 368 (12.9%) |
| cvc5 (1.3.5.dev)* | 314 | 91.63 | 289 | 1.42 | 603 (21.1%) |
| OSTRICH (2.0.1, default)* | 729 | 28.34 | 822 | 12.22 | 1,551 (54.3%) |
| OSTRICH (`-portfolio=strings`)* | 765 | — | 1,339 | — | 2,104 (73.7%) |
| Z3-Noodler (4.16.0) | 845 | 2.81 | 1,300 | 1.08 | 2,145 (75.2%) |
| **TranSMT** | **888** | **0.56** | **1,567** | **0.78** | **2,455 (86.0%)** |

\* Includes compatibility-normalized SplitSMT error inputs (raw solved totals: cvc5 593, default OSTRICH 1,546).

## Citation

```bibtex
@inproceedings{Han2027TranSMT,
  author    = {Han, Rui and Li, Jiangnan and Wang, Ziheng and Jia, Fuqi and Ma, Feifei and Zhang, Jian},
  title     = {{TranSMT}: Joint Semantic Reasoning for String Transformation Constraints},
  booktitle = {Proceedings of the AAAI Conference on Artificial Intelligence (AAAI)},
  year      = {2027}
}
```

## License

Released under the MIT License (see `LICENSE`, `transmt/LICENSE.md`, and `transmt/LICENSE_Z3.txt`).
