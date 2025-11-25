#!/usr/bin/env python3

from __future__ import annotations

import argparse
import pathlib
import re
import subprocess
import sys
import tempfile
import time
from typing import Dict, List, Optional, Tuple

MODES = ["UF", "RA", "REC"]
SOLVERS = ["z3", "z3-noodler", "cvc5", "ostrich"]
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
        "solver",
        "mode",
        "status",
        "exit_code",
        "runtime",
        "timeout_sec",
        "stdout",
        "stderr",
        "error",
    )

    def __init__(
        self,
        solver: str,
        mode: str,
        status: str,
        exit_code: int,
        runtime: float,
        timeout_sec: float,
        stdout: str,
        stderr: str,
        error: Optional[str] = None,
    ) -> None:
        self.solver = solver
        self.mode = mode
        self.status = status
        self.exit_code = exit_code
        self.runtime = runtime
        self.timeout_sec = timeout_sec
        self.stdout = stdout
        self.stderr = stderr
        self.error = error


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Transform an SMT-LIB file for all mode×solver combinations and run each solver on its 3 modes.",
    )
    parser.add_argument(
        "smt_file",
        type=pathlib.Path,
        help="Path to the input SMT-LIB v2 file.",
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
        "--no-color",
        action="store_true",
        help="Disable colored output.",
    )
    parser.add_argument(
        "--keep-temp",
        action="store_true",
        help="Keep temporary files after execution.",
    )
    parser.add_argument(
        "--mode",
        type=str,
        choices=MODES,
        help="Run only a specific mode (UF, RA, or REC). If not specified, all modes are run.",
    )
    parser.add_argument(
        "--solver",
        type=str,
        choices=SOLVERS,
        help="Run only a specific solver. If not specified, all solvers are run.",
    )
    return parser.parse_args()


def ensure_repo_root() -> pathlib.Path:
    return pathlib.Path(__file__).resolve().parents[2]


def read_snippet(mode: str, solver: str, snippet_root: pathlib.Path) -> Tuple[List[str], str]:
    mode_dir = snippet_root / mode
    path = mode_dir / f"{solver}.txt"
    if path.exists():
        try:
            with open(path, "r", encoding="utf-8") as f:
                lines = [line.rstrip("\n") for line in f.readlines()]
            while lines and lines[-1] == "":
                lines.pop()
            return lines, solver
        except Exception:
            return [], solver
    fallback = mode_dir / "default.txt"
    if fallback.exists():
        try:
            with open(fallback, "r", encoding="utf-8") as f:
                lines = [line.rstrip("\n") for line in f.readlines()]
            while lines and lines[-1] == "":
                lines.pop()
            return lines, "default"
        except Exception:
            return [], "default"
    return [], "none"


def transform_content(content: List[str], snippet_lines: List[str]) -> List[str]:
    out_lines: List[str] = []
    if not content:
        return content
    insert_pos = next((i for i, line in enumerate(content) if "set-logic" in line), -1)
    if insert_pos >= 0:
        out_lines.extend(content[:insert_pos])
        out_lines.append("(set-logic ALL)")
        remaining = content[insert_pos + 1:]
    else:
        out_lines.append("(set-logic ALL)")
        remaining = content
    if snippet_lines:
        out_lines.extend(snippet_lines)
    pat_split = re.compile(r"\(\s*str\.split")
    pat_num_splits = re.compile(r"\(\s*str\.num_splits")

    def _repl_split(m):
        return m.group(0).replace("str.", "")

    def _repl_num(m):
        return m.group(0).replace("str.", "")

    for line in remaining:
        new_line = pat_split.sub(_repl_split, line)
        new_line = pat_num_splits.sub(_repl_num, new_line)
        out_lines.append(new_line)
    return out_lines


def prepare_file(
    src_path: pathlib.Path,
    dst_path: pathlib.Path,
    mode: str,
    solver: str,
    snippet_root: pathlib.Path,
) -> bool:
    snippet_lines, tag = read_snippet(mode, solver, snippet_root)
    try:
        with open(src_path, "r", encoding="utf-8", errors="ignore") as f:
            content = f.read().splitlines()
        new_lines = transform_content(content, snippet_lines)
        dst_path.parent.mkdir(parents=True, exist_ok=True)
        with open(dst_path, "w", encoding="utf-8") as f:
            f.write("\n".join(new_lines) + "\n")
        return True
    except Exception:
        return False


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


def run_solver(
    script_path: pathlib.Path,
    timeout: int,
    smt_file: pathlib.Path,
    solver: str,
    mode: str,
    repo_root: pathlib.Path,
) -> SolverResult:
    start = time.perf_counter()
    try:
        completed = subprocess.run(
            [str(script_path), str(timeout), str(smt_file)],
            cwd=str(repo_root),
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
    except FileNotFoundError as exc:
        runtime = time.perf_counter() - start
        error = f"Solver script not found: {exc}"
        return SolverResult(solver, mode, "missing", 127, runtime, float(timeout), "", "", error)
    except PermissionError as exc:
        runtime = time.perf_counter() - start
        error = f"Solver script not executable: {exc}"
        return SolverResult(solver, mode, "permission", 126, runtime, float(timeout), "", "", error)
    runtime = time.perf_counter() - start
    stdout = completed.stdout or ""
    stderr = completed.stderr or ""
    exit_code = completed.returncode
    parsed_status = detect_status(stdout, stderr)
    if parsed_status in {"sat", "unsat", "unknown"}:
        status = parsed_status
    elif runtime > timeout:
        status = "timeout"
    elif exit_code == 124:
        status = "timeout"
    elif exit_code == 0:
        status = "ok"
    else:
        status = "error"
    error_message = None
    if exit_code != 0 and status not in {"timeout", "sat", "unsat", "unknown"}:
        error_message = f"Command exited with code {exit_code}"
    return SolverResult(solver, mode, status, exit_code, runtime, float(timeout), stdout, stderr, error_message)


def resolve_solver_script(solver: str, repo_root: pathlib.Path) -> pathlib.Path:
    platform_dir = {"darwin": "macos", "linux": "linux"}.get(sys.platform)
    if platform_dir is None:
        raise RuntimeError(
            f"Unsupported platform: {sys.platform}. "
            "Only 'darwin' (macOS) and 'linux' are supported."
        )
    script_path = pathlib.Path("solvers") / platform_dir / solver / "run.sh"
    resolved = (repo_root / script_path).resolve()
    if not resolved.is_file():
        raise FileNotFoundError(
            f"Solver script not found: {resolved}\n"
            f"Expected path: solvers/{platform_dir}/{solver}/run.sh"
        )
    return resolved


def format_duration(seconds: float) -> str:
    if seconds >= 600:
        return f"{seconds / 60:.1f}m"
    if seconds >= 10:
        return f"{seconds:.1f}s"
    return f"{seconds:.2f}s"


def print_summary(results: Dict[str, List[SolverResult]], modes: List[str], solvers: List[str]) -> None:
    print(f"\n{Colors.BOLD}{'Solver':<14} {'Mode':<6} {'Status':<12} {'Time':<8}{Colors.RESET}")
    print(Colors.GRAY + "-" * 40 + Colors.RESET)
    for solver in solvers:
        solver_results = results.get(solver, [])
        result_dict = {r.mode: r for r in solver_results}
        for i, mode in enumerate(modes):
            solver_name = solver if i == 0 else ""
            result = result_dict.get(mode)
            if result is None:
                status_str = f"{Colors.GRAY}-{Colors.RESET}"
                time_str = f"{Colors.GRAY}-{Colors.RESET}"
                print(f"{solver_name:<14} {mode:<6} {status_str:<20} {time_str:<16}")
            else:
                status_color = Colors.status_color(result.status)
                status_str = f"{status_color}{result.status:<12}{Colors.RESET}"
                time_str = f"{Colors.CYAN}{format_duration(result.runtime):<8}{Colors.RESET}"
                print(f"{solver_name:<14} {result.mode:<6} {status_str} {time_str}")
        if solver in solvers:
            print(Colors.GRAY + "-" * 40 + Colors.RESET)


def print_details(results: Dict[str, List[SolverResult]]) -> None:
    for solver, solver_results in results.items():
        for result in solver_results:
            has_error = result.error is not None
            has_stderr = bool(result.stderr.strip())
            has_output = bool(result.stdout.strip())
            if not (has_error or has_stderr or has_output):
                continue
            print()
            print(f"{Colors.BOLD}== {result.solver} / {result.mode} =={Colors.RESET}")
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


def analyze_results(results: Dict[str, List[SolverResult]]) -> int:
    all_statuses = set()
    for solver_results in results.values():
        for result in solver_results:
            if result.status in {"sat", "unsat"}:
                all_statuses.add(result.status)
    if "sat" in all_statuses and "unsat" in all_statuses:
        print(f"\n{Colors.YELLOW}Warning:{Colors.RESET} Solvers returned conflicting results!", file=sys.stderr)
        return 1
    if not all_statuses:
        print(f"\n{Colors.YELLOW}Warning:{Colors.RESET} No definitive results obtained.", file=sys.stderr)
        return 1
    return 0


def main() -> int:
    args = parse_args()
    if args.no_color or not sys.stdout.isatty():
        Colors.disable()
    repo_root = ensure_repo_root()
    snippet_root = repo_root / "scripts" / "convert" / "configs"
    smt_file = args.smt_file.resolve()
    if not smt_file.is_file():
        print(f"{Colors.RED}Error:{Colors.RESET} file not found: {smt_file}", file=sys.stderr)
        return 2
    timeout = args.timeout
    if timeout <= 0:
        print(f"{Colors.RED}Error:{Colors.RESET} timeout must be a positive integer", file=sys.stderr)
        return 2
    modes_to_run = [args.mode] if args.mode else MODES
    solvers_to_run = [args.solver] if args.solver else SOLVERS
    mode_info = f"mode: {args.mode}" if args.mode else "all modes"
    solver_info = f"solver: {args.solver}" if args.solver else "all solvers"
    print(f"{Colors.BOLD}Preparing transformed files ({mode_info}, {solver_info})...{Colors.RESET}")
    temp_dir = pathlib.Path(tempfile.mkdtemp(prefix="check_all_"))
    print(f"{Colors.GRAY}Temporary directory: {temp_dir}{Colors.RESET}")
    prepared_files: Dict[Tuple[str, str], pathlib.Path] = {}
    for mode in modes_to_run:
        for solver in solvers_to_run:
            dst = temp_dir / f"{solver}_{mode}.smt2"
            if prepare_file(smt_file, dst, mode, solver, snippet_root):
                prepared_files[(solver, mode)] = dst
            else:
                print(f"{Colors.YELLOW}Warning:{Colors.RESET} Failed to prepare {solver}/{mode}", file=sys.stderr)
    print(f"{Colors.GREEN}Prepared {len(prepared_files)} files.{Colors.RESET}")
    print(f"\n{Colors.BOLD}Running solvers...{Colors.RESET}")
    results: Dict[str, List[SolverResult]] = {}
    for solver in solvers_to_run:
        solver_results: List[SolverResult] = []
        try:
            script_path = resolve_solver_script(solver, repo_root)
        except (RuntimeError, FileNotFoundError) as exc:
            print(f"{Colors.RED}Error:{Colors.RESET} {exc}", file=sys.stderr)
            for mode in modes_to_run:
                solver_results.append(
                    SolverResult(solver, mode, "missing", 127, 0.0, float(timeout), "", "", str(exc))
                )
            results[solver] = solver_results
            continue
        for mode in modes_to_run:
            prepared_file = prepared_files.get((solver, mode))
            if prepared_file is None:
                solver_results.append(
                    SolverResult(solver, mode, "error", 1, 0.0, float(timeout), "", "", "File preparation failed")
                )
                continue
            result = run_solver(script_path, timeout, prepared_file, solver, mode, repo_root)
            solver_results.append(result)
        results[solver] = solver_results
    if not args.no_details:
        print_details(results)
    print_summary(results, MODES, SOLVERS)
    if not args.keep_temp:
        import shutil
        shutil.rmtree(temp_dir, ignore_errors=True)
        print(f"\n{Colors.GRAY}Cleaned up temporary directory.{Colors.RESET}")
    else:
        print(f"\n{Colors.CYAN}Temporary files kept at: {temp_dir}{Colors.RESET}")
    return analyze_results(results)


if __name__ == "__main__":
    sys.exit(main())

