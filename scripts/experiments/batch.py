#!/usr/bin/env python3
"""Run one immutable solver configuration over SMT-LIB inputs.

This is the low-level runner used by :mod:`scripts.experiments.run`. Every
invocation owns one configuration directory and records portable source IDs,
hashes, separate stdout/stderr, task completion state, and provenance.
"""

from __future__ import annotations

import argparse
import concurrent.futures
import csv
import hashlib
import io
import json
import os
import platform
import re
import signal
import socket
import subprocess
import sys
import threading
import time
from collections import Counter
from dataclasses import dataclass
from datetime import datetime, timezone
from pathlib import Path

from ..solvers.catalog import (
    TRANSMT_CONFIGURATION_TO_PROFILE,
    TRANSMT_PROFILES,
    TRANSMT_PROFILE_IDS,
    canonical_configuration_id,
    validate_solver_configuration,
)
from .task import (
    MANIFEST_FIELDS,
    TASK_FIELDS,
    ManifestEntry,
    TaskAudit,
    audit_task,
    write_manifest,
)
_SAFE_ID = re.compile(r"^[A-Za-z0-9][A-Za-z0-9_.-]*$")
_SET_LOGIC = re.compile(r"\(\s*set-logic\s+([^\s()]+)\s*\)", re.IGNORECASE)
_SMT_PARAMETER = re.compile(r"^\s*([A-Za-z0-9_.-]+)\s+\(", re.MULTILINE)


@dataclass(frozen=True)
class SourceCase:
    path: Path
    manifest: ManifestEntry


@dataclass(frozen=True)
class CaseResult:
    source: SourceCase
    duration_sec: float
    status: str
    code: int | None
    stdout: str
    stderr: str
    trace_path: str


class BatchInterrupted(Exception):
    """Raised in worker threads after the controller requests shutdown."""


class ActiveProcesses:
    """Track solver process groups so controller signals cannot orphan them."""

    def __init__(self) -> None:
        self.stopping = threading.Event()
        self._lock = threading.Lock()
        self._processes: set[subprocess.Popen[str]] = set()

    @staticmethod
    def _signal_group(process: subprocess.Popen[str], signum: int) -> None:
        try:
            # start_new_session=True makes the wrapper PID its process-group ID.
            os.killpg(process.pid, signum)
        except (ProcessLookupError, PermissionError):
            pass

    def add(self, process: subprocess.Popen[str]) -> None:
        with self._lock:
            self._processes.add(process)
            stopping = self.stopping.is_set()
        if stopping:
            self._terminate_with_grace((process,))

    def remove(self, process: subprocess.Popen[str]) -> None:
        with self._lock:
            self._processes.discard(process)

    def _terminate_with_grace(
        self,
        processes: tuple[subprocess.Popen[str], ...],
    ) -> None:
        for process in processes:
            self._signal_group(process, signal.SIGTERM)
        if processes:
            def kill_remaining() -> None:
                for process in processes:
                    if process.poll() is None:
                        self._signal_group(process, signal.SIGKILL)

            timer = threading.Timer(
                1.0,
                kill_remaining,
            )
            timer.daemon = True
            timer.start()

    def terminate_all(self) -> None:
        self.stopping.set()
        with self._lock:
            processes = tuple(self._processes)
        self._terminate_with_grace(processes)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--solver", required=True, help="wrapper name under scripts/solvers")
    parser.add_argument("--configuration", required=True, help="stable configuration ID written to every row")
    parser.add_argument("--run-id", required=True, help="immutable run ID supplied by the experiment controller")
    parser.add_argument(
        "--profile",
        choices=TRANSMT_PROFILE_IDS,
        help="runtime profile passed to the TranSMT wrapper",
    )
    parser.add_argument(
        "--input",
        action="append",
        type=Path,
        required=True,
        help="directory to scan recursively for .smt2 files; repeat as needed",
    )
    parser.add_argument("--output", type=Path, required=True, help="new configuration result directory")
    parser.add_argument("--timeout", type=float, default=1200.0, help="timeout per formula in seconds")
    parser.add_argument("--jobs", type=int, default=10, help="parallel solver workers")
    parser.add_argument("--group", type=int, default=100, help="formulas per task TSV")
    parser.add_argument("--limit", type=int, default=0, help="select at most N formulas (0 = all)")
    parser.add_argument(
        "--log",
        choices=("fail", "all", "none"),
        default="all",
        help="stdout/stderr retention policy (default: all)",
    )
    parser.add_argument("--statistics", action="store_true", help="request Z3 statistics")
    parser.add_argument(
        "--trace",
        action="store_true",
        help="request TranSMT trace output in an isolated per-formula working directory",
    )
    return parser.parse_args()


def repo_root() -> Path:
    return Path(__file__).resolve().parents[2]


def utc_now() -> str:
    return datetime.now(timezone.utc).isoformat(timespec="seconds")


def sha256_path(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def sha256_text(value: str) -> str:
    return hashlib.sha256(value.encode("utf-8")).hexdigest()


def resolve_solver_script(solver: str) -> Path:
    if not _SAFE_ID.fullmatch(solver):
        raise FileNotFoundError(f"invalid solver name: {solver!r}")
    script = repo_root() / "scripts" / "solvers" / f"{solver}.sh"
    if not script.is_file() or not os.access(script, os.X_OK):
        raise FileNotFoundError(f"solver wrapper is missing or not executable: {script}")
    return script


def controlled_environment(args: argparse.Namespace) -> dict[str, str]:
    env = os.environ.copy()
    for name in (
        "TRANSMT_PROFILE",
        "TRANSMT_STATISTICS",
        "TRANSMT_TRACE",
        "TRANSMT_MODEL_VALIDATE",
        "Z3_NOODLER_ENABLE_TRANSMT",
        "Z3_NOODLER_TRANSMT_CONFIG",
        "Z3_NOODLER_STATISTICS",
        "Z3_NOODLER_TRANSMT_TRACE",
        "Z3_NOODLER_MODEL_VALIDATE",
    ):
        env.pop(name, None)
    if args.profile:
        env["TRANSMT_PROFILE"] = args.profile
        env["TRANSMT_STATISTICS"] = "1" if args.statistics else "0"
        env["TRANSMT_TRACE"] = "1" if args.trace else "0"
    elif args.solver == "z3-noodler":
        env["Z3_NOODLER_STATISTICS"] = "1" if args.statistics else "0"
    return env


def resolve_solver_binary(wrapper: Path, env: dict[str, str]) -> Path:
    completed = subprocess.run(
        [str(wrapper), "--print-binary"],
        cwd=repo_root(),
        env=env,
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        timeout=30,
        check=False,
    )
    if completed.returncode != 0:
        detail = completed.stderr.strip() or completed.stdout.strip()
        raise FileNotFoundError(f"cannot resolve binary through {wrapper}: {detail}")
    binary = Path(completed.stdout.strip()).expanduser().resolve()
    if not binary.is_file() or not os.access(binary, os.X_OK):
        raise FileNotFoundError(f"resolved solver binary is missing or not executable: {binary}")
    return binary


def verify_transmt_profile(
    wrapper: Path,
    profile: str,
    env: dict[str, str],
) -> None:
    completed = subprocess.run(
        [str(wrapper), "--profile", profile, "--print-profile"],
        cwd=repo_root(),
        env=env,
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        timeout=30,
        check=False,
    )
    if completed.returncode != 0:
        detail = completed.stderr.strip() or completed.stdout.strip()
        raise ValueError(f"cannot inspect TranSMT wrapper profile {profile!r}: {detail}")
    reader = csv.DictReader(io.StringIO(completed.stdout), delimiter="\t")
    rows = list(reader)
    expected_fields = ["profile", "parikh", "factor", "witness", "path", "local"]
    if reader.fieldnames != expected_fields or len(rows) != 1:
        raise ValueError(f"invalid TranSMT profile output for {profile!r}")
    specification = TRANSMT_PROFILES[profile]
    expected = {
        "profile": profile,
        "parikh": str(specification.parikh).lower(),
        "factor": str(specification.factor).lower(),
        "witness": str(specification.witness).lower(),
        "path": str(specification.path).lower(),
        "local": str(specification.local).lower(),
    }
    if rows[0] != expected:
        raise ValueError(
            f"TranSMT wrapper profile {profile!r} disagrees with catalog.py: "
            f"expected {expected}, found {rows[0]}"
        )


def inspect_smt_parameters(binary: Path) -> tuple[set[str], str]:
    completed = subprocess.run(
        [str(binary), "-pm:smt"],
        cwd=repo_root(),
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        timeout=30,
        check=False,
    )
    parameter_text = f"{completed.stdout}\n{completed.stderr}"
    if completed.returncode != 0:
        detail = completed.stderr.strip() or completed.stdout.strip()
        raise ValueError(f"cannot inspect SMT parameters for {binary}: {detail}")
    return set(_SMT_PARAMETER.findall(parameter_text)), parameter_text


def verify_transmt_parameters(binary: Path) -> None:
    parameter_names, _parameter_text = inspect_smt_parameters(binary)
    required = {
        "str.transmt",
        "str.transmt.parikh",
        "str.transmt.factor",
        "str.transmt.witness",
        "str.transmt.path",
        "str.transmt.local",
    }
    missing = sorted(required - parameter_names)
    if missing:
        raise ValueError(
            "resolved TranSMT binary does not support this experiment; "
            f"missing parameters: {', '.join(missing)}"
        )


def verify_upstream_z3_noodler(binary: Path) -> None:
    """Reject a customized or stock Z3 binary mislabeled as Z3-Noodler."""
    parameter_names, parameter_text = inspect_smt_parameters(binary)
    transmt_parameters = sorted(
        name
        for name in parameter_names
        if name == "str.transmt" or name.startswith("str.transmt.")
    )
    if transmt_parameters:
        raise ValueError(
            "the binary selected as z3-noodler exposes TranSMT parameters; "
            "use an unmodified upstream Z3-Noodler build"
        )
    noodler_parameters = {"str.preprocess_nft", "str.underapprox"}
    string_solver_line = next(
        (
            line
            for line in parameter_text.splitlines()
            if line.lstrip().startswith("string_solver ")
        ),
        "",
    )
    if (
        not noodler_parameters.issubset(parameter_names)
        or "'noodler'" not in string_solver_line
        or "default: noodler" not in string_solver_line
    ):
        raise ValueError(
            "the binary selected as z3-noodler is not identifiable as "
            "upstream Z3-Noodler"
        )


def read_logic(path: Path) -> str:
    try:
        text = path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return ""
    text = re.sub(r";[^\n]*", "", text)
    match = _SET_LOGIC.search(text)
    return match.group(1) if match else ""


def classify_family(source_path: str) -> str:
    normalized = source_path.lower()
    if normalized.startswith("benchmarks/splitsmt/"):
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


def source_identity(path: Path, input_root: Path, input_index: int) -> tuple[str, str]:
    root = repo_root()
    try:
        source_path = path.relative_to(root).as_posix()
    except ValueError:
        relative = path.relative_to(input_root).as_posix()
        source_path = f"external-{input_index}/{relative}"

    smtlib_prefix = "benchmarks/SMTLIB-String/replace-all/"
    split_prefix = "benchmarks/SplitSMT/"
    if source_path.startswith(smtlib_prefix):
        formula_id = f"smtlib-string:{source_path[len(smtlib_prefix):]}"
    elif source_path.startswith(split_prefix):
        formula_id = f"splitsmt:{source_path[len(split_prefix):]}"
    else:
        formula_id = f"path:{source_path}"
    return formula_id, source_path


def discover_cases(input_dirs: list[Path], limit: int) -> list[SourceCase]:
    cases: list[SourceCase] = []
    seen_paths: set[Path] = set()
    seen_ids: set[str] = set()
    for input_index, raw_dir in enumerate(input_dirs, start=1):
        input_dir = raw_dir.expanduser().resolve()
        if not input_dir.is_dir():
            raise FileNotFoundError(f"input directory not found: {input_dir}")
        for path in sorted(input_dir.rglob("*.smt2")):
            resolved = path.resolve()
            if resolved in seen_paths:
                continue
            formula_id, source_path = source_identity(resolved, input_dir, input_index)
            if formula_id in seen_ids:
                raise ValueError(f"duplicate formula_id {formula_id!r}: {resolved}")
            seen_paths.add(resolved)
            seen_ids.add(formula_id)
            cases.append(
                SourceCase(
                    resolved,
                    ManifestEntry(
                        formula_id=formula_id,
                        source_path=source_path,
                        source_sha256=sha256_path(resolved),
                        family=classify_family(source_path),
                        logic=read_logic(resolved),
                    ),
                )
            )
            if limit > 0 and len(cases) >= limit:
                return cases
    return cases


def chunked(items: list[SourceCase], size: int) -> list[list[SourceCase]]:
    return [items[index : index + size] for index in range(0, len(items), size)]


def format_timeout(seconds: float) -> str:
    return str(int(seconds)) if float(seconds).is_integer() else repr(seconds)


def classify_output(stdout: str, stderr: str) -> str:
    status = "ERROR"
    for line in f"{stdout}\n{stderr}".splitlines():
        token = line.strip().split(maxsplit=1)
        if token and token[0].lower() in {"sat", "unsat", "unknown"}:
            status = token[0].upper()
    return status


def classify_process_result(code: int | None, stdout: str, stderr: str) -> str:
    if code in {124, 137, 143}:
        return "TIMEOUT"
    if code != 0:
        return "ERROR"
    return classify_output(stdout, stderr)


def run_case(
    solver_script: Path,
    solver_binary: Path,
    source: SourceCase,
    timeout: float,
    outer_timeout: float,
    env: dict[str, str],
    trace_root: Path,
    task_id: int,
    case_index: int,
    trace_enabled: bool,
    active_processes: ActiveProcesses,
) -> CaseResult:
    if active_processes.stopping.is_set():
        raise BatchInterrupted("batch interrupted before solver launch")
    start = time.perf_counter()
    code: int | None = None
    stdout = ""
    stderr = ""
    trace_path = ""
    case_token = f"task_{task_id:05d}_case_{case_index:04d}"
    work_dir = trace_root / case_token
    if trace_enabled:
        work_dir.mkdir(parents=True, exist_ok=False)
    else:
        work_dir = repo_root()
    if solver_script.name == "transmt.sh":
        command = [
            str(solver_script),
            "--binary",
            str(solver_binary),
            "--profile",
            env["TRANSMT_PROFILE"],
            "--timeout",
            format_timeout(timeout),
            str(source.path),
        ]
    elif solver_script.name == "z3-noodler.sh":
        command = [
            str(solver_script),
            "--binary",
            str(solver_binary),
            "--timeout",
            format_timeout(timeout),
            str(source.path),
        ]
    else:
        command = [str(solver_script), str(source.path), format_timeout(timeout)]
    proc = subprocess.Popen(
        command,
        cwd=work_dir,
        env=env,
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        start_new_session=True,
    )
    active_processes.add(proc)
    try:
        stdout, stderr = proc.communicate(timeout=outer_timeout)
        stdout = stdout or ""
        stderr = stderr or ""
        code = proc.returncode
        status = classify_process_result(code, stdout, stderr)
    except BatchInterrupted:
        raise
    except subprocess.TimeoutExpired:
        try:
            os.killpg(os.getpgid(proc.pid), signal.SIGKILL)
        except (ProcessLookupError, PermissionError):
            pass
        stdout, stderr = proc.communicate()
        stdout = stdout or ""
        stderr = stderr or ""
        code = proc.returncode
        status = "TIMEOUT"
    except Exception as exc:  # noqa: BLE001 - preserve runner failures as artifacts.
        try:
            os.killpg(os.getpgid(proc.pid), signal.SIGKILL)
        except (ProcessLookupError, PermissionError):
            pass
        proc.communicate()
        code = proc.returncode
        stderr = f"{type(exc).__name__}: {exc}\n"
        status = "ERROR"
    finally:
        active_processes.remove(proc)

    if active_processes.stopping.is_set():
        raise BatchInterrupted("batch interrupted while solver was running")

    if trace_enabled:
        raw_trace = work_dir / ".z3-trace"
        if raw_trace.is_file():
            final_trace = trace_root / f"{case_token}.trace"
            raw_trace.replace(final_trace)
            trace_path = final_trace.relative_to(trace_root.parent).as_posix()
        try:
            work_dir.rmdir()
        except OSError:
            pass

    return CaseResult(
        source=source,
        duration_sec=time.perf_counter() - start,
        status=status,
        code=code,
        stdout=stdout,
        stderr=stderr,
        trace_path=trace_path,
    )


def write_case_streams(
    output_dir: Path,
    logs_dir: Path,
    log_policy: str,
    task_id: int,
    case_index: int,
    item: CaseResult,
) -> tuple[str, str]:
    if log_policy == "none" or (
        log_policy == "fail" and item.status not in {"TIMEOUT", "ERROR"}
    ):
        return "", ""
    token = f"task_{task_id:05d}_case_{case_index:04d}"
    logs_dir.mkdir(parents=True, exist_ok=True)
    stdout_path = logs_dir / f"{token}.stdout"
    stderr_path = logs_dir / f"{token}.stderr"
    stdout_path.write_text(item.stdout, encoding="utf-8", errors="replace")
    stderr_path.write_text(item.stderr, encoding="utf-8", errors="replace")
    return (
        stdout_path.relative_to(output_dir).as_posix(),
        stderr_path.relative_to(output_dir).as_posix(),
    )


def write_summary(
    output_dir: Path,
    groups: list[list[SourceCase]],
    configuration: str,
    solver: str,
) -> list[TaskAudit]:
    summary_dir = output_dir / "summary"
    tsv_dir = output_dir / "tsv"
    summary_dir.mkdir(parents=True, exist_ok=True)
    audits = [
        audit_task(
            task_id,
            [case.manifest for case in cases],
            tsv_dir / f"task_{task_id:05d}.tsv",
            expected_configuration=configuration,
            expected_solver=solver,
        )
        for task_id, cases in enumerate(groups, start=1)
    ]

    with (summary_dir / "tasks.tsv").open("w", encoding="utf-8", newline="") as handle:
        fields = [
            "task_id",
            "status",
            "expected_cases",
            "completed_cases",
            "rerun_cases",
            "tsv_path",
            "error",
        ]
        writer = csv.DictWriter(handle, fieldnames=fields, delimiter="\t")
        writer.writeheader()
        for audit in audits:
            writer.writerow(
                {
                    "task_id": audit.task_id,
                    "status": audit.status,
                    "expected_cases": audit.expected_cases,
                    "completed_cases": audit.completed_cases,
                    "rerun_cases": audit.rerun_cases,
                    "tsv_path": f"tsv/task_{audit.task_id:05d}.tsv",
                    "error": audit.error,
                }
            )

    with (summary_dir / "missing.tsv").open("w", encoding="utf-8", newline="") as handle:
        fields = ["task_id", "case_index", "formula_id", "source_path", "task_status"]
        writer = csv.DictWriter(handle, fieldnames=fields, delimiter="\t")
        writer.writeheader()
        for audit in audits:
            for case_index, source in enumerate(groups[audit.task_id - 1], start=1):
                if case_index <= audit.rerun_from:
                    continue
                writer.writerow(
                    {
                        "task_id": audit.task_id,
                        "case_index": case_index,
                        "formula_id": source.manifest.formula_id,
                        "source_path": source.manifest.source_path,
                        "task_status": audit.status,
                    }
                )

    counts = {
        status: sum(audit.status == status for audit in audits)
        for status in ("complete", "partial", "missing", "corrupt")
    }
    metrics = [
        ("status", "complete" if counts["complete"] == len(audits) else "incomplete"),
        ("expected_tasks", len(audits)),
        ("complete_tasks", counts["complete"]),
        ("partial_tasks", counts["partial"]),
        ("missing_tasks", counts["missing"]),
        ("corrupt_tasks", counts["corrupt"]),
        ("expected_cases", sum(audit.expected_cases for audit in audits)),
        ("completed_cases", sum(audit.completed_cases for audit in audits)),
        ("rerun_cases", sum(audit.rerun_cases for audit in audits)),
    ]
    with (summary_dir / "overall.tsv").open("w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle, delimiter="\t", lineterminator="\n")
        writer.writerow(["metric", "value"])
        writer.writerows(metrics)
    return audits


def run_group(
    task_id: int,
    cases: list[SourceCase],
    args: argparse.Namespace,
    solver_script: Path,
    solver_binary: Path,
    env: dict[str, str],
    outer_timeout: float,
    output_dir: Path,
    binary_sha256: str,
    command_sha256: str,
    active_processes: ActiveProcesses,
) -> tuple[int, int, Counter[str]]:
    tsv_path = output_dir / "tsv" / f"task_{task_id:05d}.tsv"
    logs_dir = output_dir / "logs"
    trace_root = output_dir / "traces"
    completed = 0
    statuses: Counter[str] = Counter()
    with tsv_path.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=TASK_FIELDS, delimiter="\t")
        writer.writeheader()
        handle.flush()
        for case_index, source in enumerate(cases, start=1):
            item = run_case(
                solver_script,
                solver_binary,
                source,
                args.timeout,
                outer_timeout,
                env,
                trace_root,
                task_id,
                case_index,
                args.trace,
                active_processes,
            )
            stdout_path, stderr_path = write_case_streams(
                output_dir,
                logs_dir,
                args.log,
                task_id,
                case_index,
                item,
            )
            writer.writerow(
                {
                    "formula_id": source.manifest.formula_id,
                    "configuration": args.configuration,
                    "solver": args.solver,
                    "source_path": source.manifest.source_path,
                    "source_sha256": source.manifest.source_sha256,
                    "status": item.status,
                    "wall_seconds": f"{item.duration_sec:.6f}",
                    "exit_code": "" if item.code is None else str(item.code),
                    "run_id": args.run_id,
                    "binary_sha256": binary_sha256,
                    "command_sha256": command_sha256,
                    "stdout_path": stdout_path,
                    "stderr_path": stderr_path,
                    "trace_path": item.trace_path,
                }
            )
            handle.flush()
            completed += 1
            statuses[item.status] += 1
        os.fsync(handle.fileno())
    return task_id, completed, statuses


def command_version(command: list[str]) -> str:
    try:
        completed = subprocess.run(
            command,
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            timeout=15,
            check=False,
        )
    except (OSError, subprocess.SubprocessError):
        return ""
    return (completed.stdout or "").splitlines()[0] if completed.stdout else ""


def solver_metadata(binary: Path) -> dict[str, str]:
    """Capture portable binary identity without assuming how it was built."""
    return {"solver_version": command_version([str(binary), "--version"])}


def git_state() -> tuple[str, bool]:
    try:
        revision = subprocess.run(
            ["git", "rev-parse", "HEAD"],
            cwd=repo_root(),
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            timeout=15,
            check=True,
        ).stdout.strip()
        dirty = bool(
            subprocess.run(
                ["git", "status", "--porcelain", "--untracked-files=normal"],
                cwd=repo_root(),
                text=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.DEVNULL,
                timeout=30,
                check=True,
            ).stdout
        )
        return revision, dirty
    except (OSError, subprocess.SubprocessError):
        return "unknown", True


def write_json(path: Path, value: object) -> None:
    path.write_text(
        json.dumps(value, indent=2, sort_keys=True, ensure_ascii=False) + "\n",
        encoding="utf-8",
    )


def write_checksum_index(output_dir: Path) -> None:
    rows: list[tuple[str, str, int]] = []
    for path in sorted(output_dir.rglob("*")):
        if not path.is_file() or path.name == "checksums.tsv":
            continue
        rows.append((path.relative_to(output_dir).as_posix(), sha256_path(path), path.stat().st_size))
    with (output_dir / "checksums.tsv").open("w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle, delimiter="\t", lineterminator="\n")
        writer.writerow(["path", "sha256", "bytes"])
        writer.writerows(rows)


def validate_args(args: argparse.Namespace) -> None:
    if not _SAFE_ID.fullmatch(args.configuration):
        raise ValueError(f"invalid --configuration: {args.configuration!r}")
    if not _SAFE_ID.fullmatch(args.run_id):
        raise ValueError(f"invalid --run-id: {args.run_id!r}")
    if args.timeout <= 0:
        raise ValueError("--timeout must be positive")
    if args.jobs <= 0 or args.group <= 0 or args.limit < 0:
        raise ValueError("--jobs and --group must be positive; --limit must be non-negative")
    canonical_solver = validate_solver_configuration(
        args.solver,
        args.configuration,
    )
    canonical_configuration = canonical_configuration_id(args.configuration)
    if canonical_solver != args.solver:
        raise ValueError(
            f"legacy solver ID {args.solver!r} is accepted only when importing "
            f"old artifacts; use {canonical_solver!r} for new runs"
        )
    if canonical_configuration != args.configuration:
        raise ValueError(
            f"legacy configuration ID {args.configuration!r} is accepted only "
            f"when importing old artifacts; use {canonical_configuration!r} "
            "for new runs"
        )
    transmt_solver = canonical_solver == "transmt"
    if args.profile and not transmt_solver:
        raise ValueError("--profile requires the TranSMT wrapper")
    if transmt_solver and not args.profile:
        raise ValueError("TranSMT experiment runs require an explicit --profile")
    if args.trace and not transmt_solver:
        raise ValueError("--trace requires the TranSMT wrapper")
    expected_profile = TRANSMT_CONFIGURATION_TO_PROFILE.get(args.configuration)
    if transmt_solver and expected_profile != args.profile:
        raise ValueError(
            f"configuration {args.configuration!r} requires TranSMT profile "
            f"{expected_profile!r}, not {args.profile!r}"
        )


def main() -> int:
    args = parse_args()
    output_dir = args.output.expanduser().resolve()
    if output_dir == (repo_root() / "results").resolve():
        print("error: --output must be an experiment/configuration subdirectory, not bare results/", file=sys.stderr)
        return 2
    if output_dir.exists():
        print(f"error: refusing to overwrite existing output: {output_dir}", file=sys.stderr)
        return 2
    try:
        validate_args(args)
        solver_script = resolve_solver_script(args.solver)
        env = controlled_environment(args)
        if args.profile:
            verify_transmt_profile(solver_script, args.profile, env)
        solver_binary = resolve_solver_binary(solver_script, env)
        if args.solver == "transmt":
            verify_transmt_parameters(solver_binary)
        elif args.solver == "z3-noodler":
            verify_upstream_z3_noodler(solver_binary)
        runtime_metadata = solver_metadata(solver_binary)
        cases = discover_cases(args.input, args.limit)
    except (FileNotFoundError, ValueError, subprocess.SubprocessError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    if not cases:
        print("error: no .smt2 files selected", file=sys.stderr)
        return 2

    output_dir.mkdir(parents=True)
    (output_dir / "tsv").mkdir()
    if args.trace:
        (output_dir / "traces").mkdir()

    groups = chunked(cases, args.group)
    write_manifest(
        output_dir / "manifest.tsv",
        [[source.manifest for source in group] for group in groups],
    )
    binary_sha256 = sha256_path(solver_binary)
    normalized_command = json.dumps(
        {
            "wrapper": solver_script.relative_to(repo_root()).as_posix(),
            "configuration": args.configuration,
            "profile": args.profile or "",
            "timeout": args.timeout,
            "statistics": args.statistics,
            "trace": args.trace,
        },
        sort_keys=True,
        separators=(",", ":"),
    )
    command_sha256 = sha256_text(normalized_command)
    revision, dirty = git_state()
    metadata = {
        "schema": "transmt.configuration-run.v1",
        "status": "running",
        "run_id": args.run_id,
        "configuration": args.configuration,
        "solver": args.solver,
        "profile": args.profile or "",
        "started_at": utc_now(),
        "finished_at": "",
        "host": socket.gethostname().split(".")[0],
        "platform": platform.platform(),
        "kernel": platform.release(),
        "hardware_threads": os.cpu_count(),
        "timeout_seconds": args.timeout,
        "jobs": args.jobs,
        "group_size": args.group,
        "log_policy": args.log,
        "statistics": args.statistics,
        "trace": args.trace,
        "inputs": [str(path.expanduser().resolve()) for path in args.input],
        "selected_formulas": len(cases),
        "tasks": len(groups),
        "manifest_fields": MANIFEST_FIELDS,
        "task_fields": TASK_FIELDS,
        "git_revision": revision,
        "git_dirty": dirty,
        **runtime_metadata,
        "wrapper_path": solver_script.relative_to(repo_root()).as_posix(),
        "wrapper_sha256": sha256_path(solver_script),
        "binary_path": str(solver_binary),
        "binary_sha256": binary_sha256,
        "normalized_command": normalized_command,
        "command_sha256": command_sha256,
        "environment": {
            key: env[key]
            for key in (
                "TRANSMT_PROFILE",
                "TRANSMT_STATISTICS",
                "TRANSMT_TRACE",
            )
            if key in env
        },
    }
    write_json(output_dir / "metadata.json", metadata)

    print(
        f"[batch] configuration={args.configuration} formulas={len(cases)} "
        f"tasks={len(groups)} jobs={args.jobs} output={output_dir}"
    )
    outer_timeout = args.timeout + max(15.0, args.timeout * 0.5)
    completed_files = 0
    status_counts: Counter[str] = Counter()
    failure: BaseException | None = None
    active_processes = ActiveProcesses()
    received_signal: list[int | None] = [None]

    def stop_active_processes(signum: int, _frame: object) -> None:
        received_signal[0] = signum
        active_processes.terminate_all()

    signal.signal(signal.SIGINT, stop_active_processes)
    signal.signal(signal.SIGTERM, stop_active_processes)
    try:
        with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as executor:
            futures = {
                executor.submit(
                    run_group,
                    task_id,
                    group,
                    args,
                    solver_script,
                    solver_binary,
                    env,
                    outer_timeout,
                    output_dir,
                    binary_sha256,
                    command_sha256,
                    active_processes,
                ): task_id
                for task_id, group in enumerate(groups, start=1)
            }
            for future in concurrent.futures.as_completed(futures):
                task_id, task_count, task_statuses = future.result()
                completed_files += task_count
                status_counts.update(task_statuses)
                print(f"[batch] task_{task_id:05d} done ({completed_files}/{len(cases)})")
    except BaseException as exc:  # Preserve KeyboardInterrupt while finalizing the ledger.
        failure = exc
    finally:
        active_processes.terminate_all()
        try:
            audits = write_summary(output_dir, groups, args.configuration, args.solver)
            complete = all(audit.status == "complete" for audit in audits)
        except Exception as exc:  # noqa: BLE001
            complete = False
            if failure is None:
                failure = exc
        if received_signal[0] is not None and failure is None:
            failure = BatchInterrupted(f"received signal {received_signal[0]}")
        if status_counts["ERROR"] == len(cases) and len(cases) > 0:
            complete = False
            if failure is None:
                failure = RuntimeError("every solver invocation returned ERROR")
        if sha256_path(solver_binary) != binary_sha256:
            complete = False
            if failure is None:
                failure = RuntimeError(
                    f"solver binary changed during the run: {solver_binary}"
                )
        metadata["status"] = "complete" if complete and failure is None else "failed"
        metadata["finished_at"] = utc_now()
        metadata["status_counts"] = dict(sorted(status_counts.items()))
        write_json(output_dir / "metadata.json", metadata)
        write_checksum_index(output_dir)

    if failure is not None:
        print(f"error: batch failed: {type(failure).__name__}: {failure}", file=sys.stderr)
        return 130 if received_signal[0] is not None else 1
    print(f"[batch] complete: {output_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
