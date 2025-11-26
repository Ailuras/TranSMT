#!/usr/bin/env python3
"""Compare two aggregate Excel reports and highlight per-example differences.

匹配键：filename + suite + category（忽略 path）。
只处理两个报表中 consistency 属于 Consistent 或 Other，且能得出唯一 SAT/UNSAT
的例子，计算每个报表的结果并对比是否一致。

输出一个新的 Excel，总表包含：
- filename | suite | category | consistency(对比结果) | result_<A> | result_<B>
  - <A>/<B> 取自输入文件名（stem），如 charts/Norn.xlsx → result_Norn。
  - consistency：两个报表结果相同为 Consistent，不同为 Conflict，仅单边可用则标记 Missing。
"""

from __future__ import annotations

import argparse
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Optional, Tuple

from openpyxl import Workbook, load_workbook
from openpyxl.styles import PatternFill, Font


ALLOWED_CONSISTENCY = {"CONSISTENT", "OTHER"}


@dataclass
class ExampleResult:
    result: str  # "SAT" or "UNSAT"
    source_consistency: str
    suite: str


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Compare two aggregate.xlsx files (Results sheet) and summarize per-example differences."
    )
    parser.add_argument("xlsx_a", type=Path, help="第一个 Excel（aggregate.py 生成）")
    parser.add_argument("xlsx_b", type=Path, help="第二个 Excel（aggregate.py 生成）")
    parser.add_argument(
        "--output",
        type=Path,
        default=Path("charts/compare.xlsx"),
        help="输出对比结果的 Excel（默认 charts/compare.xlsx）",
    )
    return parser.parse_args()


def load_results(xlsx_path: Path) -> Dict[Tuple[str, str], ExampleResult]:
    """Load usable rows from a report."""
    if not xlsx_path.exists():
        print(f"error: Excel file not found: {xlsx_path}", file=sys.stderr)
        sys.exit(1)

    wb = load_workbook(xlsx_path, read_only=True, data_only=True)
    try:
        if "Results" not in wb.sheetnames:
            print(f"error: 'Results' sheet not found in {xlsx_path}", file=sys.stderr)
            sys.exit(1)
        ws = wb["Results"]

        headers = {
            str(cell.value).strip().lower(): idx
            for idx, cell in enumerate(ws[1], start=1)
            if cell.value
        }

        filename_col = headers.get("filename")
        if filename_col is None and headers.get("file") is not None:
            filename_col = headers["file"]
        suite_col = headers.get("suite")
        category_col = headers.get("category")
        consistency_col = headers.get("consistency")

        if filename_col is None or suite_col is None or category_col is None or consistency_col is None:
            print(
                f"error: required columns missing in {xlsx_path} (need filename/file, suite, category, consistency)",
                file=sys.stderr,
            )
            sys.exit(1)

        solver_result_cols = {
            header[:-7]: idx
            for header, idx in headers.items()
            if header.endswith("_result")
        }
        if not solver_result_cols:
            print(f"error: no <solver>_result columns found in {xlsx_path}", file=sys.stderr)
            sys.exit(1)

        results: Dict[Tuple[str, str], ExampleResult] = {}

        for row in ws.iter_rows(min_row=2):
            filename_raw = row[filename_col - 1].value
            suite_raw = row[suite_col - 1].value
            category_raw = row[category_col - 1].value
            consistency_raw = row[consistency_col - 1].value

            filename = str(filename_raw).strip() if filename_raw else ""
            if filename:
                filename = Path(filename).name  # 兼容老版“file”列含路径的情况
            suite = str(suite_raw).strip() if suite_raw else ""
            category = str(category_raw).strip() if category_raw else ""
            consistency = str(consistency_raw).strip().upper() if consistency_raw else ""

            if not filename or not suite or not category:
                continue
            if consistency not in ALLOWED_CONSISTENCY:
                continue

            sat_count = 0
            unsat_count = 0
            for idx in solver_result_cols.values():
                value = row[idx - 1].value
                if not value:
                    continue
                val = str(value).strip().upper()
                if val == "SAT":
                    sat_count += 1
                elif val == "UNSAT":
                    unsat_count += 1

            # 仅接受唯一 SAT 或唯一 UNSAT，可消除混合/缺失的干扰
            if sat_count > 0 and unsat_count == 0:
                derived = "SAT"
            elif unsat_count > 0 and sat_count == 0:
                derived = "UNSAT"
            else:
                continue

            key = (filename, category)
            if key in results:
                # 若重复，保留首次出现，避免覆盖
                continue
            results[key] = ExampleResult(result=derived, source_consistency=consistency, suite=suite)

        return results
    finally:
        wb.close()


def normalize_label(xlsx_path: Path) -> str:
    label = xlsx_path.stem.strip()
    if not label:
        return "report"
    return label.replace(" ", "_")


def compare_results(
    a: Dict[Tuple[str, str], ExampleResult],
    b: Dict[Tuple[str, str], ExampleResult],
) -> List[Tuple[str, str, str, str, str, str]]:
    rows: List[Tuple[str, str, str, str, str, str]] = []
    keys = sorted(set(a.keys()) | set(b.keys()))

    for filename, category in keys:
        res_a = a.get((filename, category))
        res_b = b.get((filename, category))

        if res_a and res_b:
            combined = "Consistent" if res_a.result == res_b.result else "Conflict"
        else:
            combined = "Missing"

        suite_val = res_a.suite if res_a else (res_b.suite if res_b else "")
        rows.append(
            (
                filename,
                suite_val,
                category,
                combined,
                res_a.result if res_a else "",
                res_b.result if res_b else "",
            )
        )
    return rows


def write_output(
    output_path: Path,
    rows: List[Tuple[str, str, str, str, str, str]],
    label_a: str,
    label_b: str,
) -> None:
    wb = Workbook()
    ws = wb.active
    ws.title = "Comparison"

    header_fill = PatternFill(start_color="4472C4", end_color="4472C4", fill_type="solid")
    header_font = Font(bold=True, color="FFFFFF")
    consistency_fills = {
        "Consistent": PatternFill(start_color="C6EFCE", end_color="C6EFCE", fill_type="solid"),
        "Conflict": PatternFill(start_color="FFC7CE", end_color="FFC7CE", fill_type="solid"),
        "Missing": PatternFill(start_color="D9D9D9", end_color="D9D9D9", fill_type="solid"),
    }

    headers = [
        "filename",
        "suite",
        "category",
        "consistency",
        f"result_{label_a}",
        f"result_{label_b}",
    ]
    ws.append(headers)
    for cell in ws[1]:
        cell.fill = header_fill
        cell.font = header_font

    for row in rows:
        ws.append(list(row))
        current_row = ws.max_row
        cons_val = row[3]
        fill = consistency_fills.get(cons_val)
        if fill:
            ws.cell(row=current_row, column=4).fill = fill

    # 自动列宽（粗略）
    for col in ws.columns:
        max_len = 0
        column_letter = col[0].column_letter
        for cell in col:
            if cell.value:
                max_len = max(max_len, len(str(cell.value)))
        ws.column_dimensions[column_letter].width = min(5 + max_len * 1.2, 80)

    output_path.parent.mkdir(parents=True, exist_ok=True)
    wb.save(output_path)


def main() -> int:
    args = parse_args()

    results_a = load_results(args.xlsx_a)
    results_b = load_results(args.xlsx_b)

    rows = compare_results(results_a, results_b)
    if not rows:
        print("warning: no comparable rows found", file=sys.stderr)

    label_a = normalize_label(args.xlsx_a)
    label_b = normalize_label(args.xlsx_b)
    write_output(args.output, rows, label_a, label_b)
    print(f"Comparison written to: {args.output}")
    print(f"Total rows: {len(rows)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
