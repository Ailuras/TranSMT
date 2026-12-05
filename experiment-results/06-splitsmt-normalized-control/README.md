# SplitSMT compatibility-normalized control

This control reruns the 14 cvc5 and 24 OSTRICH ERROR rows from the raw SplitSMT
comparison.  The original benchmark files are unchanged.  Copies in
`normalized/` replace the non-standard `(RegEx String)` sort with `RegLan` and
rename user declarations that shadow SMT-LIB theory symbols; the 12 Java-path
inputs with unsupported floating-point sort aliases or an undeclared symbol
require no applicable compatibility rewrite.

After normalization, cvc5 reports 6 SAT, 4 UNSAT, and 4 TIMEOUT results on its
14 inputs, with no errors.  On the 12 rewritten constructed inputs, OSTRICH
reports 3 SAT, 2 UNSAT, and 7 TIMEOUT results, with no errors; its other 12
Java-path inputs retain their original ERROR classification.  In particular,
the normalized `scenario_0043` input times out in both cvc5 and OSTRICH, so its
TranSMT-only verdict is not an artifact of the raw parse rejection.

`manifest.tsv` records the exact rewrite and both hashes for every distinct
input.  `results.tsv`, `summary.tsv`, `provenance.tsv`, and `logs/` contain the
38 solver-input outcomes and solver fingerprints.

The control is reproduced by `scripts/validation/run_splitsmt_fairness.py`
using `experiment-results/04-final-analysis/errors.tsv` as its population.
