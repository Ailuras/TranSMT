#!/usr/bin/env python3
"""Generate raw-run evaluation artifacts from an explicit experiment report.

The final jobs=200 paper tables are synchronized from the immutable aggregate
TSVs by ``scripts.results.sync_final_analysis``.  Keeping the raw-run table at
a separate path prevents this legacy exporter from overwriting the calibrated
micro/macro and leave-one-out tables.
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import math
from collections import Counter
from dataclasses import dataclass
from pathlib import Path
from statistics import mean, median
from typing import Dict, Iterable, List, Sequence

from ..solvers.catalog import (
    CONFIGURATION_TO_SOLVER as CATALOG_CONFIGURATION_TO_SOLVER,
    SOLVER_IDS,
    canonical_configuration_id,
    validate_solver_configuration,
)

DECIDED = {"SAT", "UNSAT"}
OUTCOMES = ("SAT", "UNSAT", "UNKNOWN", "TIMEOUT", "ERROR")
FAMILIES = ("PCP", "RNA", "Transducer+", "WebApp", "SplitSMT")
SOLVERS = SOLVER_IDS
BASELINE = "z3-noodler"
TOOL = "transmt"
CONFIGURATION_TO_SOLVER = {
    configuration: CATALOG_CONFIGURATION_TO_SOLVER[configuration]
    for configuration in ("z3", "cvc5", "ostrich", "z3-noodler", "transmt")
}
LEGACY_WORKBOOK_SOLVER_IDS = {"transmt": "z3-noodler-transmt"}
EXPECTED_FAMILY_COUNTS = {
    "PCP": 1000,
    "RNA": 1000,
    "Transducer+": 91,
    "WebApp": 255,
    "SplitSMT": 508,
}

DISPLAY_NAMES = {
    "z3": "Z3",
    "cvc5": "cvc5",
    "ostrich": "OSTRICH",
    "z3-noodler": "Z3-Noodler",
    "transmt": "TranSMT",
}

OVERALL_MACRO_PREFIXES = {
    "z3": "EvalZThree",
    "cvc5": "EvalCvcFive",
    "ostrich": "EvalOstrich",
    "z3-noodler": "EvalBase",
    "transmt": "EvalTool",
}

FAMILY_MACROS = {
    "PCP": "PCP",
    "RNA": "RNA",
    "Transducer+": "Transducer",
    "WebApp": "WebApp",
    "SplitSMT": "Split",
}


@dataclass(frozen=True)
class ResultRow:
    key: str
    family: str
    outcomes: Dict[str, str]
    times: Dict[str, float]


def parse_args() -> argparse.Namespace:
    repo_root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(
        description="Generate TranSMT paper tables, number macros, and result figure."
    )
    parser.add_argument(
        "--input",
        "--workbook",
        dest="input",
        type=Path,
        required=True,
        help="explicit end-to-end config-results.tsv or legacy workbook",
    )
    parser.add_argument(
        "--numbers",
        type=Path,
        default=repo_root / "runs" / "paper-figures" / "evaluation-numbers.tex",
        help="generated LaTeX number macros",
    )
    parser.add_argument(
        "--tables",
        type=Path,
        default=repo_root
        / "runs"
        / "paper-figures"
        / "evaluation-raw-tables.tex",
        help="raw-run LaTeX result table (not the final aggregate table)",
    )
    parser.add_argument(
        "--coverage-figure",
        "--cactus-figure",
        "--figure",
        dest="coverage_figure",
        type=Path,
        default=repo_root / "runs" / "paper-figures" / "evaluation-cactus.pdf",
        help="generated single-column coverage-over-time PDF figure",
    )
    parser.add_argument(
        "--coverage-preview",
        "--cactus-preview",
        "--preview",
        dest="coverage_preview",
        type=Path,
        help="generated coverage-over-time PNG preview (default: beside the input report)",
    )
    parser.add_argument(
        "--summary",
        type=Path,
        help="machine-readable summary TSV (default: beside the input report)",
    )
    parser.add_argument(
        "--skip-figure",
        action="store_true",
        help="generate numbers, tables, and summary without importing plotting dependencies",
    )
    return parser.parse_args()


def classify_family(path: str) -> str:
    normalized = path.replace("\\", "/").lower()
    if "/splitsmt/" in normalized:
        return "SplitSMT"
    if "pcp-string" in normalized:
        return "PCP"
    if "20250403-rna" in normalized:
        return "RNA"
    if "transducer-plus" in normalized:
        return "Transducer+"
    if "webapp" in normalized:
        return "WebApp"
    raise ValueError(f"cannot classify benchmark family: {path}")


def load_workbook_rows(workbook: Path) -> List[ResultRow]:
    try:
        from openpyxl import load_workbook
    except ImportError as exc:
        raise RuntimeError("legacy workbook input requires openpyxl") from exc
    wb = load_workbook(workbook, read_only=False, data_only=True)
    if "Results" not in wb.sheetnames:
        raise ValueError(f"missing Results sheet in {workbook}")
    ws = wb["Results"]
    headers = [cell.value for cell in ws[1]]
    index = {name: position for position, name in enumerate(headers)}
    missing = sorted({"path", "filename"} - index.keys())
    workbook_solver_ids: Dict[str, str] = {}
    for solver in SOLVERS:
        candidates = (solver, LEGACY_WORKBOOK_SOLVER_IDS.get(solver, solver))
        selected = next(
            (
                candidate
                for candidate in dict.fromkeys(candidates)
                if f"{candidate}_result" in index and f"{candidate}_time" in index
            ),
            "",
        )
        if selected:
            workbook_solver_ids[solver] = selected
        else:
            missing.extend((f"{solver}_result", f"{solver}_time"))
    if missing:
        raise ValueError(f"missing workbook columns: {', '.join(sorted(missing))}")

    rows: List[ResultRow] = []
    seen = set()
    for values in ws.iter_rows(min_row=2, values_only=True):
        path = str(values[index["path"]])
        filename = str(values[index["filename"]])
        key = f"{path}/{filename}"
        if key in seen:
            raise ValueError(f"duplicate result row: {key}")
        seen.add(key)

        outcomes: Dict[str, str] = {}
        times: Dict[str, float] = {}
        for solver in SOLVERS:
            column_solver = workbook_solver_ids[solver]
            outcome = str(values[index[f"{column_solver}_result"]]).upper()
            if outcome not in OUTCOMES:
                raise ValueError(f"unexpected outcome {outcome!r} for {solver}: {key}")
            raw_time = values[index[f"{column_solver}_time"]]
            if raw_time is None:
                raise ValueError(f"missing time for {solver}: {key}")
            outcomes[solver] = outcome
            times[solver] = float(raw_time)
        rows.append(
            ResultRow(
                key=key,
                family=classify_family(path),
                outcomes=outcomes,
                times=times,
            )
        )

    if not rows:
        raise ValueError(f"no result rows in {workbook}")
    return rows


def load_tsv_rows(path: Path) -> List[ResultRow]:
    grouped: Dict[str, Dict[str, object]] = {}
    with path.open("r", encoding="utf-8", newline="") as handle:
        reader = csv.DictReader(handle, delimiter="\t")
        required = {
            "formula_id",
            "source_path",
            "family",
            "configuration",
            "solver",
            "status",
            "wall_seconds",
        }
        missing = sorted(required - set(reader.fieldnames or ()))
        if missing:
            raise ValueError(f"missing TSV columns in {path}: {', '.join(missing)}")
        for row_number, record in enumerate(reader, start=2):
            raw_configuration = record.get("configuration") or ""
            try:
                configuration = canonical_configuration_id(raw_configuration)
            except ValueError:
                continue
            if configuration not in CONFIGURATION_TO_SOLVER:
                continue
            try:
                solver = validate_solver_configuration(
                    record.get("solver") or "",
                    configuration,
                )
            except ValueError as exc:
                raise ValueError(
                    f"invalid solver identity at {path}:{row_number}: {exc}"
                ) from exc
            formula_id = record.get("formula_id") or ""
            source_path = record.get("source_path") or ""
            family = record.get("family") or classify_family(source_path)
            if family not in FAMILIES:
                raise ValueError(f"unknown family at {path}:{row_number}: {family!r}")
            status = (record.get("status") or "").upper()
            if status not in OUTCOMES:
                raise ValueError(f"invalid status at {path}:{row_number}: {status!r}")
            try:
                wall_seconds = float(record.get("wall_seconds") or "")
            except ValueError as exc:
                raise ValueError(f"invalid wall time at {path}:{row_number}") from exc
            group = grouped.setdefault(
                formula_id,
                {
                    "source_path": source_path,
                    "family": family,
                    "outcomes": {},
                    "times": {},
                },
            )
            if group["source_path"] != source_path or group["family"] != family:
                raise ValueError(f"inconsistent formula metadata for {formula_id}")
            outcomes = group["outcomes"]
            times = group["times"]
            assert isinstance(outcomes, dict)
            assert isinstance(times, dict)
            if solver in outcomes:
                raise ValueError(f"duplicate configuration {configuration} for {formula_id}")
            outcomes[solver] = status
            times[solver] = wall_seconds

    rows: List[ResultRow] = []
    for formula_id in sorted(grouped):
        group = grouped[formula_id]
        outcomes = group["outcomes"]
        times = group["times"]
        assert isinstance(outcomes, dict)
        assert isinstance(times, dict)
        missing_solvers = sorted(set(SOLVERS) - set(outcomes))
        if missing_solvers:
            raise ValueError(
                f"formula {formula_id} is missing end-to-end configurations: "
                + ", ".join(missing_solvers)
            )
        rows.append(
            ResultRow(
                key=formula_id,
                family=str(group["family"]),
                outcomes={solver: str(outcomes[solver]) for solver in SOLVERS},
                times={solver: float(times[solver]) for solver in SOLVERS},
            )
        )
    if not rows:
        raise ValueError(f"no end-to-end rows in {path}")
    return rows


def validate_rows(rows: Sequence[ResultRow], source: Path) -> None:
    if len(rows) != 2854:
        raise ValueError(f"expected 2,854 formulas in {source}, found {len(rows)}")
    family_counts = Counter(row.family for row in rows)
    if family_counts != Counter(EXPECTED_FAMILY_COUNTS):
        raise ValueError(
            f"unexpected family counts in {source}: "
            + ", ".join(f"{family}={family_counts[family]}" for family in FAMILIES)
        )


def load_rows(path: Path) -> List[ResultRow]:
    if path.suffix.lower() == ".tsv":
        rows = load_tsv_rows(path)
    elif path.suffix.lower() == ".xlsx":
        rows = load_workbook_rows(path)
    else:
        raise ValueError("--input must be a .tsv or .xlsx file")
    validate_rows(rows, path)
    return rows


def subset(rows: Iterable[ResultRow], family: str) -> List[ResultRow]:
    if family == "Total":
        return list(rows)
    return [row for row in rows if row.family == family]


def outcome_counts(rows: Sequence[ResultRow], solver: str) -> Counter[str]:
    return Counter(row.outcomes[solver] for row in rows)


def is_conflict(row: ResultRow) -> bool:
    return len({row.outcomes[solver] for solver in SOLVERS if row.outcomes[solver] in DECIDED}) > 1


def is_paired_conflict(row: ResultRow) -> bool:
    baseline = row.outcomes[BASELINE]
    tool = row.outcomes[TOOL]
    return baseline in DECIDED and tool in DECIDED and baseline != tool


def set_rows(rows: Sequence[ResultRow], metric: str) -> List[ResultRow]:
    if metric == "New":
        return [
            row
            for row in rows
            if row.outcomes[TOOL] in DECIDED and row.outcomes[BASELINE] not in DECIDED
        ]
    if metric == "Regression":
        return [
            row
            for row in rows
            if row.outcomes[BASELINE] in DECIDED and row.outcomes[TOOL] not in DECIDED
        ]
    if metric == "Conflict":
        return [row for row in rows if is_conflict(row)]
    if metric == "Unique":
        return [
            row
            for row in rows
            if row.outcomes[TOOL] in DECIDED
            and all(row.outcomes[solver] not in DECIDED for solver in SOLVERS if solver != TOOL)
        ]
    raise ValueError(f"unknown set metric: {metric}")


def latex_int(value: int) -> str:
    return f"{value:,}"


def pct(numerator: int, denominator: int, digits: int = 1) -> str:
    return f"{100.0 * numerator / denominator:.{digits}f}"


def percentile(values: Sequence[float], fraction: float) -> float:
    if not values:
        raise ValueError("percentile of empty sequence")
    ordered = sorted(values)
    position = (len(ordered) - 1) * fraction
    lower = math.floor(position)
    upper = math.ceil(position)
    if lower == upper:
        return ordered[lower]
    weight = position - lower
    return ordered[lower] * (1.0 - weight) + ordered[upper] * weight


def write_numbers(path: Path, rows: Sequence[ResultRow], source_hash: str) -> None:
    total = len(rows)
    base_decided = sum(row.outcomes[BASELINE] in DECIDED for row in rows)
    tool_decided = sum(row.outcomes[TOOL] in DECIDED for row in rows)
    new = set_rows(rows, "New")
    regression = set_rows(rows, "Regression")
    conflict = set_rows(rows, "Conflict")
    paired_conflict = [row for row in rows if is_paired_conflict(row)]
    unique = set_rows(rows, "Unique")
    common = [
        row
        for row in rows
        if row.outcomes[BASELINE] in DECIDED and row.outcomes[TOOL] in DECIDED
    ]
    cvc5_common = [
        row
        for row in rows
        if row.outcomes["cvc5"] in DECIDED and row.outcomes[TOOL] in DECIDED
    ]
    cvc5_conflicts = [
        row
        for row in cvc5_common
        if row.outcomes["cvc5"] != row.outcomes[TOOL]
    ]
    deltas = [row.times[TOOL] - row.times[BASELINE] for row in common]
    within_fifty_ms = sum(abs(delta) <= 0.05 for delta in deltas)
    tool_faster_fifty_ms = sum(delta < -0.05 for delta in deltas)
    base_faster_fifty_ms = sum(delta > 0.05 for delta in deltas)
    base_counts = outcome_counts(rows, BASELINE)
    tool_counts = outcome_counts(rows, TOOL)
    new_counts = Counter(row.outcomes[TOOL] for row in new)
    regression_counts = Counter(row.outcomes[BASELINE] for row in regression)
    paired_conflict_counts = Counter(
        row.outcomes[TOOL] for row in paired_conflict
    )
    unique_counts = Counter(row.outcomes[TOOL] for row in unique)
    new_transducer_counts = Counter(
        row.outcomes[TOOL] for row in new if row.family == "Transducer+"
    )
    unique_transducer_counts = Counter(
        row.outcomes[TOOL] for row in unique if row.family == "Transducer+"
    )

    values = {
        "EvalWorkbookHash": rf"\texttt{{{source_hash}}}",
        "EvalTotal": latex_int(total),
        "EvalBaseSat": latex_int(base_counts["SAT"]),
        "EvalBaseUnsat": latex_int(base_counts["UNSAT"]),
        "EvalToolSat": latex_int(tool_counts["SAT"]),
        "EvalToolUnsat": latex_int(tool_counts["UNSAT"]),
        "EvalBaseDecided": latex_int(base_decided),
        "EvalToolDecided": latex_int(tool_decided),
        "EvalBaseSolveRate": rf"{pct(base_decided, total)}\%",
        "EvalToolSolveRate": rf"{pct(tool_decided, total)}\%",
        "EvalDecisionPointGain": f"{100.0 * (tool_decided - base_decided) / total:.1f}",
        "EvalRelativeDecisionGain": rf"{pct(tool_decided - base_decided, base_decided)}\%",
        "EvalNew": latex_int(len(new)),
        "EvalRegression": latex_int(len(regression)),
        "EvalRegressionSat": latex_int(regression_counts["SAT"]),
        "EvalRegressionUnsat": latex_int(regression_counts["UNSAT"]),
        "EvalConflict": latex_int(len(conflict)),
        "EvalPairedConflict": latex_int(len(paired_conflict)),
        "EvalPairedConflictChildSat": latex_int(paired_conflict_counts["SAT"]),
        "EvalPairedConflictChildUnsat": latex_int(paired_conflict_counts["UNSAT"]),
        "EvalUnique": latex_int(len(unique)),
        "EvalCvcFiveCommon": latex_int(len(cvc5_common)),
        "EvalCvcFiveConflict": latex_int(len(cvc5_conflicts)),
        "EvalNewSat": latex_int(new_counts["SAT"]),
        "EvalNewUnsat": latex_int(new_counts["UNSAT"]),
        "EvalUniqueSat": latex_int(unique_counts["SAT"]),
        "EvalUniqueUnsat": latex_int(unique_counts["UNSAT"]),
        "EvalNewPCP": latex_int(sum(row.family == "PCP" for row in new)),
        "EvalNewRNA": latex_int(sum(row.family == "RNA" for row in new)),
        "EvalNewTransducer": latex_int(sum(row.family == "Transducer+" for row in new)),
        "EvalNewTransducerSat": latex_int(new_transducer_counts["SAT"]),
        "EvalNewTransducerUnsat": latex_int(new_transducer_counts["UNSAT"]),
        "EvalNewWebApp": latex_int(sum(row.family == "WebApp" for row in new)),
        "EvalNewSplit": latex_int(sum(row.family == "SplitSMT" for row in new)),
        "EvalUniquePCP": latex_int(sum(row.family == "PCP" for row in unique)),
        "EvalUniqueTransducer": latex_int(sum(row.family == "Transducer+" for row in unique)),
        "EvalUniqueTransducerSat": latex_int(unique_transducer_counts["SAT"]),
        "EvalUniqueTransducerUnsat": latex_int(unique_transducer_counts["UNSAT"]),
        "EvalUniqueSplit": latex_int(sum(row.family == "SplitSMT" for row in unique)),
        "EvalCommon": latex_int(len(common)),
        "EvalCommonMedianDeltaMs": f"{1000.0 * median(deltas):.0f}",
        "EvalCommonFirstQuartileDeltaMs": (
            f"{1000.0 * percentile(deltas, 0.25):.0f}"
        ),
        "EvalCommonThirdQuartileDeltaMs": (
            f"{1000.0 * percentile(deltas, 0.75):.0f}"
        ),
        "EvalCommonNinetiethDeltaMs": (
            f"{1000.0 * percentile(deltas, 0.90):.0f}"
        ),
        "EvalToolFasterFifty": latex_int(tool_faster_fifty_ms),
        "EvalToolFasterFiftyRate": rf"{pct(tool_faster_fifty_ms, len(common))}\%",
        "EvalCommonWithinFifty": latex_int(within_fifty_ms),
        "EvalCommonWithinFiftyRate": rf"{pct(within_fifty_ms, len(common))}\%",
        "EvalBaseFasterFifty": latex_int(base_faster_fifty_ms),
        "EvalBaseFasterFiftyRate": rf"{pct(base_faster_fifty_ms, len(common))}\%",
        "EvalBaseMeanTime": f"{mean(row.times[BASELINE] for row in rows):.2f}",
        "EvalToolMeanTime": f"{mean(row.times[TOOL] for row in rows):.2f}",
        "EvalBaseMedianTime": f"{median(row.times[BASELINE] for row in rows):.3f}",
        "EvalToolMedianTime": f"{median(row.times[TOOL] for row in rows):.3f}",
        "EvalBaseDecidedMedianTime": (
            f"{median(row.times[BASELINE] for row in rows if row.outcomes[BASELINE] in DECIDED):.3f}"
        ),
        "EvalToolDecidedMedianTime": (
            f"{median(row.times[TOOL] for row in rows if row.outcomes[TOOL] in DECIDED):.3f}"
        ),
        "EvalBaseParTwo": (
            f"{mean(row.times[BASELINE] if row.outcomes[BASELINE] in DECIDED else 2400.0 for row in rows):.2f}"
        ),
        "EvalToolParTwo": (
            f"{mean(row.times[TOOL] if row.outcomes[TOOL] in DECIDED else 2400.0 for row in rows):.2f}"
        ),
        "EvalBaseUnknown": latex_int(base_counts["UNKNOWN"]),
        "EvalToolUnknown": latex_int(tool_counts["UNKNOWN"]),
        "EvalBaseTimeout": latex_int(base_counts["TIMEOUT"]),
        "EvalToolTimeout": latex_int(tool_counts["TIMEOUT"]),
        "EvalBaseError": latex_int(base_counts["ERROR"]),
        "EvalToolError": latex_int(tool_counts["ERROR"]),
    }

    for solver, prefix in OVERALL_MACRO_PREFIXES.items():
        counts = outcome_counts(rows, solver)
        decided = counts["SAT"] + counts["UNSAT"]
        values[f"{prefix}Sat"] = latex_int(counts["SAT"])
        values[f"{prefix}Unsat"] = latex_int(counts["UNSAT"])
        values[f"{prefix}Unknown"] = latex_int(counts["UNKNOWN"])
        values[f"{prefix}Timeout"] = latex_int(counts["TIMEOUT"])
        values[f"{prefix}Error"] = latex_int(counts["ERROR"])
        values[f"{prefix}Decided"] = latex_int(decided)
        values[f"{prefix}Rate"] = rf"{pct(decided, total)}\%"
        values[f"{prefix}SatMeanTime"] = (
            f"{mean(row.times[solver] for row in rows if row.outcomes[solver] == 'SAT'):.2f}"
        )
        values[f"{prefix}UnsatMeanTime"] = (
            f"{mean(row.times[solver] for row in rows if row.outcomes[solver] == 'UNSAT'):.2f}"
        )
        values[f"{prefix}ParTwo"] = (
            f"{mean(row.times[solver] if row.outcomes[solver] in DECIDED else 2400.0 for row in rows):.2f}"
        )

    for solver, prefix in ((BASELINE, "EvalBase"), (TOOL, "EvalTool")):
        for family in FAMILIES:
            family_rows = subset(rows, family)
            counts = outcome_counts(family_rows, solver)
            macro_family = FAMILY_MACROS[family]
            values[f"{prefix}{macro_family}Sat"] = latex_int(counts["SAT"])
            values[f"{prefix}{macro_family}Unsat"] = latex_int(counts["UNSAT"])
            values[f"{prefix}{macro_family}Unknown"] = latex_int(counts["UNKNOWN"])
            values[f"{prefix}{macro_family}Timeout"] = latex_int(counts["TIMEOUT"])
            values[f"{prefix}{macro_family}Error"] = latex_int(counts["ERROR"])
            values[f"{prefix}{macro_family}MeanTime"] = (
                f"{mean(row.times[solver] for row in family_rows):.2f}"
            )
        for threshold, suffix in (
            (1.0, "OneSecond"),
            (10.0, "TenSeconds"),
            (60.0, "SixtySeconds"),
            (300.0, "ThreeHundredSeconds"),
        ):
            values[f"{prefix}DecidedWithin{suffix}"] = latex_int(
                sum(
                    row.outcomes[solver] in DECIDED
                    and row.times[solver] <= threshold
                    for row in rows
                )
            )

    for family in FAMILIES:
        macro_family = FAMILY_MACROS[family]
        family_new = [row for row in new if row.family == family]
        family_regression = [
            row for row in regression if row.family == family
        ]
        family_paired_conflict = [
            row for row in paired_conflict if row.family == family
        ]
        values[f"EvalNew{macro_family}Sat"] = latex_int(
            sum(row.outcomes[TOOL] == "SAT" for row in family_new)
        )
        values[f"EvalNew{macro_family}Unsat"] = latex_int(
            sum(row.outcomes[TOOL] == "UNSAT" for row in family_new)
        )
        values[f"EvalRegression{macro_family}Sat"] = latex_int(
            sum(row.outcomes[BASELINE] == "SAT" for row in family_regression)
        )
        values[f"EvalRegression{macro_family}Unsat"] = latex_int(
            sum(row.outcomes[BASELINE] == "UNSAT" for row in family_regression)
        )
        values[f"EvalPairedConflict{macro_family}"] = latex_int(
            len(family_paired_conflict)
        )
        for parent_status in OUTCOMES:
            parent_name = parent_status.title()
            for child_status in ("SAT", "UNSAT"):
                child_name = child_status.title()
                values[
                    f"EvalNew{macro_family}{parent_name}To{child_name}"
                ] = latex_int(
                    sum(
                        row.outcomes[BASELINE] == parent_status
                        and row.outcomes[TOOL] == child_status
                        for row in family_new
                    )
                )

    lines = [
        "% Generated by scripts/results/evaluate.py; do not edit by hand.",
        f"% Source SHA-256: {source_hash}",
    ]
    lines.extend(rf"\providecommand{{\{name}}}{{{value}}}" for name, value in values.items())
    lines.append("")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(lines), encoding="utf-8")


def decision_cell(rows: Sequence[ResultRow], solver: str, best: int) -> str:
    counts = outcome_counts(rows, solver)
    decided = counts["SAT"] + counts["UNSAT"]
    value = latex_int(decided)
    return rf"\textbf{{{value}}}" if decided == best else value


def verdict_pair_cell(rows: Sequence[ResultRow]) -> str:
    sat = sum(row.outcomes[TOOL] == "SAT" for row in rows)
    unsat = sum(row.outcomes[TOOL] == "UNSAT" for row in rows)
    return "--" if sat + unsat == 0 else f"{latex_int(sat)}/{latex_int(unsat)}"


def write_tables(path: Path, rows: Sequence[ResultRow], source_hash: str) -> None:
    lines = [
        "% Generated by scripts/results/evaluate.py; do not edit by hand.",
        f"% Source SHA-256: {source_hash}",
        r"\begin{table}[t]",
        r"\centering",
        r"\footnotesize",
        r"\setlength{\tabcolsep}{2.8pt}",
        r"\renewcommand{\arraystretch}{1.02}",
        r"\begin{tabular*}{\columnwidth}{@{\extracolsep{\fill}}lrrrr@{}}",
        r"\toprule",
        r"\textbf{Method} & \multicolumn{2}{c}{\textbf{SAT / UNSAT}} & \textbf{Decided} & \textbf{PAR-2 (s)} \\",
        r"\cmidrule(lr){2-3}",
        r" & \textbf{Solved} & \textbf{Mean (s)} & & \\",
        r"\midrule",
    ]
    for solver in SOLVERS:
        counts = outcome_counts(rows, solver)
        decided = counts["SAT"] + counts["UNSAT"]
        sat_mean = mean(
            row.times[solver] for row in rows if row.outcomes[solver] == "SAT"
        )
        unsat_mean = mean(
            row.times[solver] for row in rows if row.outcomes[solver] == "UNSAT"
        )
        par2 = mean(
            row.times[solver] if row.outcomes[solver] in DECIDED else 2400.0
            for row in rows
        )
        cells = (
            f"{latex_int(counts['SAT'])}/{latex_int(counts['UNSAT'])}",
            f"{sat_mean:.2f}/{unsat_mean:.2f}",
            f"{latex_int(decided)} ({pct(decided, len(rows))}\\%)",
            f"{par2:.2f}",
        )
        if solver == TOOL:
            label = r"\textbf{TranSMT}"
            cells = tuple(rf"\textbf{{{cell}}}" for cell in cells)
        else:
            label = DISPLAY_NAMES[solver]
        lines.append(label + " & " + " & ".join(cells) + r" \\")
    lines.extend(
        [
            r"\bottomrule",
            r"\end{tabular*}",
            r"\caption{Overall solver comparison on all \EvalTotal{} formulas.}",
            r"\label{tab:main-results}",
            r"\end{table}",
            "",
        ]
    )
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(lines), encoding="utf-8")


def save_figure(
    figure: object,
    pdf_path: Path,
    preview_path: Path,
) -> None:
    pdf_path.parent.mkdir(parents=True, exist_ok=True)
    preview_path.parent.mkdir(parents=True, exist_ok=True)
    figure.savefig(
        pdf_path,
        format="pdf",
        metadata={
            "Creator": "scripts/results/evaluate.py",
            "CreationDate": None,
            "ModDate": None,
        },
    )
    figure.savefig(preview_path, format="png")


def write_coverage_figure(
    coverage_pdf_path: Path,
    coverage_preview_path: Path,
    rows: Sequence[ResultRow],
) -> None:
    try:
        import matplotlib

        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        import numpy as np
    except ImportError as exc:
        raise RuntimeError(
            "figure generation requires matplotlib and numpy; use --skip-figure "
            "to generate the tabular artifacts only"
        ) from exc
    matplotlib.rcParams.update(
        {
            "font.family": "sans-serif",
            "font.sans-serif": ["Helvetica", "Arial", "DejaVu Sans"],
            "font.size": 7.5,
            "axes.labelsize": 8,
            "xtick.labelsize": 7,
            "ytick.labelsize": 7,
            "legend.fontsize": 6.2,
            "figure.dpi": 300,
            "savefig.dpi": 300,
            "savefig.bbox": "tight",
            "axes.spines.top": False,
            "axes.spines.right": False,
            "pdf.fonttype": 42,
            "ps.fonttype": 42,
        }
    )
    colors = {
        "z3": "#0077BB",
        "cvc5": "#33BBEE",
        "ostrich": "#EE7733",
        "z3-noodler": "#CC3311",
        "transmt": "#009988",
    }
    linestyles = {
        "z3": "-",
        "cvc5": "--",
        "ostrich": "-.",
        "z3-noodler": ":",
        "transmt": "-",
    }
    markers = {
        "z3": "o",
        "cvc5": "s",
        "ostrich": "^",
        "z3-noodler": "D",
        "transmt": "v",
    }

    coverage_figure, ax_coverage = plt.subplots(figsize=(3.35, 2.35))
    for solver in SOLVERS:
        solved_times = sorted(
            row.times[solver] for row in rows if row.outcomes[solver] in DECIDED
        )
        solved_counts = np.arange(1, len(solved_times) + 1)
        mark_every = max(1, len(solved_times) // 9)
        ax_coverage.plot(
            solved_times,
            solved_counts,
            color=colors[solver],
            linestyle=linestyles[solver],
            linewidth=1.15 if solver == TOOL else 0.95,
            marker=markers[solver],
            markersize=2.2,
            markevery=mark_every,
            label=DISPLAY_NAMES[solver],
        )
    ax_coverage.set_xscale("log")
    ax_coverage.set_xlim(0.04, 1600)
    ax_coverage.set_ylim(0, len(rows) + 30)
    ax_coverage.set_xlabel("Wall time (s, log scale)")
    ax_coverage.set_ylabel("Solved formulas (n)")
    ax_coverage.grid(
        axis="both",
        color="#D0D0D0",
        linewidth=0.45,
        linestyle="--",
        alpha=0.7,
    )
    ax_coverage.set_axisbelow(True)
    ax_coverage.legend(
        frameon=False,
        ncol=1,
        loc="lower right",
        handlelength=2.0,
    )
    coverage_figure.tight_layout()
    save_figure(coverage_figure, coverage_pdf_path, coverage_preview_path)
    plt.close(coverage_figure)


def write_summary(path: Path, rows: Sequence[ResultRow], source_hash: str) -> None:
    records = [
        ("source", "all", "", "input_sha256", source_hash),
        ("source", "all", "", "formulas", str(len(rows))),
    ]
    for family in (*FAMILIES, "Total"):
        family_rows = subset(rows, family)
        for solver in SOLVERS:
            counts = outcome_counts(family_rows, solver)
            for outcome in OUTCOMES:
                records.append(
                    ("outcome", family, solver, outcome.lower(), str(counts[outcome]))
                )
            records.append(
                (
                    "runtime",
                    family,
                    solver,
                    "mean_seconds",
                    f"{mean(row.times[solver] for row in family_rows):.6f}",
                )
            )
            records.append(
                (
                    "runtime",
                    family,
                    solver,
                    "median_seconds",
                    f"{median(row.times[solver] for row in family_rows):.6f}",
                )
            )
            decided_times = [
                row.times[solver]
                for row in family_rows
                if row.outcomes[solver] in DECIDED
            ]
            records.append(
                (
                    "runtime",
                    family,
                    solver,
                    "decided_median_seconds",
                    (
                        f"{median(decided_times):.6f}"
                        if decided_times
                        else ""
                    ),
                )
            )
            records.append(
                (
                    "runtime",
                    family,
                    solver,
                    "par2_seconds",
                    f"{mean(row.times[solver] if row.outcomes[solver] in DECIDED else 2400.0 for row in family_rows):.6f}",
                )
            )
            for threshold in (1, 10, 60, 300, 1200):
                records.append(
                    (
                        "runtime",
                        family,
                        solver,
                        f"decided_within_{threshold}s",
                        str(
                            sum(
                                row.outcomes[solver] in DECIDED
                                and row.times[solver] <= threshold
                                for row in family_rows
                            )
                        ),
                    )
                )
    for metric in ("New", "Regression", "Conflict", "Unique"):
        metric_rows = set_rows(rows, metric)
        records.append(("set", "Total", TOOL, metric.lower(), str(len(metric_rows))))
        for outcome in ("SAT", "UNSAT"):
            records.append(
                (
                    "set",
                    "Total",
                    TOOL,
                    f"{metric.lower()}_{outcome.lower()}",
                    str(sum(row.outcomes[TOOL] == outcome for row in metric_rows)),
                )
            )
        for family in FAMILIES:
            family_metric_rows = [row for row in metric_rows if row.family == family]
            records.append(
                (
                    "set",
                    family,
                    TOOL,
                    metric.lower(),
                    str(len(family_metric_rows)),
                )
            )
            for outcome in ("SAT", "UNSAT"):
                records.append(
                    (
                        "set",
                        family,
                        TOOL,
                        f"{metric.lower()}_{outcome.lower()}",
                        str(
                            sum(
                                row.outcomes[TOOL] == outcome
                                for row in family_metric_rows
                            )
                        ),
                    )
                )

    paired_conflict = [row for row in rows if is_paired_conflict(row)]
    records.append(
        ("set", "Total", TOOL, "paired_conflict", str(len(paired_conflict)))
    )
    cvc5_common = [
        row
        for row in rows
        if row.outcomes["cvc5"] in DECIDED and row.outcomes[TOOL] in DECIDED
    ]
    records.extend(
        (
            (
                "cross-check",
                "Total",
                f"{TOOL}/cvc5",
                "common_decided",
                str(len(cvc5_common)),
            ),
            (
                "cross-check",
                "Total",
                f"{TOOL}/cvc5",
                "opposite_verdicts",
                str(
                    sum(
                        row.outcomes[TOOL] != row.outcomes["cvc5"]
                        for row in cvc5_common
                    )
                ),
            ),
        )
    )
    common = [
        row
        for row in rows
        if row.outcomes[BASELINE] in DECIDED and row.outcomes[TOOL] in DECIDED
    ]
    deltas = [row.times[TOOL] - row.times[BASELINE] for row in common]
    pair_runtime = {
        "common_decided": len(common),
        "child_faster_50ms": sum(delta < -0.05 for delta in deltas),
        "within_50ms": sum(abs(delta) <= 0.05 for delta in deltas),
        "parent_faster_50ms": sum(delta > 0.05 for delta in deltas),
        "delta_p25_ms": 1000.0 * percentile(deltas, 0.25),
        "delta_median_ms": 1000.0 * median(deltas),
        "delta_p75_ms": 1000.0 * percentile(deltas, 0.75),
        "delta_p90_ms": 1000.0 * percentile(deltas, 0.90),
    }
    for metric, value in pair_runtime.items():
        rendered = str(value) if isinstance(value, int) else f"{value:.6f}"
        records.append(("pair-runtime", "Total", f"{TOOL}/{BASELINE}", metric, rendered))

    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle, delimiter="\t", lineterminator="\n")
        writer.writerow(("record", "scope", "solver", "metric", "value"))
        writer.writerows(records)


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def main() -> int:
    args = parse_args()
    coverage_preview = (
        args.coverage_preview or args.input.parent / "evaluation-cactus.png"
    )
    summary = args.summary or args.input.parent / "paper-evaluation.tsv"
    rows = load_rows(args.input)
    source_hash = sha256(args.input)

    write_numbers(args.numbers, rows, source_hash)
    write_tables(args.tables, rows, source_hash)
    if not args.skip_figure:
        write_coverage_figure(
            args.coverage_figure,
            coverage_preview,
            rows,
        )
    write_summary(summary, rows, source_hash)

    print(
        "formulas={total} decided={decided} new={new} unique={unique} "
        "regressions={regressions} conflicts={conflicts}".format(
            total=len(rows),
            decided=sum(row.outcomes[TOOL] in DECIDED for row in rows),
            new=len(set_rows(rows, "New")),
            unique=len(set_rows(rows, "Unique")),
            regressions=len(set_rows(rows, "Regression")),
            conflicts=len(set_rows(rows, "Conflict")),
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
