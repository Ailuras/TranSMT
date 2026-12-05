#!/usr/bin/env python3
"""Run one named experiment into ``runs/<experiment>/<run-id>/``."""

from __future__ import annotations

import argparse
import csv
import hashlib
import json
import re
import shlex
import signal
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

from ..solvers.catalog import EXPERIMENTS, Experiment


def repo_root() -> Path:
    return Path(__file__).resolve().parents[2]


def default_run_id() -> str:
    return datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")


def utc_now() -> str:
    return datetime.now(timezone.utc).isoformat(timespec="seconds")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("experiment", choices=sorted(EXPERIMENTS))
    parser.add_argument("--run-id", default=default_run_id(), help="immutable run ID")
    parser.add_argument(
        "--runs-root",
        type=Path,
        default=repo_root() / "runs",
        help="internal run-artifact root (default: runs/)",
    )
    parser.add_argument("--timeout", type=float, default=1200.0)
    parser.add_argument("--jobs-per-configuration", type=int, default=10)
    parser.add_argument("--group", type=int, default=100)
    parser.add_argument("--limit", type=int, default=0, help="smoke-test limit (0 = full corpus)")
    parser.add_argument("--log", choices=("fail", "all", "none"), default="all")
    parser.add_argument("--serial-configurations", action="store_true")
    parser.add_argument("--skip-xlsx", action="store_true", help="write deterministic TSV only")
    parser.add_argument("--dry-run", action="store_true")
    return parser.parse_args()


def benchmark_inputs() -> list[Path]:
    root = repo_root()
    candidates = [
        root / "benchmarks" / "SMTLIB-String" / "replace-all" / "QF_S",
        root / "benchmarks" / "SMTLIB-String" / "replace-all" / "QF_SLIA",
        root / "benchmarks" / "SplitSMT",
    ]
    missing = [path for path in candidates if not path.is_dir()]
    if missing:
        raise FileNotFoundError("missing benchmark roots: " + ", ".join(str(path) for path in missing))
    return candidates


def selected_count(inputs: list[Path], limit: int) -> int:
    seen: set[Path] = set()
    for root in inputs:
        for path in root.rglob("*.smt2"):
            seen.add(path.resolve())
            if limit > 0 and len(seen) >= limit:
                return len(seen)
    return len(seen)


def write_json(path: Path, value: object) -> None:
    path.write_text(
        json.dumps(value, indent=2, sort_keys=True, ensure_ascii=False) + "\n",
        encoding="utf-8",
    )


def sha256_path(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def write_checksum_index(run_root: Path) -> None:
    rows: list[tuple[str, str, int]] = []
    for path in sorted(run_root.rglob("*")):
        if not path.is_file() or path == run_root / "checksums.tsv":
            continue
        rows.append(
            (
                path.relative_to(run_root).as_posix(),
                sha256_path(path),
                path.stat().st_size,
            )
        )
    with (run_root / "checksums.tsv").open(
        "w",
        encoding="utf-8",
        newline="",
    ) as handle:
        writer = csv.writer(handle, delimiter="\t", lineterminator="\n")
        writer.writerow(("path", "sha256", "bytes"))
        writer.writerows(rows)


def batch_command(
    args: argparse.Namespace,
    experiment: Experiment,
    configuration_index: int,
    inputs: list[Path],
    run_root: Path,
) -> list[str]:
    arm = experiment.arms[configuration_index]
    command = [
        sys.executable,
        "-m",
        "scripts.experiments.batch",
        "--solver",
        arm.solver,
        "--configuration",
        arm.configuration,
        "--run-id",
        args.run_id,
        "--output",
        str(run_root / "configurations" / arm.configuration),
        "--timeout",
        str(args.timeout),
        "--jobs",
        str(args.jobs_per_configuration),
        "--group",
        str(args.group),
        "--limit",
        str(args.limit),
        "--log",
        args.log,
    ]
    for input_path in inputs:
        command.extend(("--input", str(input_path)))
    if arm.profile:
        command.extend(("--profile", arm.profile))
    if arm.statistics:
        command.append("--statistics")
    if arm.trace:
        command.append("--trace")
    return command


def report_command(
    args: argparse.Namespace,
    experiment: Experiment,
    run_root: Path,
) -> list[str]:
    command = [
        sys.executable,
        "-m",
        "scripts.experiments.aggregate",
    ]
    command.extend(
        str(run_root / "configurations" / arm.configuration)
        for arm in experiment.arms
    )
    command.extend(
        (
            "--output",
            str(run_root / "derived" / "config-results.tsv"),
        )
    )
    if not args.skip_xlsx:
        command.extend(
            (
                "--output",
                str(run_root / "derived" / "results.xlsx"),
            )
        )
    return command


def validate_args(args: argparse.Namespace) -> None:
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_.-]*", args.run_id or ""):
        raise ValueError(
            "--run-id must start with a letter or digit and contain only "
            "letters, digits, dot, underscore, and hyphen"
        )
    if args.timeout <= 0 or args.jobs_per_configuration <= 0 or args.group <= 0 or args.limit < 0:
        raise ValueError("timeout/jobs/group must be positive and limit must be non-negative")


def main() -> int:
    args = parse_args()
    experiment = EXPERIMENTS[args.experiment]
    try:
        validate_args(args)
        inputs = benchmark_inputs()
    except (FileNotFoundError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2

    count = selected_count(inputs, args.limit)
    expected = min(args.limit, experiment.expected_formulas) if args.limit else experiment.expected_formulas
    if count != expected:
        print(f"error: expected {expected} selected formulas, found {count}", file=sys.stderr)
        return 2

    runs_root = args.runs_root.expanduser().resolve()
    run_root = runs_root / experiment.name / args.run_id
    commands = [
        batch_command(args, experiment, index, inputs, run_root)
        for index in range(len(experiment.arms))
    ]
    aggregate = report_command(args, experiment, run_root)

    print(
        f"[experiment] name={experiment.name} run_id={args.run_id} "
        f"formulas={count} output={run_root}",
        flush=True,
    )
    for command in commands:
        print("[configuration]", shlex.join(command), flush=True)
    print("[aggregate]", shlex.join(aggregate), flush=True)
    if run_root.exists():
        print(f"error: refusing to overwrite existing run: {run_root}", file=sys.stderr)
        return 2
    if args.dry_run:
        print(
            "[dry-run] preflight complete; no files or solver processes created",
            flush=True,
        )
        return 0

    (run_root / "configurations").mkdir(parents=True)
    (run_root / "derived").mkdir()
    metadata = {
        "schema": "transmt.experiment.v1",
        "experiment": experiment.name,
        "description": experiment.description,
        "run_id": args.run_id,
        "status": "running",
        "started_at": utc_now(),
        "finished_at": "",
        "expected_formulas": expected,
        "timeout_seconds": args.timeout,
        "jobs_per_configuration": args.jobs_per_configuration,
        "max_solver_workers": (
            args.jobs_per_configuration
            if args.serial_configurations
            else args.jobs_per_configuration * len(experiment.arms)
        ),
        "configurations": [arm.configuration for arm in experiment.arms],
        "commands": commands,
    }
    write_json(run_root / "experiment.json", metadata)

    processes: list[tuple[str, subprocess.Popen[str], object]] = []
    received_signal: list[int | None] = [None]

    def terminate_process(process: subprocess.Popen[str]) -> None:
        if process.poll() is not None:
            return
        try:
            process.terminate()
        except ProcessLookupError:
            pass

    def stop_children(signum: int, _frame: object) -> None:
        received_signal[0] = signum
        for _configuration, process, _log in processes:
            terminate_process(process)

    def register_process(
        label: str,
        process: subprocess.Popen[str],
        log: object,
    ) -> None:
        processes.append((label, process, log))
        # Close the Popen -> registry race if a signal arrived between them.
        if received_signal[0] is not None:
            terminate_process(process)

    signal.signal(signal.SIGINT, stop_children)
    signal.signal(signal.SIGTERM, stop_children)

    exit_codes: dict[str, int] = {}
    if args.serial_configurations:
        for arm, command in zip(experiment.arms, commands):
            if received_signal[0] is not None:
                break
            log_path = run_root / "configurations" / f"{arm.configuration}.controller.log"
            log = log_path.open("w", encoding="utf-8")
            process = subprocess.Popen(
                command,
                cwd=repo_root(),
                text=True,
                stdout=log,
                stderr=subprocess.STDOUT,
            )
            register_process(arm.configuration, process, log)
            code = process.wait()
            log.close()
            processes.clear()
            exit_codes[arm.configuration] = code
            if code != 0:
                break
    else:
        for arm, command in zip(experiment.arms, commands):
            if received_signal[0] is not None:
                break
            log_path = run_root / "configurations" / f"{arm.configuration}.controller.log"
            log = log_path.open("w", encoding="utf-8")
            process = subprocess.Popen(
                command,
                cwd=repo_root(),
                text=True,
                stdout=log,
                stderr=subprocess.STDOUT,
            )
            register_process(arm.configuration, process, log)
        for configuration, process, log in processes:
            exit_codes[configuration] = process.wait()
            log.close()

    success = (
        received_signal[0] is None
        and len(exit_codes) == len(experiment.arms)
        and all(code == 0 for code in exit_codes.values())
    )
    if success and received_signal[0] is None:
        report_process = subprocess.Popen(aggregate, cwd=repo_root(), text=True)
        register_process("report", report_process, None)
        report_code = report_process.wait()
        success = report_code == 0 and received_signal[0] is None
    else:
        report_code = None

    metadata["status"] = "complete" if success else "failed"
    metadata["finished_at"] = utc_now()
    metadata["configuration_exit_codes"] = exit_codes
    metadata["report_exit_code"] = report_code
    write_json(run_root / "experiment.json", metadata)
    write_checksum_index(run_root)
    if not success:
        print(f"error: experiment failed; inspect {run_root}", file=sys.stderr)
        return 130 if received_signal[0] is not None else 1
    print(f"[experiment] complete: {run_root}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
