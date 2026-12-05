#!/usr/bin/env python3
"""Run the normalized SplitSMT fairness control for every baseline ERROR row."""

from __future__ import annotations

import argparse
import csv
import hashlib
import subprocess
import time
from collections import Counter
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

from normalize_smtlib import normalize


CONFIGS = {
    "full-cvc5": "cvc5",
    "full-ostrich": "ostrich",
}


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def write_tsv(filename: Path, rows: list[dict[str, object]]) -> None:
    if not rows:
        raise ValueError(f"refusing to write empty table: {filename}")
    filename.parent.mkdir(parents=True, exist_ok=True)
    with filename.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(
            handle,
            fieldnames=list(rows[0]),
            delimiter="\t",
            extrasaction="raise",
            lineterminator="\n",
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


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--errors-tsv", required=True, type=Path)
    parser.add_argument("--benchmark-root", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--cvc5-wrapper", required=True, type=Path)
    parser.add_argument("--ostrich-wrapper", required=True, type=Path)
    parser.add_argument(
        "--config",
        action="append",
        choices=tuple(CONFIGS),
        help="run only the selected configuration; repeat to select more than one",
    )
    parser.add_argument("--timeout", type=int, default=1200)
    parser.add_argument("--jobs", type=int, default=38)
    args = parser.parse_args()

    selected_configs = set(args.config or CONFIGS)
    wrappers = {
        "full-cvc5": args.cvc5_wrapper.resolve(),
        "full-ostrich": args.ostrich_wrapper.resolve(),
    }
    wrappers = {
        config: wrapper
        for config, wrapper in wrappers.items()
        if config in selected_configs
    }
    with args.errors_tsv.open(encoding="utf-8", newline="") as handle:
        rows = [
            row
            for row in csv.DictReader(handle, delimiter="\t")
            if row.get("config") in selected_configs
        ]
    counts = Counter(row["config"] for row in rows)
    expected_counts = Counter(
        {
            config: {"full-cvc5": 14, "full-ostrich": 24}[config]
            for config in selected_configs
        }
    )
    if counts != expected_counts:
        raise ValueError(f"unexpected ERROR population: {dict(counts)}")

    args.out.mkdir(parents=True, exist_ok=True)
    normalized_by_source: dict[str, Path] = {}
    manifest: list[dict[str, object]] = []
    for source_path in sorted({row["source_path"] for row in rows}):
        source = args.benchmark_root / source_path
        original = source.read_bytes()
        rewritten, rewrites = normalize(original.decode(errors="replace"))
        relative = Path(source_path)
        destination = args.out / "normalized" / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_text(rewritten, encoding="utf-8")
        normalized_by_source[source_path] = destination
        manifest.append(
            {
                "source_path": source_path,
                "normalized_path": (Path("normalized") / relative).as_posix(),
                "rewrites": ";".join(rewrites) or "(none)",
                "changed": int(bool(rewrites)),
                "original_sha256": digest(original),
                "normalized_sha256": digest(rewritten.encode()),
            }
        )
    write_tsv(args.out / "manifest.tsv", manifest)

    provenance: list[dict[str, object]] = []
    for config, wrapper in wrappers.items():
        resolved = subprocess.run(
            [str(wrapper), "--print-binary"],
            check=True,
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
        ).stdout.strip()
        binary = Path(resolved)
        version = subprocess.run(
            [str(binary), "--version"],
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            timeout=20,
        ).stdout.replace("\t", " ").replace("\n", " | ").strip()[:500]
        provenance.append(
            {
                "config": config,
                "binary": binary.name,
                "binary_sha256": digest(binary.read_bytes()),
                "version": version,
            }
        )
    write_tsv(args.out / "provenance.tsv", provenance)

    partial = args.out / "partial"
    partial.mkdir(exist_ok=True)

    def run(row: dict[str, str]) -> dict[str, object]:
        config = row["config"]
        source_path = row["source_path"]
        normalized = normalized_by_source[source_path]
        job_id = digest(f"{config}\0{source_path}".encode())[:16]
        started = time.monotonic()
        timed_out = False
        try:
            process = subprocess.run(
                [str(wrappers[config]), str(normalized), str(args.timeout)],
                text=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                timeout=args.timeout + 30,
            )
            output = process.stdout
            exit_code = process.returncode
        except subprocess.TimeoutExpired as error:
            timed_out = True
            output = (error.stdout or "") if isinstance(error.stdout, str) else ""
            exit_code = 124
        wall_seconds = time.monotonic() - started
        log_path = args.out / "logs" / f"{job_id}.out"
        log_path.parent.mkdir(exist_ok=True)
        log_path.write_text(output, encoding="utf-8")
        result = {
            "config": config,
            "source_path": source_path,
            "status": classify(output, exit_code, timed_out),
            "wall_seconds": f"{wall_seconds:.6f}",
            "exit_code": exit_code,
            "log": (Path("logs") / log_path.name).as_posix(),
        }
        write_tsv(partial / f"{job_id}.tsv", [result])
        return result

    results: list[dict[str, object]] = []
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        futures = [pool.submit(run, row) for row in rows]
        for future in as_completed(futures):
            result = future.result()
            results.append(result)
            print(
                f"{result['config']:<20} {result['status']:<7} "
                f"{result['source_path']}",
                flush=True,
            )
    results.sort(key=lambda row: (str(row["config"]), str(row["source_path"])))
    write_tsv(args.out / "results.tsv", results)

    summary: list[dict[str, object]] = []
    for config in CONFIGS:
        if config not in selected_configs:
            continue
        selected = [row for row in results if row["config"] == config]
        statuses = Counter(str(row["status"]) for row in selected)
        summary.append(
            {
                "config": config,
                "n": len(selected),
                "sat": statuses["SAT"],
                "unsat": statuses["UNSAT"],
                "unknown": statuses["UNKNOWN"],
                "timeout": statuses["TIMEOUT"],
                "error": statuses["ERROR"],
            }
        )
    write_tsv(args.out / "summary.tsv", summary)
    print(f"complete: {args.out / 'results.tsv'}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
