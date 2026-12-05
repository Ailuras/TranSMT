#!/usr/bin/env python3
"""Export internal experiment artifacts as compact reviewer-facing results."""

from __future__ import annotations

import argparse
import csv
import shutil
from collections import Counter
from decimal import Decimal, InvalidOperation
from pathlib import Path

from ..solvers.catalog import (
    CONFIGURATION_TO_PROFILE,
    canonical_configuration_id,
    validate_solver_configuration,
)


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
    "stdout_log",
    "stderr_log",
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


EXPERIMENTS = (
    {
        "name": "full-z3",
        "source_experiment": "end-to-end",
        "configuration": "z3",
        "table": "end_to_end",
        "log_root": ("full", "z3", "logs"),
    },
    {
        "name": "full-cvc5",
        "source_experiment": "end-to-end",
        "configuration": "cvc5",
        "table": "end_to_end",
        "log_root": ("full", "cvc5", "logs"),
    },
    {
        "name": "full-z3-noodler",
        "source_experiment": "end-to-end",
        "configuration": "z3-noodler",
        "table": "end_to_end",
        "log_root": ("full", "z3-noodler", "logs"),
    },
    {
        "name": "full-ostrich",
        "source_experiment": "end-to-end",
        "configuration": "ostrich",
        "table": "end_to_end",
        "log_root": ("full", "ostrich", "logs"),
    },
    {
        "name": "full-transmt",
        "source_experiment": "end-to-end",
        "configuration": "transmt",
        "table": "end_to_end",
        "log_root": ("full", "transmt", "logs"),
    },
    {
        "name": "ablation-no-pcp",
        "configuration": "transmt-no-pcp",
        "table": "ablation",
    },
    {
        "name": "ablation-no-factor",
        "configuration": "transmt-no-factor",
        "table": "ablation",
    },
    {
        "name": "ablation-no-witness",
        "configuration": "transmt-no-witness",
        "table": "ablation",
    },
    {
        "name": "ablation-no-path",
        "configuration": "transmt-no-path",
        "table": "ablation",
    },
    {
        "name": "ablation-no-local",
        "configuration": "transmt-no-local",
        "table": "ablation",
    },
)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Create a reviewer-facing results tree containing only TSVs and logs."
    )
    parser.add_argument("--source-root", type=Path, required=True)
    parser.add_argument("--end-to-end", type=Path, required=True)
    parser.add_argument("--ablation", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    return parser.parse_args()


def read_rows(path: Path) -> list[dict[str, str]]:
    with path.open("r", encoding="utf-8", newline="") as handle:
        reader = csv.DictReader(handle, delimiter="\t")
        required = {
            "formula_id",
            "source_path",
            "family",
            "logic",
            "configuration",
            "solver",
            "status",
            "wall_seconds",
            "exit_code",
            "run_id",
            "stdout_path",
            "stderr_path",
        }
        missing = required - set(reader.fieldnames or ())
        if missing:
            raise RuntimeError(f"{path}: missing fields: {sorted(missing)}")
        rows: list[dict[str, str]] = []
        for row_number, row in enumerate(reader, start=2):
            record = dict(row)
            try:
                record["_source_configuration"] = (
                    record.get("configuration") or ""
                )
                record["configuration"] = canonical_configuration_id(
                    record["_source_configuration"]
                )
                record["solver"] = validate_solver_configuration(
                    record.get("solver") or "",
                    record["configuration"],
                )
            except ValueError as exc:
                raise RuntimeError(
                    f"{path}:{row_number}: invalid solver identity: {exc}"
                ) from exc
            rows.append(record)
        return rows


def log_suffix(raw_path: str) -> Path | None:
    if not raw_path:
        return None
    parts = Path(raw_path).parts
    positions = [index for index, part in enumerate(parts) if part == "logs"]
    if not positions:
        raise RuntimeError(f"log path has no logs component: {raw_path}")
    suffix = Path(*parts[positions[-1] + 1 :])
    if not suffix.parts or ".." in suffix.parts:
        raise RuntimeError(f"unsafe log path: {raw_path}")
    return suffix


def format_log_reference(raw_path: str, log_root: Path) -> str:
    suffix = log_suffix(raw_path)
    if suffix is None:
        return ""
    source = log_root / suffix
    if not source.is_file():
        raise RuntimeError(f"referenced log does not exist: {source}")
    return (Path("..") / "logs" / suffix).as_posix()


def configuration_log_root(
    source_root: Path,
    source_experiment: str,
    configuration: str,
    rows: list[dict[str, str]],
    legacy_parts: tuple[str, ...] | None = None,
) -> Path:
    run_ids = {row["run_id"] for row in rows}
    if len(run_ids) != 1:
        raise RuntimeError(
            f"{configuration}: expected one run_id, found {sorted(run_ids)}"
        )
    run_id = next(iter(run_ids))
    source_configurations = {
        row.get("_source_configuration") or configuration for row in rows
    }
    candidates = []
    for source_configuration in sorted(source_configurations | {configuration}):
        candidates.extend(
            (
                source_root
                / source_experiment
                / run_id
                / "configurations"
                / source_configuration
                / "logs",
                source_root
                / source_experiment
                / "runs"
                / run_id
                / "configurations"
                / source_configuration
                / "logs",
            )
        )
    if legacy_parts:
        candidates.append(source_root.joinpath(*legacy_parts))
    for candidate in candidates:
        if candidate.is_dir():
            return candidate
    raise RuntimeError(
        f"{configuration}: no log directory found; checked "
        + ", ".join(str(candidate) for candidate in candidates)
    )


def write_results(
    path: Path, rows: list[dict[str, str]], log_root: Path
) -> None:
    with path.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(
            handle, fieldnames=RESULT_FIELDS, delimiter="\t", lineterminator="\n"
        )
        writer.writeheader()
        for row in sorted(rows, key=lambda item: item["formula_id"]):
            writer.writerow(
                {
                    "formula_id": row["formula_id"],
                    "source_path": row["source_path"],
                    "family": row["family"],
                    "logic": row["logic"],
                    "solver": row["solver"],
                    "profile": CONFIGURATION_TO_PROFILE[row["configuration"]],
                    "status": row["status"],
                    "wall_seconds": row["wall_seconds"],
                    "exit_code": row["exit_code"],
                    "stdout_log": format_log_reference(
                        row["stdout_path"], log_root
                    ),
                    "stderr_log": format_log_reference(
                        row["stderr_path"], log_root
                    ),
                }
            )


def summary_row(
    solver: str,
    profile: str,
    family: str,
    rows: list[dict[str, str]],
) -> dict[str, str | int]:
    counts = Counter(row["status"] for row in rows)
    unexpected = set(counts) - set(STATUSES)
    if unexpected:
        raise RuntimeError(f"{family}: unexpected statuses: {sorted(unexpected)}")
    total_wall = Decimal("0")
    for row in rows:
        try:
            total_wall += Decimal(row["wall_seconds"])
        except InvalidOperation as error:
            raise RuntimeError(
                f"{row['formula_id']}: invalid wall_seconds={row['wall_seconds']!r}"
            ) from error
    return {
        "solver": solver,
        "profile": profile,
        "family": family,
        "total": len(rows),
        "sat": counts["SAT"],
        "unsat": counts["UNSAT"],
        "unknown": counts["UNKNOWN"],
        "timeout": counts["TIMEOUT"],
        "error": counts["ERROR"],
        "decided": counts["SAT"] + counts["UNSAT"],
        "total_wall_seconds": f"{total_wall:.6f}",
    }


def write_summary(path: Path, rows: list[dict[str, str]]) -> None:
    identities = {
        (row["solver"], CONFIGURATION_TO_PROFILE[row["configuration"]])
        for row in rows
    }
    if len(identities) != 1:
        raise RuntimeError(f"summary requires one solver identity, found {identities}")
    solver, profile = next(iter(identities))
    families = {row["family"] for row in rows}
    ordered_families = [family for family in FAMILY_ORDER if family in families]
    ordered_families.extend(sorted(families - set(ordered_families)))
    summary_rows = [summary_row(solver, profile, "ALL", rows)]
    summary_rows.extend(
        summary_row(
            solver,
            profile,
            family,
            [row for row in rows if row["family"] == family],
        )
        for family in ordered_families
    )
    with path.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(
            handle, fieldnames=SUMMARY_FIELDS, delimiter="\t", lineterminator="\n"
        )
        writer.writeheader()
        writer.writerows(summary_rows)


def copy_logs(source: Path, destination: Path) -> None:
    if not source.is_dir():
        raise RuntimeError(f"missing log directory: {source}")
    shutil.copytree(source, destination)


def validate_rows(configuration: str, rows: list[dict[str, str]]) -> None:
    if len(rows) != 2854:
        raise RuntimeError(
            f"{configuration}: expected 2854 rows, found {len(rows)}"
        )
    formula_ids = [row["formula_id"] for row in rows]
    if len(set(formula_ids)) != len(formula_ids):
        raise RuntimeError(f"{configuration}: duplicate formula_id")
    for row in rows:
        try:
            validate_solver_configuration(row["solver"], configuration)
        except ValueError as exc:
            raise RuntimeError(
                f"{configuration}: invalid solver identity for "
                f"{row['formula_id']}: {exc}"
            ) from exc


def main() -> None:
    args = parse_args()
    source_root = args.source_root.resolve()
    output = args.output.resolve()
    if output.exists():
        raise RuntimeError(f"output already exists: {output}")

    tables = {
        "end_to_end": read_rows(args.end_to_end.resolve()),
        "ablation": read_rows(args.ablation.resolve()),
    }
    output.mkdir(parents=True)

    for experiment in EXPERIMENTS:
        configuration = experiment["configuration"]
        rows = [
            row
            for row in tables[experiment["table"]]
            if row["configuration"] == configuration
        ]
        validate_rows(configuration, rows)

        log_root = configuration_log_root(
            source_root,
            experiment.get("source_experiment", experiment["name"]),
            configuration,
            rows,
            experiment.get("log_root"),
        )

        experiment_root = output / experiment["name"]
        tsv_root = experiment_root / "tsv"
        logs_root = experiment_root / "logs"
        tsv_root.mkdir(parents=True)
        copy_logs(log_root, logs_root)
        write_results(tsv_root / "results.tsv", rows, log_root)
        write_summary(tsv_root / "summary.tsv", rows)


if __name__ == "__main__":
    main()
