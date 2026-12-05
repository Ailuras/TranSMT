#!/usr/bin/env python3
"""E1 / E3 drivers for the TranSMT verdict-soundness checks.

E1  known-solution regression
    Runs the full profile on instances whose ground truth is SAT.  Any `unsat`
    verdict is a soundness defect.  Also records the factor/parikh producer
    counters so the run can be shown to be NON-VACUOUS: if the analysis never
    recognised these instances, "no unsat" says nothing about the analysis.

E3  independent corroboration on pcp-3-3-random
    On that subfamily the host decides every instance without the PCP analyses
    (ablation-no-pcp answers unsat on all 500), so the host derivation is an
    INDEPENDENT path to the same conclusion.  This run reports, per instance,
    whether the factor rule fired and whether its verdict agrees with the
    host-only verdict.  Any disagreement is a defect.

Usage:
    python3 run_soundness_checks.py e1 --instances benchmarks/generated/pcp-known-sat
    python3 run_soundness_checks.py e3 --instances benchmarks/SMTLIB-String/replace-all/QF_S/20250403-pcp-string/pcp-3-3-random
"""

from __future__ import annotations

import argparse
import csv
import os
import re
import subprocess
import sys
import time
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
WRAPPER = REPO_ROOT / "scripts" / "solvers" / "transmt.sh"

STAT_LINE = re.compile(r":([a-zA-Z0-9_\-]+)\s+([0-9]+(?:\.[0-9]+)?)")
COUNTERS = (
    "transmt-factor-recognized",
    "transmt-factor-attempted",
    "transmt-factor-produced",
    "transmt-factor-consumed",
    "transmt-parikh-recognized",
    "transmt-parikh-attempted",
    "transmt-pcp-kgram-abstractions",
    "transmt-pcp-kgram-conflict",
)


def run_one(smt_file: Path, profile: str, timeout: float) -> dict:
    env = dict(os.environ)
    env["TRANSMT_STATISTICS"] = "1"
    started = time.monotonic()
    try:
        completed = subprocess.run(
            [str(WRAPPER), "--profile", profile, "--timeout", str(timeout), str(smt_file)],
            capture_output=True,
            text=True,
            env=env,
            timeout=timeout + 30,
        )
        stdout = completed.stdout
        exit_code = completed.returncode
    except subprocess.TimeoutExpired:
        stdout, exit_code = "", -1
    elapsed = time.monotonic() - started

    verdict = "unknown"
    for line in stdout.splitlines():
        token = line.strip()
        if token in ("sat", "unsat", "unknown"):
            verdict = token
            break
    if exit_code == -1:
        verdict = "timeout"

    stats = {name: 0 for name in COUNTERS}
    for name, value in STAT_LINE.findall(stdout):
        if name in stats:
            stats[name] = int(float(value))

    row = {"verdict": verdict, "wall_seconds": round(elapsed, 3), "exit_code": exit_code}
    row.update({name.replace("transmt-", "").replace("-", "_"): stats[name] for name in COUNTERS})
    return row


def write_tsv(path: Path, rows: list[dict]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=list(rows[0].keys()), delimiter="\t")
        writer.writeheader()
        writer.writerows(rows)


def mode_e1(args) -> int:
    instances = Path(args.instances)
    manifest = instances / "manifest.tsv"
    if not manifest.exists():
        print(f"missing manifest: {manifest}", file=sys.stderr)
        return 2
    entries = list(csv.DictReader(manifest.open(), delimiter="\t"))

    rows = []
    for entry in entries:
        smt_file = instances / entry["file"]
        result = run_one(smt_file, "full", args.timeout)
        rows.append(
            {
                "file": entry["file"],
                "ground_truth": "sat",
                "solution_selector_word": entry["solution_selector_word"],
                "solution_length": entry["solution_length"],
                **result,
            }
        )
        print(f"{entry['file']}\t{result['verdict']}\t{result['wall_seconds']}s", flush=True)

    out = Path(args.out or (instances / "e1-results.tsv"))
    write_tsv(out, rows)

    unsound = [r for r in rows if r["verdict"] == "unsat"]
    recognized = [r for r in rows if r["factor_recognized"] > 0]
    attempted = [r for r in rows if r["factor_attempted"] > 0]
    verdicts: dict[str, int] = {}
    for row in rows:
        verdicts[row["verdict"]] = verdicts.get(row["verdict"], 0) + 1

    print()
    print(f"[E1] instances                : {len(rows)}")
    print(f"[E1] verdicts                 : {verdicts}")
    print(f"[E1] factor analysis recognized: {len(recognized)}/{len(rows)}")
    print(f"[E1] factor analysis attempted : {len(attempted)}/{len(rows)}")
    print(f"[E1] UNSOUND (unsat on sat)    : {len(unsound)}")
    print(f"[E1] results                   : {out}")

    if unsound:
        print("\nFAIL — soundness defect, these files have a known solution:", file=sys.stderr)
        for row in unsound[:20]:
            print(f"  {row['file']}  solution={row['solution_selector_word']}", file=sys.stderr)
        return 1
    if len(attempted) < len(rows) * args.min_engagement:
        print(
            f"\nWARN — the analysis engaged on only {len(attempted)}/{len(rows)} instances; "
            "a clean result here is weak evidence.  Report this number in the paper.",
            file=sys.stderr,
        )
        return 3
    print("\nPASS — no unsat verdict on any instance with a known solution")
    return 0


def mode_e3(args) -> int:
    instances = sorted(Path(args.instances).glob("*.smt2"))
    if not instances:
        print(f"no .smt2 files under {args.instances}", file=sys.stderr)
        return 2

    rows = []
    for smt_file in instances:
        full = run_one(smt_file, "full", args.timeout)
        host = run_one(smt_file, "no-pcp", args.timeout)
        rows.append(
            {
                "file": smt_file.name,
                "transmt_verdict": full["verdict"],
                "host_only_verdict": host["verdict"],
                "factor_consumed": full["factor_consumed"],
                "kgram_conflict": full["pcp_kgram_conflict"],
                "parikh_attempted": full["parikh_attempted"],
                "transmt_wall": full["wall_seconds"],
                "host_wall": host["wall_seconds"],
            }
        )
        print(
            f"{smt_file.name}\t{full['verdict']}\thost={host['verdict']}"
            f"\tfactor_consumed={full['factor_consumed']}",
            flush=True,
        )

    out = Path(args.out or (REPO_ROOT / "results" / "e3-pcp-3-3-random.tsv"))
    write_tsv(out, rows)

    decided_both = [
        r
        for r in rows
        if r["transmt_verdict"] in ("sat", "unsat") and r["host_only_verdict"] in ("sat", "unsat")
    ]
    disagreements = [r for r in decided_both if r["transmt_verdict"] != r["host_only_verdict"]]
    fired = [r for r in rows if r["factor_consumed"] > 0]
    corroborated = [
        r
        for r in fired
        if r["host_only_verdict"] in ("sat", "unsat")
        and r["transmt_verdict"] == r["host_only_verdict"]
    ]

    print()
    print(f"[E3] instances                       : {len(rows)}")
    print(f"[E3] decided by both configurations  : {len(decided_both)}")
    print(f"[E3] factor rule fired               : {len(fired)}")
    print(f"[E3] fired AND independently confirmed: {len(corroborated)}")
    print(f"[E3] DISAGREEMENTS                   : {len(disagreements)}")
    print(f"[E3] results                         : {out}")

    if disagreements:
        print("\nFAIL — the factor rule contradicts the host-only derivation:", file=sys.stderr)
        for row in disagreements[:20]:
            print(f"  {row['file']}  transmt={row['transmt_verdict']} host={row['host_only_verdict']}", file=sys.stderr)
        return 1
    if not fired:
        print(
            "\nWARN — the factor rule never fired on this subfamily, so this run "
            "provides no corroboration.  Report that instead of claiming agreement.",
            file=sys.stderr,
        )
        return 3
    print(f"\nPASS — {len(corroborated)} independently corroborated firings, 0 contradictions")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="mode", required=True)

    e1 = sub.add_parser("e1", help="known-solution regression")
    e1.add_argument("--instances", required=True)
    e1.add_argument("--timeout", type=float, default=120.0)
    e1.add_argument("--min-engagement", type=float, default=0.8)
    e1.add_argument("--out")
    e1.set_defaults(func=mode_e1)

    e3 = sub.add_parser("e3", help="independent corroboration on pcp-3-3-random")
    e3.add_argument("--instances", required=True)
    e3.add_argument("--timeout", type=float, default=120.0)
    e3.add_argument("--out")
    e3.set_defaults(func=mode_e3)

    args = parser.parse_args()
    return args.func(args)


if __name__ == "__main__":
    raise SystemExit(main())
