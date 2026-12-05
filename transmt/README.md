# TranSMT

TranSMT is a research prototype built on Z3-Noodler. This directory contains
the modified TranSMT source tree, not the unmodified Z3-Noodler baseline.

The exact upstream repository and imported revision are recorded in
[`UPSTREAM`](UPSTREAM). The original Z3-Noodler and Z3 license texts are
preserved in this directory.

Build TranSMT with the standard CMake workflow from the repository root:

```bash
cmake -S transmt -B transmt/build -DCMAKE_BUILD_TYPE=Release
cmake --build transmt/build --parallel
```

The experiment wrapper resolves this build by default:

```bash
scripts/solvers/transmt.sh --print-binary
```

The executable reports itself as TranSMT while retaining the compatible Z3
numeric version.

The unmodified Z3-Noodler baseline is an external dependency selected with
`Z3_NOODLER_BIN`; it must not point to `transmt/build/z3`.
