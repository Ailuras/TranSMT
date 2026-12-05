#!/usr/bin/env python3
"""Export and independently replay TranSMT's PCP factor-flow obligations.

The driver selects the 254 PCP UNSAT verdicts unique to TranSMT, reruns each
input with Parikh disabled, and asks TranSMT to serialize the exact order-four
QF_LIA obligation submitted by factor flow.  It then replays every exported
query with unmodified Z3 and cvc5 binaries.

The C++ exporter is opt-in through TRANSMT_PCP_DUMP.  Normal solver runs are
unchanged when that environment variable is absent.
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import json
import os
import re
import subprocess
import time
from collections import Counter
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path


EXPECTED_PCP = 254
EXPECTED_REPORTED_RULES = Counter(
    {
        "pcp-4gram-flow-conflict": 240,
        "pcp-parikh-kernel-conflict": 14,
    }
)
STAT_LINE = re.compile(r":([a-zA-Z0-9_\-]+)\s+([0-9]+(?:\.[0-9]+)?)")
FACTOR_STATS = (
    "transmt-factor-recognized",
    "transmt-factor-attempted",
    "transmt-factor-produced",
    "transmt-factor-consumed",
    "transmt-pcp-kgram-abstractions",
    "transmt-pcp-kgram-conflict",
)
MANIFEST_FIELDS = (
    "formula_id",
    "source_path",
    "source_sha256",
    "export_profile",
    "factor_order",
    "query_path",
    "query_sha256",
)
RESULT_FIELDS = (
    *MANIFEST_FIELDS,
    "transmt_status",
    "transmt_wall_seconds",
    *FACTOR_STATS,
    "z3_status",
    "z3_wall_seconds",
    "cvc5_status",
    "cvc5_wall_seconds",
    "transmt_log",
    "z3_log",
    "cvc5_log",
    "validation_status",
    "detail",
)


def sha256_path(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def stable_id(value: str) -> str:
    return hashlib.sha256(value.encode()).hexdigest()[:16]


def write_tsv(path: Path, fields: tuple[str, ...], rows: list[dict[str, object]]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(
            handle, fieldnames=fields, delimiter="\t", lineterminator="\n"
        )
        writer.writeheader()
        writer.writerows(rows)


def classify(output: str, exit_code: int, timed_out: bool) -> str:
    if timed_out or exit_code in (124, 137):
        return "TIMEOUT"
    for line in output.splitlines():
        token = line.strip().lower()
        if token in {"sat", "unsat", "unknown"}:
            return token.upper()
    return "ERROR"


def run_command(
    command: list[str],
    timeout: int,
    env: dict[str, str] | None = None,
) -> tuple[str, float, int, str]:
    started = time.monotonic()
    timed_out = False
    try:
        completed = subprocess.run(
            command,
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            timeout=timeout + 30,
            env=env,
        )
        output = completed.stdout
        exit_code = completed.returncode
    except subprocess.TimeoutExpired as error:
        timed_out = True
        output = error.stdout if isinstance(error.stdout, str) else ""
        exit_code = 124
    wall_seconds = time.monotonic() - started
    return classify(output, exit_code, timed_out), wall_seconds, exit_code, output


def resolve_provenance(role: str, wrapper: Path) -> dict[str, object]:
    resolved = subprocess.run(
        [str(wrapper), "--print-binary"],
        check=True,
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    ).stdout.strip()
    binary = Path(resolved).resolve()
    version = subprocess.run(
        [str(binary), "--version"],
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        timeout=20,
    ).stdout.replace("\t", " ").replace("\n", " | ").strip()[:500]
    return {
        "role": role,
        "wrapper": wrapper.name,
        "wrapper_sha256": sha256_path(wrapper),
        "binary": binary.name,
        "binary_sha256": sha256_path(binary),
        "version": version,
    }


def read_population(path: Path, limit: int | None) -> list[dict[str, str]]:
    with path.open(encoding="utf-8", newline="") as handle:
        rows = [
            row
            for row in csv.DictReader(handle, delimiter="\t")
            if row.get("family") == "PCP"
            and row.get("expected_status") == "UNSAT"
        ]
    rows.sort(key=lambda row: row["formula_id"])
    if limit is not None:
        rows = rows[:limit]
    expected = limit if limit is not None else EXPECTED_PCP
    if len(rows) != expected:
        raise ValueError(f"selected {len(rows)} PCP rows, expected {expected}")
    if limit is None:
        distribution = Counter(row["rule_id"] for row in rows)
        if distribution != EXPECTED_REPORTED_RULES:
            raise ValueError(
                f"reported PCP rule distribution differs: {dict(distribution)}"
            )
    return rows


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verdicts-tsv", required=True, type=Path)
    parser.add_argument("--benchmark-root", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--transmt-wrapper", required=True, type=Path)
    parser.add_argument("--z3-wrapper", required=True, type=Path)
    parser.add_argument("--cvc5-wrapper", required=True, type=Path)
    parser.add_argument("--generation-timeout", type=int, default=120)
    parser.add_argument("--solver-timeout", type=int, default=120)
    parser.add_argument("--jobs", type=int, default=32)
    parser.add_argument("--limit", type=int)
    parser.add_argument("--resume", action="store_true")
    args = parser.parse_args()

    if args.limit is not None and args.limit < 1:
        raise ValueError("--limit must be positive")
    wrappers = {
        "transmt": args.transmt_wrapper.resolve(),
        "z3": args.z3_wrapper.resolve(),
        "cvc5": args.cvc5_wrapper.resolve(),
    }
    for role, wrapper in wrappers.items():
        if not wrapper.is_file():
            raise ValueError(f"{role} wrapper is missing: {wrapper}")

    population = read_population(args.verdicts_tsv, args.limit)
    args.out.mkdir(parents=True, exist_ok=True)
    (args.out / "queries").mkdir(exist_ok=True)
    (args.out / "logs").mkdir(exist_ok=True)
    (args.out / "partial").mkdir(exist_ok=True)

    provenance = [
        resolve_provenance(role, wrapper) for role, wrapper in wrappers.items()
    ]
    write_tsv(
        args.out / "provenance.tsv",
        (
            "role",
            "wrapper",
            "wrapper_sha256",
            "binary",
            "binary_sha256",
            "version",
        ),
        provenance,
    )

    def validate_one(row: dict[str, str]) -> dict[str, object]:
        job_id = stable_id(row["formula_id"])
        partial_path = args.out / "partial" / f"{job_id}.json"
        if args.resume and partial_path.is_file():
            cached = json.loads(partial_path.read_text(encoding="utf-8"))
            query = args.out / cached["query_path"]
            if query.is_file() and sha256_path(query) == cached["query_sha256"]:
                return cached

        source = args.benchmark_root / row["source_path"]
        if not source.is_file():
            raise ValueError(f"missing benchmark: {source}")
        source_digest = sha256_path(source)
        if source_digest != row["source_sha256"]:
            raise ValueError(f"benchmark hash mismatch: {row['source_path']}")

        query_rel = Path("queries") / f"{job_id}.smt2"
        query = args.out / query_rel
        log_rel = {
            role: Path("logs") / f"{job_id}.{role}.out"
            for role in wrappers
        }
        env = dict(os.environ)
        env["TRANSMT_PCP_DUMP"] = str(query.resolve())
        env["TRANSMT_STATISTICS"] = "1"
        transmt_status, transmt_wall, _, transmt_output = run_command(
            [
                str(wrappers["transmt"]),
                "--profile",
                "no-parikh",
                "--timeout",
                str(args.generation_timeout),
                str(source),
            ],
            args.generation_timeout,
            env,
        )
        (args.out / log_rel["transmt"]).write_text(
            transmt_output, encoding="utf-8"
        )

        stats = {name: 0 for name in FACTOR_STATS}
        for name, value in STAT_LINE.findall(transmt_output):
            if name in stats:
                stats[name] = int(float(value))

        detail: list[str] = []
        if not query.is_file():
            detail.append("query-not-exported")
            query_digest = ""
            query_text = ""
        else:
            query_digest = sha256_path(query)
            query_text = query.read_text(encoding="utf-8")
            if "(set-logic QF_LIA)" not in query_text:
                detail.append("logic-not-qf-lia")
            if "(check-sat)" not in query_text:
                detail.append("missing-check-sat")
            if "String" in query_text or "str." in query_text:
                detail.append("non-arithmetic-symbol")

        solver_results: dict[str, tuple[str, float]] = {}
        for role in ("z3", "cvc5"):
            if not query.is_file():
                solver_results[role] = ("NOT_RUN", 0.0)
                output = "query was not exported\n"
            else:
                status, wall, _, output = run_command(
                    [str(wrappers[role]), str(query), str(args.solver_timeout)],
                    args.solver_timeout,
                )
                solver_results[role] = (status, wall)
            (args.out / log_rel[role]).write_text(output, encoding="utf-8")

        if transmt_status != "UNSAT":
            detail.append(f"transmt-{transmt_status.lower()}")
        for name in FACTOR_STATS:
            if stats[name] < 1:
                detail.append(f"missing-{name}")
        for role in ("z3", "cvc5"):
            if solver_results[role][0] != "UNSAT":
                detail.append(f"{role}-{solver_results[role][0].lower()}")

        result: dict[str, object] = {
            "formula_id": row["formula_id"],
            "source_path": row["source_path"],
            "source_sha256": source_digest,
            "export_profile": "no-parikh",
            "factor_order": 4,
            "query_path": query_rel.as_posix(),
            "query_sha256": query_digest,
            "transmt_status": transmt_status,
            "transmt_wall_seconds": f"{transmt_wall:.6f}",
            **stats,
            "z3_status": solver_results["z3"][0],
            "z3_wall_seconds": f"{solver_results['z3'][1]:.6f}",
            "cvc5_status": solver_results["cvc5"][0],
            "cvc5_wall_seconds": f"{solver_results['cvc5'][1]:.6f}",
            "transmt_log": log_rel["transmt"].as_posix(),
            "z3_log": log_rel["z3"].as_posix(),
            "cvc5_log": log_rel["cvc5"].as_posix(),
            "validation_status": "PASS" if not detail else "FAIL",
            "detail": ";".join(detail) or "(none)",
        }
        partial_path.write_text(
            json.dumps(result, indent=2, sort_keys=True) + "\n",
            encoding="utf-8",
        )
        return result

    results: list[dict[str, object]] = []
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        futures = {pool.submit(validate_one, row): row for row in population}
        for future in as_completed(futures):
            row = futures[future]
            try:
                result = future.result()
            except Exception as error:  # preserve every failed job in the audit
                result = {field: "" for field in RESULT_FIELDS}
                result.update(
                    {
                        "formula_id": row["formula_id"],
                        "source_path": row["source_path"],
                        "source_sha256": row["source_sha256"],
                        "export_profile": "no-parikh",
                        "factor_order": 4,
                        "validation_status": "FAIL",
                        "detail": f"exception:{type(error).__name__}:{error}",
                    }
                )
            results.append(result)
            print(
                f"{result['validation_status']:<4} "
                f"z3={result['z3_status'] or '-':<7} "
                f"cvc5={result['cvc5_status'] or '-':<7} "
                f"{result['source_path']}",
                flush=True,
            )

    results.sort(key=lambda result: str(result["formula_id"]))
    manifest = [{field: row[field] for field in MANIFEST_FIELDS} for row in results]
    write_tsv(args.out / "manifest.tsv", MANIFEST_FIELDS, manifest)
    write_tsv(args.out / "results.tsv", RESULT_FIELDS, results)

    validation_counts = Counter(str(row["validation_status"]) for row in results)
    summary = [
        {"metric": "population", "value": len(results)},
        {
            "metric": "queries_exported",
            "value": sum(bool(row["query_sha256"]) for row in results),
        },
        {
            "metric": "transmt_unsat",
            "value": sum(row["transmt_status"] == "UNSAT" for row in results),
        },
        {
            "metric": "z3_unsat",
            "value": sum(row["z3_status"] == "UNSAT" for row in results),
        },
        {
            "metric": "cvc5_unsat",
            "value": sum(row["cvc5_status"] == "UNSAT" for row in results),
        },
        {"metric": "validation_pass", "value": validation_counts["PASS"]},
        {"metric": "validation_fail", "value": validation_counts["FAIL"]},
    ]
    write_tsv(args.out / "summary.tsv", ("metric", "value"), summary)
    print(
        f"complete: PASS={validation_counts['PASS']} "
        f"FAIL={validation_counts['FAIL']} out={args.out}",
        flush=True,
    )
    return 0 if validation_counts["PASS"] == len(results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
