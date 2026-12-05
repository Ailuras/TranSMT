# Additional Experiments and Audits

This directory records the additional experiments and audits reported in the
AAAI-27 camera-ready paper and extended version:

- `ostrich-portfolio/`: OSTRICH 2.0.1 evaluated with `-portfolio=strings` on
  the compatibility-normalized 2,854-formula corpus (2,104 solved: 765 SAT,
  1,339 UNSAT, 738 TIMEOUT, 12 ERROR). TranSMT retains 274 unique verdicts
  (14 SAT, 260 UNSAT) against the union of all default baselines plus
  OSTRICH `-portfolio=strings` (275 if replacing default OSTRICH).
- `factor-order-sensitivity/`: Factor-flow order sweep `k = 1..5` across all
  1,000 SMT-LIB PCP formulas (`UNSAT`: 514, 625, 713, 754, 786). Moving from
  `k = 4` to `k = 5` adds 32 UNSAT verdicts and increases mean runtime on the
  754 jointly solved formulas by 25.0% (0.346 s to 0.432 s).
- `witness-ordering-sensitivity/`: Witness candidate ordering sensitivity
  across all 2,854 formulas comparing interaction-priority ordering (888 SAT),
  traversal ordering (879 SAT), and five seeded random shuffles (879-886 SAT).
- `factor-flow-structural-audit/`: Independent structural reconstruction of
  all 254 exported order-four PCP QF_LIA encodings directly from source tiles
  (254/254 exact normalized multiset matches; 111,041 constraints; 27,415
  nonzero output-factor coefficients; 5/5 synthetic corruption controls
  detected). Reproducible via `python3 scripts/validation/audit_factor_flow_serialization.py`.
- `webapp-selection-audit/`: Audit of the 340 WebApp formulas in the CAV 2026
  artifact against the 255 formulas containing `str.replace_all` (243 literal
  only, 12 literal + regex) and the 85 excluded regex-only formulas (all 85
  solved by Z3-Noodler: 26 SAT, 59 UNSAT). Reproducible via
  `python3 scripts/validation/verify_webapp_selection.py`.
- `vbs-analysis/`: Virtual Best Solver (VBS) coverage and unresolved-instance
  breakdown on raw (2,297 -> 2,573) and compatibility-normalized (2,303 -> 2,579)
  results. Reproducible via `python3 scripts/validation/analyze_vbs.py`.
- `resource-monitoring/`: Host-anonymized memory and swap monitoring summary
  from a full monitored rerun across all five solvers (available memory stayed
  above 776 GiB across all hosts with zero swap activity and zero OOM kills).
