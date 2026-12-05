#!/usr/bin/env python3
"""Run the default TranSMT ablation suite."""

from __future__ import annotations

import argparse
import re
import signal
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

from ..solvers.catalog import DEFAULT_ABLATIONS


def repo_root() -> Path:
    return Path(__file__).resolve().parents[2]


def default_run_id() -> str:
    return datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--run-id", default=default_run_id())
    parser.add_argument("--runs-root", type=Path, default=repo_root() / "runs")
    parser.add_argument("--timeout", type=float, default=1200.0)
    parser.add_argument("--jobs-per-experiment", type=int, default=10)
    parser.add_argument("--group", type=int, default=100)
    parser.add_argument("--limit", type=int, default=0)
    parser.add_argument("--log", choices=("fail", "all", "none"), default="all")
    parser.add_argument("--serial", action="store_true")
    parser.add_argument("--skip-xlsx", action="store_true")
    parser.add_argument("--dry-run", action="store_true")
    return parser.parse_args()


def validate_args(args: argparse.Namespace) -> None:
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_.-]*", args.run_id or ""):
        raise ValueError("invalid --run-id")
    if args.timeout <= 0 or args.jobs_per_experiment <= 0 or args.group <= 0:
        raise ValueError("timeout, jobs, and group must be positive")
    if args.limit < 0:
        raise ValueError("limit must be non-negative")


def run_command(args: argparse.Namespace, experiment: str) -> list[str]:
    command = [
        sys.executable,
        "-m",
        "scripts.experiments.run",
        experiment,
        "--run-id",
        args.run_id,
        "--runs-root",
        str(args.runs_root),
        "--timeout",
        str(args.timeout),
        "--jobs-per-configuration",
        str(args.jobs_per_experiment),
        "--group",
        str(args.group),
        "--limit",
        str(args.limit),
        "--log",
        args.log,
    ]
    if args.skip_xlsx:
        command.append("--skip-xlsx")
    if args.dry_run:
        command.append("--dry-run")
    return command


def main() -> int:
    args = parse_args()
    try:
        validate_args(args)
    except ValueError as error:
        print(f"error: {error}", file=sys.stderr)
        return 2

    processes: dict[str, subprocess.Popen[str]] = {}
    interrupted = False

    def stop_children(_signum: int, _frame: object) -> None:
        nonlocal interrupted
        interrupted = True
        for process in processes.values():
            if process.poll() is None:
                process.terminate()

    signal.signal(signal.SIGINT, stop_children)
    signal.signal(signal.SIGTERM, stop_children)

    commands = {
        experiment: run_command(args, experiment)
        for experiment in DEFAULT_ABLATIONS
    }
    print(
        f"[suite] run_id={args.run_id} experiments={','.join(DEFAULT_ABLATIONS)} "
        f"max_solver_workers={args.jobs_per_experiment if args.serial else args.jobs_per_experiment * len(DEFAULT_ABLATIONS)}"
    )

    status = 0
    if args.serial or args.dry_run:
        for experiment, command in commands.items():
            code = subprocess.run(command, cwd=repo_root(), check=False).returncode
            if code != 0:
                status = 1
                if not args.dry_run:
                    break
    else:
        for experiment, command in commands.items():
            processes[experiment] = subprocess.Popen(
                command,
                cwd=repo_root(),
                text=True,
            )
        for experiment in DEFAULT_ABLATIONS:
            code = processes[experiment].wait()
            if code != 0:
                status = 1

    if interrupted:
        return 130
    return status


if __name__ == "__main__":
    raise SystemExit(main())
