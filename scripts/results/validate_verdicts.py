#!/usr/bin/env python3
"""Account for and replay every TranSMT verdict missed by all baselines.

The input is either the reviewer-facing results directory produced by
``export-results`` or its ``.tar.gz`` archive.  The static phase reconstructs
the unique set and assigns exactly one marginal producer from the five
documented profile contrasts.  With ``--execute``, each unique formula is
rerun with statistics enabled; SAT runs additionally enable Z3's internal
model validator.  The output is an immutable, per-formula audit trail.
"""

from __future__ import annotations

import argparse
import concurrent.futures
import csv
import hashlib
import os
import re
import subprocess
import sys
import tarfile
import tempfile
import time
from collections import Counter
from contextlib import contextmanager
from dataclasses import dataclass
from pathlib import Path
from typing import Iterator, Sequence

from .export import RESULT_FIELDS


DECIDED = frozenset({"SAT", "UNSAT"})
BASELINE_EXPERIMENTS = (
    ("z3", "full-z3"),
    ("cvc5", "full-cvc5"),
    ("ostrich", "full-ostrich"),
    ("z3-noodler", "full-z3-noodler"),
)
RESULT_EXPERIMENTS = (
    *(name for _solver, name in BASELINE_EXPERIMENTS),
    "full-transmt",
    "ablation-no-pcp",
    "ablation-no-factor",
    "ablation-no-witness",
    "ablation-no-path",
    "ablation-no-local",
)
ATTRIBUTION_PROFILES = {
    "parikh": ("ablation-no-factor", "ablation-no-pcp"),
    "factor": ("full-transmt", "ablation-no-factor"),
    "witness": ("full-transmt", "ablation-no-witness"),
    "path": ("full-transmt", "ablation-no-path"),
    "local": ("full-transmt", "ablation-no-local"),
}
STAT_RE = re.compile(
    r"^\s*:([A-Za-z0-9_.-]+)\s+(-?[0-9]+(?:\.[0-9]+)?)\s*\)?\s*$",
    re.MULTILINE,
)
MODEL_FAILURE_RE = re.compile(
    r"(model validation failed|invalid model|failed to validate model)",
    re.IGNORECASE,
)
AUDIT_FIELDS = (
    "formula_id",
    "source_path",
    "source_sha256",
    "family",
    "expected_status",
    "z3_status",
    "cvc5_status",
    "ostrich_status",
    "z3_noodler_status",
    "marginal_producer",
    "enabled_profile",
    "enabled_status",
    "disabled_profile",
    "disabled_status",
    "original_wall_seconds",
    "replay_status",
    "replay_wall_seconds",
    "replay_exit_code",
    "statistics_available",
    "producer_recognized",
    "producer_attempted",
    "producer_produced",
    "producer_consumed",
    "rule_id",
    "model_validation",
    "validation_status",
    "stdout_log",
    "stderr_log",
)
SUMMARY_FIELDS = ("metric", "value")


@dataclass(frozen=True)
class ReplayResult:
    formula_id: str
    status: str
    wall_seconds: float
    exit_code: int
    stdout: str
    stderr: str
    statistics: dict[str, int]


def repo_root() -> Path:
    return Path(__file__).resolve().parents[2]


def parse_args() -> argparse.Namespace:
    root = repo_root()
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--results",
        type=Path,
        default=root / "transmt-results-20260725.tar.gz",
        help="reviewer results directory or .tar.gz archive",
    )
    parser.add_argument(
        "--output",
        type=Path,
        required=True,
        help="new immutable audit directory",
    )
    parser.add_argument(
        "--execute",
        action="store_true",
        help="rerun every unique formula with statistics and model validation",
    )
    parser.add_argument(
        "--binary",
        type=Path,
        help="TranSMT binary override (default: wrapper resolution)",
    )
    parser.add_argument("--timeout", type=float, default=60.0)
    parser.add_argument("--jobs", type=int, default=min(8, os.cpu_count() or 1))
    parser.add_argument("--expected-formulas", type=int, default=2854)
    parser.add_argument("--expected-unique", type=int, default=276)
    parser.add_argument(
        "--latex-numbers",
        type=Path,
        help="write generated validation macros after a complete passing replay",
    )
    parser.add_argument(
        "--latex-rows",
        type=Path,
        help="write generated validation table rows after a complete passing replay",
    )
    return parser.parse_args()


def sha256_path(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def _safe_archive_members(
    archive: tarfile.TarFile,
    destination: Path,
) -> list[tarfile.TarInfo]:
    destination = destination.resolve()
    members = archive.getmembers()
    for member in members:
        target = (destination / member.name).resolve()
        if not target.is_relative_to(destination):
            raise ValueError(f"unsafe archive member: {member.name}")
        if member.issym() or member.islnk():
            raise ValueError(f"links are not allowed in results archive: {member.name}")
    return members


@contextmanager
def materialized_results(raw_path: Path) -> Iterator[tuple[Path, str]]:
    path = raw_path.expanduser().resolve()
    if path.is_dir():
        root = path / "results" if (path / "results").is_dir() else path
        yield root, ""
        return
    if not path.is_file():
        raise FileNotFoundError(f"results input not found: {path}")
    if not (path.name.endswith(".tar.gz") or path.suffix == ".tgz"):
        raise ValueError("--results must be a directory or .tar.gz archive")
    archive_hash = sha256_path(path)
    with tempfile.TemporaryDirectory(prefix="transmt-verdicts-") as temporary:
        destination = Path(temporary)
        with tarfile.open(path, "r:gz") as archive:
            members = _safe_archive_members(archive, destination)
            archive.extractall(destination, members=members)
        root = destination / "results"
        if not root.is_dir():
            raise ValueError("results archive does not contain results/")
        yield root, archive_hash


def read_result_table(path: Path) -> dict[str, dict[str, str]]:
    with path.open("r", encoding="utf-8", newline="") as handle:
        reader = csv.DictReader(handle, delimiter="\t")
        if tuple(reader.fieldnames or ()) != RESULT_FIELDS:
            raise ValueError(
                f"{path}: expected columns {RESULT_FIELDS}, found {reader.fieldnames}"
            )
        rows = list(reader)
    by_id = {row["formula_id"]: row for row in rows}
    if len(by_id) != len(rows):
        raise ValueError(f"{path}: duplicate formula_id")
    return by_id


def load_result_tree(
    root: Path,
    expected_formulas: int,
) -> dict[str, dict[str, dict[str, str]]]:
    tables: dict[str, dict[str, dict[str, str]]] = {}
    reference_ids: set[str] | None = None
    reference_metadata: dict[str, tuple[str, str, str]] | None = None
    for experiment in RESULT_EXPERIMENTS:
        path = root / experiment / "tsv" / "results.tsv"
        if not path.is_file():
            raise FileNotFoundError(f"missing result table: {path}")
        rows = read_result_table(path)
        if len(rows) != expected_formulas:
            raise ValueError(
                f"{experiment}: expected {expected_formulas} rows, found {len(rows)}"
            )
        metadata = {
            formula_id: (
                row["source_path"],
                row["family"],
                row["logic"],
            )
            for formula_id, row in rows.items()
        }
        if reference_ids is None:
            reference_ids = set(rows)
            reference_metadata = metadata
        elif set(rows) != reference_ids or metadata != reference_metadata:
            raise ValueError(f"{experiment}: benchmark population differs")
        tables[experiment] = rows
    return tables


def marginal_producers(
    formula_id: str,
    expected_status: str,
    tables: dict[str, dict[str, dict[str, str]]],
) -> list[str]:
    producers: list[str] = []
    for producer, (enabled_profile, disabled_profile) in ATTRIBUTION_PROFILES.items():
        enabled = tables[enabled_profile][formula_id]["status"]
        disabled = tables[disabled_profile][formula_id]["status"]
        if enabled == expected_status and disabled not in DECIDED:
            producers.append(producer)
    return producers


def unique_records(
    tables: dict[str, dict[str, dict[str, str]]],
) -> list[dict[str, str]]:
    records: list[dict[str, str]] = []
    tool = tables["full-transmt"]
    for formula_id, row in sorted(tool.items()):
        expected = row["status"]
        baseline_statuses = {
            solver: tables[experiment][formula_id]["status"]
            for solver, experiment in BASELINE_EXPERIMENTS
        }
        if expected not in DECIDED or any(
            status in DECIDED for status in baseline_statuses.values()
        ):
            continue
        producers = marginal_producers(formula_id, expected, tables)
        producer = producers[0] if len(producers) == 1 else ",".join(producers)
        enabled_profile = ""
        disabled_profile = ""
        enabled_status = ""
        disabled_status = ""
        if len(producers) == 1:
            enabled_profile, disabled_profile = ATTRIBUTION_PROFILES[producers[0]]
            enabled_status = tables[enabled_profile][formula_id]["status"]
            disabled_status = tables[disabled_profile][formula_id]["status"]
        source = repo_root() / row["source_path"]
        if not source.is_file():
            raise FileNotFoundError(f"missing benchmark source: {source}")
        records.append(
            {
                "formula_id": formula_id,
                "source_path": row["source_path"],
                "source_sha256": sha256_path(source),
                "family": row["family"],
                "expected_status": expected,
                "z3_status": baseline_statuses["z3"],
                "cvc5_status": baseline_statuses["cvc5"],
                "ostrich_status": baseline_statuses["ostrich"],
                "z3_noodler_status": baseline_statuses["z3-noodler"],
                "marginal_producer": producer,
                "enabled_profile": enabled_profile,
                "enabled_status": enabled_status,
                "disabled_profile": disabled_profile,
                "disabled_status": disabled_status,
                "original_wall_seconds": row["wall_seconds"],
            }
        )
    return records


def parse_status(stdout: str, stderr: str) -> str:
    status = "ERROR"
    for line in f"{stdout}\n{stderr}".splitlines():
        token = line.strip().lower()
        if token in {"sat", "unsat", "unknown"}:
            status = token.upper()
    return status


def parse_statistics(text: str) -> dict[str, int]:
    statistics: dict[str, int] = {}
    for key, raw_value in STAT_RE.findall(text):
        if not key.startswith("transmt-"):
            continue
        try:
            statistics[key] = int(float(raw_value))
        except ValueError:
            continue
    return statistics


def replay_one(
    record: dict[str, str],
    wrapper: Path,
    binary: Path | None,
    timeout: float,
) -> ReplayResult:
    source = repo_root() / record["source_path"]
    command = [str(wrapper)]
    if binary is not None:
        command.extend(("--binary", str(binary)))
    command.extend(
        (
            "--profile",
            "full",
            "--timeout",
            f"{timeout:g}",
            str(source),
        )
    )
    environment = os.environ.copy()
    environment["TRANSMT_STATISTICS"] = "1"
    environment["TRANSMT_MODEL_VALIDATE"] = "1"
    environment["TRANSMT_TRACE"] = "0"
    start = time.perf_counter()
    try:
        completed = subprocess.run(
            command,
            cwd=repo_root(),
            env=environment,
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            timeout=timeout + 10.0,
            check=False,
        )
        exit_code = completed.returncode
        stdout = completed.stdout or ""
        stderr = completed.stderr or ""
        status = parse_status(stdout, stderr)
    except subprocess.TimeoutExpired as error:
        exit_code = 124
        stdout = error.stdout or ""
        stderr = error.stderr or ""
        status = "TIMEOUT"
    wall_seconds = time.perf_counter() - start
    return ReplayResult(
        formula_id=record["formula_id"],
        status=status,
        wall_seconds=wall_seconds,
        exit_code=exit_code,
        stdout=stdout,
        stderr=stderr,
        statistics=parse_statistics(f"{stdout}\n{stderr}"),
    )


def statistic_flag(statistics: dict[str, int], producer: str, state: str) -> int:
    return int(statistics.get(f"transmt-{producer}-{state}", 0) > 0)


def rule_evidence(
    producer: str,
    family: str,
    expected_status: str,
    statistics: dict[str, int],
) -> tuple[str, bool]:
    consumed = statistic_flag(statistics, producer, "consumed") == 1
    if producer == "parikh":
        return (
            "pcp-parikh-kernel-conflict",
            consumed and statistics.get("transmt-pcp-parikh-conflicts", 0) > 0,
        )
    if producer == "factor":
        return (
            "pcp-4gram-flow-conflict",
            consumed
            and statistics.get("transmt-pcp-kgram-abstractions", 0) > 0
            and statistics.get("transmt-pcp-kgram-conflict", 0) > 0,
        )
    if producer == "witness":
        if family == "SplitSMT":
            rule_id = "separator-count-witness"
            candidate_key = "transmt-witness-split-candidates"
        else:
            rule_id = "literal-transducer-witness"
            candidate_key = "transmt-witness-transducer-candidates"
        return (
            rule_id,
            expected_status == "SAT"
            and consumed
            and statistics.get(candidate_key, 0) > 0
            and statistics.get("transmt-validated-candidate-sat", 0) > 0,
        )
    if producer == "path":
        return (
            "single-character-path-equality",
            consumed
            and statistics.get("transmt-path-equalities", 0) > 0
            and statistics.get("transmt-transducer-equality", 0) > 0,
        )
    if producer == "local":
        counters = (
            ("transmt-local-presence-lemmas", "guarded-presence-absence"),
            ("transmt-delete-count-lemmas", "guarded-deletion-count"),
            ("transmt-local-length-lemmas", "literal-length-monotonicity"),
        )
        rules = [rule for key, rule in counters if statistics.get(key, 0) > 0]
        return (
            "+".join(rules) or "local-lemma",
            consumed
            and statistics.get("transmt-generated-lemmas", 0) > 0
            and bool(rules),
        )
    return ("", False)


def complete_record(
    record: dict[str, str],
    replay: ReplayResult | None,
    logs_root: Path,
) -> dict[str, str]:
    result = dict(record)
    result.update(
        {
            "replay_status": "",
            "replay_wall_seconds": "",
            "replay_exit_code": "",
            "statistics_available": "0",
            "producer_recognized": "0",
            "producer_attempted": "0",
            "producer_produced": "0",
            "producer_consumed": "0",
            "rule_id": "",
            "model_validation": "NOT_EXECUTED",
            "validation_status": "NOT_EXECUTED",
            "stdout_log": "",
            "stderr_log": "",
        }
    )
    producer = record["marginal_producer"]
    if replay is None:
        return result

    token = hashlib.sha256(record["formula_id"].encode("utf-8")).hexdigest()[:16]
    stdout_path = logs_root / f"{token}.stdout"
    stderr_path = logs_root / f"{token}.stderr"
    stdout_path.write_text(replay.stdout, encoding="utf-8", errors="replace")
    stderr_path.write_text(replay.stderr, encoding="utf-8", errors="replace")
    statistics = replay.statistics
    result.update(
        {
            "replay_status": replay.status,
            "replay_wall_seconds": f"{replay.wall_seconds:.6f}",
            "replay_exit_code": str(replay.exit_code),
            "statistics_available": str(int(bool(statistics))),
            "stdout_log": (Path("logs") / stdout_path.name).as_posix(),
            "stderr_log": (Path("logs") / stderr_path.name).as_posix(),
        }
    )
    for state in ("recognized", "attempted", "produced", "consumed"):
        result[f"producer_{state}"] = str(
            statistic_flag(statistics, producer, state)
        )
    rule_id, evidence_ok = rule_evidence(
        producer,
        record["family"],
        record["expected_status"],
        statistics,
    )
    result["rule_id"] = rule_id
    combined_output = f"{replay.stdout}\n{replay.stderr}"
    if record["expected_status"] == "SAT":
        model_ok = (
            replay.exit_code == 0
            and replay.status == "SAT"
            and not MODEL_FAILURE_RE.search(combined_output)
        )
        result["model_validation"] = "PASS" if model_ok else "FAIL"
    else:
        model_ok = True
        result["model_validation"] = "NOT_APPLICABLE"
    result["validation_status"] = (
        "PASS"
        if replay.exit_code == 0
        and replay.status == record["expected_status"]
        and evidence_ok
        and model_ok
        else "FAIL"
    )
    return result


def write_tsv(
    path: Path,
    fields: Sequence[str],
    rows: Sequence[dict[str, str]],
) -> None:
    with path.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(
            handle,
            fieldnames=fields,
            delimiter="\t",
            lineterminator="\n",
        )
        writer.writeheader()
        writer.writerows(rows)


def summary_rows(
    records: Sequence[dict[str, str]],
    archive_hash: str,
    executed: bool,
) -> list[dict[str, str]]:
    counts = Counter(record["expected_status"] for record in records)
    producers = Counter(record["marginal_producer"] for record in records)
    validation = Counter(record["validation_status"] for record in records)
    rows = [
        {"metric": "archive_sha256", "value": archive_hash},
        {"metric": "unique_total", "value": str(len(records))},
        {"metric": "unique_sat", "value": str(counts["SAT"])},
        {"metric": "unique_unsat", "value": str(counts["UNSAT"])},
        {
            "metric": "attribution_missing",
            "value": str(sum(not record["marginal_producer"] for record in records)),
        },
        {
            "metric": "attribution_ambiguous",
            "value": str(
                sum("," in record["marginal_producer"] for record in records)
            ),
        },
    ]
    rows.extend(
        {
            "metric": f"producer_{producer}",
            "value": str(producers[producer]),
        }
        for producer in ATTRIBUTION_PROFILES
    )
    rows.extend(
        (
            {"metric": "replay_executed", "value": str(int(executed))},
            {"metric": "validation_pass", "value": str(validation["PASS"])},
            {"metric": "validation_fail", "value": str(validation["FAIL"])},
            {
                "metric": "model_validation_pass",
                "value": str(
                    sum(record["model_validation"] == "PASS" for record in records)
                ),
            },
        )
    )
    return rows


def write_latex(
    numbers_path: Path,
    rows_path: Path,
    records: Sequence[dict[str, str]],
    archive_hash: str,
) -> None:
    counts = Counter(record["expected_status"] for record in records)
    producers = Counter(record["marginal_producer"] for record in records)
    passed = sum(record["validation_status"] == "PASS" for record in records)
    model_passed = sum(
        record["model_validation"] == "PASS" for record in records
    )
    numbers = (
        f"% Generated by scripts/results/validate_verdicts.py\n"
        f"% Source archive SHA-256: {archive_hash}\n"
        f"\\providecommand{{\\EvalValidationUnique}}{{{len(records)}}}\n"
        f"\\providecommand{{\\EvalValidationSat}}{{{counts['SAT']}}}\n"
        f"\\providecommand{{\\EvalValidationUnsat}}{{{counts['UNSAT']}}}\n"
        f"\\providecommand{{\\EvalValidationPass}}{{{passed}}}\n"
        f"\\providecommand{{\\EvalValidationModelPass}}{{{model_passed}}}\n"
        f"\\providecommand{{\\EvalValidationParikh}}{{{producers['parikh']}}}\n"
        f"\\providecommand{{\\EvalValidationFactor}}{{{producers['factor']}}}\n"
        f"\\providecommand{{\\EvalValidationWitness}}{{{producers['witness']}}}\n"
        f"\\providecommand{{\\EvalValidationPath}}{{{producers['path']}}}\n"
        f"\\providecommand{{\\EvalValidationLocal}}{{{producers['local']}}}\n"
    )
    table_rows = (
        "\\providecommand{\\EvalValidationRows}{%\n"
        f"SAT & {counts['SAT']} & {model_passed} & "
        "Fresh replay with internal model validation \\\\\n"
        f"UNSAT & {counts['UNSAT']} & "
        f"{sum(record['validation_status'] == 'PASS' and record['expected_status'] == 'UNSAT' for record in records)} & "
        "Fresh replay with consumed-rule evidence \\\\\n"
        f"All & {len(records)} & {passed} & "
        "Exact one-producer profile attribution \\\\\n"
        "}\n"
    )
    numbers_path.parent.mkdir(parents=True, exist_ok=True)
    rows_path.parent.mkdir(parents=True, exist_ok=True)
    numbers_path.write_text(numbers, encoding="utf-8")
    rows_path.write_text(table_rows, encoding="utf-8")


def main() -> int:
    args = parse_args()
    output = args.output.expanduser().resolve()
    try:
        if args.timeout <= 0 or args.jobs <= 0:
            raise ValueError("--timeout and --jobs must be positive")
        if args.expected_formulas <= 0 or args.expected_unique <= 0:
            raise ValueError("expected counts must be positive")
        if output.exists():
            raise ValueError(f"refusing to overwrite existing output: {output}")
        if bool(args.latex_numbers) != bool(args.latex_rows):
            raise ValueError("--latex-numbers and --latex-rows must be used together")
        wrapper = repo_root() / "scripts" / "solvers" / "transmt.sh"
        if not wrapper.is_file() or not os.access(wrapper, os.X_OK):
            raise FileNotFoundError(f"missing TranSMT wrapper: {wrapper}")
        binary = args.binary.expanduser().resolve() if args.binary else None
        if binary is not None and (
            not binary.is_file() or not os.access(binary, os.X_OK)
        ):
            raise FileNotFoundError(f"TranSMT binary is not executable: {binary}")

        with materialized_results(args.results) as (results_root, archive_hash):
            tables = load_result_tree(results_root, args.expected_formulas)
            records = unique_records(tables)
            if len(records) != args.expected_unique:
                raise ValueError(
                    f"expected {args.expected_unique} unique verdicts, "
                    f"found {len(records)}"
                )
            missing = [
                record["formula_id"]
                for record in records
                if not record["marginal_producer"]
            ]
            ambiguous = [
                record["formula_id"]
                for record in records
                if "," in record["marginal_producer"]
            ]
            if missing or ambiguous:
                raise ValueError(
                    "producer attribution is not exact: "
                    f"missing={len(missing)} ambiguous={len(ambiguous)}"
                )

            output.mkdir(parents=True)
            logs_root = output / "logs"
            logs_root.mkdir()
            replay_by_id: dict[str, ReplayResult] = {}
            if args.execute:
                with concurrent.futures.ThreadPoolExecutor(
                    max_workers=args.jobs
                ) as executor:
                    futures = {
                        executor.submit(
                            replay_one,
                            record,
                            wrapper,
                            binary,
                            args.timeout,
                        ): record["formula_id"]
                        for record in records
                    }
                    for index, future in enumerate(
                        concurrent.futures.as_completed(futures),
                        start=1,
                    ):
                        replay = future.result()
                        replay_by_id[replay.formula_id] = replay
                        if index % 25 == 0 or index == len(futures):
                            print(
                                f"[verdict-validation] replayed "
                                f"{index}/{len(futures)}",
                                flush=True,
                            )

            completed = [
                complete_record(
                    record,
                    replay_by_id.get(record["formula_id"]),
                    logs_root,
                )
                for record in records
            ]
            write_tsv(output / "unique-verdicts.tsv", AUDIT_FIELDS, completed)
            summary = summary_rows(completed, archive_hash, args.execute)
            write_tsv(output / "summary.tsv", SUMMARY_FIELDS, summary)
            failures = [
                record for record in completed
                if args.execute and record["validation_status"] != "PASS"
            ]
            if args.latex_numbers and args.latex_rows:
                if not args.execute or failures:
                    raise ValueError(
                        "LaTeX artifacts require a complete passing replay"
                    )
                write_latex(
                    args.latex_numbers.expanduser().resolve(),
                    args.latex_rows.expanduser().resolve(),
                    completed,
                    archive_hash,
                )
    except (FileNotFoundError, OSError, ValueError, tarfile.TarError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1

    counts = Counter(record["expected_status"] for record in completed)
    validation = Counter(record["validation_status"] for record in completed)
    print(
        "[verdict-validation] "
        f"unique={len(completed)} sat={counts['SAT']} unsat={counts['UNSAT']} "
        f"pass={validation['PASS']} fail={validation['FAIL']} output={output}"
    )
    return 1 if args.execute and validation["FAIL"] else 0


if __name__ == "__main__":
    raise SystemExit(main())
