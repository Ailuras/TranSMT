#!/usr/bin/env python3
"""Run all bundled solvers on a single SMT-LIB example and compare their outputs."""

from __future__ import annotations

import argparse
import pathlib
import re
import subprocess
import sys
import time
from typing import Dict, Optional

# Ordered list to keep summary table deterministic
SOLVER_NAMES = ("z3", "z3-noodler", "cvc5", "ostrich")

STATUS_PATTERN = re.compile(r"\b(sat|unsat|unknown)\b", re.IGNORECASE)


class Colors:
    RESET = "\033[0m"
    BOLD = "\033[1m"
    GREEN = "\033[32m"
    RED = "\033[31m"
    YELLOW = "\033[33m"
    BLUE = "\033[34m"
    MAGENTA = "\033[35m"
    CYAN = "\033[36m"
    GRAY = "\033[90m"

    @staticmethod
    def status_color(status: str) -> str:
        if status == "sat":
            return Colors.GREEN
        elif status == "unsat":
            return Colors.RED
        elif status == "unknown":
            return Colors.YELLOW
        elif status == "error":
            return Colors.RED
        elif status == "timeout":
            return Colors.YELLOW
        else:
            return Colors.RESET

    @staticmethod
    def disable() -> None:
        Colors.RESET = ""
        Colors.BOLD = ""
        Colors.GREEN = ""
        Colors.RED = ""
        Colors.YELLOW = ""
        Colors.BLUE = ""
        Colors.MAGENTA = ""
        Colors.CYAN = ""
        Colors.GRAY = ""


class SolverResult:
    __slots__ = (
        "name",
        "status",
        "exit_code",
        "runtime",
        "stdout",
        "stderr",
        "error",
    )

    def __init__(
        self,
        name: str,
        status: str,
        exit_code: int,
        runtime: float,
        stdout: str,
        stderr: str,
        error: Optional[str] = None,
    ) -> None:
        self.name = name
        self.status = status
        self.exit_code = exit_code
        self.runtime = runtime
        self.stdout = stdout
        self.stderr = stderr
        self.error = error


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Run the four bundled solvers on a single SMT-LIB file and compare their results.",
    )
    parser.add_argument(
        "smt_file",
        type=pathlib.Path,
        help="Path to the SMT-LIB v2 file to solve.",
    )
    parser.add_argument(
        "--timeout",
        type=int,
        default=300,
        help="Per-solver timeout in seconds (default: 300).",
    )
    parser.add_argument(
        "--no-details",
        action="store_true",
        help="Only print the summary table without stdout/stderr dumps.",
    )
    parser.add_argument(
        "--solvers",
        nargs="*",
        choices=list(SOLVER_NAMES),
        help="Optional subset of solvers to run (default: all).",
    )
    parser.add_argument(
        "--no-color",
        action="store_true",
        help="Disable colored output.",
    )
    return parser.parse_args()


def detect_status(stdout: str, stderr: str) -> Optional[str]:
    for stream in (stdout, stderr):
        for line in stream.splitlines():
            stripped = line.strip()
            if not stripped:
                continue
            match = STATUS_PATTERN.search(stripped)
            if match:
                return match.group(1).lower()
    return None


def run_solver(script_path: pathlib.Path, timeout: int, smt_file: pathlib.Path, name: str) -> SolverResult:
    start = time.perf_counter()
    try:
        completed = subprocess.run(
            [str(script_path), str(timeout), str(smt_file)],
            cwd=str(REPO_ROOT),
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
    except FileNotFoundError as exc:
        runtime = time.perf_counter() - start
        error = f"Solver script not found: {exc}"
        return SolverResult(name, "missing", 127, runtime, "", "", error)
    except PermissionError as exc:
        runtime = time.perf_counter() - start
        error = f"Solver script not executable: {exc}"
        return SolverResult(name, "permission", 126, runtime, "", "", error)

    runtime = time.perf_counter() - start
    stdout = completed.stdout or ""
    stderr = completed.stderr or ""
    exit_code = completed.returncode

    if exit_code == 124:
        status = "timeout"
    else:
        status = detect_status(stdout, stderr)
        if status is None:
            status = "ok" if exit_code == 0 else "error"

    error_message = None
    if exit_code != 0 and status not in {"timeout", "sat", "unsat", "unknown"}:
        error_message = f"Command exited with code {exit_code}"

    return SolverResult(name, status, exit_code, runtime, stdout, stderr, error_message)


def resolve_solver_script(name: str) -> pathlib.Path:
    platform_dir = {"darwin": "macos", "linux": "linux"}.get(sys.platform)
    if platform_dir is None:
        raise RuntimeError(
            f"Unsupported platform: {sys.platform}. "
            "Only 'darwin' (macOS) and 'linux' are supported."
        )
    script_path = pathlib.Path("solvers") / platform_dir / name / "run.sh"
    resolved = (REPO_ROOT / script_path).resolve()
    if not resolved.is_file():
        raise FileNotFoundError(
            f"Solver script not found: {resolved}\n"
            f"Expected path: solvers/{platform_dir}/{name}/run.sh"
        )
    return resolved


def ensure_repo_root() -> pathlib.Path:
    # compare_solvers.py lives in scripts/check/, so repo root is two levels up
    return pathlib.Path(__file__).resolve().parents[2]


def format_duration(seconds: float) -> str:
    if seconds >= 600:
        return f"{seconds / 60:.1f}m"
    if seconds >= 10:
        return f"{seconds:.1f}s"
    return f"{seconds:.2f}s"


def print_summary(results: Dict[str, SolverResult]) -> None:
    print(f"{Colors.BOLD}{'Solver':<14} {'Status':<12} {'Time':<8}{Colors.RESET}")
    print(Colors.GRAY + "-" * 34 + Colors.RESET)
    for name, result in results.items():
        status_color = Colors.status_color(result.status)
        status_str = f"{status_color}{result.status:<12}{Colors.RESET}"
        time_str = f"{Colors.CYAN}{format_duration(result.runtime):<8}{Colors.RESET}"
        print(f"{name:<14} {status_str} {time_str}")


def print_details(results: Dict[str, SolverResult]) -> None:
    for name, result in results.items():
        has_error = result.error is not None
        has_stderr = bool(result.stderr.strip())
        has_output = bool(result.stdout.strip())
        if not (has_error or has_stderr or has_output):
            continue
        print()
        print(f"{Colors.BOLD}== {name} =={Colors.RESET}")
        if result.error:
            print(f"{Colors.RED}Error:{Colors.RESET} {result.error}")
        if has_output:
            print(f"{Colors.CYAN}stdout:{Colors.RESET}")
            output_lines = result.stdout.strip().splitlines()
            for line in output_lines[:10]:
                print(f"  {line}")
            if len(output_lines) > 10:
                print(f"  {Colors.GRAY}... ({len(output_lines) - 10} more lines){Colors.RESET}")
        if has_stderr:
            print(f"{Colors.YELLOW}stderr:{Colors.RESET}")
            error_lines = result.stderr.strip().splitlines()
            for line in error_lines[:10]:
                print(f"  {line}")
            if len(error_lines) > 10:
                print(f"  {Colors.GRAY}... ({len(error_lines) - 10} more lines){Colors.RESET}")


def main() -> int:
    args = parse_args()
    if args.no_color or not sys.stdout.isatty():
        Colors.disable()
    smt_file = args.smt_file.resolve()
    if not smt_file.is_file():
        print(f"{Colors.RED}Error:{Colors.RESET} file not found: {smt_file}", file=sys.stderr)
        return 2
    timeout = args.timeout
    if timeout <= 0:
        print(f"{Colors.RED}Error:{Colors.RESET} timeout must be a positive integer", file=sys.stderr)
        return 2
    selected = args.solvers or list(SOLVER_NAMES)
    results: Dict[str, SolverResult] = {}
    for name in selected:
        try:
            script_path = resolve_solver_script(name)
        except (RuntimeError, FileNotFoundError) as exc:
            print(f"{Colors.RED}Error:{Colors.RESET} {exc}", file=sys.stderr)
            return 2
        result = run_solver(script_path, timeout, smt_file, name)
        results[name] = result
    print_summary({name: results[name] for name in selected})
    if not args.no_details:
        print_details({name: results[name] for name in selected})
    statuses = {res.status for res in results.values() if res.status in {"sat", "unsat"}}
    if "sat" in statuses and "unsat" in statuses:
        print(f"\n{Colors.YELLOW}Warning:{Colors.RESET} Solvers returned different results!", file=sys.stderr)
        return 1
    return 0


REPO_ROOT = ensure_repo_root()

if __name__ == "__main__":
    sys.exit(main())
