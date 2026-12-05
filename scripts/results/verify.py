#!/usr/bin/env python3
"""Verify the compact reviewer-facing results tree."""

from __future__ import annotations

import argparse
import csv
import sys
from collections import Counter
from decimal import Decimal, InvalidOperation
from pathlib import Path

from ..solvers.catalog import CONFIGURATION_TO_PROFILE, CONFIGURATION_TO_SOLVER
from .evaluate import EXPECTED_FAMILY_COUNTS
from .export import (
    EXPERIMENTS,
    FAMILY_ORDER,
    RESULT_FIELDS,
    STATUSES,
    SUMMARY_FIELDS,
)


def repo_root() -> Path:
    return Path(__file__).resolve().parents[2]


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "root",
        nargs="?",
        type=Path,
        default=repo_root() / "results",
        help="results tree to verify (default: results/)",
    )
    parser.add_argument("--expected-formulas", type=int, default=2854)
    return parser.parse_args()


def read_table(path: Path, fields: tuple[str, ...]) -> list[dict[str, str]]:
    with path.open("r", encoding="utf-8", newline="") as handle:
        reader = csv.DictReader(handle, delimiter="\t")
        if tuple(reader.fieldnames or ()) != fields:
            raise ValueError(
                f"{path}: expected columns {fields}, found {reader.fieldnames}"
            )
        return list(reader)


def expected_summary(
    rows: list[dict[str, str]],
    solver: str,
    profile: str,
) -> list[dict[str, str]]:
    summaries: list[dict[str, str]] = []
    families = ("ALL", *FAMILY_ORDER)
    for family in families:
        selected = rows if family == "ALL" else [
            row for row in rows if row["family"] == family
        ]
        counts = Counter(row["status"] for row in selected)
        try:
            total_wall = sum(
                (Decimal(row["wall_seconds"]) for row in selected),
                Decimal(),
            )
        except InvalidOperation as exc:
            raise ValueError(f"{family}: invalid wall_seconds") from exc
        summaries.append(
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
    return summaries


def verify_experiment(
    root: Path,
    specification: dict[str, object],
    expected_formulas: int,
) -> tuple[set[str], dict[str, tuple[str, str, str]], int]:
    name = str(specification["name"])
    configuration = str(specification["configuration"])
    solver = CONFIGURATION_TO_SOLVER[configuration]
    profile = CONFIGURATION_TO_PROFILE[configuration]
    experiment_root = root / name
    children = {path.name for path in experiment_root.iterdir()}
    if children != {"logs", "tsv"}:
        raise ValueError(f"{name}: expected only logs/ and tsv/, found {children}")
    tsv_root = experiment_root / "tsv"
    tsv_files = {path.name for path in tsv_root.iterdir() if path.is_file()}
    if tsv_files != {"results.tsv", "summary.tsv"}:
        raise ValueError(f"{name}: unexpected TSV files: {tsv_files}")

    rows = read_table(tsv_root / "results.tsv", RESULT_FIELDS)
    if len(rows) != expected_formulas:
        raise ValueError(
            f"{name}: expected {expected_formulas} rows, found {len(rows)}"
        )
    formula_ids = [row["formula_id"] for row in rows]
    if len(set(formula_ids)) != len(formula_ids):
        raise ValueError(f"{name}: duplicate formula_id")
    if {(row["solver"], row["profile"]) for row in rows} != {(solver, profile)}:
        raise ValueError(f"{name}: inconsistent solver/profile identity")
    statuses = {row["status"] for row in rows}
    if not statuses <= set(STATUSES):
        raise ValueError(f"{name}: invalid statuses: {sorted(statuses)}")
    family_counts = Counter(row["family"] for row in rows)
    if family_counts != Counter(EXPECTED_FAMILY_COUNTS):
        raise ValueError(f"{name}: unexpected benchmark family population")

    metadata: dict[str, tuple[str, str, str]] = {}
    referenced_logs: set[Path] = set()
    logs_root = (experiment_root / "logs").resolve()
    for row in rows:
        source = repo_root() / row["source_path"]
        if not source.is_file():
            raise ValueError(f"{name}: missing benchmark source: {source}")
        metadata[row["formula_id"]] = (
            row["source_path"],
            row["family"],
            row["logic"],
        )
        for field in ("stdout_log", "stderr_log"):
            if not row[field]:
                continue
            log = (tsv_root / row[field]).resolve()
            if not log.is_relative_to(logs_root) or not log.is_file():
                raise ValueError(f"{name}: invalid {field}: {row[field]}")
            referenced_logs.add(log)

    present_logs = {
        path.resolve() for path in logs_root.rglob("*") if path.is_file()
    }
    if present_logs != referenced_logs:
        raise ValueError(
            f"{name}: log mismatch: missing={len(referenced_logs - present_logs)}, "
            f"unreferenced={len(present_logs - referenced_logs)}"
        )

    summary = read_table(tsv_root / "summary.tsv", SUMMARY_FIELDS)
    if summary != expected_summary(rows, solver, profile):
        raise ValueError(f"{name}: summary.tsv does not match results.tsv")
    return set(formula_ids), metadata, len(present_logs)


def main() -> int:
    args = parse_args()
    root = args.root.expanduser().resolve()
    try:
        if args.expected_formulas <= 0:
            raise ValueError("--expected-formulas must be positive")
        expected_names = {str(item["name"]) for item in EXPERIMENTS}
        actual_names = {path.name for path in root.iterdir() if path.is_dir()}
        if actual_names != expected_names:
            raise ValueError(
                f"experiment directories differ: expected={sorted(expected_names)}, "
                f"actual={sorted(actual_names)}"
            )
        reference_ids: set[str] | None = None
        reference_metadata: dict[str, tuple[str, str, str]] | None = None
        total_logs = 0
        for specification in EXPERIMENTS:
            formula_ids, metadata, log_count = verify_experiment(
                root,
                specification,
                args.expected_formulas,
            )
            if reference_ids is None:
                reference_ids = formula_ids
                reference_metadata = metadata
            elif formula_ids != reference_ids or metadata != reference_metadata:
                raise ValueError(
                    f"{specification['name']}: benchmark population differs"
                )
            total_logs += log_count
            print(
                f"[results] {specification['name']}: "
                f"rows={len(formula_ids)} logs={log_count}"
            )
    except (FileNotFoundError, OSError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    print(
        f"[results] verified experiments={len(EXPERIMENTS)} "
        f"formulas={args.expected_formulas} logs={total_logs}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
