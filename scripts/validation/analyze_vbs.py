#!/usr/bin/env python3
"""Recompute VBS coverage from submitted results, including normalized controls."""

import argparse
import collections
import csv
import hashlib
import json
from pathlib import Path


SOLVERS = ("transmt", "z3-noodler", "z3", "cvc5", "ostrich")
DECIDED = {"SAT", "UNSAT"}


def read_tsv(path):
    with path.open() as handle:
        return list(csv.DictReader(handle, delimiter="\t"))


def distribution(values):
    return dict(sorted(collections.Counter(values).items()))


def analyze(data):
    population = set(data["transmt"])
    assert all(set(rows) == population for rows in data.values())
    solved = {
        solver: {path for path, row in rows.items() if row["status"] in DECIDED}
        for solver, rows in data.items()
    }
    baseline_union = set.union(*(solved[solver] for solver in SOLVERS[1:]))
    all_union = baseline_union | solved["transmt"]
    misses = population - solved["transmt"]
    rescues = baseline_union & misses
    conflicts = []
    rescue_rows = []
    for path in sorted(population):
        verdicts = {
            solver: data[solver][path]["status"]
            for solver in SOLVERS if path in solved[solver]
        }
        if len(set(verdicts.values())) > 1:
            conflicts.append({"source_path": path, "verdicts": verdicts})
        if path in rescues:
            rescue_rows.append({
                "source_path": path,
                "family": data["transmt"][path]["family"],
                "transmt_status": data["transmt"][path]["status"],
                "baseline_status": next(iter(verdicts.values())),
                "solvers": ",".join(verdicts),
            })
    miss_breakdown = collections.Counter(
        (data["transmt"][path]["family"], data["transmt"][path]["status"])
        for path in misses
    )
    summary = {
        "population": len(population),
        "solved_by_solver": {solver: len(solved[solver]) for solver in SOLVERS},
        "baseline_vbs": len(baseline_union),
        "vbs_with_transmt": len(all_union),
        "transmt_unique_decisions": len(solved["transmt"] - baseline_union),
        "transmt_misses": len(misses),
        "baseline_rescues_of_transmt_misses": len(rescues),
        "still_unsolved_by_all": len(population - all_union),
        "rescues_by_baseline": {
            solver: len(solved[solver] & misses) for solver in SOLVERS[1:]
        },
        "rescues_by_family": distribution(row["family"] for row in rescue_rows),
        "rescues_by_status": distribution(row["baseline_status"] for row in rescue_rows),
        "transmt_misses_by_family_and_status": [
            {"family": family, "status": status, "count": count}
            for (family, status), count in sorted(miss_breakdown.items())
        ],
        "opposite_verdict_count": len(conflicts),
        "opposite_verdicts": conflicts,
    }
    assert not conflicts, conflicts
    return summary, rescue_rows


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--repo", type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument("--out", type=Path, default=Path(__file__).resolve().parents[2] / "experiment-results/07-additional-experiments/vbs-analysis")
    args = parser.parse_args()
    root = args.repo.resolve()
    results = root / "experiment-results"
    inputs = [results / "01-main-comparison" / solver / "results.tsv" for solver in SOLVERS]
    control = results / "06-splitsmt-normalized-control/results.tsv"
    inputs.append(control)
    provenance = [
        {"path": str(path.relative_to(root)), "sha256": hashlib.sha256(path.read_bytes()).hexdigest()}
        for path in inputs
    ]
    raw = {}
    for solver, path in zip(SOLVERS, inputs):
        rows = read_tsv(path)
        raw[solver] = {row["source_path"]: row for row in rows}
        assert len(raw[solver]) == len(rows), (solver, "duplicate source_path")
    raw_summary, raw_rescues = analyze(raw)
    normalized = {solver: dict(rows) for solver, rows in raw.items()}
    replacements = []
    for row in read_tsv(control):
        solver = {"full-cvc5": "cvc5", "full-ostrich": "ostrich"}[row["config"]]
        path = row["source_path"]
        assert normalized[solver][path]["status"] == "ERROR", (solver, path)
        replacements.append({"solver": solver, "source_path": path, "status": row["status"]})
        normalized[solver][path] = {**normalized[solver][path], **row}
    normalized_summary, normalized_rescues = analyze(normalized)
    raw_rescue_paths = {row["source_path"] for row in raw_rescues}
    report = {
        "method": "Coverage union over SAT/UNSAT; all other outcomes unsolved; exact source_path join; pairwise opposite-verdict check over every input.",
        "normalization": "Only submitted cvc5/OSTRICH ERROR rows are replaced by existing compatibility-normalized control outcomes; this is not a new solver run.",
        "failure_taxonomy_limit": "UNKNOWN/TIMEOUT/ERROR are observed outcomes, not causal classifications of unsupported structure or failed abstraction.",
        "inputs": provenance,
        "raw": raw_summary,
        "normalized": normalized_summary,
        "control_replacement_counts": distribution(row["solver"] for row in replacements),
        "control_outcomes_by_solver": {
            solver: distribution(row["status"] for row in replacements if row["solver"] == solver)
            for solver in ("cvc5", "ostrich")
        },
        "new_rescues_after_normalization": [
            row["source_path"] for row in normalized_rescues if row["source_path"] not in raw_rescue_paths
        ],
    }
    args.out.mkdir(parents=True, exist_ok=True)
    (args.out / "vbs-summary.json").write_text(json.dumps(report, indent=2) + "\n")
    for name, rows in (("raw", raw_rescues), ("normalized", normalized_rescues)):
        with (args.out / f"vbs-{name}-rescues.tsv").open("w", newline="") as handle:
            writer = csv.DictWriter(handle, fieldnames=("source_path", "family", "transmt_status", "baseline_status", "solvers"), delimiter="\t", lineterminator="\n")
            writer.writeheader()
            writer.writerows(rows)
    print(json.dumps({"raw": raw_summary, "normalized": normalized_summary}, indent=2))


if __name__ == "__main__":
    main()
