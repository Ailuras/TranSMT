#!/usr/bin/env python3
"""Recompute aggregate evaluation tables and diagnostic views.

The script computes runtimes on common decided sets, per-family PAR-2,
family-macro averages, solver errors, and decisions that differ between the
combined and single-component PCP ablations.

Usage:
    python3 analyze_results.py --tree /tmp/rx/results --out results/analysis
"""

from __future__ import annotations

import argparse
import csv
import json
from collections import Counter, defaultdict
from pathlib import Path

TIMEOUT_LIMIT = 1200.0
PAR_FACTOR = 2

BASELINES = ["full-z3", "full-cvc5", "full-ostrich", "full-z3-noodler"]
HOST = "full-z3-noodler"
SYSTEM = "full-transmt"
ABLATIONS = [
    "ablation-no-pcp",
    "ablation-no-parikh",
    "ablation-no-factor",
    "ablation-no-witness",
    "ablation-no-path",
    "ablation-no-local",
]
DECIDED = ("SAT", "UNSAT")


def load(tree: Path, config: str) -> dict[str, dict]:
    path = tree / config / "tsv" / "results.tsv"
    if not path.exists():
        return {}
    rows = {}
    for row in csv.DictReader(path.open(), delimiter="\t"):
        row["wall_seconds"] = float(row["wall_seconds"])
        rows[row["source_path"]] = row
    return rows


def subfamily(source_path: str, family: str) -> str:
    """Split PCP into its two generator subdirectories; leave others intact."""
    if family != "PCP":
        return family
    parts = source_path.split("/")
    return f"PCP/{parts[-2]}" if len(parts) >= 2 else family


def par2(rows) -> float:
    if not rows:
        return float("nan")
    total = sum(
        r["wall_seconds"] if r["status"] in DECIDED else PAR_FACTOR * TIMEOUT_LIMIT
        for r in rows
    )
    return total / len(rows)


def summarize(name: str, rows: dict[str, dict]) -> dict:
    values = list(rows.values())
    counts = Counter(r["status"] for r in values)
    decided = [r for r in values if r["status"] in DECIDED]
    sat = [r for r in decided if r["status"] == "SAT"]
    unsat = [r for r in decided if r["status"] == "UNSAT"]
    return {
        "config": name,
        "n": len(values),
        "sat": len(sat),
        "unsat": len(unsat),
        "decided": len(decided),
        "unknown": counts.get("UNKNOWN", 0),
        "timeout": counts.get("TIMEOUT", 0),
        "error": counts.get("ERROR", 0),
        "mean_own_sat": round(sum(r["wall_seconds"] for r in sat) / len(sat), 2) if sat else None,
        "mean_own_unsat": round(sum(r["wall_seconds"] for r in unsat) / len(unsat), 2) if unsat else None,
        "par2": round(par2(values), 2),
    }


def common_set_means(reference: dict, other: dict) -> dict:
    """Mean runtime of both systems restricted to formulas both decide identically."""
    keys = [
        k
        for k in reference
        if k in other
        and reference[k]["status"] in DECIDED
        and other[k]["status"] == reference[k]["status"]
    ]
    if not keys:
        return {}
    return {
        "common_n": len(keys),
        "ref_mean": round(sum(reference[k]["wall_seconds"] for k in keys) / len(keys), 3),
        "other_mean": round(sum(other[k]["wall_seconds"] for k in keys) / len(keys), 3),
        "ref_par2": round(par2([reference[k] for k in keys]), 3),
        "other_par2": round(par2([other[k] for k in keys]), 3),
    }


def per_family(rows: dict[str, dict], split_pcp: bool) -> dict[str, dict]:
    buckets: dict[str, list] = defaultdict(list)
    for key, row in rows.items():
        fam = subfamily(key, row["family"]) if split_pcp else row["family"]
        buckets[fam].append(row)
    out = {}
    for fam, items in sorted(buckets.items()):
        decided = [r for r in items if r["status"] in DECIDED]
        out[fam] = {
            "n": len(items),
            "sat": sum(1 for r in decided if r["status"] == "SAT"),
            "unsat": sum(1 for r in decided if r["status"] == "UNSAT"),
            "decided": len(decided),
            "par2": round(par2(items), 2),
        }
    return out


def error_report(tree: Path, config: str, rows: dict[str, dict]) -> list[dict]:
    out = []
    for key, row in rows.items():
        if row["status"] != "ERROR":
            continue
        cause = ""
        for column in ("stderr_log", "stdout_log"):
            rel = row.get(column) or ""
            if not rel:
                continue
            path = tree / config / rel
            if path.exists():
                text = path.read_text(errors="replace").strip().splitlines()
                if text:
                    cause = text[-1][:200]
                    break
        out.append(
            {
                "config": config,
                "family": row["family"],
                "source_path": key,
                "exit_code": row.get("exit_code", ""),
                "wall_seconds": row["wall_seconds"],
                "cause": cause,
            }
        )
    return out


def write_tsv(path: Path, rows: list[dict]) -> None:
    if not rows:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    # Rows may have heterogeneous keys (e.g., per-family PAR-2 when some
    # solvers decide no formulas in a family).  Preserve first-row order and
    # append any missing keys sorted at the end.
    fieldnames = list(rows[0].keys())
    seen = set(fieldnames)
    for row in rows[1:]:
        for key in row:
            if key not in seen:
                seen.add(key)
                fieldnames.append(key)
    with path.open("w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=fieldnames, delimiter="\t")
        writer.writeheader()
        writer.writerows(rows)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tree", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()

    configs = BASELINES + [SYSTEM] + ABLATIONS
    data = {c: load(args.tree, c) for c in configs}
    data = {c: rows for c, rows in data.items() if rows}
    args.out.mkdir(parents=True, exist_ok=True)

    # Overall summary.
    overall = [summarize(c, rows) for c, rows in data.items()]
    write_tsv(args.out / "overall.tsv", overall)
    print("== overall ==")
    print(f"{'config':<22}{'sat':>6}{'unsat':>7}{'decided':>9}{'unk':>6}{'to':>5}{'err':>5}{'PAR-2':>10}")
    for r in overall:
        print(
            f"{r['config']:<22}{r['sat']:>6}{r['unsat']:>7}{r['decided']:>9}"
            f"{r['unknown']:>6}{r['timeout']:>5}{r['error']:>5}{r['par2']:>10.2f}"
        )

    # Means restricted to the common decided set.
    print("\n== means on the common decided set (vs %s) ==" % SYSTEM)
    common_rows = []
    if SYSTEM in data:
        for c, rows in data.items():
            if c == SYSTEM:
                continue
            stats = common_set_means(data[SYSTEM], rows)
            if not stats:
                continue
            entry = {"pair": f"{SYSTEM} vs {c}", **stats}
            common_rows.append(entry)
            print(
                f"{c:<22} n={stats['common_n']:<6} "
                f"{SYSTEM}={stats['ref_mean']:<8} {c}={stats['other_mean']:<8}"
            )
        write_tsv(args.out / "common-decided-means.tsv", common_rows)

    # Per-family PAR-2 and macro average.
    print("\n== per-family PAR-2 (PCP split by subdirectory) ==")
    family_rows = []
    for c, rows in data.items():
        fams = per_family(rows, split_pcp=True)
        macro = sum(f["par2"] for f in fams.values()) / len(fams)
        micro = par2(list(rows.values()))
        line = {"config": c, "macro_par2": round(macro, 2), "micro_par2": round(micro, 2)}
        for fam, stats in fams.items():
            line[f"{fam}|n"] = stats["n"]
            line[f"{fam}|decided"] = stats["decided"]
            line[f"{fam}|par2"] = stats["par2"]
        family_rows.append(line)
        print(f"{c:<22} micro={micro:>8.2f}  macro={macro:>8.2f}")
    write_tsv(args.out / "per-family.tsv", family_rows)

    # ---- R3d: full gain table, including families with zero gain
    if SYSTEM in data and HOST in data:
        print("\n== gains vs host, all families (PCP split) ==")
        gain_rows = []
        fam_sys = per_family(data[SYSTEM], split_pcp=True)
        fam_host = per_family(data[HOST], split_pcp=True)
        for fam in sorted(set(fam_sys) | set(fam_host)):
            s, h = fam_sys.get(fam, {}), fam_host.get(fam, {})
            row = {
                "family": fam,
                "n": s.get("n", h.get("n", 0)),
                "host_sat": h.get("sat", 0),
                "host_unsat": h.get("unsat", 0),
                "sys_sat": s.get("sat", 0),
                "sys_unsat": s.get("unsat", 0),
                "gain_sat": s.get("sat", 0) - h.get("sat", 0),
                "gain_unsat": s.get("unsat", 0) - h.get("unsat", 0),
            }
            gain_rows.append(row)
            print(
                f"{fam:<24} N={row['n']:<6} host={row['host_sat']}/{row['host_unsat']:<8}"
                f" sys={row['sys_sat']}/{row['sys_unsat']:<8}"
                f" gain={row['gain_sat']:+d}/{row['gain_unsat']:+d}"
            )
        write_tsv(args.out / "gains-by-family.tsv", gain_rows)

    # Formulas decided by no-pcp but not by no-factor.
    print("\n== decisions lost between no-factor and no-pcp ==")
    lost = []
    if "ablation-no-factor" in data and "ablation-no-pcp" in data:
        a, b = data["ablation-no-factor"], data["ablation-no-pcp"]
        for key in b:
            if key not in a:
                continue
            if b[key]["status"] in DECIDED and a[key]["status"] not in DECIDED:
                lost.append(
                    {
                        "source_path": key,
                        "family": b[key]["family"],
                        "no_pcp_status": b[key]["status"],
                        "no_pcp_wall": b[key]["wall_seconds"],
                        "no_factor_status": a[key]["status"],
                        "no_factor_wall": a[key]["wall_seconds"],
                        "full_status": data.get(SYSTEM, {}).get(key, {}).get("status", ""),
                        "host_status": data.get(HOST, {}).get(key, {}).get("status", ""),
                    }
                )
        for row in lost:
            print(json.dumps(row, ensure_ascii=False))
        if not lost:
            print("(none)")
        write_tsv(args.out / "lost-decisions.tsv", lost)

    # Per-formula solver errors.
    print("\n== ERROR outcomes ==")
    errors = []
    for c in data:
        errors.extend(error_report(args.tree, c, data[c]))
    by_config = Counter((e["config"], e["family"]) for e in errors)
    for (c, fam), count in sorted(by_config.items()):
        print(f"{c:<22}{fam:<12}{count:>4}")
    causes = Counter(e["cause"][:80] for e in errors)
    for cause, count in causes.most_common(10):
        print(f"  [{count:>3}] {cause or '(empty log)'}")
    write_tsv(args.out / "errors.tsv", errors)

    print(f"\nwrote analysis to {args.out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
