#!/usr/bin/env python3
"""Generate paper-facing LaTeX data from the final aggregate analysis.

This script deliberately consumes only the immutable aggregate TSVs produced
for the jobs=200 run.  It does not launch solvers or modify experiment results.
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import os
import tempfile
from decimal import Decimal
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
FULL_CONFIGS = (
    ("full-z3", "FinalZThree", "Z3"),
    ("full-cvc5", "FinalCvcFive", "cvc5"),
    ("full-ostrich", "FinalOstrich", "OSTRICH"),
    ("full-z3-noodler", "FinalBase", "Z3-Noodler"),
    ("full-transmt", "FinalTool", r"\textbf{TranSMT}"),
)
ABLATIONS = (
    ("ablation-no-parikh", "FinalNoParikh", "no-parikh"),
    ("ablation-no-factor", "FinalNoFactor", "no-factor"),
    ("ablation-no-witness", "FinalNoWitness", "no-witness"),
    ("ablation-no-path", "FinalNoPath", "no-path"),
    ("ablation-no-local", "FinalNoLocal", "no-local"),
    ("ablation-no-pcp", "FinalNoPcp", "no-factor/parikh"),
)
FAMILY_ORDER = ("PCP", "RNA", "Transducer+", "WebApp", "SplitSMT")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--analysis",
        type=Path,
        default=ROOT / "results" / "analysis-20260727-jobs200",
    )
    parser.add_argument(
        "--numbers",
        type=Path,
        default=ROOT
        / "runs"
        / "paper-figures"
        / "evaluation-analysis-numbers.tex",
    )
    parser.add_argument(
        "--rows",
        type=Path,
        default=ROOT / "runs" / "paper-figures" / "evaluation-tables.tex",
    )
    return parser.parse_args()


def read_tsv(path: Path) -> list[dict[str, str]]:
    with path.open("r", encoding="utf-8", newline="") as handle:
        return list(csv.DictReader(handle, delimiter="\t"))


def index_unique(
    rows: list[dict[str, str]], key: str
) -> dict[str, dict[str, str]]:
    result: dict[str, dict[str, str]] = {}
    for row in rows:
        value = row[key]
        if value in result:
            raise ValueError(f"duplicate {key}={value}")
        result[value] = row
    return result


def latex_int(value: str | int) -> str:
    return f"{int(value):,}"


def latex_decimal(value: str, places: int = 2) -> str:
    quantum = Decimal(1).scaleb(-places)
    return f"{Decimal(value).quantize(quantum):.{places}f}"


def latex_time_delta(ref_mean: str, other_mean: str) -> str:
    delta = (Decimal(other_mean) - Decimal(ref_mean)).quantize(
        Decimal("0.001")
    )
    rendered = f"{delta:+.3f}"
    return rf"\textbf{{{rendered}}}" if delta > 0 else rendered


def atomic_write(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temporary = tempfile.mkstemp(
        prefix=f".{path.name}.", dir=path.parent, text=True
    )
    try:
        with os.fdopen(descriptor, "w", encoding="utf-8", newline="") as handle:
            handle.write(text)
            handle.flush()
            os.fsync(handle.fileno())
        os.replace(temporary, path)
    except BaseException:
        try:
            os.unlink(temporary)
        except FileNotFoundError:
            pass
        raise


def aggregate_gains(
    rows: list[dict[str, str]],
) -> dict[str, dict[str, int]]:
    result: dict[str, dict[str, int]] = {}
    for row in rows:
        family = "PCP" if row["family"].startswith("PCP/") else row["family"]
        target = result.setdefault(
            family,
            {
                "n": 0,
                "host_sat": 0,
                "host_unsat": 0,
                "sys_sat": 0,
                "sys_unsat": 0,
                "gain_sat": 0,
                "gain_unsat": 0,
            },
        )
        for key in target:
            target[key] += int(row[key])
    if set(result) != set(FAMILY_ORDER):
        raise ValueError(
            f"unexpected gain families: {sorted(result)}"
        )
    return result


def source_digest(paths: list[Path]) -> str:
    digest = hashlib.sha256()
    for path in paths:
        digest.update(path.name.encode("utf-8"))
        digest.update(path.read_bytes())
    return digest.hexdigest()


def render_numbers(
    overall: dict[str, dict[str, str]],
    per_family: dict[str, dict[str, str]],
    common: dict[str, dict[str, str]],
    validation: dict[str, str],
    digest: str,
) -> str:
    values: list[tuple[str, str]] = []
    for config, prefix, _ in FULL_CONFIGS:
        row = overall[config]
        family_row = per_family[config]
        values.extend(
            (
                (f"{prefix}Sat", latex_int(row["sat"])),
                (f"{prefix}Unsat", latex_int(row["unsat"])),
                (f"{prefix}Decided", latex_int(row["decided"])),
                (
                    f"{prefix}Rate",
                    rf"{100 * int(row['decided']) / int(row['n']):.1f}\%",
                ),
                (f"{prefix}MicroParTwo", latex_decimal(row["par2"])),
                (
                    f"{prefix}MacroParTwo",
                    latex_decimal(family_row["macro_par2"]),
                ),
            )
        )

    full = overall["full-transmt"]
    for config, prefix, _ in ABLATIONS:
        row = overall[config]
        values.extend(
            (
                (f"{prefix}Sat", latex_int(row["sat"])),
                (f"{prefix}Unsat", latex_int(row["unsat"])),
                (f"{prefix}Decided", latex_int(row["decided"])),
                (
                    f"{prefix}DeltaDecided",
                    str(int(row["decided"]) - int(full["decided"])),
                ),
                (f"{prefix}MicroParTwo", latex_decimal(row["par2"])),
                (
                    f"{prefix}MacroParTwo",
                    latex_decimal(per_family[config]["macro_par2"]),
                ),
            )
        )

    host_pair = common["full-transmt vs full-z3-noodler"]
    values.extend(
        (
            ("FinalHostCommon", latex_int(host_pair["common_n"])),
            ("FinalToolHostCommonMean", latex_decimal(host_pair["ref_mean"], 3)),
            ("FinalHostCommonMean", latex_decimal(host_pair["other_mean"], 3)),
            (
                "FinalDecisionGain",
                latex_int(int(full["decided"]) - int(overall["full-z3-noodler"]["decided"])),
            ),
        )
    )

    validation_macros = {
        ("E1", "instances"): "FinalKnownSatInstances",
        ("E1", "ground_truth_sat"): "FinalKnownSatGroundTruthSat",
        ("E1", "transmt_sat"): "FinalKnownSatToolSat",
        ("E1", "transmt_unsat"): "FinalKnownSatToolUnsat",
        ("E1", "transmt_unknown"): "FinalKnownSatToolUnknown",
        ("E1", "factor_recognized"): "FinalKnownSatFactorRecognized",
        ("E1", "factor_attempted"): "FinalKnownSatFactorAttempted",
        ("E1", "parikh_attempted"): "FinalKnownSatParikhAttempted",
        ("E2", "flow_words"): "FinalFlowValidationWords",
        ("E2", "flow_violations"): "FinalFlowValidationViolations",
        ("E2", "output_instances"): "FinalOutputValidationInstances",
        ("E2", "output_violations"): "FinalOutputValidationViolations",
        ("E3", "instances"): "FinalPcpAgreementInstances",
        ("E3", "common_same_verdict"): "FinalPcpAgreementSameResult",
        ("E3", "factor_consumed"): "FinalPcpAgreementFactorUsed",
        ("E3", "parikh_attempted"): "FinalPcpAgreementParikhAttempted",
        ("E3", "disagreements"): "FinalPcpAgreementDisagreements",
    }
    missing_validation = set(validation_macros) - {
        tuple(key.split("/", 1)) for key in validation
    }
    if missing_validation:
        raise ValueError(
            f"missing validation metrics: {sorted(missing_validation)}"
        )
    for key, macro in validation_macros.items():
        values.append((macro, latex_int(validation["/".join(key)])))

    lines = [
        "% Generated by scripts/results/sync_final_analysis.py; do not hand-edit.",
        f"% Aggregate source SHA-256: {digest}",
    ]
    lines.extend(
        rf"\providecommand{{\{name}}}{{{value}}}" for name, value in values
    )
    lines.append("")
    return "\n".join(lines)


def render_rows(
    overall: dict[str, dict[str, str]],
    per_family: dict[str, dict[str, str]],
    common_rows: list[dict[str, str]],
    detailed_gain_rows: list[dict[str, str]],
    gains: dict[str, dict[str, int]],
    digest: str,
) -> str:
    lines = [
        "% Generated by scripts/results/sync_final_analysis.py; do not hand-edit.",
        f"% Aggregate source SHA-256: {digest}",
        r"\providecommand{\OverallResultRows}{%",
    ]
    for config, _, label in FULL_CONFIGS:
        row = overall[config]
        cells = (
            latex_int(row["sat"]),
            latex_decimal(row["mean_own_sat"]),
            latex_int(row["unsat"]),
            latex_decimal(row["mean_own_unsat"]),
            (
                f"{latex_int(row['decided'])} "
                rf"({100 * int(row['decided']) / int(row['n']):.1f}\%)"
            ),
        )
        rendered = " & ".join(cells)
        if config == "full-transmt":
            rendered = " & ".join(rf"\textbf{{{cell}}}" for cell in cells)
        lines.append(f"  {label} & {rendered} \\\\")
    lines.extend((r"}", "", r"\providecommand{\FamilyGainRows}{%"))
    labels = {"SplitSMT": "Split"}
    for family in ("PCP", "Transducer+", "SplitSMT"):
        row = gains[family]
        host = row["host_sat"] + row["host_unsat"]
        system = row["sys_sat"] + row["sys_unsat"]
        lines.append(
            f"  {labels.get(family, family)} & {latex_int(row['n'])} "
            f"& {latex_int(host)} & {latex_int(system)} "
            f"& {row['gain_sat']:+d}/{row['gain_unsat']:+d} \\\\"
        )
    lines.extend((r"}", "", r"\providecommand{\DetailedFamilyGainRows}{%"))
    detailed_order = {
        "PCP/pcp-3-3-random": 0,
        "PCP/pcp-3-4-hard": 1,
        "RNA": 2,
        "Transducer+": 3,
        "WebApp": 4,
        "SplitSMT": 5,
    }
    detailed_labels = {
        "PCP/pcp-3-3-random": r"PCP/\code{3-3-random}",
        "PCP/pcp-3-4-hard": r"PCP/\code{3-4-hard}",
        "SplitSMT": "Split",
    }
    for row in sorted(
        detailed_gain_rows, key=lambda item: detailed_order[item["family"]]
    ):
        host = int(row["host_sat"]) + int(row["host_unsat"])
        system = int(row["sys_sat"]) + int(row["sys_unsat"])
        label = detailed_labels.get(row["family"], row["family"])
        lines.append(
            f"  {label} & {latex_int(row['n'])} "
            f"& {latex_int(host)} & {latex_int(system)} "
            f"& {int(row['gain_sat']):+d}/{int(row['gain_unsat']):+d} \\\\"
        )
    lines.extend((r"}", "", r"\providecommand{\AblationRows}{%"))
    full_decided = int(overall["full-transmt"]["decided"])
    common_by_other = {
        row["pair"].split(" vs ", 1)[1]: row for row in common_rows
    }
    for config, _, label in ABLATIONS:
        row = overall[config]
        timing = common_by_other[config]
        delta = int(row["decided"]) - full_decided
        rendered_delta = (
            rf"\(\mathbf{{{delta:+d}}}\)"
            if delta != 0
            else "0"
        )
        rendered_time_delta = latex_time_delta(
            timing["ref_mean"], timing["other_mean"]
        )
        if config == "ablation-no-pcp":
            lines.append(r"  \midrule")
        lines.append(
            rf"  \code{{{label}}} & {latex_int(row['sat'])} "
            f"& {latex_int(row['unsat'])} "
            f"& {rendered_delta} "
            f"& {rendered_time_delta} \\\\"
        )
    lines.extend((r"}", "", r"\providecommand{\AblationDetailRows}{%"))
    lines.append(
        "  \\code{full} & "
        f"{latex_int(overall['full-transmt']['sat'])} "
        f"& {latex_int(overall['full-transmt']['unsat'])} "
        f"& {latex_int(overall['full-transmt']['decided'])} \\\\"
    )
    for config, _, label in ABLATIONS:
        row = overall[config]
        lines.append(
            rf"  \code{{{label}}} & {latex_int(row['sat'])} "
            f"& {latex_int(row['unsat'])} & {latex_int(row['decided'])} \\\\"
        )
    lines.extend((r"}", "", r"\providecommand{\CommonTimingRows}{%"))
    display = {
        "full-z3": "Z3",
        "full-cvc5": "cvc5",
        "full-ostrich": "OSTRICH",
        "full-z3-noodler": "Z3-Noodler",
    }
    for row in common_rows:
        other = row["pair"].split(" vs ", 1)[1]
        if other not in display:
            continue
        lines.append(
            f"  {display[other]} & {latex_int(row['common_n'])} "
            f"& {latex_decimal(row['ref_mean'], 3)} "
            f"& {latex_decimal(row['other_mean'], 3)} \\\\"
        )
    lines.extend((r"}", "", r"\providecommand{\AblationCommonTimingRows}{%"))
    ablation_labels = {config: label for config, _, label in ABLATIONS}
    for row in common_rows:
        other = row["pair"].split(" vs ", 1)[1]
        if other not in ablation_labels:
            continue
        lines.append(
            rf"  \code{{{ablation_labels[other]}}} "
            f"& {latex_int(row['common_n'])} "
            f"& {latex_time_delta(row['ref_mean'], row['other_mean'])} \\\\"
        )
    lines.extend((r"}", ""))
    return "\n".join(lines)


def main() -> int:
    args = parse_args()
    analysis = args.analysis.expanduser().resolve()
    paths = {
        "overall": analysis / "overall.tsv",
        "per_family": analysis / "per-family.tsv",
        "common": analysis / "common-decided-means.tsv",
        "gains": analysis / "gains-by-family.tsv",
        "validation": analysis / "validation-summary.tsv",
    }
    overall = index_unique(read_tsv(paths["overall"]), "config")
    per_family = index_unique(read_tsv(paths["per_family"]), "config")
    common_rows = read_tsv(paths["common"])
    common = index_unique(common_rows, "pair")
    detailed_gain_rows = read_tsv(paths["gains"])
    gains = aggregate_gains(detailed_gain_rows)
    validation_rows = read_tsv(paths["validation"])
    validation = {
        f"{row['experiment']}/{row['metric']}": row["value"]
        for row in validation_rows
    }

    required = {config for config, _, _ in (*FULL_CONFIGS, *ABLATIONS)}
    if not required <= set(overall) or not required <= set(per_family):
        raise ValueError("analysis is missing a required full or ablation profile")
    if any(int(overall[config]["n"]) != 2854 for config in required):
        raise ValueError("every final profile must contain exactly 2,854 formulas")

    digest = source_digest(list(paths.values()))
    atomic_write(
        args.numbers.expanduser().resolve(),
        render_numbers(overall, per_family, common, validation, digest),
    )
    atomic_write(
        args.rows.expanduser().resolve(),
        render_rows(
            overall,
            per_family,
            common_rows,
            detailed_gain_rows,
            gains,
            digest,
        ),
    )
    print(
        f"[sync-final-analysis] numbers={args.numbers} rows={args.rows} "
        f"source_sha256={digest}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
