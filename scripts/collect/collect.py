#!/usr/bin/env python3
"""Collect SMT examples from the aggregate Excel report.

Works with the output of scripts/report/aggregate.py. Supports filtering by
consistency and/or solver results (AND/OR expressions). Matching rows'
`path` + `filename` are joined and copied to the output directory.
"""

from __future__ import annotations

import argparse
import re
import shutil
import sys
from pathlib import Path
from typing import Dict, List, Optional, Sequence, Set, Tuple

from openpyxl import load_workbook


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Collect SMT files from aggregate.xlsx using consistency or solver result filters."
    )
    parser.add_argument(
        "xlsx_file",
        type=Path,
        help="Excel file produced by scripts/report/aggregate.py",
    )
    parser.add_argument(
        "--consistency",
        default=None,
        help="Filter rows by consistency label（例如 Other, Conflict），缺省不过滤。",
    )
    parser.add_argument(
        "--result",
        dest="result_value",
        default=None,
        help="目标求解结果，匹配 <solver>_result 列（例如 TIMEOUT, UNKNOWN, SAT）。",
    )
    parser.add_argument(
        "--solvers",
        dest="solvers_expr",
        default=None,
        help="求解器表达式（AND: &, &&, +, and；OR: ||, |, ,, or），例如 'z3&cvc5' 或 'z3||cvc5'，推荐用 '+' 表示 AND、',' 表示 OR，可省去引号。",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=None,
        help="复制到的输出目录前缀（默认当前工作目录）。",
    )
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="仅展示匹配文件，不执行复制。",
    )
    return parser.parse_args()


def parse_solver_expression(expr: Optional[str]) -> List[Tuple[str, ...]]:
    """Return OR groups of solver names, all lower-case.

    支持符号和关键字：
    - AND: &, &&, +, and
    - OR : ||, |, ,, or
    """
    if not expr:
        return []
    normalized = expr.lower().strip()
    # 统一 AND/OR 符号，移除空格
    normalized = re.sub(r"\s+", "", normalized)
    normalized = normalized.replace("&&", "&").replace("+", "&").replace("and", "&")
    normalized = normalized.replace("||", "|").replace(",", "|").replace("or", "|")
    or_parts = [part for part in re.split(r"\|+", normalized) if part]
    groups: List[Tuple[str, ...]] = []
    for part in or_parts:
        solvers = [s for s in re.split(r"&+", part) if s]
        if solvers:
            groups.append(tuple(solvers))
    return groups


def matches_solver_filter(
    target_result: Optional[str],
    solver_groups: Sequence[Tuple[str, ...]],
    solver_results: Dict[str, str],
) -> bool:
    """Check whether solver result filters match for a row."""
    if target_result is None and not solver_groups:
        return True
    if target_result is None:
        return False
    target = target_result.upper().strip()
    if solver_groups:
        for group in solver_groups:
            if all(solver_results.get(solver, "").upper() == target for solver in group):
                return True
        return False
    return any(res.upper() == target for res in solver_results.values())


def collect_file_paths(
    xlsx_file: Path,
    consistency: Optional[str],
    target_result: Optional[str],
    solver_groups: Sequence[Tuple[str, ...]],
) -> tuple[Set[Path], List[str]]:
    workbook = load_workbook(xlsx_file, read_only=True, data_only=True)
    try:
        if "Results" not in workbook.sheetnames:
            print(f"error: 'Results' sheet not found in {xlsx_file}", file=sys.stderr)
            sys.exit(1)
        worksheet = workbook["Results"]

        headers = {
            str(cell.value).strip(): idx
            for idx, cell in enumerate(worksheet[1], start=1)
            if cell.value
        }
        path_col = headers.get("path")
        filename_col = headers.get("filename")
        if path_col is None or filename_col is None:
            print("error: 'path' and/or 'filename' column not found in Results sheet", file=sys.stderr)
            sys.exit(1)
        consistency_col = headers.get("consistency")
        if consistency and consistency_col is None:
            print("error: 'consistency' column missing but --consistency provided", file=sys.stderr)
            sys.exit(1)

        solver_result_cols = {
            header[:-7].lower(): idx
            for header, idx in headers.items()
            if header.endswith("_result")
        }
        available_solvers = sorted(solver_result_cols.keys())

        if target_result and not solver_result_cols:
            print("error: no <solver>_result columns found in the Results sheet", file=sys.stderr)
            sys.exit(1)

        normalized_target = target_result.upper().strip() if target_result else None
        consistency_check = consistency.lower().strip() if consistency else None

        requested = {solver for group in solver_groups for solver in group}
        missing = sorted(requested - set(available_solvers))
        if missing:
            print(
                f"warning: solver(s) not found in sheet and will be ignored: {', '.join(missing)}",
                file=sys.stderr,
            )

        file_paths: Set[Path] = set()
        for row in worksheet.iter_rows(min_row=2):
            path_cell = row[path_col - 1].value
            filename_cell = row[filename_col - 1].value

            if not filename_cell:
                continue

            if consistency_check and consistency_col:
                row_consistency = row[consistency_col - 1].value
                if not row_consistency or str(row_consistency).strip().lower() != consistency_check:
                    continue

            solver_results: Dict[str, str] = {}
            for solver, idx in solver_result_cols.items():
                value = row[idx - 1].value
                solver_results[solver] = str(value).upper().strip() if value else ""

            if not matches_solver_filter(normalized_target, solver_groups, solver_results):
                continue

            path_str = str(path_cell).strip() if path_cell is not None else ""
            filename_str = str(filename_cell).strip()
            if not filename_str:
                continue
            base_path = Path(path_str).expanduser() if path_str else Path()
            file_paths.add((base_path / filename_str).expanduser())

        return file_paths, available_solvers
    finally:
        workbook.close()


def copy_files(
    file_paths: Set[Path],
    output_prefix: Path,
    dry_run: bool = False,
) -> tuple[int, int, int]:
    copied = 0
    skipped = 0
    failed = 0
    for file_path in sorted(file_paths):
        target_relative = file_path if not file_path.is_absolute() else file_path.relative_to(file_path.anchor)
        target_path = output_prefix / target_relative
        if not file_path.exists():
            print(f"warning: source file not found: {file_path}", file=sys.stderr)
            skipped += 1
            continue
        if dry_run:
            print(f"would copy: {file_path} -> {target_path}")
            copied += 1
            continue
        try:
            target_path.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(file_path, target_path)
            copied += 1
        except Exception as exc:
            print(f"error copying {file_path}: {exc}", file=sys.stderr)
            failed += 1
    return copied, skipped, failed


def main() -> int:
    args = parse_args()

    if not args.xlsx_file.exists():
        print(f"error: Excel file not found: {args.xlsx_file}", file=sys.stderr)
        return 1

    solver_groups = parse_solver_expression(args.solvers_expr)
    defaulted_timeout = False
    target_result = args.result_value.upper() if args.result_value else None
    if solver_groups and target_result is None:
        target_result = "TIMEOUT"
        defaulted_timeout = True

    output_dir = args.output or Path.cwd()

    print("=" * 60)
    print("Configuration:")
    print(f"  Excel file: {args.xlsx_file}")
    print(f"  Consistency filter: {args.consistency or 'Any'}")
    print(f"  Solver result filter: {target_result or 'Any'}")
    if args.solvers_expr:
        print(f"  Solver expression: {args.solvers_expr}")
    if defaulted_timeout:
        print("  Note: --solvers provided without --result，默认按 TIMEOUT 过滤")
    print(f"  Output directory: {output_dir}")
    if args.dry_run:
        print("  Mode: DRY RUN (no files will be copied)")
    print("=" * 60)
    print()

    file_paths, available_solvers = collect_file_paths(
        args.xlsx_file,
        args.consistency,
        target_result,
        solver_groups,
    )

    if available_solvers:
        print(f"Available solver columns: {', '.join(available_solvers)}")
    print(f"Matching files found: {len(file_paths)}")

    print()
    if not file_paths:
        print("No files to collect after filtering")
        return 0

    print(f"Copying {len(file_paths)} file(s)...")
    copied, skipped, failed = copy_files(file_paths, output_dir, args.dry_run)
    print()
    print("=" * 60)
    print("Summary:")
    if args.dry_run:
        print(f"  Would copy: {copied}")
    else:
        print(f"  Successfully copied: {copied}")
    if skipped > 0:
        print(f"  Skipped (not found): {skipped}")
    if failed > 0:
        print(f"  Failed: {failed}")
    print("=" * 60)

    return 1 if failed > 0 else 0


if __name__ == "__main__":
    raise SystemExit(main())
