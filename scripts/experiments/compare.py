#!/usr/bin/env python3
"""Derive pair sets, runtime tables, overlap, and producer funnels.

All configuration tables must be supplied explicitly.  The output directory is
new and immutable, so cross-experiment analysis cannot overwrite raw runs.
"""

from __future__ import annotations

import argparse
import csv
import math
import re
import statistics
import sys
from collections import Counter, defaultdict
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable, Sequence

from ..solvers.catalog import (
    canonical_configuration_id,
    validate_solver_configuration,
)


DECIDED = {"SAT", "UNSAT"}
STATUSES = ("SAT", "UNSAT", "UNKNOWN", "TIMEOUT", "ERROR")
FAMILIES = ("PCP", "RNA", "Transducer+", "WebApp", "SplitSMT")
COMPARISONS = (
    ("transmt/z3-noodler", "transmt", "z3-noodler"),
    (
        "transmt-no-factor/transmt-no-pcp",
        "transmt-no-factor",
        "transmt-no-pcp",
    ),
    ("transmt/transmt-no-factor", "transmt", "transmt-no-factor"),
    ("transmt/transmt-no-witness", "transmt", "transmt-no-witness"),
    ("transmt/transmt-no-path", "transmt", "transmt-no-path"),
    ("transmt/transmt-no-local", "transmt", "transmt-no-local"),
)
PRODUCER_COMPARISONS = {
    "PARIKH": ("transmt-no-factor", "transmt-no-pcp"),
    "FACTOR": ("transmt", "transmt-no-factor"),
    "WITNESS": ("transmt", "transmt-no-witness"),
    "PATH": ("transmt", "transmt-no-path"),
    "LOCAL": ("transmt", "transmt-no-local"),
}
PRODUCERS = tuple(PRODUCER_COMPARISONS)
REQUIRED_CONFIGURATIONS = frozenset(
    {
        "z3-noodler",
        "transmt",
        "transmt-no-pcp",
        "transmt-no-factor",
        "transmt-no-witness",
        "transmt-no-path",
        "transmt-no-local",
    }
)
FUNNEL_STATES = ("recognized", "attempted", "produced", "consumed")
STAT_RE = re.compile(
    r"^\s*\(?\s*:transmt-(parikh|factor|witness|path|local)-"
    r"(recognized|attempted|produced|consumed)\s+([0-9]+)\s*\)?\s*$",
    re.MULTILINE,
)
STAT_BLOCK_RE = re.compile(r"^\s*\(\s*:[A-Za-z0-9_.-]+", re.MULTILINE)


@dataclass(frozen=True)
class Result:
    formula_id: str
    source_path: str
    source_sha256: str
    family: str
    configuration: str
    solver: str
    status: str
    wall_seconds: float
    stdout_path: str
    stderr_path: str
    trace_path: str
    source_table: Path


def repo_root() -> Path:
    return Path(__file__).resolve().parents[2]


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("inputs", nargs="+", type=Path, help="explicit config-results.tsv files")
    parser.add_argument("--output", required=True, type=Path, help="new derived output directory")
    parser.add_argument("--timeout", type=float, default=1200.0)
    parser.add_argument("--expected-formulas", type=int, default=2854)
    return parser.parse_args()


def load_results(paths: Sequence[Path]) -> tuple[list[Result], dict[str, dict[str, Result]]]:
    results: list[Result] = []
    by_configuration: dict[str, dict[str, Result]] = defaultdict(dict)
    formula_metadata: dict[str, tuple[str, str, str]] = {}
    for raw_path in paths:
        path = raw_path.expanduser().resolve()
        if not path.is_file():
            raise FileNotFoundError(f"input table not found: {path}")
        with path.open("r", encoding="utf-8", newline="") as handle:
            reader = csv.DictReader(handle, delimiter="\t")
            required = {
                "formula_id",
                "source_path",
                "source_sha256",
                "family",
                "configuration",
                "solver",
                "status",
                "wall_seconds",
                "stdout_path",
                "stderr_path",
                "trace_path",
            }
            missing = sorted(required - set(reader.fieldnames or ()))
            if missing:
                raise ValueError(f"missing columns in {path}: {', '.join(missing)}")
            for row_number, row in enumerate(reader, start=2):
                formula_id = row.get("formula_id") or ""
                raw_configuration = row.get("configuration") or ""
                raw_solver = row.get("solver") or ""
                status = (row.get("status") or "").upper()
                family = row.get("family") or ""
                if not formula_id or not raw_configuration:
                    raise ValueError(f"missing key at {path}:{row_number}")
                try:
                    configuration = canonical_configuration_id(raw_configuration)
                    solver = validate_solver_configuration(
                        raw_solver,
                        configuration,
                    )
                except ValueError as exc:
                    raise ValueError(
                        f"invalid solver identity at {path}:{row_number}: {exc}"
                    ) from exc
                if status not in STATUSES:
                    raise ValueError(f"invalid status at {path}:{row_number}: {status!r}")
                if family not in FAMILIES:
                    raise ValueError(f"invalid family at {path}:{row_number}: {family!r}")
                try:
                    wall_seconds = float(row.get("wall_seconds") or "")
                except ValueError as exc:
                    raise ValueError(f"invalid wall time at {path}:{row_number}") from exc
                if not math.isfinite(wall_seconds) or wall_seconds < 0:
                    raise ValueError(f"invalid wall time at {path}:{row_number}")
                if formula_id in by_configuration[configuration]:
                    raise ValueError(
                        f"duplicate ({formula_id}, {configuration}) across input tables"
                    )
                metadata = (
                    row.get("source_path") or "",
                    row.get("source_sha256") or "",
                    family,
                )
                if not metadata[0]:
                    raise ValueError(f"missing source_path at {path}:{row_number}")
                if not re.fullmatch(r"[0-9a-f]{64}", metadata[1]):
                    raise ValueError(f"invalid source_sha256 at {path}:{row_number}")
                if formula_id in formula_metadata and formula_metadata[formula_id] != metadata:
                    raise ValueError(f"inconsistent metadata for {formula_id}")
                formula_metadata[formula_id] = metadata
                result = Result(
                    formula_id=formula_id,
                    source_path=metadata[0],
                    source_sha256=metadata[1],
                    family=family,
                    configuration=configuration,
                    solver=solver,
                    status=status,
                    wall_seconds=wall_seconds,
                    stdout_path=row.get("stdout_path") or "",
                    stderr_path=row.get("stderr_path") or "",
                    trace_path=row.get("trace_path") or "",
                    source_table=path,
                )
                by_configuration[configuration][formula_id] = result
                results.append(result)
    return results, dict(by_configuration)


def validate_populations(
    by_configuration: dict[str, dict[str, Result]],
    expected_formulas: int,
) -> None:
    if expected_formulas <= 0:
        raise ValueError("--expected-formulas must be positive")
    missing = sorted(REQUIRED_CONFIGURATIONS - set(by_configuration))
    if missing:
        raise ValueError(
            "missing configurations required for producer analysis: "
            + ", ".join(missing)
        )
    for configuration, rows in sorted(by_configuration.items()):
        if len(rows) != expected_formulas:
            raise ValueError(
                f"configuration {configuration} has {len(rows)} formulas; "
                f"expected {expected_formulas}"
            )
    populations = {frozenset(rows) for rows in by_configuration.values()}
    if len(populations) > 1:
        raise ValueError("configuration formula populations differ")


def write_tsv(path: Path, fields: Sequence[str], rows: Iterable[dict[str, object]]) -> None:
    with path.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(
            handle,
            fieldnames=fields,
            delimiter="\t",
            lineterminator="\n",
            extrasaction="ignore",
        )
        writer.writeheader()
        writer.writerows(rows)


def comparison_rows(
    by_configuration: dict[str, dict[str, Result]],
) -> list[dict[str, object]]:
    rows: list[dict[str, object]] = []
    for name, child_name, parent_name in COMPARISONS:
        if child_name not in by_configuration or parent_name not in by_configuration:
            continue
        child_rows = by_configuration[child_name]
        parent_rows = by_configuration[parent_name]
        if set(child_rows) != set(parent_rows):
            raise ValueError(f"population mismatch for comparison {name}")
        for formula_id in sorted(child_rows):
            child = child_rows[formula_id]
            parent = parent_rows[formula_id]
            child_decided = child.status in DECIDED
            parent_decided = parent.status in DECIDED
            metrics: list[str] = []
            if child_decided and not parent_decided:
                metrics.append("NEW")
            if parent_decided and not child_decided:
                metrics.append("LOST")
            if child_decided and parent_decided:
                metrics.append("COMMON")
                if child.status != parent.status:
                    metrics.append("CONFLICT")
            for metric in metrics:
                rows.append(
                    {
                        "comparison": name,
                        "formula_id": formula_id,
                        "family": child.family,
                        "metric": metric,
                        "child_status": child.status,
                        "parent_status": parent.status,
                        "child_time": f"{child.wall_seconds:.6f}",
                        "parent_time": f"{parent.wall_seconds:.6f}",
                    }
                )
    return rows


def percentile(values: Sequence[float], fraction: float) -> float:
    if not values:
        raise ValueError("percentile of empty data")
    ordered = sorted(values)
    position = (len(ordered) - 1) * fraction
    lower = math.floor(position)
    upper = math.ceil(position)
    if lower == upper:
        return ordered[lower]
    weight = position - lower
    return ordered[lower] * (1.0 - weight) + ordered[upper] * weight


def runtime_rows(
    by_configuration: dict[str, dict[str, Result]],
    timeout: float,
) -> tuple[list[dict[str, object]], list[dict[str, object]]]:
    summary: list[dict[str, object]] = []
    cactus: list[dict[str, object]] = []
    for configuration in sorted(by_configuration):
        values = list(by_configuration[configuration].values())
        for family in (*FAMILIES, "Total"):
            subset = values if family == "Total" else [row for row in values if row.family == family]
            if not subset:
                continue
            counts = Counter(row.status for row in subset)
            decided_times = [row.wall_seconds for row in subset if row.status in DECIDED]
            par2 = [
                row.wall_seconds if row.status in DECIDED else 2.0 * timeout
                for row in subset
            ]
            summary.append(
                {
                    "configuration": configuration,
                    "family": family,
                    "total": len(subset),
                    **{status: counts[status] for status in STATUSES},
                    "mean": f"{statistics.fmean(row.wall_seconds for row in subset):.6f}",
                    "median": f"{statistics.median(row.wall_seconds for row in subset):.6f}",
                    "decided_median": (
                        f"{statistics.median(decided_times):.6f}" if decided_times else ""
                    ),
                    "par2": f"{statistics.fmean(par2):.6f}",
                    **{
                        f"decided_le_{threshold}": sum(
                            row.status in DECIDED and row.wall_seconds <= threshold
                            for row in subset
                        )
                        for threshold in (1, 10, 60, 300, 1200)
                    },
                }
            )
        decided = sorted(
            (row for row in values if row.status in DECIDED),
            key=lambda row: (row.wall_seconds, row.formula_id),
        )
        for rank, row in enumerate(decided, start=1):
            cactus.append(
                {
                    "configuration": configuration,
                    "rank": rank,
                    "wall_seconds": f"{row.wall_seconds:.6f}",
                    "verdict": row.status,
                    "formula_id": row.formula_id,
                    "family": row.family,
                }
            )
    return summary, cactus


def pair_runtime_rows(
    by_configuration: dict[str, dict[str, Result]],
) -> list[dict[str, object]]:
    rows: list[dict[str, object]] = []
    for name, child_name, parent_name in COMPARISONS:
        if child_name not in by_configuration or parent_name not in by_configuration:
            continue
        for family in (*FAMILIES, "Total"):
            deltas = [
                child.wall_seconds - by_configuration[parent_name][formula_id].wall_seconds
                for formula_id, child in by_configuration[child_name].items()
                if (family == "Total" or child.family == family)
                and child.status in DECIDED
                and by_configuration[parent_name][formula_id].status in DECIDED
            ]
            if not deltas:
                continue
            rows.append(
                {
                    "comparison": name,
                    "family": family,
                    "common": len(deltas),
                    "p25": f"{percentile(deltas, 0.25):.6f}",
                    "median": f"{percentile(deltas, 0.50):.6f}",
                    "p75": f"{percentile(deltas, 0.75):.6f}",
                    "p90": f"{percentile(deltas, 0.90):.6f}",
                    "child_faster_50ms": sum(delta < -0.05 for delta in deltas),
                    "within_50ms": sum(abs(delta) <= 0.05 for delta in deltas),
                    "parent_faster_50ms": sum(delta > 0.05 for delta in deltas),
                }
            )
    return rows


def new_set(
    by_configuration: dict[str, dict[str, Result]],
    child_name: str,
    parent_name: str,
) -> set[str]:
    if child_name not in by_configuration or parent_name not in by_configuration:
        return set()
    return {
        formula_id
        for formula_id, child in by_configuration[child_name].items()
        if child.status in DECIDED
        and by_configuration[parent_name][formula_id].status not in DECIDED
    }


def overlap_rows(
    by_configuration: dict[str, dict[str, Result]],
) -> list[dict[str, object]]:
    sets = {
        producer: new_set(by_configuration, child, parent)
        for producer, (child, parent) in PRODUCER_COMPARISONS.items()
    }
    rows: list[dict[str, object]] = []
    for producer in PRODUCERS:
        rows.append({"metric": "SET", "producers": producer, "count": len(sets[producer])})
    for left_index, left in enumerate(PRODUCERS):
        for right in PRODUCERS[left_index + 1 :]:
            rows.append(
                {
                    "metric": "PAIRWISE_INTERSECTION",
                    "producers": f"{left}&{right}",
                    "count": len(sets[left] & sets[right]),
                }
            )
    union = set().union(*sets.values())
    gain = new_set(by_configuration, "transmt", "z3-noodler")
    multi = {
        formula_id
        for formula_id in union
        if sum(formula_id in producer_set for producer_set in sets.values()) >= 2
    }
    rows.extend(
        (
            {"metric": "UNION", "producers": "*", "count": len(union)},
            {
                "metric": "TRANSMT_NOODLER_GAIN_INTERSECTION",
                "producers": "*",
                "count": len(gain & union),
            },
            {
                "metric": "TRANSMT_NOODLER_GAIN_NOT_EXPOSED",
                "producers": "*",
                "count": len(gain - union),
            },
            {"metric": "MULTI_PRODUCER", "producers": "*", "count": len(multi)},
        )
    )
    exact_counts: Counter[str] = Counter()
    for formula_id in union:
        combination = "&".join(
            producer for producer in PRODUCERS if formula_id in sets[producer]
        )
        exact_counts[combination] += 1
    rows.extend(
        {
            "metric": "EXACT_COMBINATION",
            "producers": combination,
            "count": exact_counts[combination],
        }
        for combination in sorted(exact_counts)
    )
    return rows


def resolve_artifact(result: Result, value: str) -> Path | None:
    if not value:
        return None
    raw = Path(value)
    if raw.is_absolute():
        return raw
    if value.startswith("results/"):
        return repo_root() / raw
    run_root = result.source_table.parent.parent
    candidate = run_root / raw
    if candidate.is_file():
        return candidate
    return result.source_table.parent / raw


def parse_funnel_stats(text: str) -> tuple[dict[str, dict[str, int]], bool]:
    stats = {
        producer: {state: 0 for state in FUNNEL_STATES}
        for producer in PRODUCERS
    }
    matches = STAT_RE.findall(text)
    for producer, state, value in matches:
        stats[producer.upper()][state] = max(stats[producer.upper()][state], int(value))
    return stats, bool(matches) or bool(STAT_BLOCK_RE.search(text))


def funnel_rows(results: Sequence[Result]) -> list[dict[str, object]]:
    rows: list[dict[str, object]] = []
    transmt_results = (
        result
        for result in results
        if result.configuration == "transmt"
        or result.configuration.startswith("transmt-no-")
    )
    for result in sorted(
        transmt_results,
        key=lambda item: (item.formula_id, item.configuration),
    ):
        stdout = resolve_artifact(result, result.stdout_path)
        available = bool(stdout and stdout.is_file())
        text = (
            stdout.read_text(encoding="utf-8", errors="replace")
            if available and stdout is not None
            else ""
        )
        stats, statistics_available = parse_funnel_stats(text)
        for producer in PRODUCERS:
            progress = stats[producer]
            rows.append(
                {
                    "formula_id": result.formula_id,
                    "configuration": result.configuration,
                    "producer": producer,
                    **{state: int(progress[state] > 0) for state in FUNNEL_STATES},
                    "event_count": sum(progress.values()),
                    "stdout_available": int(available),
                    "statistics_available": int(statistics_available),
                    "stdout_path": result.stdout_path,
                    "trace_path": result.trace_path,
                }
            )
    return rows


def main() -> int:
    args = parse_args()
    output = args.output.expanduser().resolve()
    try:
        if args.timeout <= 0:
            raise ValueError("--timeout must be positive")
        if output.exists():
            raise ValueError(f"refusing to overwrite existing output: {output}")
        results, by_configuration = load_results(args.inputs)
        validate_populations(by_configuration, args.expected_formulas)

        pairs = comparison_rows(by_configuration)
        runtime, cactus = runtime_rows(by_configuration, args.timeout)
        pair_runtime = pair_runtime_rows(by_configuration)
        overlap = overlap_rows(by_configuration)
        funnel = funnel_rows(results)
        output.mkdir(parents=True)

        write_tsv(
            output / "pair-sets.tsv",
            (
                "comparison",
                "formula_id",
                "family",
                "metric",
                "child_status",
                "parent_status",
                "child_time",
                "parent_time",
            ),
            pairs,
        )
        write_tsv(
            output / "runtime-summary.tsv",
            (
                "configuration",
                "family",
                "total",
                *STATUSES,
                "mean",
                "median",
                "decided_median",
                "par2",
                "decided_le_1",
                "decided_le_10",
                "decided_le_60",
                "decided_le_300",
                "decided_le_1200",
            ),
            runtime,
        )
        write_tsv(
            output / "cactus.tsv",
            ("configuration", "rank", "wall_seconds", "verdict", "formula_id", "family"),
            cactus,
        )
        write_tsv(
            output / "pair-runtime.tsv",
            (
                "comparison",
                "family",
                "common",
                "p25",
                "median",
                "p75",
                "p90",
                "child_faster_50ms",
                "within_50ms",
                "parent_faster_50ms",
            ),
            pair_runtime,
        )
        write_tsv(
            output / "producer-overlap.tsv",
            ("metric", "producers", "count"),
            overlap,
        )
        write_tsv(
            output / "producer-funnel.tsv",
            (
                "formula_id",
                "configuration",
                "producer",
                *FUNNEL_STATES,
                "event_count",
                "stdout_available",
                "statistics_available",
                "stdout_path",
                "trace_path",
            ),
            funnel,
        )
    except (FileNotFoundError, OSError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    print(
        f"[derive] configurations={','.join(sorted(by_configuration))} "
        f"formulas={args.expected_formulas} output={output}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
