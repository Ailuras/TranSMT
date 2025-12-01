#!/usr/bin/env python3
"""Compare two aggregate Excel reports and highlight per-example differences.

默认匹配键：filename + suite + category（要求三者都相同）。
--soft 时仅按 filename 匹配，suite/category 仅作为附带信息，可缺省；若某份报表中同一
filename 出现多次，则跳过该 filename（避免 suite/category 不一致时误匹配）。

只处理两个报表中 consistency 属于 Consistent 或 Other，且能得出唯一 SAT/UNSAT 的例子，
计算每个报表的结果并对比是否一致。

输出一个新的 Excel，总表包含：
- filename | suite | category | consistency(对比结果) | path_<A> | result_<A> | path_<B> | result_<B>
  - <A>/<B> 取自输入文件名（stem），如 charts/Norn.xlsx → result_Norn/path_Norn。
  - consistency：两个报表结果相同为 Consistent，不同为 Conflict。仅收集双方都有的用例（不会输出 Missing）。
"""

from __future__ import annotations

import argparse
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Set, Tuple

from openpyxl import Workbook, load_workbook
from openpyxl.styles import PatternFill, Font


ALLOWED_CONSISTENCY = {"CONSISTENT", "OTHER"}
ExampleKey = Tuple[str, str, str] | str


@dataclass
class ExampleResult:
    result: str  # "SAT" or "UNSAT"
    source_consistency: str
    suite: str
    path: str
    category: str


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
    parser.add_argument(
        "--soft",
        action="store_true",
        help="仅按 filename 匹配，suite/category 可缺省；若某份报表中存在重复 filename，则跳过该用例。",
    )
    return parser.parse_args()


def load_results(xlsx_path: Path, soft: bool) -> Tuple[Dict[ExampleKey, ExampleResult], Set[ExampleKey]]:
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
        file_col = headers.get("file")
        if filename_col is None and file_col is not None:
            filename_col = file_col
        suite_col = headers.get("suite")
        category_col = headers.get("category")
        consistency_col = headers.get("consistency")
        path_col = headers.get("path")

        if filename_col is None or consistency_col is None or (not soft and (suite_col is None or category_col is None)):
            print(
                f"error: required columns missing in {xlsx_path} "
                f"(need filename/file and consistency; suite/category required unless --soft)",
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

        results: Dict[ExampleKey, ExampleResult] = {}
        duplicates: Set[ExampleKey] = set()

        for row in ws.iter_rows(min_row=2):
            filename_raw = row[filename_col - 1].value if filename_col else None
            suite_raw = row[suite_col - 1].value if suite_col else None
            category_raw = row[category_col - 1].value if category_col else None
            consistency_raw = row[consistency_col - 1].value
            path_raw = row[path_col - 1].value if path_col else None

            filename = str(filename_raw).strip() if filename_raw else ""
            if filename:
                filename_only = Path(filename).name  # 兼容老版“file”列含路径的情况
            else:
                filename_only = ""
            suite = str(suite_raw).strip() if suite_raw else ""
            category = str(category_raw).strip() if category_raw else ""
            consistency = str(consistency_raw).strip().upper() if consistency_raw else ""
            path_str = str(path_raw).strip() if path_raw else ""

            # 若没有独立 path 列，则尝试从 file/filename 列提取完整路径
            file_col_value = str(row[file_col - 1].value).strip() if file_col and row[file_col - 1].value else ""
            if not path_str and file_col_value:
                extracted_parent = Path(file_col_value).parent
                path_str = "" if str(extracted_parent) == "." else str(extracted_parent)
            if not filename_only and file_col_value:
                filename_only = Path(file_col_value).name

            if path_str and filename_only:
                file_path = str(Path(path_str) / filename_only)
            else:
                file_path = file_col_value or filename_only or path_str

            if not filename_only:
                continue
            if (not suite or not category) and not soft:
                continue
            suite = suite or ""
            category = category or ""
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

            key: ExampleKey = filename_only if soft else (filename_only, suite, category)
            if key in duplicates:
                continue
            if key in results:
                # soft 模式下重复 filename：标记并跳过该 filename
                if soft:
                    duplicates.add(key)
                    results.pop(key, None)
                continue
            results[key] = ExampleResult(
                result=derived,
                source_consistency=consistency,
                suite=suite,
                path=file_path,
                category=category,
            )

        return results, duplicates
    finally:
        wb.close()


def normalize_label(xlsx_path: Path) -> str:
    label = xlsx_path.stem.strip()
    if not label:
        return "report"
    return label.replace(" ", "_")


def compare_results(
    a: Dict[ExampleKey, ExampleResult],
    b: Dict[ExampleKey, ExampleResult],
    skip_keys: Set[ExampleKey],
    soft: bool,
) -> List[Tuple[str, str, str, str, str, str, str, str]]:
    rows: List[Tuple[str, str, str, str, str, str, str, str]] = []
    keys = sorted((set(a.keys()) & set(b.keys())) - skip_keys)

    for key in keys:
        res_a = a.get(key)
        res_b = b.get(key)

        if soft:
            filename = str(key)
            suite_val = res_a.suite if res_a else (res_b.suite if res_b else "")
            category_val = res_a.category if res_a else (res_b.category if res_b else "")
        else:
            filename, suite_val, category_val = key  # type: ignore[misc]

        if not res_a or not res_b:
            # should not happen with intersection, but guard in case of filtering mismatch
            continue

        combined = "Consistent" if res_a.result == res_b.result else "Conflict"

        rows.append(
            (
                filename,
                suite_val,
                category_val,
                combined,
                res_a.path if res_a else "",
                res_a.result if res_a else "",
                res_b.path if res_b else "",
                res_b.result if res_b else "",
            )
        )
    return rows


def write_output(
    output_path: Path,
    rows: List[Tuple[str, str, str, str, str, str, str, str]],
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
        f"path_{label_a}",
        f"result_{label_a}",
        f"path_{label_b}",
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

    results_a, duplicates_a = load_results(args.xlsx_a, soft=args.soft)
    results_b, duplicates_b = load_results(args.xlsx_b, soft=args.soft)

    skip_keys: Set[ExampleKey] = set()
    if args.soft:
        skip_keys = duplicates_a | duplicates_b
        if skip_keys:
            print(f"soft mode: skipped {len(skip_keys)} filename(s) due to duplicates", file=sys.stderr)

    rows = compare_results(results_a, results_b, skip_keys=skip_keys, soft=args.soft)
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
