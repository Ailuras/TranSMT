# Exact PCP QF_LIA replay

This directory independently checks the arithmetic verdict used by TranSMT's
order-four factor-flow analysis.  The population is the 254 PCP UNSAT formulas
among the 276 verdicts produced only by TranSMT.  Consistent with the RQ3
ablation, the `full` and `no-parikh` configurations solve the same 254 formulas.
Under `no-parikh`, factor flow refuted all 254 and an opt-in hook serialized the
exact QF_LIA goal submitted to its component solver.

Unmodified Z3 5.0.0 and cvc5 1.3.5.dev each returned UNSAT on all 254 exported
queries.  `summary.tsv` records the aggregate 254/254 agreement and
`results.tsv` links every source formula to its query, logs, analysis counters,
and verdicts.  `manifest.tsv` and `provenance.tsv` record SHA-256 digests and
solver identities; `queries/` contains the independently replayable SMT-LIB
files.

The replay checks that the implemented analysis serialized and solved its own
arithmetic obligation consistently.  It does not by itself prove that the
obligation is a necessary condition of the original string formula; that
direction is established by the factor-flow proposition and separately tested
on known solutions.

To reproduce the control after building TranSMT and the two baseline solvers:

```bash
python3 scripts/validation/run_pcp_lia_validation.py \
  --verdicts-tsv experiment-results/03-soundness-validation/verdict-replay/unique-verdicts.tsv \
  --benchmark-root . \
  --out /tmp/transmt-pcp-lia \
  --transmt-wrapper scripts/solvers/transmt.sh \
  --z3-wrapper scripts/solvers/z3.sh \
  --cvc5-wrapper scripts/solvers/cvc5.sh
```
