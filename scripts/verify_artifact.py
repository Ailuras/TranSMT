#!/usr/bin/env python3
"""Verify the TranSMT repository artifact and packaged results."""

from __future__ import annotations

import csv
import hashlib
import json
import sys
from collections import Counter
from decimal import Decimal
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
STATUSES = ("SAT", "UNSAT", "UNKNOWN", "TIMEOUT", "ERROR")
FAMILY_ORDER = ("PCP", "RNA", "Transducer+", "WebApp", "SplitSMT")
RESULT_FIELDS = (
    "formula_id",
    "source_path",
    "family",
    "logic",
    "solver",
    "profile",
    "status",
    "wall_seconds",
    "exit_code",
)
SUMMARY_FIELDS = (
    "solver",
    "profile",
    "family",
    "total",
    "sat",
    "unsat",
    "unknown",
    "timeout",
    "error",
    "decided",
    "total_wall_seconds",
)
ERROR_FIELDS = (
    "config",
    "family",
    "source_path",
    "exit_code",
    "wall_seconds",
    "cause",
)
PCP_LIA_MANIFEST_FIELDS = (
    "formula_id",
    "source_path",
    "source_sha256",
    "export_profile",
    "factor_order",
    "query_path",
    "query_sha256",
)
PCP_LIA_STAT_FIELDS = (
    "transmt-factor-recognized",
    "transmt-factor-attempted",
    "transmt-factor-produced",
    "transmt-factor-consumed",
    "transmt-pcp-kgram-abstractions",
    "transmt-pcp-kgram-conflict",
)
PCP_LIA_RESULT_FIELDS = (
    *PCP_LIA_MANIFEST_FIELDS,
    "transmt_status",
    "transmt_wall_seconds",
    *PCP_LIA_STAT_FIELDS,
    "z3_status",
    "z3_wall_seconds",
    "cvc5_status",
    "cvc5_wall_seconds",
    "transmt_log",
    "z3_log",
    "cvc5_log",
    "validation_status",
    "detail",
)
SPLIT_CONTROL_RESULT_FIELDS = (
    "config",
    "source_path",
    "status",
    "wall_seconds",
    "exit_code",
    "log",
)
SPLIT_CONTROL_MANIFEST_FIELDS = (
    "source_path",
    "normalized_path",
    "rewrites",
    "changed",
    "original_sha256",
    "normalized_sha256",
)
EXPERIMENTS = {
    "full-z3": "experiment-results/01-main-comparison/z3",
    "full-cvc5": "experiment-results/01-main-comparison/cvc5",
    "full-ostrich": "experiment-results/01-main-comparison/ostrich",
    "full-z3-noodler": "experiment-results/01-main-comparison/z3-noodler",
    "full-transmt": "experiment-results/01-main-comparison/transmt",
    "ablation-no-parikh": "experiment-results/02-ablations/no-parikh",
    "ablation-no-pcp": "experiment-results/02-ablations/no-pcp",
    "ablation-no-factor": "experiment-results/02-ablations/no-factor",
    "ablation-no-witness": "experiment-results/02-ablations/no-witness",
    "ablation-no-path": "experiment-results/02-ablations/no-path",
    "ablation-no-local": "experiment-results/02-ablations/no-local",
}


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def read_tsv(
    path: Path,
    expected_fields: tuple[str, ...] | None = None,
) -> list[dict[str, str]]:
    with path.open("r", encoding="utf-8", newline="") as handle:
        reader = csv.DictReader(handle, delimiter="\t")
        fields = tuple(reader.fieldnames or ())
        if expected_fields is not None and fields != expected_fields:
            raise ValueError(
                f"{path.relative_to(ROOT)}: expected columns "
                f"{expected_fields}, found {fields}"
            )
        return list(reader)


def checked_relative_file(root: Path, relative: str, label: str) -> Path:
    relative_path = Path(relative)
    if relative_path.is_absolute() or ".." in relative_path.parts:
        raise ValueError(f"{label}: unsafe path {relative!r}")
    path = root / relative_path
    if not path.is_file() or path.is_symlink():
        raise ValueError(f"{label}: missing regular file {relative!r}")
    return path


def verify_checksums() -> None:
    index = ROOT / "CHECKSUMS.sha256"
    checked = 0
    indexed: set[Path] = set()
    for line_number, line in enumerate(
        index.read_text(encoding="utf-8").splitlines(),
        start=1,
    ):
        if not line:
            continue
        digest, separator, relative = line.partition("  ")
        if not separator or len(digest) != 64:
            raise ValueError(f"CHECKSUMS.sha256:{line_number}: malformed entry")
        relative_path = Path(relative)
        if relative_path.is_absolute() or ".." in relative_path.parts:
            raise ValueError(
                f"CHECKSUMS.sha256:{line_number}: unsafe path {relative!r}"
            )
        if relative_path in indexed:
            raise ValueError(f"duplicate checksum entry: {relative}")
        indexed.add(relative_path)
        path = ROOT / relative_path
        if not path.is_file():
            raise ValueError(f"checksum target is missing: {relative}")
        if path.is_symlink():
            raise ValueError(f"checksum target must not be a symlink: {relative}")
        actual = sha256(path)
        if actual != digest:
            raise ValueError(f"checksum mismatch: {relative}")
        checked += 1
    def is_ignored_local(rel: Path) -> bool:
        parts = rel.parts
        if not parts:
            return True
        if parts[0] in {".git", "runs", "results", ".vscode", ".idea", ".pytest_cache"}:
            return True
        if parts[0].startswith("build"):
            return True
        if len(parts) >= 2 and parts[0] == "transmt" and parts[1].startswith("build"):
            return True
        if len(parts) >= 2 and parts[0] == "solvers" and parts[1] in {"z3", "cvc5", "ostrich", "z3-noodler"}:
            return True
        if any(p in {"__pycache__", ".pytest_cache", ".DS_Store", ".z3-trace"} for p in parts):
            return True
        if rel.name.endswith((".pyc", ".pyo")):
            return True
        return False

    symlinks = [
        path.relative_to(ROOT).as_posix()
        for path in ROOT.rglob("*")
        if path.is_symlink() and not is_ignored_local(path.relative_to(ROOT))
    ]
    if symlinks:
        raise ValueError(f"artifact contains symlinks: {', '.join(symlinks[:5])}")
    present = {
        path.relative_to(ROOT)
        for path in ROOT.rglob("*")
        if path.is_file() and path != index and not is_ignored_local(path.relative_to(ROOT))
    }
    if indexed != present:
        missing = sorted(path.as_posix() for path in present - indexed)
        extra = sorted(path.as_posix() for path in indexed - present)
        detail = []
        if missing:
            detail.append(f"unindexed files: {', '.join(missing[:5])}")
        if extra:
            detail.append(f"missing indexed files: {', '.join(extra[:5])}")
        raise ValueError("; ".join(detail))
    print(f"[checksums] files={checked} OK")


def verify_benchmarks() -> dict[str, dict[str, str]]:
    manifest_path = ROOT / "benchmarks" / "MANIFEST.tsv"
    fields = (
        "formula_id",
        "source_path",
        "family",
        "logic",
        "bytes",
        "sha256",
    )
    rows = read_tsv(manifest_path, fields)
    if len(rows) != 2854:
        raise ValueError(f"benchmark manifest has {len(rows)} rows, expected 2854")
    metadata: dict[str, dict[str, str]] = {}
    for row in rows:
        formula_id = row["formula_id"]
        if formula_id in metadata:
            raise ValueError(f"duplicate benchmark formula_id: {formula_id}")
        relative = Path(row["source_path"])
        if relative.is_absolute() or ".." in relative.parts:
            raise ValueError(f"unsafe benchmark path: {row['source_path']}")
        path = ROOT / relative
        if not path.is_file():
            raise ValueError(f"missing benchmark: {row['source_path']}")
        if path.stat().st_size != int(row["bytes"]):
            raise ValueError(f"benchmark size mismatch: {row['source_path']}")
        if sha256(path) != row["sha256"]:
            raise ValueError(f"benchmark hash mismatch: {row['source_path']}")
        metadata[formula_id] = row
    present = list((ROOT / "benchmarks").rglob("*.smt2"))
    if len(present) != len(rows):
        raise ValueError(
            f"found {len(present)} SMT files but manifest records {len(rows)}"
        )
    print(f"[benchmarks] formulas={len(rows)} hashes=OK")
    return metadata


def expected_summary(rows: list[dict[str, str]]) -> list[dict[str, str]]:
    identities = {(row["solver"], row["profile"]) for row in rows}
    if len(identities) != 1:
        raise ValueError(f"inconsistent solver/profile identity: {identities}")
    solver, profile = next(iter(identities))
    output: list[dict[str, str]] = []
    for family in ("ALL", *FAMILY_ORDER):
        selected = rows if family == "ALL" else [
            row for row in rows if row["family"] == family
        ]
        counts = Counter(row["status"] for row in selected)
        total_wall = sum(
            (Decimal(row["wall_seconds"]) for row in selected),
            Decimal("0"),
        )
        output.append(
            {
                "solver": solver,
                "profile": profile,
                "family": family,
                "total": str(len(selected)),
                "sat": str(counts["SAT"]),
                "unsat": str(counts["UNSAT"]),
                "unknown": str(counts["UNKNOWN"]),
                "timeout": str(counts["TIMEOUT"]),
                "error": str(counts["ERROR"]),
                "decided": str(counts["SAT"] + counts["UNSAT"]),
                "total_wall_seconds": f"{total_wall:.6f}",
            }
        )
    return output


def verify_results(
    benchmarks: dict[str, dict[str, str]],
) -> dict[str, dict[str, int]]:
    reference_ids = set(benchmarks)
    counts_by_experiment: dict[str, dict[str, int]] = {}
    for name, relative_root in EXPERIMENTS.items():
        experiment_root = ROOT / relative_root
        rows = read_tsv(experiment_root / "results.tsv", RESULT_FIELDS)
        if len(rows) != 2854:
            raise ValueError(f"{name}: found {len(rows)} rows, expected 2854")
        ids = [row["formula_id"] for row in rows]
        if len(set(ids)) != len(ids) or set(ids) != reference_ids:
            raise ValueError(f"{name}: benchmark population mismatch")
        for row in rows:
            benchmark = benchmarks[row["formula_id"]]
            for field in ("source_path", "family", "logic"):
                if row[field] != benchmark[field]:
                    raise ValueError(
                        f"{name}: {row['formula_id']} has inconsistent {field}"
                    )
            if row["status"] not in STATUSES:
                raise ValueError(
                    f"{name}: unexpected status {row['status']!r}"
                )
            Decimal(row["wall_seconds"])
            int(row["exit_code"])
        expected = expected_summary(rows)
        actual = read_tsv(experiment_root / "summary.tsv", SUMMARY_FIELDS)
        if actual != expected:
            raise ValueError(f"{name}: summary.tsv does not match results.tsv")
        counts = Counter(row["status"] for row in rows)
        counts_by_experiment[name] = {
            "n": len(rows),
            "sat": counts["SAT"],
            "unsat": counts["UNSAT"],
            "decided": counts["SAT"] + counts["UNSAT"],
            "unknown": counts["UNKNOWN"],
            "timeout": counts["TIMEOUT"],
            "error": counts["ERROR"],
        }
        print(
            f"[results] {name}: SAT={counts['SAT']} "
            f"UNSAT={counts['UNSAT']} decided="
            f"{counts['SAT'] + counts['UNSAT']} OK"
        )
    return counts_by_experiment


def verify_analysis(counts: dict[str, dict[str, int]]) -> None:
    path = ROOT / "experiment-results" / "04-final-analysis" / "overall.tsv"
    rows = read_tsv(path)
    by_name = {row["config"]: row for row in rows}
    if set(by_name) != set(counts):
        raise ValueError("overall.tsv configuration set differs from results")
    for name, actual in counts.items():
        row = by_name[name]
        for field, value in actual.items():
            if int(row[field]) != value:
                raise ValueError(
                    f"overall.tsv: {name} {field}={row[field]}, expected {value}"
                )
    print("[analysis] overall categorical counts=OK")


def verify_error_audit() -> None:
    path = ROOT / "experiment-results" / "04-final-analysis" / "errors.tsv"
    rows = read_tsv(path, ERROR_FIELDS)
    expected_counts = {
        "full-cvc5": 14,
        "full-ostrich": 24,
        "full-z3-noodler": 2,
        "full-transmt": 2,
        "ablation-no-pcp": 2,
        "ablation-no-parikh": 2,
        "ablation-no-factor": 2,
        "ablation-no-witness": 2,
        "ablation-no-path": 2,
        "ablation-no-local": 2,
    }
    actual_counts = Counter(row["config"] for row in rows)
    if actual_counts != Counter(expected_counts):
        raise ValueError(
            f"errors.tsv configuration counts differ: {dict(actual_counts)}"
        )
    if any(not row["cause"].strip() for row in rows):
        raise ValueError("errors.tsv contains an unclassified error")

    cvc5 = [row for row in rows if row["config"] == "full-cvc5"]
    ostrich = [row for row in rows if row["config"] == "full-ostrich"]
    if any("/Constructed/" not in row["source_path"] for row in cvc5):
        raise ValueError("cvc5 error audit contains a non-Constructed input")
    ostrich_sources = Counter(
        "Constructed" if "/Constructed/" in row["source_path"] else "Java"
        for row in ostrich
    )
    if ostrich_sources != Counter({"Constructed": 12, "Java": 12}):
        raise ValueError(
            f"OSTRICH error-source split differs: {dict(ostrich_sources)}"
        )
    print("[errors] classified=54 cvc5=14 OSTRICH=24 causes=OK")


def verify_pcp_lia_replay(benchmarks: dict[str, dict[str, str]]) -> None:
    root = (
        ROOT
        / "experiment-results"
        / "03-soundness-validation"
        / "pcp-lia-replay"
    )
    results = read_tsv(root / "results.tsv", PCP_LIA_RESULT_FIELDS)
    if len(results) != 254:
        raise ValueError(f"PCP LIA replay has {len(results)} rows, expected 254")
    formula_ids = [row["formula_id"] for row in results]
    if len(set(formula_ids)) != len(formula_ids):
        raise ValueError("PCP LIA replay contains duplicate formula IDs")
    verdicts = read_tsv(
        ROOT
        / "experiment-results"
        / "03-soundness-validation"
        / "verdict-replay"
        / "unique-verdicts.tsv"
    )
    expected_ids = {
        row["formula_id"]
        for row in verdicts
        if row.get("family") == "PCP" and row.get("expected_status") == "UNSAT"
    }
    if set(formula_ids) != expected_ids:
        raise ValueError("PCP LIA replay population differs from unique verdicts")
    for row in results:
        benchmark = benchmarks.get(row["formula_id"])
        if benchmark is None or benchmark["family"] != "PCP":
            raise ValueError(
                f"PCP LIA replay has unknown formula: {row['formula_id']}"
            )
        if row["source_path"] != benchmark["source_path"]:
            raise ValueError(
                f"PCP LIA source mismatch: {row['formula_id']}"
            )
        if row["source_sha256"] != benchmark["sha256"]:
            raise ValueError(
                f"PCP LIA source hash mismatch: {row['source_path']}"
            )
        if row["export_profile"] != "no-parikh" or row["factor_order"] != "4":
            raise ValueError(f"PCP LIA export setting mismatch: {row['formula_id']}")
        if any(row[role + "_status"] != "UNSAT" for role in ("transmt", "z3", "cvc5")):
            raise ValueError(f"PCP LIA verdict mismatch: {row['formula_id']}")
        if row["validation_status"] != "PASS" or row["detail"] != "(none)":
            raise ValueError(f"PCP LIA validation failed: {row['formula_id']}")
        for field in PCP_LIA_STAT_FIELDS:
            if int(row[field]) < 1:
                raise ValueError(
                    f"PCP LIA replay did not exercise {field}: {row['formula_id']}"
                )
        for field in (
            "transmt_wall_seconds",
            "z3_wall_seconds",
            "cvc5_wall_seconds",
        ):
            Decimal(row[field])

        query = checked_relative_file(root, row["query_path"], "PCP LIA query")
        if sha256(query) != row["query_sha256"]:
            raise ValueError(f"PCP LIA query hash mismatch: {row['query_path']}")
        query_text = query.read_text(encoding="utf-8")
        if "(set-logic QF_LIA)" not in query_text or "(check-sat)" not in query_text:
            raise ValueError(f"PCP LIA query is incomplete: {row['query_path']}")
        if "String" in query_text or "str." in query_text:
            raise ValueError(f"PCP LIA query contains string terms: {row['query_path']}")
        for field in ("transmt_log", "z3_log", "cvc5_log"):
            checked_relative_file(root, row[field], "PCP LIA log")

    manifest = read_tsv(root / "manifest.tsv", PCP_LIA_MANIFEST_FIELDS)
    expected_manifest = [
        {field: row[field] for field in PCP_LIA_MANIFEST_FIELDS}
        for row in results
    ]
    if manifest != expected_manifest:
        raise ValueError("PCP LIA manifest does not match results.tsv")
    summary = read_tsv(root / "summary.tsv", ("metric", "value"))
    expected_summary = {
        "population": "254",
        "queries_exported": "254",
        "transmt_unsat": "254",
        "z3_unsat": "254",
        "cvc5_unsat": "254",
        "validation_pass": "254",
        "validation_fail": "0",
    }
    if {row["metric"]: row["value"] for row in summary} != expected_summary:
        raise ValueError("PCP LIA summary does not match the validated rows")
    provenance = read_tsv(
        root / "provenance.tsv",
        (
            "role",
            "wrapper",
            "wrapper_sha256",
            "binary",
            "binary_sha256",
            "version",
        ),
    )
    if {row["role"] for row in provenance} != {"transmt", "z3", "cvc5"}:
        raise ValueError("PCP LIA provenance is incomplete")
    if any(
        len(row[field]) != 64
        for row in provenance
        for field in ("wrapper_sha256", "binary_sha256")
    ):
        raise ValueError("PCP LIA provenance contains a malformed digest")
    print("[validation] exact PCP QF_LIA replay=254 Z3/cvc5 UNSAT=254/254")


def verify_split_control(benchmarks: dict[str, dict[str, str]]) -> None:
    root = ROOT / "experiment-results" / "06-splitsmt-normalized-control"
    results = read_tsv(root / "results.tsv", SPLIT_CONTROL_RESULT_FIELDS)
    if len(results) != 38:
        raise ValueError(f"Split control has {len(results)} rows, expected 38")
    identities = [(row["config"], row["source_path"]) for row in results]
    if len(set(identities)) != len(identities):
        raise ValueError("Split control contains duplicate solver-input rows")

    raw_errors = read_tsv(
        ROOT / "experiment-results" / "04-final-analysis" / "errors.tsv",
        ERROR_FIELDS,
    )
    expected_identities = {
        (row["config"], row["source_path"])
        for row in raw_errors
        if row["config"] in {"full-cvc5", "full-ostrich"}
    }
    if set(identities) != expected_identities:
        raise ValueError("Split control population differs from raw ERROR rows")
    expected_statuses = {
        "full-cvc5": Counter({"SAT": 6, "UNSAT": 4, "TIMEOUT": 4}),
        "full-ostrich": Counter(
            {"SAT": 3, "UNSAT": 2, "TIMEOUT": 7, "ERROR": 12}
        ),
    }
    for config, expected in expected_statuses.items():
        actual = Counter(
            row["status"] for row in results if row["config"] == config
        )
        if actual != expected:
            raise ValueError(
                f"Split control outcomes differ for {config}: {dict(actual)}"
            )
    for row in results:
        Decimal(row["wall_seconds"])
        exit_code = int(row["exit_code"])
        if row["status"] == "TIMEOUT" and exit_code != 124:
            raise ValueError(f"Split timeout has exit code {exit_code}")
        log = checked_relative_file(root, row["log"], "Split control log")
        if row["status"] in {"SAT", "UNSAT"}:
            tokens = {line.strip().upper() for line in log.read_text().splitlines()}
            if row["status"] not in tokens:
                raise ValueError(f"Split control log lacks {row['status']}: {row['log']}")

    by_source = {row["source_path"]: row for row in benchmarks.values()}
    manifest = read_tsv(root / "manifest.tsv", SPLIT_CONTROL_MANIFEST_FIELDS)
    if len(manifest) != 26 or len({row["source_path"] for row in manifest}) != 26:
        raise ValueError("Split control manifest must contain 26 distinct inputs")
    if Counter(row["changed"] for row in manifest) != Counter({"1": 14, "0": 12}):
        raise ValueError("Split control has an unexpected rewrite population")
    for row in manifest:
        benchmark = by_source.get(row["source_path"])
        if benchmark is None or benchmark["family"] != "SplitSMT":
            raise ValueError(f"unknown Split control source: {row['source_path']}")
        if row["original_sha256"] != benchmark["sha256"]:
            raise ValueError(f"Split original hash mismatch: {row['source_path']}")
        normalized = checked_relative_file(
            root, row["normalized_path"], "normalized Split input"
        )
        if sha256(normalized) != row["normalized_sha256"]:
            raise ValueError(
                f"Split normalized hash mismatch: {row['normalized_path']}"
            )

    summary = read_tsv(
        root / "summary.tsv",
        ("config", "n", "sat", "unsat", "unknown", "timeout", "error"),
    )
    expected_summary = {
        "full-cvc5": ("14", "6", "4", "0", "4", "0"),
        "full-ostrich": ("24", "3", "2", "0", "7", "12"),
    }
    actual_summary = {
        row["config"]: tuple(
            row[field]
            for field in ("n", "sat", "unsat", "unknown", "timeout", "error")
        )
        for row in summary
    }
    if actual_summary != expected_summary:
        raise ValueError("Split control summary does not match results.tsv")
    provenance = read_tsv(
        root / "provenance.tsv",
        ("config", "binary", "binary_sha256", "version"),
    )
    if {row["config"] for row in provenance} != {"full-cvc5", "full-ostrich"}:
        raise ValueError("Split control provenance is incomplete")
    if any(len(row["binary_sha256"]) != 64 for row in provenance):
        raise ValueError("Split control provenance contains a malformed digest")
    print("[validation] normalized Split control=cvc5 14, OSTRICH 24 outcomes=OK")


def verify_validation(benchmarks: dict[str, dict[str, str]]) -> None:
    root = ROOT / "experiment-results" / "03-soundness-validation"
    known_sat = list((root / "known-sat-pcp").glob("*.smt2"))
    if len(known_sat) != 200:
        raise ValueError(
            f"known-sat validation has {len(known_sat)} formulas, expected 200"
        )
    verdicts = read_tsv(root / "verdict-replay" / "unique-verdicts.tsv")
    if len(verdicts) != 276:
        raise ValueError(
            f"verdict replay has {len(verdicts)} rows, expected 276"
        )
    for row in verdicts:
        for field in ("stdout_log", "stderr_log"):
            reference = row.get(field, "")
            if reference and not (root / "verdict-replay" / reference).is_file():
                raise ValueError(f"missing replay log: {reference}")
    print("[validation] known-sat=200 replay-verdicts=276 references=OK")
    verify_pcp_lia_replay(benchmarks)
    verify_split_control(benchmarks)



def verify_additional_experiments() -> None:
    root = ROOT / "experiment-results" / "07-additional-experiments"
    op = json.loads((root / "ostrich-portfolio" / "summary.json").read_text(encoding="utf-8"))
    if op["decided"] != 2104 or op["transmt_unique_against_default_baselines_plus_ostrich_portfolio"]["total"] != 274:
        raise ValueError("unexpected OSTRICH portfolio summary counts")
    fo = json.loads((root / "factor-order-sensitivity" / "summary.json").read_text(encoding="utf-8"))
    if [fo["by_order"][f"k={k}"]["UNSAT"] for k in range(1, 6)] != [514, 625, 713, 754, 786]:
        raise ValueError("unexpected factor-order sensitivity counts")
    wo = json.loads((root / "witness-ordering-sensitivity" / "summary.json").read_text(encoding="utf-8"))
    if wo["configurations"]["witness-default"]["counts"]["SAT"] != 888 or wo["configurations"]["witness-traversal"]["counts"]["SAT"] != 879:
        raise ValueError("unexpected witness-ordering sensitivity counts")
    ff = json.loads((root / "factor-flow-structural-audit" / "factor-flow-structural-summary.json").read_text(encoding="utf-8"))
    if ff["matched_queries"] != 254 or ff["actual_conjuncts"] != 111041:
        raise ValueError("unexpected factor-flow structural audit summary")
    vbs = json.loads((root / "vbs-analysis" / "vbs-summary.json").read_text(encoding="utf-8"))
    if vbs["normalized"]["baseline_vbs"] != 2303 or vbs["normalized"]["vbs_with_transmt"] != 2579:
        raise ValueError("unexpected VBS summary counts")
    wa = json.loads((root / "webapp-selection-audit" / "webapp-selection-audit.json").read_text(encoding="utf-8"))
    if wa["artifact_webapp_count"] != 340 or wa["literal_replace_all_count"] != 255:
        raise ValueError("unexpected WebApp selection audit counts")
    res = json.loads((root / "resource-monitoring" / "resources-summary.json").read_text(encoding="utf-8"))
    if res["summary"]["total_swap_in_pages"] != 0 or res["summary"]["total_swap_out_pages"] != 0:
        raise ValueError("unexpected resource monitoring swap counts")
    print("[additional] portfolio=2104 factor-k=1..5 witness-order=7 ff-audit=254 vbs=2303->2579 OK")


def main() -> int:
    try:
        verify_checksums()
        benchmarks = verify_benchmarks()
        counts = verify_results(benchmarks)
        verify_analysis(counts)
        verify_error_audit()
        verify_validation(benchmarks)
        verify_additional_experiments()
    except (OSError, ValueError, ArithmeticError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    print("[artifact] verification complete")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
