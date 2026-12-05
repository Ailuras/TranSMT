# Baseline Solvers

The baseline sources and binaries are not redistributed in this artifact.
Place them under this directory so that the wrappers in `../scripts/solvers/`
find them without relying on a user-specific home directory.

```text
solvers/
├── z3/build/z3
├── cvc5/build/bin/cvc5
├── ostrich/ostrich
└── z3-noodler/build/z3
```

The wrappers honor an explicit `Z3_BIN`, `CVC5_BIN`, `OSTRICH_BIN`, or
`Z3_NOODLER_BIN` override, then check these package-local paths, and finally
search conventional user installations and `PATH`.

## Fetch the exact sources

From the artifact root:

```bash
./solvers/fetch-baselines.sh
```

The script checks out the exact revisions reported in the supplementary
material:

| Solver | Repository | Submitted revision |
|---|---|---|
| Z3 5.0.0 | `https://github.com/Z3Prover/z3.git` | `c9a4a5907` |
| cvc5 1.3.5.dev | `https://github.com/cvc5/cvc5.git` | `ed5e08073b` |
| OSTRICH 2.0.1 | `https://github.com/uuverifiers/ostrich.git` | `v2.0.1` |
| Z3-Noodler 4.16.0 | `https://github.com/VeriFIT/z3-noodler.git` | `859a0eddc70954a2` |

Network access and Git are required.  The fetch script reuses an existing
checkout only when its origin and revision match the table, refuses to
overwrite any other directory, and stages each new checkout before moving it
into the package-local path.  An interrupted fetch therefore does not leave a
partial solver in the path used by the wrappers, and the command can safely be
rerun after a download failure.

## Build

Z3:

```bash
cmake -S solvers/z3 -B solvers/z3/build -DCMAKE_BUILD_TYPE=Release
cmake --build solvers/z3/build --parallel
```

cvc5:

```bash
(cd solvers/cvc5 && ./configure.sh production --auto-download)
cmake --build solvers/cvc5/build --parallel
```

OSTRICH requires Java and SBT:

```bash
(cd solvers/ostrich && sbt assembly)
```

The repository's `ostrich` launcher then uses the assembled JAR.

Z3-Noodler:

```bash
cmake -S solvers/z3-noodler -B solvers/z3-noodler/build \
  -DCMAKE_BUILD_TYPE=Release
cmake --build solvers/z3-noodler/build --parallel
```

Mata is fetched automatically by the Z3-Noodler build when it is not already
installed.

## Check resolution

```bash
scripts/solvers/z3.sh --print-binary
scripts/solvers/cvc5.sh --print-binary
scripts/solvers/ostrich.sh --print-binary
scripts/solvers/z3-noodler.sh --print-binary
scripts/solvers/transmt.sh --print-binary
```
