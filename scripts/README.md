# Experiment Scripts

Run all commands from the repository root.  Core verification and execution require
Python 3.9 or newer and the standard library only.

The public command entry point contains the experiment operations that are
self-contained in this package:

```bash
python3 -m scripts --help
```

## Quick checks

Verify every submitted file, benchmark, result table, and validation
population:

```bash
python3 scripts/verify_artifact.py
```

Inspect a TranSMT feature profile and preview the full commands without
building or starting a solver:

```bash
scripts/solvers/transmt.sh --profile no-path --print-profile
python3 -m scripts run end-to-end --dry-run --limit 1 --skip-xlsx
python3 -m scripts suite --dry-run --limit 1 --skip-xlsx
```

## Solver wrappers

Each wrapper accepts an SMT-LIB file followed by an optional timeout.  Use
`--print-binary` to inspect the selected executable.

| Solver | Wrapper |
|---|---|
| Z3 | `scripts/solvers/z3.sh` |
| cvc5 | `scripts/solvers/cvc5.sh` |
| OSTRICH | `scripts/solvers/ostrich.sh` |
| Z3-Noodler | `scripts/solvers/z3-noodler.sh` |
| TranSMT | `scripts/solvers/transmt.sh` |

The baseline wrappers first honor an explicit environment-variable override,
then use a package-local build under `solvers/<name>/`, and finally search
conventional installations and `PATH`.  Exact baseline source and build
instructions are in `solvers/README.md`.  TranSMT uses `transmt/build/z3`.

TranSMT profiles have descriptive names:

| Profile | Meaning |
|---|---|
| `full` | all TranSMT producers enabled |
| `no-pcp` | disable Parikh and factor-flow PCP refutation |
| `no-parikh` | disable Parikh balance only |
| `no-factor` | disable factor-flow |
| `no-witness` | disable bounded witnesses |
| `no-path` | disable transducer-path equalities |
| `no-local` | disable local length and content lemmas |

The manuscript presents `no-pcp` as `no-factor/parikh` to make the two
disabled abstractions explicit.

## Running experiments

Run the main comparison and the six ablations into new, immutable run
directories:

```bash
python3 -m scripts run end-to-end \
  --run-id end-to-end-review \
  --runs-root runs \
  --timeout 1200 \
  --jobs-per-configuration 10 \
  --skip-xlsx

python3 -m scripts suite \
  --run-id ablation-review \
  --runs-root runs \
  --timeout 1200 \
  --jobs-per-experiment 10 \
  --skip-xlsx
```

Every configuration records its command, outcome, runtime, and raw
stdout/stderr.  `--limit 1` performs a small rerun after the solvers are
built; omit it only for the complete 2,854-formula experiment.

## Analysis utilities

Fresh configuration directories can be aggregated and compared explicitly:

```bash
python3 -m scripts aggregate \
  runs/end-to-end/end-to-end-review/configurations/z3 \
  runs/end-to-end/end-to-end-review/configurations/transmt \
  --output runs/selected-results.tsv

python3 -m scripts compare \
  runs/end-to-end/end-to-end-review/derived/config-results.tsv \
  runs/ablation-no-pcp/ablation-review/derived/config-results.tsv \
  runs/ablation-no-parikh/ablation-review/derived/config-results.tsv \
  runs/ablation-no-factor/ablation-review/derived/config-results.tsv \
  runs/ablation-no-witness/ablation-review/derived/config-results.tsv \
  runs/ablation-no-path/ablation-review/derived/config-results.tsv \
  runs/ablation-no-local/ablation-review/derived/config-results.tsv \
  --output runs/comparison

python3 -m scripts corpus \
  --input runs/end-to-end/end-to-end-review/derived/config-results.tsv \
  --output runs/corpus
```

The submitted, already aggregated tables are under `experiment-results/`.
Preparation modules retained under `scripts/results/` document how the
packaged exports and manuscript tables were derived, but they consume
development-time run or paper paths and are not required for reproducing or verifying this
repository.
