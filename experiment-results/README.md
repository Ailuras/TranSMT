# Experiment Results

This directory contains the compact data used for the manuscript tables and
the supplementary validation claims.

- `01-main-comparison/`: one `results.tsv` and one computed `summary.tsv` for
  TranSMT and each baseline.
- `02-ablations/`: the six feature-removal configurations.
- `03-soundness-validation/`: constructed satisfiable PCP instances, agreement
  checks, the extracted verdict-replay audit, and 254 exact QF_LIA queries
  independently replayed with Z3 and cvc5.
- `04-final-analysis/`: compact manuscript-facing analysis tables.
- `05-provenance/`: hardware/resource information and cryptographic
  fingerprints for the TranSMT runs.
- `06-splitsmt-normalized-control/`: compatibility-normalized reruns of all 38
  cvc5 and OSTRICH SplitSMT ERROR rows, with inputs, hashes, logs, and outcomes.
- `07-additional-experiments/`: additional Camera-Ready studies including
  OSTRICH `-portfolio=strings`, factor-order sensitivity (k=1..5), witness
  ordering sensitivity, independent structural reconstruction of all 254 PCP
  QF_LIA encodings, WebApp 255/340 selection audit, VBS analysis, and
  monitored memory/swap resource summaries.

In `04-final-analysis/`, `overall.tsv` and `per-family.tsv` contain the full
configuration summaries, `common-decided-means.tsv` contains paired runtime
means, `gains-by-family.tsv` contains the family-level coverage comparison,
and `errors.tsv` and `lost-decisions.tsv` provide the corresponding
per-formula diagnostic rows.  The `cause` column of `errors.tsv` distinguishes
non-standard/shadowed declarations, unsupported sorts or symbols, and solver
memory failures; none of these rows is used as a semantic verdict.

The directory `02-ablations/no-pcp/` corresponds to the manuscript row
`no-factor/parikh`: both Parikh and factor-flow PCP reasoning are disabled.
The `no-local` directory disables only the extension's guarded local-lemma
producer.  Exact fixed-point and duplicate rewrites in the sequence-rewriter
kernel remain enabled in all TranSMT ablation profiles.

Repository-relative benchmark paths are retained so that rows can be matched
to the submitted benchmarks.  Local scheduler manifests, controller logs,
host and user names, absolute filesystem paths, empty or unreferenced task
logs, mutable-worktree flags, and legacy spreadsheet reports are not included.
This directory is self-contained for checking the reported
categorical outcomes, runtimes, aggregate tables, and validation evidence.
