#!/usr/bin/env python3
"""Normalize explicit configuration runs into deterministic result tables.

Inputs are mandatory. The command never scans the whole run-artifact tree,
and duplicate ``(formula_id, configuration)`` rows are fatal.
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import math
import re
import sys
from collections import Counter
from dataclasses import asdict, dataclass, replace
from functools import lru_cache
from pathlib import Path
from typing import Iterable

from ..solvers.catalog import (
    canonical_configuration_id,
    canonical_solver_id,
    validate_solver_configuration,
)
from .task import (
    LEGACY_TASK_FIELDS,
    TASK_FIELDS,
    audit_task,
    load_task_table,
    load_manifest,
    manifest_path_for_task,
    task_id_from_path,
)


CONFIG_RESULT_FIELDS = [
    "formula_id",
    "source_path",
    "source_sha256",
    "family",
    "logic",
    "configuration",
    "solver",
    "status",
    "wall_seconds",
    "exit_code",
    "run_id",
    "binary_sha256",
    "command_sha256",
    "stdout_path",
    "stderr_path",
    "trace_path",
]
NORMALIZATION_FIELDS = [
    "formula_id",
    "configuration",
    "source_path",
    "raw_status",
    "normalized_status",
    "exit_code",
    "stdout_path",
    "stderr_path",
    "reason",
]
VALID_STATUSES = {"SAT", "UNSAT", "UNKNOWN", "TIMEOUT", "ERROR"}
LEGACY_CONFIGURATION = {
    "z3": "z3",
    "cvc5": "cvc5",
    "ostrich": "ostrich",
    "z3-noodler": "z3-noodler",
    "z3-noodler-transmt": "transmt",
    "transmt": "transmt",
}
_SET_LOGIC = re.compile(r"\(\s*set-logic\s+([^\s()]+)\s*\)", re.IGNORECASE)
_CHECK_SAT = re.compile(r"\(\s*check-sat\s*\)", re.IGNORECASE)
_POST_RESULT_QUERY = re.compile(r"\(\s*get-(?:model|value)\b", re.IGNORECASE)
_UNSAT_LINE = re.compile(r"^\s*unsat\s*$", re.IGNORECASE | re.MULTILINE)
_MODEL_UNAVAILABLE = re.compile(r"model is not available", re.IGNORECASE)


@dataclass(frozen=True)
class ConfigResult:
    formula_id: str
    source_path: str
    source_sha256: str
    family: str
    logic: str
    configuration: str
    solver: str
    status: str
    wall_seconds: str
    exit_code: str
    run_id: str
    binary_sha256: str
    command_sha256: str
    stdout_path: str
    stderr_path: str
    trace_path: str


@dataclass(frozen=True)
class NormalizationRecord:
    formula_id: str
    configuration: str
    source_path: str
    raw_status: str
    normalized_status: str
    exit_code: str
    stdout_path: str
    stderr_path: str
    reason: str


def repo_root() -> Path:
    return Path(__file__).resolve().parents[2]


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "inputs",
        nargs="+",
        type=Path,
        help="explicit configuration result directories or task_*.tsv files",
    )
    parser.add_argument(
        "--output",
        action="append",
        required=True,
        type=Path,
        help="output .tsv, .csv, or .xlsx path; repeat as needed",
    )
    parser.add_argument(
        "--normalize-post-result-query-errors",
        action="store_true",
        help=(
            "in the derived view only, recover an UNSAT result followed by a "
            "failing get-model/get-value query; raw task TSVs remain unchanged"
        ),
    )
    parser.add_argument(
        "--normalization-ledger",
        type=Path,
        help="required audit TSV when --normalize-post-result-query-errors is used",
    )
    return parser.parse_args()


@lru_cache(maxsize=None)
def sha256_path(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def classify_family(source_path: str) -> str:
    normalized = source_path.replace("\\", "/").lower()
    if "/splitsmt/" in f"/{normalized}" or normalized.startswith("benchmarks/splitsmt/"):
        return "SplitSMT"
    if "pcp-string" in normalized:
        return "PCP"
    if "20250403-rna" in normalized:
        return "RNA"
    if "transducer-plus" in normalized:
        return "Transducer+"
    if "webapp" in normalized:
        return "WebApp"
    return "Other"


def source_identity(path: Path) -> tuple[str, str]:
    resolved = path.expanduser().resolve()
    try:
        source_path = resolved.relative_to(repo_root()).as_posix()
    except ValueError:
        marker = "/benchmarks/"
        normalized = resolved.as_posix()
        if marker in normalized:
            source_path = "benchmarks/" + normalized.split(marker, 1)[1]
        else:
            source_path = normalized
    smtlib_prefix = "benchmarks/SMTLIB-String/replace-all/"
    split_prefix = "benchmarks/SplitSMT/"
    if source_path.startswith(smtlib_prefix):
        formula_id = f"smtlib-string:{source_path[len(smtlib_prefix):]}"
    elif source_path.startswith(split_prefix):
        formula_id = f"splitsmt:{source_path[len(split_prefix):]}"
    else:
        formula_id = f"path:{source_path}"
    return formula_id, source_path


@lru_cache(maxsize=None)
def read_logic(path: Path) -> str:
    try:
        text = path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return ""
    text = re.sub(r";[^\n]*", "", text)
    match = _SET_LOGIC.search(text)
    return match.group(1) if match else ""


def iter_task_tsvs(inputs: Iterable[Path]) -> list[Path]:
    task_files: list[Path] = []
    seen: set[Path] = set()
    for raw_path in inputs:
        path = raw_path.expanduser()
        if not path.exists():
            raise FileNotFoundError(f"input not found: {path}")
        candidates = [path] if path.is_file() else sorted(path.rglob("task_*.tsv"))
        for candidate in candidates:
            resolved = candidate.resolve()
            if resolved not in seen:
                seen.add(resolved)
                task_files.append(resolved)
    return complete_task_tsvs(task_files)


def complete_task_tsvs(task_files: list[Path]) -> list[Path]:
    complete: list[Path] = []
    manifest_cache: dict[Path, dict[int, list[object]]] = {}
    for task_file in task_files:
        manifest_path = manifest_path_for_task(task_file)
        if manifest_path is None:
            complete.append(task_file)
            continue
        if manifest_path not in manifest_cache:
            manifest_cache[manifest_path] = load_manifest(manifest_path)
        groups = manifest_cache[manifest_path]
        task_id = task_id_from_path(task_file)
        if task_id is None or task_id not in groups:
            raise ValueError(f"task absent from manifest: {task_file}")
        audit = audit_task(task_id, groups[task_id], task_file)
        if audit.status != "complete":
            detail = f": {audit.error}" if audit.error else ""
            raise ValueError(f"{audit.status} task cannot be aggregated: {task_file}{detail}")
        complete.append(task_file)
    return complete


def portable_artifact_path(task_file: Path, value: str) -> str:
    if not value:
        return ""
    batch_root = task_file.parent.parent
    raw = Path(value)
    if raw.is_absolute():
        fallback = batch_root / "logs" / raw.name
        try:
            return fallback.relative_to(repo_root()).as_posix()
        except ValueError:
            return fallback.as_posix()
    return f"configurations/{batch_root.name}/{raw.as_posix()}"


def task_artifact_path(task_file: Path, value: str) -> Path | None:
    if not value:
        return None
    raw = Path(value)
    return raw if raw.is_absolute() else task_file.parent.parent / raw


def normalize_post_result_query_error(
    task_file: Path,
    raw_row: dict[str, str],
    result: ConfigResult,
) -> tuple[ConfigResult, NormalizationRecord | None]:
    """Recover a semantic UNSAT printed before a source-requested model query fails.

    This is deliberately narrower than accepting a semantic token from every
    nonzero process.  The source must contain one check-sat followed by
    get-model/get-value, the process must exit 1, and the retained output must
    contain both an UNSAT line and Z3's "model is not available" diagnostic.
    """

    if result.status != "ERROR" or result.exit_code != "1":
        return result, None

    source_file = repo_root() / result.source_path
    try:
        source_text = source_file.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return result, None
    source_text = re.sub(r";[^\n]*", "", source_text)
    checks = list(_CHECK_SAT.finditer(source_text))
    if len(checks) != 1 or not _POST_RESULT_QUERY.search(source_text[checks[0].end() :]):
        return result, None

    output_parts: list[str] = []
    for field in ("stdout_path", "stderr_path"):
        artifact = task_artifact_path(task_file, raw_row.get(field) or "")
        if artifact is None:
            continue
        try:
            output_parts.append(artifact.read_text(encoding="utf-8", errors="replace"))
        except OSError:
            continue
    output = "\n".join(output_parts)
    if not _UNSAT_LINE.search(output) or not _MODEL_UNAVAILABLE.search(output):
        return result, None

    normalized = replace(result, status="UNSAT")
    return normalized, NormalizationRecord(
        formula_id=result.formula_id,
        configuration=result.configuration,
        source_path=result.source_path,
        raw_status=result.status,
        normalized_status=normalized.status,
        exit_code=result.exit_code,
        stdout_path=result.stdout_path,
        stderr_path=result.stderr_path,
        reason="unsat-before-source-requested-model-query-failure",
    )


def _validated_time(value: str, source: str) -> str:
    try:
        parsed = float(value)
    except ValueError as exc:
        raise ValueError(f"invalid wall time in {source}: {value!r}") from exc
    if not math.isfinite(parsed) or parsed < 0:
        raise ValueError(f"invalid wall time in {source}: {value!r}")
    return f"{parsed:.6f}"


def load_new_row(task_file: Path, row: dict[str, str]) -> ConfigResult:
    status = (row.get("status") or "").upper()
    if status not in VALID_STATUSES:
        raise ValueError(f"invalid status in {task_file}: {status!r}")
    source_path = row.get("source_path") or ""
    source_file = repo_root() / source_path
    logic = read_logic(source_file)
    raw_configuration = row.get("configuration") or ""
    raw_solver = row.get("solver") or ""
    try:
        configuration = canonical_configuration_id(raw_configuration)
        solver = validate_solver_configuration(raw_solver, configuration)
    except ValueError as exc:
        raise ValueError(f"invalid solver identity in {task_file}: {exc}") from exc
    return ConfigResult(
        formula_id=row.get("formula_id") or "",
        source_path=source_path,
        source_sha256=row.get("source_sha256") or "",
        family=classify_family(source_path),
        logic=logic,
        configuration=configuration,
        solver=solver,
        status=status,
        wall_seconds=_validated_time(row.get("wall_seconds") or "", str(task_file)),
        exit_code=row.get("exit_code") or "",
        run_id=row.get("run_id") or "",
        binary_sha256=row.get("binary_sha256") or "",
        command_sha256=row.get("command_sha256") or "",
        stdout_path=portable_artifact_path(task_file, row.get("stdout_path") or ""),
        stderr_path=portable_artifact_path(task_file, row.get("stderr_path") or ""),
        trace_path=portable_artifact_path(task_file, row.get("trace_path") or ""),
    )


def load_legacy_row(task_file: Path, row: dict[str, str]) -> ConfigResult:
    raw_solver = row.get("solver") or ""
    if raw_solver not in LEGACY_CONFIGURATION:
        raise ValueError(f"unknown legacy solver in {task_file}: {raw_solver!r}")
    configuration = canonical_configuration_id(LEGACY_CONFIGURATION[raw_solver])
    try:
        solver = canonical_solver_id(raw_solver)
        validate_solver_configuration(solver, configuration)
    except ValueError as exc:
        raise ValueError(f"invalid legacy solver identity in {task_file}: {exc}") from exc
    file_path = Path(row.get("file") or "")
    formula_id, source_path = source_identity(file_path)
    source_file = repo_root() / source_path
    if not source_file.is_file() and file_path.is_file():
        source_file = file_path
    legacy_status = (row.get("result") or "").upper()
    status = legacy_status if legacy_status in VALID_STATUSES else "ERROR"
    output_path = portable_artifact_path(task_file, row.get("output_path") or "")
    return ConfigResult(
        formula_id=formula_id,
        source_path=source_path,
        source_sha256=sha256_path(source_file) if source_file.is_file() else "",
        family=classify_family(source_path),
        logic=read_logic(source_file),
        configuration=configuration,
        solver=solver,
        status=status,
        wall_seconds=_validated_time(row.get("time") or "", str(task_file)),
        exit_code=row.get("code") or "",
        run_id="legacy",
        binary_sha256="",
        command_sha256="",
        stdout_path=output_path,
        stderr_path="",
        trace_path="",
    )


def load_results(
    task_files: list[Path],
    *,
    normalize_post_result_errors: bool = False,
    normalization_records: list[NormalizationRecord] | None = None,
) -> list[ConfigResult]:
    results: list[ConfigResult] = []
    seen: dict[tuple[str, str], Path] = {}
    for task_file in task_files:
        table = load_task_table(task_file)
        fields = list(table.fields)
        if fields not in (TASK_FIELDS, LEGACY_TASK_FIELDS):
            raise ValueError(f"unsupported task schema in {task_file}: {fields}")
        legacy = fields == LEGACY_TASK_FIELDS
        for row in table.rows:
            result = load_legacy_row(task_file, row) if legacy else load_new_row(task_file, row)
            if normalize_post_result_errors and not legacy:
                result, record = normalize_post_result_query_error(task_file, row, result)
                if record is not None and normalization_records is not None:
                    normalization_records.append(record)
            key = (result.formula_id, result.configuration)
            if key in seen:
                raise ValueError(
                    "duplicate (formula_id, configuration) "
                    f"{key!r} in {seen[key]} and {task_file}"
                )
            seen[key] = task_file
            results.append(result)
    return sorted(results, key=lambda result: (result.formula_id, result.configuration))


def write_delimited(path: Path, results: list[ConfigResult], delimiter: str) -> None:
    with path.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(
            handle,
            fieldnames=CONFIG_RESULT_FIELDS,
            delimiter=delimiter,
            lineterminator="\n",
        )
        writer.writeheader()
        writer.writerows(asdict(result) for result in results)


def write_normalization_ledger(
    path: Path,
    records: list[NormalizationRecord],
) -> None:
    with path.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(
            handle,
            fieldnames=NORMALIZATION_FIELDS,
            delimiter="\t",
            lineterminator="\n",
        )
        writer.writeheader()
        writer.writerows(asdict(record) for record in records)


def write_xlsx(path: Path, results: list[ConfigResult]) -> None:
    try:
        from openpyxl import Workbook
        from openpyxl.styles import Font, PatternFill
    except ImportError as exc:
        raise RuntimeError("XLSX output requires openpyxl; activate the REST conda base environment") from exc

    workbook = Workbook(write_only=False)
    worksheet = workbook.active
    worksheet.title = "Results"
    worksheet.append(CONFIG_RESULT_FIELDS)
    header_fill = PatternFill(start_color="4472C4", end_color="4472C4", fill_type="solid")
    for cell in worksheet[1]:
        cell.fill = header_fill
        cell.font = Font(bold=True, color="FFFFFF")
    for result in results:
        row = asdict(result)
        worksheet.append([row[field] for field in CONFIG_RESULT_FIELDS])
    worksheet.freeze_panes = "A2"
    worksheet.auto_filter.ref = worksheet.dimensions

    statistics = workbook.create_sheet("Statistics")
    statistics.append(["configuration", "total", "SAT", "UNSAT", "UNKNOWN", "TIMEOUT", "ERROR"])
    by_configuration: dict[str, Counter[str]] = {}
    for result in results:
        by_configuration.setdefault(result.configuration, Counter())[result.status] += 1
    for configuration in sorted(by_configuration):
        counts = by_configuration[configuration]
        statistics.append(
            [
                configuration,
                sum(counts.values()),
                *(counts[status] for status in ("SAT", "UNSAT", "UNKNOWN", "TIMEOUT", "ERROR")),
            ]
        )
    workbook.save(path)


def main() -> int:
    args = parse_args()
    try:
        if args.normalize_post_result_query_errors and args.normalization_ledger is None:
            raise ValueError(
                "--normalization-ledger is required with "
                "--normalize-post-result-query-errors"
            )
        if args.normalization_ledger is not None and not args.normalize_post_result_query_errors:
            raise ValueError(
                "--normalization-ledger requires --normalize-post-result-query-errors"
            )
        task_files = iter_task_tsvs(args.inputs)
        if not task_files:
            raise ValueError("no task_*.tsv files found in the explicit inputs")
        normalization_records: list[NormalizationRecord] = []
        results = load_results(
            task_files,
            normalize_post_result_errors=args.normalize_post_result_query_errors,
            normalization_records=normalization_records,
        )
        if not results:
            raise ValueError("no result rows found")
        output_paths: list[Path] = []
        seen_outputs: set[Path] = set()
        task_inputs = set(task_files)
        for raw_output in args.output:
            output = raw_output.expanduser()
            if output.suffix.lower() not in {".tsv", ".csv", ".xlsx"}:
                raise ValueError(f"unsupported output extension: {output}")
            resolved = output.resolve()
            if resolved.exists():
                raise ValueError(f"refusing to overwrite existing output: {resolved}")
            if resolved in task_inputs:
                raise ValueError(f"output path is also an input task TSV: {resolved}")
            if resolved.parent.name == "tsv" or task_id_from_path(resolved) is not None:
                raise ValueError(
                    f"refusing to write a derived report into a task TSV location: {resolved}"
                )
            if resolved in seen_outputs:
                continue
            seen_outputs.add(resolved)
            output_paths.append(output)
        normalization_ledger = (
            args.normalization_ledger.expanduser()
            if args.normalization_ledger is not None
            else None
        )
        if normalization_ledger is not None:
            resolved_ledger = normalization_ledger.resolve()
            if resolved_ledger.exists():
                raise ValueError(
                    f"refusing to overwrite existing output: {resolved_ledger}"
                )
            if resolved_ledger in task_inputs:
                raise ValueError(
                    f"normalization ledger is also an input task TSV: {resolved_ledger}"
                )
            if resolved_ledger in seen_outputs:
                raise ValueError("normalization ledger must be distinct from --output paths")
        for output in output_paths:
            output.parent.mkdir(parents=True, exist_ok=True)
            if output.suffix.lower() == ".tsv":
                write_delimited(output, results, "\t")
            elif output.suffix.lower() == ".csv":
                write_delimited(output, results, ",")
            else:
                write_xlsx(output, results)
        if normalization_ledger is not None:
            normalization_ledger.parent.mkdir(parents=True, exist_ok=True)
            write_normalization_ledger(normalization_ledger, normalization_records)
    except (FileNotFoundError, OSError, RuntimeError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1

    configurations = sorted({result.configuration for result in results})
    print(
        f"[report] tasks={len(task_files)} rows={len(results)} "
        f"configurations={','.join(configurations)} "
        f"normalized={len(normalization_records)} "
        f"outputs={','.join(str(path) for path in output_paths)}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
