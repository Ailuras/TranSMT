"""Manifest and result-row schemas used by the execution layer."""

from __future__ import annotations

import csv
import math
import re
from dataclasses import dataclass
from functools import lru_cache
from pathlib import Path
from typing import Dict, List, Optional

LEGACY_MANIFEST_FIELDS = ["task_id", "case_index", "file"]
MANIFEST_FIELDS = [
    "task_id",
    "case_index",
    "formula_id",
    "source_path",
    "source_sha256",
    "family",
    "logic",
]
LEGACY_TASK_FIELDS = ["solver", "file", "result", "time", "code", "output_path"]
TASK_FIELDS = [
    "formula_id",
    "configuration",
    "solver",
    "source_path",
    "source_sha256",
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
VALID_TASK_RESULTS = {"SAT", "UNSAT", "UNKNOWN", "TIMEOUT", "ERROR"}
_TASK_NAME_RE = re.compile(r"^task_(\d+)\.tsv$")


@dataclass(frozen=True)
class ManifestEntry:
    formula_id: str
    source_path: str
    source_sha256: str
    family: str
    logic: str


@dataclass(frozen=True)
class TaskAudit:
    task_id: int
    status: str
    expected_cases: int
    completed_cases: int
    rerun_from: int
    error: str = ""

    @property
    def rerun_cases(self) -> int:
        return self.expected_cases - self.rerun_from


@dataclass(frozen=True)
class TaskTable:
    fields: tuple[str, ...]
    rows: tuple[Dict[str, str], ...]


@lru_cache(maxsize=None)
def load_task_table(path: Path) -> TaskTable:
    """Read one immutable task file once per process.

    The report first audits and then normalizes each task.  Sharing this cache
    avoids a second pass over thousands of small legacy files on networked
    storage.
    """

    with path.open("r", encoding="utf-8", newline="") as handle:
        reader = csv.DictReader(handle, delimiter="\t")
        return TaskTable(
            tuple(reader.fieldnames or ()),
            tuple(dict(row) for row in reader),
        )


def task_id_from_path(path: Path) -> Optional[int]:
    match = _TASK_NAME_RE.match(path.name)
    return int(match.group(1)) if match else None


def write_manifest(path: Path, groups: List[List[ManifestEntry]]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=MANIFEST_FIELDS, delimiter="\t")
        writer.writeheader()
        for task_id, entries in enumerate(groups, start=1):
            for case_index, entry in enumerate(entries, start=1):
                writer.writerow(
                    {
                        "task_id": task_id,
                        "case_index": case_index,
                        "formula_id": entry.formula_id,
                        "source_path": entry.source_path,
                        "source_sha256": entry.source_sha256,
                        "family": entry.family,
                        "logic": entry.logic,
                    }
                )
        handle.flush()


def load_manifest(path: Path) -> Dict[int, List[ManifestEntry]]:
    groups: Dict[int, List[ManifestEntry]] = {}
    with path.open("r", encoding="utf-8", newline="") as handle:
        reader = csv.DictReader(handle, delimiter="\t")
        if reader.fieldnames not in (MANIFEST_FIELDS, LEGACY_MANIFEST_FIELDS):
            raise ValueError(f"invalid manifest header in {path}: {reader.fieldnames}")
        legacy = reader.fieldnames == LEGACY_MANIFEST_FIELDS
        for row_number, row in enumerate(reader, start=2):
            try:
                task_id = int(row.get("task_id") or "")
                case_index = int(row.get("case_index") or "")
            except ValueError as exc:
                raise ValueError(f"invalid manifest index at {path}:{row_number}") from exc
            if legacy:
                source_path = row.get("file") or ""
                entry = ManifestEntry(source_path, source_path, "", "", "")
            else:
                entry = ManifestEntry(
                    row.get("formula_id") or "",
                    row.get("source_path") or "",
                    row.get("source_sha256") or "",
                    row.get("family") or "",
                    row.get("logic") or "",
                )
            if task_id <= 0 or case_index <= 0 or not entry.formula_id or not entry.source_path:
                raise ValueError(f"invalid manifest row at {path}:{row_number}")
            task = groups.setdefault(task_id, [])
            if case_index != len(task) + 1:
                raise ValueError(f"non-sequential case_index at {path}:{row_number}")
            task.append(entry)
    if sorted(groups) != list(range(1, len(groups) + 1)):
        raise ValueError(f"non-sequential task_id values in {path}")
    return groups


def audit_task(
    task_id: int,
    expected_entries: List[ManifestEntry],
    task_path: Path,
    expected_configuration: Optional[str] = None,
    expected_solver: Optional[str] = None,
) -> TaskAudit:
    expected_count = len(expected_entries)
    if not task_path.is_file():
        return TaskAudit(task_id, "missing", expected_count, 0, 0)

    completed = 0
    try:
        table = load_task_table(task_path)
        fields = list(table.fields)
        if fields not in (TASK_FIELDS, LEGACY_TASK_FIELDS):
            return TaskAudit(
                task_id,
                "corrupt",
                expected_count,
                0,
                0,
                f"invalid header: {fields}",
            )
        legacy = fields == LEGACY_TASK_FIELDS
        for row_number, row in enumerate(table.rows, start=2):
            if completed >= expected_count:
                return TaskAudit(task_id, "corrupt", expected_count, completed, 0, "extra result rows")
            entry = expected_entries[completed]
            if legacy:
                error = _validate_legacy_task_row(row, entry.source_path, expected_solver)
            else:
                error = _validate_task_row(
                    row,
                    entry,
                    expected_configuration,
                    expected_solver,
                )
            if error:
                return TaskAudit(
                    task_id,
                    "corrupt",
                    expected_count,
                    completed,
                    0,
                    f"row {row_number}: {error}",
                )
            completed += 1
    except (OSError, csv.Error) as exc:
        return TaskAudit(task_id, "corrupt", expected_count, completed, 0, f"{type(exc).__name__}: {exc}")

    if completed == expected_count:
        return TaskAudit(task_id, "complete", expected_count, completed, expected_count)
    return TaskAudit(task_id, "partial", expected_count, completed, completed)


def _validate_task_row(
    row: Dict[str, str],
    expected: ManifestEntry,
    expected_configuration: Optional[str],
    expected_solver: Optional[str],
) -> str:
    if None in row:
        return "extra columns"
    configuration = row.get("configuration") or ""
    solver = row.get("solver") or ""
    if not configuration:
        return "missing configuration"
    if expected_configuration is not None and configuration != expected_configuration:
        return f"configuration {configuration!r} does not match {expected_configuration!r}"
    if not solver:
        return "missing solver"
    if expected_solver is not None and solver != expected_solver:
        return f"solver {solver!r} does not match {expected_solver!r}"
    if (row.get("formula_id") or "") != expected.formula_id:
        return f"formula_id does not match manifest entry {expected.formula_id!r}"
    if (row.get("source_path") or "") != expected.source_path:
        return f"source_path does not match manifest entry {expected.source_path!r}"
    if (row.get("source_sha256") or "") != expected.source_sha256:
        return "source_sha256 does not match manifest"
    result = (row.get("status") or "").upper()
    if result not in VALID_TASK_RESULTS:
        return f"invalid status {result!r}"
    try:
        wall_seconds = float(row.get("wall_seconds") or "")
    except ValueError:
        return f"invalid wall_seconds {row.get('wall_seconds')!r}"
    if not math.isfinite(wall_seconds) or wall_seconds < 0:
        return f"invalid wall_seconds {row.get('wall_seconds')!r}"
    code = row.get("exit_code") or ""
    if code:
        try:
            int(code)
        except ValueError:
            return f"invalid exit_code {code!r}"
    if not (row.get("run_id") or ""):
        return "missing run_id"
    for field in ("binary_sha256", "command_sha256"):
        value = row.get(field) or ""
        if not re.fullmatch(r"[0-9a-f]{64}", value):
            return f"invalid {field}"
    return ""


def _validate_legacy_task_row(
    row: Dict[str, str],
    expected_file: str,
    expected_solver: Optional[str],
) -> str:
    if None in row:
        return "extra columns"
    solver = row.get("solver") or ""
    if not solver:
        return "missing solver"
    if expected_solver is not None and solver != expected_solver:
        return f"solver {solver!r} does not match {expected_solver!r}"
    if (row.get("file") or "") != expected_file:
        return f"file does not match manifest entry {expected_file!r}"
    result = (row.get("result") or "").upper()
    if result not in VALID_TASK_RESULTS:
        return f"invalid result {result!r}"
    try:
        wall_seconds = float(row.get("time") or "")
    except ValueError:
        return f"invalid time {row.get('time')!r}"
    if not math.isfinite(wall_seconds) or wall_seconds < 0:
        return f"invalid time {row.get('time')!r}"
    code = row.get("code") or ""
    if code:
        try:
            int(code)
        except ValueError:
            return f"invalid code {code!r}"
    return ""


def manifest_path_for_task(task_path: Path) -> Optional[Path]:
    if task_path.parent.name != "tsv":
        return None
    manifest_path = task_path.parent.parent / "manifest.tsv"
    return manifest_path if manifest_path.is_file() else None
