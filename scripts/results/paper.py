#!/usr/bin/env python3
"""Fill artifact-supported evaluation results into the TranSMT paper.

The command consumes only the immutable tables emitted by
``scripts.experiments.compare``. It
updates scalar placeholders in ``evaluation-open-results.tex``, validates the
normalization ledger, and generates separate main-paper coverage and component
figures, the detailed supplementary producer figure, and the larger
supplementary row blocks.  It also emits the main-paper corpus-characteristic
rows.  Corpus data come from
``scripts.experiments.corpus``.
"""

from __future__ import annotations

import argparse
import csv
import json
import os
import re
import tempfile
from decimal import Decimal, InvalidOperation
from pathlib import Path
from typing import Iterable

from .evaluate import (
    DECIDED,
    DISPLAY_NAMES,
    SOLVERS,
    TOOL,
    ResultRow,
    load_rows,
)


FAMILIES = ("PCP", "RNA", "Transducer+", "WebApp", "SplitSMT")
STATUSES = ("SAT", "UNSAT", "UNKNOWN", "TIMEOUT", "ERROR")
CONFIGURATIONS = (
    "z3-noodler",
    "transmt",
    "transmt-no-pcp",
    "transmt-no-factor",
    "transmt-no-witness",
    "transmt-no-path",
    "transmt-no-local",
)
CONFIG_LABELS = {
    "transmt-no-pcp": r"\textsc{TranSMT}-no-PCP",
    "transmt-no-factor": r"\textsc{TranSMT}-no-Factor",
    "transmt-no-witness": r"\textsc{TranSMT}-no-Witness",
    "transmt-no-path": r"\textsc{TranSMT}-no-Path",
    "transmt-no-local": r"\textsc{TranSMT}-no-Local",
}
CONFIG_PREFIXES = {
    "transmt-no-pcp": "AblNoPcp",
    "transmt-no-factor": "AblNoFactor",
    "transmt-no-witness": "AblNoWitness",
    "transmt-no-path": "AblNoPath",
    "transmt-no-local": "AblNoLocal",
}
COMPARISONS = {
    "Parikh": (
        "transmt-no-factor/transmt-no-pcp",
        r"\textsc{TranSMT}-no-Factor / \textsc{TranSMT}-no-PCP",
    ),
    "Factor": (
        "transmt/transmt-no-factor",
        r"\textsc{TranSMT} / \textsc{TranSMT}-no-Factor",
    ),
    "Witness": (
        "transmt/transmt-no-witness",
        r"\textsc{TranSMT} / \textsc{TranSMT}-no-Witness",
    ),
    "Path": (
        "transmt/transmt-no-path",
        r"\textsc{TranSMT} / \textsc{TranSMT}-no-Path",
    ),
    "Local": (
        "transmt/transmt-no-local",
        r"\textsc{TranSMT} / \textsc{TranSMT}-no-Local",
    ),
}
PRODUCER_ORDER = ("PARIKH", "FACTOR", "WITNESS", "PATH", "LOCAL")
PRODUCER_LABELS = {
    "PARIKH": "Parikh",
    "FACTOR": "Factor-flow",
    "WITNESS": "Witness",
    "PATH": "Path",
    "LOCAL": "Local",
}
OVERLAP_MACROS = {
    "PARIKH&FACTOR": "AblOverlapParikhFactor",
    "PARIKH&WITNESS": "AblOverlapParikhWitness",
    "PARIKH&PATH": "AblOverlapParikhPath",
    "PARIKH&LOCAL": "AblOverlapParikhLocal",
    "FACTOR&WITNESS": "AblOverlapFactorWitness",
    "FACTOR&PATH": "AblOverlapFactorPath",
    "FACTOR&LOCAL": "AblOverlapFactorLocal",
    "WITNESS&PATH": "AblOverlapWitnessPath",
    "WITNESS&LOCAL": "AblOverlapWitnessLocal",
    "PATH&LOCAL": "AblOverlapPathLocal",
}
PROVENANCE_MACROS = {
    "cpu_model": "ExpCpuModel",
    "memory": "ExpMemory",
    "operating_system": "ExpOperatingSystem",
    "kernel_version": "ExpKernelVersion",
    "compiler_version": "ExpCompilerVersion",
    "z3_version": "ExpZThreeVersion",
    "cvc5_version": "ExpCvcFiveVersion",
    "ostrich_version": "ExpOstrichVersion",
    "noodler_revision": "ExpNoodlerRevision",
    "transmt_revision": "ExpTranSmtRevision",
    "manifest_hash": "ExpManifestHash",
    "archive_locator": "ExpArchiveLocator",
    "hardware_threads": "ExpHardwareThreads",
    "main_max_workers": "ExpMaxWorkers",
    "ablation_max_workers": "ExpAblationMaxWorkers",
    "ablation_run_id": "ExpAblationRunId",
}


def repo_root() -> Path:
    return Path(__file__).resolve().parents[2]


def parse_args() -> argparse.Namespace:
    root = repo_root()
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--analysis",
        required=True,
        type=Path,
        help="immutable output directory created by derive.py",
    )
    parser.add_argument(
        "--provenance",
        type=Path,
        help="optional JSON object whose supported keys fill provenance macros",
    )
    parser.add_argument(
        "--normalization-ledger",
        type=Path,
        help=(
            "post-result-query normalization ledger "
            "(default: ../normalization-ledger.tsv relative to --analysis)"
        ),
    )
    parser.add_argument(
        "--corpus-summary",
        required=True,
        type=Path,
        help="corpus-summary.tsv created by characterize.py",
    )
    parser.add_argument(
        "--end-to-end",
        type=Path,
        help=(
            "end-to-end TSV for the main-paper coverage figure "
            "(default: ../inputs/end-to-end.tsv relative to --analysis)"
        ),
    )
    parser.add_argument(
        "--open-results",
        type=Path,
        default=root / "runs" / "paper-figures" / "evaluation-open-results.tex",
    )
    parser.add_argument(
        "--appendix-rows",
        type=Path,
        default=root / "runs" / "paper-figures" / "evaluation-producer-appendix.tex",
    )
    parser.add_argument(
        "--corpus-rows",
        type=Path,
        default=root / "runs" / "paper-figures" / "evaluation-corpus-rows.tex",
        help="generated LaTeX rows for the main-paper corpus-characteristics table",
    )
    parser.add_argument(
        "--producer-figure",
        type=Path,
        default=root / "runs" / "paper-figures" / "evaluation-producers.pdf",
    )
    parser.add_argument(
        "--producer-preview",
        type=Path,
        help="PNG preview path (default: producer-results.png in the analysis directory)",
    )
    parser.add_argument(
        "--coverage-figure",
        "--main-figure",
        dest="coverage_figure",
        type=Path,
        default=root / "runs" / "paper-figures" / "evaluation-coverage.pdf",
        help="main-paper cumulative-coverage PDF figure",
    )
    parser.add_argument(
        "--coverage-preview",
        "--main-preview",
        dest="coverage_preview",
        type=Path,
        help="coverage PNG preview path (default: coverage-results.png in the analysis directory)",
    )
    parser.add_argument(
        "--component-figure",
        type=Path,
        default=root / "runs" / "paper-figures" / "evaluation-components.pdf",
        help="main-paper component-contribution PDF figure",
    )
    parser.add_argument(
        "--component-preview",
        type=Path,
        help="component PNG preview path (default: component-results.png in the analysis directory)",
    )
    parser.add_argument(
        "--skip-figure",
        action="store_true",
        help="fill LaTeX artifacts without importing plotting dependencies",
    )
    return parser.parse_args()


def read_tsv(path: Path) -> list[dict[str, str]]:
    if not path.is_file():
        raise FileNotFoundError(f"analysis table not found: {path}")
    with path.open("r", encoding="utf-8", newline="") as handle:
        return list(csv.DictReader(handle, delimiter="\t"))


def atomic_write(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temporary = tempfile.mkstemp(
        prefix=f".{path.name}.",
        dir=path.parent,
        text=True,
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


def macro_value(value: int | float | str) -> str:
    if isinstance(value, int):
        return f"{value:,}"
    return str(value)


def replace_macro(text: str, name: str, value: int | float | str) -> str:
    replacement = rf"\providecommand{{\{name}}}{{{macro_value(value)}}}"
    pattern = re.compile(
        rf"^\\providecommand\{{\\{re.escape(name)}\}}\{{.*\}}$",
        re.MULTILINE,
    )
    updated, count = pattern.subn(lambda _: replacement, text)
    if count != 1:
        raise ValueError(f"expected exactly one macro definition for {name}, found {count}")
    return updated


def runtime_index(
    rows: Iterable[dict[str, str]],
) -> dict[tuple[str, str], dict[str, str]]:
    index: dict[tuple[str, str], dict[str, str]] = {}
    for row in rows:
        key = (row.get("configuration") or "", row.get("family") or "")
        if key in index:
            raise ValueError(f"duplicate runtime summary row: {key}")
        index[key] = row
    for configuration in CONFIGURATIONS:
        for family in (*FAMILIES, "Total"):
            if (configuration, family) not in index:
                raise ValueError(f"missing runtime summary row: {(configuration, family)}")
    return index


def pair_counts(
    rows: Iterable[dict[str, str]],
    comparison: str,
    family: str | None = None,
) -> dict[str, int]:
    selected = [
        row
        for row in rows
        if row.get("comparison") == comparison
        and (family is None or row.get("family") == family)
    ]
    return {
        "new_sat": sum(
            row.get("metric") == "NEW" and row.get("child_status") == "SAT"
            for row in selected
        ),
        "new_unsat": sum(
            row.get("metric") == "NEW" and row.get("child_status") == "UNSAT"
            for row in selected
        ),
        "lost_sat": sum(
            row.get("metric") == "LOST" and row.get("parent_status") == "SAT"
            for row in selected
        ),
        "lost_unsat": sum(
            row.get("metric") == "LOST" and row.get("parent_status") == "UNSAT"
            for row in selected
        ),
        "conflict": sum(row.get("metric") == "CONFLICT" for row in selected),
    }


def render_compact_pair_family_rows(
    pair_rows: list[dict[str, str]],
) -> list[str]:
    comparisons = [
        ("transmt/z3-noodler", r"\textsc{TranSMT} / Z3-Noodler"),
        *(comparison for comparison in COMPARISONS.values()),
    ]
    lines = [r"\providecommand{\AblPairFamilyCompactRows}{%"]
    for comparison, label in comparisons:
        cells = []
        for family in FAMILIES:
            counts = pair_counts(pair_rows, comparison, family)
            new = (
                f"{counts['new_sat']}/{counts['new_unsat']}"
                if counts["new_sat"] or counts["new_unsat"]
                else "--"
            )
            if counts["lost_sat"] or counts["lost_unsat"]:
                new += (
                    rf" (\(L={counts['lost_sat']}/{counts['lost_unsat']}\))"
                )
            cells.append(new)
        conflicts = pair_counts(pair_rows, comparison)["conflict"]
        lines.extend(
            (
                f"  {label}",
                "    & " + " & ".join((*cells, str(conflicts))) + r" \\",
            )
        )
    lines.extend((r"}", ""))
    return lines


def producer_plot_data(
    pair_rows: list[dict[str, str]],
    overlap_rows: list[dict[str, str]],
) -> tuple[list[dict[str, int | str]], list[tuple[tuple[str, ...], int]]]:
    marginal = marginal_plot_data(pair_rows)

    combinations: list[tuple[tuple[str, ...], int]] = []
    for row in overlap_rows:
        if row.get("metric") != "EXACT_COMBINATION":
            continue
        members = tuple((row.get("producers") or "").split("&"))
        if not members or any(member not in PRODUCER_ORDER for member in members):
            raise ValueError(f"invalid exact producer combination: {members}")
        combinations.append((members, int(row["count"])))
    if not combinations:
        raise ValueError("producer-overlap.tsv has no exact combinations")
    combinations.sort(
        key=lambda item: (
            -item[1],
            tuple(PRODUCER_ORDER.index(member) for member in item[0]),
        )
    )
    return marginal, combinations


def marginal_plot_data(
    pair_rows: list[dict[str, str]],
) -> list[dict[str, int | str]]:
    marginal: list[dict[str, int | str]] = []
    for producer, (comparison, _) in COMPARISONS.items():
        counts = pair_counts(pair_rows, comparison)
        marginal.append({"producer": producer, **counts})
    return marginal


def write_coverage_figure(
    pdf_path: Path,
    preview_path: Path,
    end_to_end_rows: list[ResultRow],
) -> None:
    try:
        import matplotlib

        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        import numpy as np
    except ImportError as exc:
        raise RuntimeError(
            "coverage figure generation requires matplotlib and numpy; "
            "use --skip-figure to generate only LaTeX artifacts"
        ) from exc

    matplotlib.rcParams.update(
        {
            "font.family": "sans-serif",
            "font.sans-serif": ["Helvetica", "Arial", "DejaVu Sans"],
            "font.size": 8,
            "axes.labelsize": 8,
            "xtick.labelsize": 7,
            "ytick.labelsize": 7,
            "legend.fontsize": 6.2,
            "figure.dpi": 300,
            "savefig.dpi": 300,
            "savefig.bbox": "tight",
            "axes.spines.top": False,
            "axes.spines.right": False,
            "pdf.fonttype": 42,
            "ps.fonttype": 42,
        }
    )

    figure, axis = plt.subplots(figsize=(3.35, 2.25))

    colors = {
        "z3": "#0077BB",
        "cvc5": "#33BBEE",
        "ostrich": "#EE7733",
        "z3-noodler": "#CC3311",
        "transmt": "#009988",
    }
    linestyles = {
        "z3": "-",
        "cvc5": "--",
        "ostrich": "-.",
        "z3-noodler": ":",
        "transmt": "-",
    }
    markers = {
        "z3": "o",
        "cvc5": "s",
        "ostrich": "^",
        "z3-noodler": "D",
        "transmt": "v",
    }
    for solver in SOLVERS:
        solved_times = sorted(
            row.times[solver]
            for row in end_to_end_rows
            if row.outcomes[solver] in DECIDED
        )
        solved_counts = np.arange(1, len(solved_times) + 1)
        axis.plot(
            solved_times,
            solved_counts,
            color=colors[solver],
            linestyle=linestyles[solver],
            linewidth=1.15 if solver == TOOL else 0.9,
            marker=markers[solver],
            markersize=2.0,
            markevery=max(1, len(solved_times) // 8),
            label=DISPLAY_NAMES[solver],
        )
    axis.set_xscale("log")
    axis.set_xlim(0.04, 1600)
    axis.set_ylim(0, len(end_to_end_rows) + 30)
    axis.set_xlabel("Wall time (s, log scale)")
    axis.set_ylabel("Solved formulas (n)")
    axis.grid(
        axis="both",
        color="#D0D0D0",
        linewidth=0.4,
        linestyle="--",
        alpha=0.72,
    )
    axis.set_axisbelow(True)
    axis.legend(
        frameon=False,
        ncol=3,
        loc="lower center",
        bbox_to_anchor=(0.50, 1.01),
        columnspacing=0.65,
        handlelength=1.7,
        handletextpad=0.4,
    )

    pdf_path.parent.mkdir(parents=True, exist_ok=True)
    preview_path.parent.mkdir(parents=True, exist_ok=True)
    figure.savefig(
        pdf_path,
        format="pdf",
        metadata={
            "Creator": "scripts/results/paper.py",
            "CreationDate": None,
            "ModDate": None,
        },
    )
    figure.savefig(preview_path, format="png")
    plt.close(figure)


def write_component_figure(
    pdf_path: Path,
    preview_path: Path,
    pair_rows: list[dict[str, str]],
) -> None:
    try:
        import matplotlib

        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        import numpy as np
    except ImportError as exc:
        raise RuntimeError(
            "component figure generation requires matplotlib and numpy; "
            "use --skip-figure to generate only LaTeX artifacts"
        ) from exc

    marginal = marginal_plot_data(pair_rows)
    matplotlib.rcParams.update(
        {
            "font.family": "sans-serif",
            "font.sans-serif": ["Helvetica", "Arial", "DejaVu Sans"],
            "font.size": 8,
            "axes.labelsize": 8,
            "xtick.labelsize": 7,
            "ytick.labelsize": 7,
            "legend.fontsize": 6.3,
            "figure.dpi": 300,
            "savefig.dpi": 300,
            "savefig.bbox": "tight",
            "axes.spines.top": False,
            "axes.spines.right": False,
            "pdf.fonttype": 42,
            "ps.fonttype": 42,
        }
    )

    figure, axis = plt.subplots(figsize=(3.35, 2.15))
    positions = np.arange(len(marginal))
    new_sat = np.array([int(row["new_sat"]) for row in marginal])
    new_unsat = np.array([int(row["new_unsat"]) for row in marginal])
    lost_sat = np.array([int(row["lost_sat"]) for row in marginal])
    lost_unsat = np.array([int(row["lost_unsat"]) for row in marginal])
    bar_style = {"edgecolor": "black", "linewidth": 0.35, "width": 0.60}
    axis.bar(
        positions,
        new_sat,
        color="#0077BB",
        hatch="//",
        label="New SAT",
        **bar_style,
    )
    axis.bar(
        positions,
        new_unsat,
        bottom=new_sat,
        color="#009988",
        hatch="..",
        label="New UNSAT",
        **bar_style,
    )
    axis.bar(
        positions,
        -lost_sat,
        color="#EE7733",
        hatch="//",
        label="Lost SAT",
        **bar_style,
    )
    axis.bar(
        positions,
        -lost_unsat,
        bottom=-lost_sat,
        color="#CC3311",
        hatch="..",
        label="Lost UNSAT",
        **bar_style,
    )
    for position, row in zip(positions, marginal):
        new_total = int(row["new_sat"]) + int(row["new_unsat"])
        lost_total = int(row["lost_sat"]) + int(row["lost_unsat"])
        if new_total:
            axis.text(
                position,
                new_total + 4,
                str(new_total),
                ha="center",
                va="bottom",
                fontsize=6.5,
            )
        if lost_total:
            axis.text(
                position,
                -lost_total - 4,
                f"\N{MINUS SIGN}{lost_total}",
                ha="center",
                va="top",
                fontsize=6.5,
            )
    axis.axhline(0, color="black", linewidth=0.55)
    axis.set_ylim(-20, 275)
    axis.set_xticks(positions)
    axis.set_xticklabels(
        [
            PRODUCER_LABELS[str(row["producer"]).upper()].replace(
                "Factor-flow", "Factor-\nflow"
            )
            for row in marginal
        ]
    )
    axis.set_ylabel("Marginally solved formulas (n)")
    axis.grid(axis="y", color="#D0D0D0", linewidth=0.4, alpha=0.72)
    axis.set_axisbelow(True)
    axis.legend(
        frameon=False,
        ncol=2,
        loc="upper right",
        columnspacing=0.8,
        handlelength=1.25,
        handletextpad=0.45,
        labelspacing=0.25,
    )

    pdf_path.parent.mkdir(parents=True, exist_ok=True)
    preview_path.parent.mkdir(parents=True, exist_ok=True)
    figure.savefig(
        pdf_path,
        format="pdf",
        metadata={
            "Creator": "scripts/results/paper.py",
            "CreationDate": None,
            "ModDate": None,
        },
    )
    figure.savefig(preview_path, format="png")
    plt.close(figure)


def write_producer_figure(
    pdf_path: Path,
    preview_path: Path,
    pair_rows: list[dict[str, str]],
    overlap_rows: list[dict[str, str]],
) -> None:
    try:
        import matplotlib

        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        import numpy as np
    except ImportError as exc:
        raise RuntimeError(
            "producer figure generation requires matplotlib and numpy; "
            "use --skip-figure to generate only LaTeX artifacts"
        ) from exc

    marginal, combinations = producer_plot_data(pair_rows, overlap_rows)
    matplotlib.rcParams.update(
        {
            "font.family": "sans-serif",
            "font.sans-serif": ["Helvetica", "Arial", "DejaVu Sans"],
            "font.size": 8,
            "axes.labelsize": 8,
            "xtick.labelsize": 7,
            "ytick.labelsize": 7,
            "legend.fontsize": 6.5,
            "figure.dpi": 300,
            "savefig.dpi": 300,
            "savefig.bbox": "tight",
            "axes.spines.top": False,
            "axes.spines.right": False,
            "pdf.fonttype": 42,
            "ps.fonttype": 42,
        }
    )

    figure = plt.figure(figsize=(6.9, 2.45))
    outer = figure.add_gridspec(
        1,
        2,
        width_ratios=(1.08, 1.0),
        wspace=0.34,
    )
    ax_effect = figure.add_subplot(outer[0])
    right = outer[1].subgridspec(2, 1, height_ratios=(1.45, 1.0), hspace=0.03)
    ax_intersections = figure.add_subplot(right[0])
    ax_matrix = figure.add_subplot(right[1], sharex=ax_intersections)

    positions = np.arange(len(marginal))
    new_sat = np.array([int(row["new_sat"]) for row in marginal])
    new_unsat = np.array([int(row["new_unsat"]) for row in marginal])
    lost_sat = np.array([int(row["lost_sat"]) for row in marginal])
    lost_unsat = np.array([int(row["lost_unsat"]) for row in marginal])

    bar_style = {"edgecolor": "black", "linewidth": 0.4, "height": 0.62}
    ax_effect.barh(
        positions,
        new_sat,
        color="#0077BB",
        hatch="//",
        label="New SAT",
        **bar_style,
    )
    ax_effect.barh(
        positions,
        new_unsat,
        left=new_sat,
        color="#009988",
        hatch="..",
        label="New UNSAT",
        **bar_style,
    )
    ax_effect.barh(
        positions,
        -lost_sat,
        color="#EE7733",
        hatch="//",
        label="Lost SAT",
        **bar_style,
    )
    ax_effect.barh(
        positions,
        -lost_unsat,
        left=-lost_sat,
        color="#CC3311",
        hatch="..",
        label="Lost UNSAT",
        **bar_style,
    )
    for position, row in zip(positions, marginal):
        new_total = int(row["new_sat"]) + int(row["new_unsat"])
        lost_total = int(row["lost_sat"]) + int(row["lost_unsat"])
        if new_total:
            ax_effect.text(
                new_total + 3,
                position,
                str(new_total),
                ha="left",
                va="center",
                fontsize=7,
            )
        if lost_total:
            ax_effect.text(
                -lost_total - 1.5,
                position,
                str(lost_total),
                ha="right",
                va="center",
                fontsize=7,
            )
    ax_effect.axvline(0, color="black", linewidth=0.6)
    ax_effect.set_xlim(-18, 260)
    ax_effect.set_yticks(positions)
    ax_effect.set_yticklabels(
        [PRODUCER_LABELS[str(row["producer"]).upper()] for row in marginal]
    )
    ax_effect.invert_yaxis()
    ax_effect.set_xlabel("Formula tuples (left: Lost; right: New)")
    ax_effect.grid(axis="x", color="#D0D0D0", linewidth=0.45, alpha=0.7)
    ax_effect.set_axisbelow(True)
    ax_effect.legend(
        frameon=False,
        ncol=2,
        loc="lower right",
        columnspacing=0.8,
        handlelength=1.6,
    )
    ax_effect.text(
        -0.17,
        1.02,
        "(a)",
        transform=ax_effect.transAxes,
        fontsize=8,
        fontweight="bold",
        va="bottom",
    )

    combination_positions = np.arange(len(combinations))
    combination_counts = [count for _, count in combinations]
    bars = ax_intersections.bar(
        combination_positions,
        combination_counts,
        color="#3569A8",
        edgecolor="black",
        linewidth=0.4,
        width=0.68,
    )
    for bar, count in zip(bars, combination_counts):
        ax_intersections.text(
            bar.get_x() + bar.get_width() / 2,
            count + 4,
            str(count),
            ha="center",
            va="bottom",
            fontsize=7,
        )
    ax_intersections.set_ylim(0, max(combination_counts) * 1.18)
    ax_intersections.set_ylabel("Exact-set formulas (n)")
    ax_intersections.grid(axis="y", color="#D0D0D0", linewidth=0.45, alpha=0.7)
    ax_intersections.tick_params(axis="x", bottom=False, labelbottom=False)
    ax_intersections.text(
        0.0,
        1.05,
        "(b)",
        transform=ax_intersections.transAxes,
        fontsize=8,
        fontweight="bold",
        va="bottom",
    )

    for column, (members, _) in enumerate(combinations):
        active_rows = [PRODUCER_ORDER.index(member) for member in members]
        ax_matrix.scatter(
            [column] * len(PRODUCER_ORDER),
            range(len(PRODUCER_ORDER)),
            color="#D0D0D0",
            s=12,
            zorder=1,
        )
        if len(active_rows) > 1:
            ax_matrix.plot(
                [column, column],
                [min(active_rows), max(active_rows)],
                color="#263746",
                linewidth=1.0,
                zorder=2,
            )
        ax_matrix.scatter(
            [column] * len(active_rows),
            active_rows,
            color="#263746",
            s=18,
            zorder=3,
        )
    ax_matrix.set_yticks(range(len(PRODUCER_ORDER)))
    ax_matrix.set_yticklabels([PRODUCER_LABELS[name] for name in PRODUCER_ORDER])
    ax_matrix.set_ylim(len(PRODUCER_ORDER) - 0.5, -0.5)
    ax_matrix.set_xlim(-0.6, len(combinations) - 0.4)
    ax_matrix.set_xticks(combination_positions)
    ax_matrix.set_xticklabels([])
    ax_matrix.tick_params(axis="x", length=0)
    ax_matrix.spines["left"].set_visible(False)
    ax_matrix.spines["bottom"].set_visible(False)

    pdf_path.parent.mkdir(parents=True, exist_ok=True)
    preview_path.parent.mkdir(parents=True, exist_ok=True)
    figure.savefig(
        pdf_path,
        format="pdf",
        metadata={
            "Creator": "scripts/results/paper.py",
            "CreationDate": None,
            "ModDate": None,
        },
    )
    figure.savefig(preview_path, format="png")
    plt.close(figure)


def milliseconds(value: str) -> str:
    return f"{1000.0 * float(value):.0f}"


def format_decimal(value: str) -> str:
    try:
        number = Decimal(value)
    except InvalidOperation as exc:
        raise ValueError(f"invalid corpus summary number: {value!r}") from exc
    if not number.is_finite():
        raise ValueError(f"non-finite corpus summary number: {value!r}")
    if number == number.to_integral():
        return f"{int(number):,}"
    rendered = format(number.normalize(), "f")
    integer, fraction = rendered.split(".", 1)
    return f"{int(integer):,}.{fraction}"


def render_corpus_rows(rows: list[dict[str, str]]) -> list[str]:
    index: dict[str, dict[str, str]] = {}
    for row in rows:
        family = row.get("family") or ""
        if family in index:
            raise ValueError(f"duplicate corpus summary row: {family}")
        index[family] = row
    expected = (*FAMILIES, "Total")
    if set(index) != set(expected):
        missing = sorted(set(expected) - set(index))
        extra = sorted(set(index) - set(expected))
        raise ValueError(
            f"corpus summary family mismatch: missing={missing}, extra={extra}"
        )

    mean_fields = (
        "replace_all_terms_mean",
        "concat_terms_mean",
        "content_re_terms_mean",
        "length_terms_mean",
    )
    distribution_fields = (
        ("replace_all_terms_median", "replace_all_terms_p90"),
        ("concat_terms_median", "concat_terms_p90"),
        ("content_re_terms_median", "content_re_terms_p90"),
        ("length_terms_median", "length_terms_p90"),
    )
    labels = {"SplitSMT": "Split"}
    rendered = [r"\providecommand{\BenchmarkStructureMeanRows}{%"]
    for family in FAMILIES:
        row = index[family]
        cells = [format_decimal(row["total"])]
        cells.extend(format_decimal(row[field]) for field in mean_fields)
        label = labels.get(family, family)
        rendered.append(f"  {label} & " + " & ".join(cells) + r" \\")
    rendered.extend(
        (r"}", "", r"\providecommand{\BenchmarkStructureDistributionRows}{%")
    )
    for family in FAMILIES:
        row = index[family]
        cells = [format_decimal(row["total"])]
        cells.extend(
            f"{format_decimal(row[median])}/{format_decimal(row[p90])}"
            for median, p90 in distribution_fields
        )
        label = labels.get(family, family)
        rendered.append(f"  {label} & " + " & ".join(cells) + r" \\")
    rendered.extend((r"}", ""))
    return rendered


def render_appendix_rows(
    runtime: dict[tuple[str, str], dict[str, str]],
    pair_rows: list[dict[str, str]],
    pair_runtime_rows: list[dict[str, str]],
) -> str:
    pair_runtime = {
        (row.get("comparison") or "", row.get("family") or ""): row
        for row in pair_runtime_rows
    }
    lines = [
        "% Generated by scripts/results/paper.py; do not hand-edit.",
        "% Source tables: runtime-summary.tsv, pair-runtime.tsv, and pair-sets.tsv.",
    ]
    lines.append(r"\providecommand{\AblConfigFamilyRows}{%")
    for configuration in CONFIG_PREFIXES:
        row_values = []
        for family in FAMILIES:
            row = runtime[(configuration, family)]
            row_values.append(f"{row['SAT']}/{row['UNSAT']}")
        total = runtime[(configuration, "Total")]
        lines.extend(
            (
                f"  {CONFIG_LABELS[configuration]}",
                "    & "
                + " & ".join(
                    (*row_values, f"{total['SAT']}/{total['UNSAT']}")
                )
                + r" \\",
            )
        )
    lines.extend((r"}", "", r"\providecommand{\AblConfigRuntimeRows}{%"))
    for configuration in CONFIG_PREFIXES:
        row = runtime[(configuration, "Total")]
        lines.extend(
            (
                f"  {CONFIG_LABELS[configuration]}",
                "    & "
                + " & ".join(
                    (
                        f"{float(row['mean']):.2f}",
                        f"{float(row['median']):.3f}",
                        f"{float(row['decided_median']):.3f}",
                        f"{float(row['par2']):.2f}",
                        row["decided_le_1"],
                        row["decided_le_10"],
                        row["decided_le_60"],
                        row["decided_le_300"],
                    )
                )
                + r" \\",
            )
        )
    lines.extend((r"}", "", r"\providecommand{\AblPairRuntimeRows}{%"))
    for _, (comparison, label) in COMPARISONS.items():
        row = pair_runtime.get((comparison, "Total"))
        if row is None:
            raise ValueError(f"missing total pair-runtime row for {comparison}")
        lines.extend(
            (
                f"  {label}",
                "    & "
                + " & ".join(
                    (
                        row["common"],
                        row["child_faster_50ms"],
                        row["within_50ms"],
                        row["parent_faster_50ms"],
                        milliseconds(row["p25"]),
                        milliseconds(row["median"]),
                        milliseconds(row["p75"]),
                        milliseconds(row["p90"]),
                    )
                )
                + r" \\",
            )
        )
    lines.extend((r"}", "", r"\providecommand{\AblPairFamilyRows}{%"))
    for _, (comparison, label) in COMPARISONS.items():
        for family in FAMILIES:
            counts = pair_counts(pair_rows, comparison, family)
            lines.append(
                f"  {label} & {family} "
                f"& {counts['new_sat']}/{counts['new_unsat']} "
                f"& {counts['lost_sat']}/{counts['lost_unsat']} "
                f"& {counts['conflict']} \\\\"
            )
    lines.extend((r"}", ""))
    lines.extend(render_compact_pair_family_rows(pair_rows))
    return "\n".join(lines)


def main() -> int:
    args = parse_args()
    analysis = args.analysis.expanduser().resolve()
    try:
        end_to_end = (
            args.end_to_end.expanduser().resolve()
            if args.end_to_end is not None
            else analysis.parent / "inputs" / "end-to-end.tsv"
        )
        end_to_end_rows = load_rows(end_to_end)
        normalization_ledger = (
            args.normalization_ledger.expanduser().resolve()
            if args.normalization_ledger is not None
            else analysis.parent / "normalization-ledger.tsv"
        )
        normalization_rows = read_tsv(normalization_ledger)
        invalid_normalizations = [
            row
            for row in normalization_rows
            if row.get("raw_status") != "ERROR"
            or row.get("normalized_status") != "UNSAT"
            or row.get("reason")
            != "unsat-before-source-requested-model-query-failure"
        ]
        if invalid_normalizations:
            raise ValueError(
                "normalization ledger contains rows outside the permitted "
                "post-result model-query correction"
            )
        runtime_rows = read_tsv(analysis / "runtime-summary.tsv")
        pair_rows = read_tsv(analysis / "pair-sets.tsv")
        pair_runtime_rows = read_tsv(analysis / "pair-runtime.tsv")
        overlap_rows = read_tsv(analysis / "producer-overlap.tsv")
        corpus_rows = read_tsv(args.corpus_summary.expanduser().resolve())
        runtime = runtime_index(runtime_rows)
        pair_runtime = {
            (row.get("comparison") or "", row.get("family") or ""): row
            for row in pair_runtime_rows
        }

        open_results = args.open_results.expanduser().resolve()
        text = open_results.read_text(encoding="utf-8")
        values: dict[str, int | float | str] = {
            "ExpNormalizedAblationRecords": len(normalization_rows),
        }

        for configuration, prefix in CONFIG_PREFIXES.items():
            row = runtime[(configuration, "Total")]
            for status, suffix in (
                ("SAT", "Sat"),
                ("UNSAT", "Unsat"),
                ("UNKNOWN", "Unknown"),
                ("TIMEOUT", "Timeout"),
                ("ERROR", "Error"),
            ):
                values[f"{prefix}{suffix}"] = int(row[status])
            values[f"{prefix}MeanTime"] = f"{float(row['mean']):.2f}"

        for prefix, (comparison, _) in COMPARISONS.items():
            counts = pair_counts(pair_rows, comparison)
            values.update(
                {
                    f"Abl{prefix}New": counts["new_sat"] + counts["new_unsat"],
                    f"Abl{prefix}NewSat": counts["new_sat"],
                    f"Abl{prefix}NewUnsat": counts["new_unsat"],
                    f"Abl{prefix}Lost": counts["lost_sat"] + counts["lost_unsat"],
                    f"Abl{prefix}LostSat": counts["lost_sat"],
                    f"Abl{prefix}LostUnsat": counts["lost_unsat"],
                    f"Abl{prefix}Conflict": counts["conflict"],
                }
            )

        pair_total_rows = [
            pair_runtime[(comparison, "Total")]
            for comparison, _label in COMPARISONS.values()
        ]
        median_deltas_ms = [
            1000.0 * float(row["median"]) for row in pair_total_rows
        ]
        within_fifty_rates = [
            100.0 * int(row["within_50"]) / int(row["common"])
            for row in pair_total_rows
        ]
        values.update(
            {
                "AblCommonMedianDeltaMinMs": f"{min(median_deltas_ms):.1f}",
                "AblCommonMedianDeltaMaxMs": f"{max(median_deltas_ms):.1f}",
                "AblCommonWithinFiftyMinRate": f"{min(within_fifty_rates):.1f}",
                "AblCommonWithinFiftyMaxRate": f"{max(within_fifty_rates):.1f}",
            }
        )

        overlap = {
            (row.get("metric") or "", row.get("producers") or ""): int(row["count"])
            for row in overlap_rows
        }
        values.update(
            {
                "AblMarginalUnion": overlap[("UNION", "*")],
                "AblGainExplained": overlap[
                    ("TRANSMT_NOODLER_GAIN_INTERSECTION", "*")
                ],
                "AblGainNotExposed": overlap[
                    ("TRANSMT_NOODLER_GAIN_NOT_EXPOSED", "*")
                ],
                "AblMultiProducerOverlap": overlap[("MULTI_PRODUCER", "*")],
            }
        )
        for producers, macro in OVERLAP_MACROS.items():
            values[macro] = overlap[("PAIRWISE_INTERSECTION", producers)]

        if args.provenance is not None:
            with args.provenance.expanduser().open("r", encoding="utf-8") as handle:
                provenance = json.load(handle)
            if not isinstance(provenance, dict):
                raise ValueError("provenance JSON must contain one object")
            unknown = sorted(set(provenance) - set(PROVENANCE_MACROS))
            if unknown:
                raise ValueError(f"unsupported provenance keys: {', '.join(unknown)}")
            for key, value in provenance.items():
                values[PROVENANCE_MACROS[key]] = str(value)

        for name, value in values.items():
            text = replace_macro(text, name, value)
        atomic_write(open_results, text)
        atomic_write(
            args.appendix_rows.expanduser().resolve(),
            render_appendix_rows(runtime, pair_rows, pair_runtime_rows),
        )
        corpus_rows_path = args.corpus_rows.expanduser().resolve()
        atomic_write(
            corpus_rows_path,
            "\n".join(
                (
                    "% Generated by scripts/results/paper.py; do not hand-edit.",
                    "% Source table: corpus-summary.tsv.",
                    *render_corpus_rows(corpus_rows),
                )
            ),
        )
        producer_figure = args.producer_figure.expanduser().resolve()
        producer_preview = (
            args.producer_preview.expanduser().resolve()
            if args.producer_preview is not None
            else analysis / "producer-results.png"
        )
        coverage_figure = args.coverage_figure.expanduser().resolve()
        coverage_preview = (
            args.coverage_preview.expanduser().resolve()
            if args.coverage_preview is not None
            else analysis / "coverage-results.png"
        )
        component_figure = args.component_figure.expanduser().resolve()
        component_preview = (
            args.component_preview.expanduser().resolve()
            if args.component_preview is not None
            else analysis / "component-results.png"
        )
        if not args.skip_figure:
            write_coverage_figure(
                coverage_figure,
                coverage_preview,
                end_to_end_rows,
            )
            write_component_figure(
                component_figure,
                component_preview,
                pair_rows,
            )
            write_producer_figure(
                producer_figure,
                producer_preview,
                pair_rows,
                overlap_rows,
            )
    except (
        FileNotFoundError,
        KeyError,
        OSError,
        RuntimeError,
        ValueError,
        json.JSONDecodeError,
    ) as exc:
        print(f"error: {exc}", file=os.sys.stderr)
        return 1

    print(
        f"[fill-paper] macros={len(values)} open_results={open_results} "
        f"appendix_rows={args.appendix_rows.expanduser().resolve()} "
        f"corpus_rows={corpus_rows_path} "
        f"coverage_figure={coverage_figure if not args.skip_figure else 'skipped'} "
        f"component_figure={component_figure if not args.skip_figure else 'skipped'} "
        f"producer_figure={producer_figure if not args.skip_figure else 'skipped'}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
