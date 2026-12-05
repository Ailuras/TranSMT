# Benchmarks

This directory contains the exact 2,854-formula population used in the paper:

- 2,346 formulas selected syntactically from the SMT-LIB 2025 non-incremental
  QF_S and QF_SLIA release because they contain `str.replace_all`;
- 508 fixed-index, quantifier-free SplitSMT formulas: 142 derived from Java
  program paths and 366 constructed examples organized into 194 basic, 88
  compound, and 84 application-scenario cases.

The SplitSMT files are grouped accordingly under `JavaProgramPaths/` and
`Constructed/{basic,compound,application-scenarios}/`.
`SplitSMT` is the internal family identifier and directory name for the
`Split` benchmark reported in the paper and supplementary material.

`MANIFEST.tsv` records a stable formula identifier, repository-relative path,
family, logic, file size, and SHA-256 digest.  It replaces the internal corpus
materialization metadata, which is neither needed for reproduction nor
needed for reproduction.
