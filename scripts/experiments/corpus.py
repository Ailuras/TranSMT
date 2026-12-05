#!/usr/bin/env python3
"""Characterize the immutable benchmark population with a small SMT-LIB parser.

The input is an explicit ``config-results.tsv``.  Repeated configurations are
deduplicated by formula ID after metadata consistency checks.  Every source
hash is verified before the new, immutable output directory is created.
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import math
import sys
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Iterable, Iterator, List, Sequence, Union


FAMILIES = ("PCP", "RNA", "Transducer+", "WebApp", "SplitSMT")
CONTENT_RE_SYMBOLS = (
    "str.contains",
    "str.prefixof",
    "str.suffixof",
    "str.in_re",
    "str.is_digit",
)
FORMULA_FIELDS = (
    "formula_id",
    "source_path",
    "source_sha256",
    "family",
    "bytes",
    "assertions",
    "assertion_ast_nodes",
    "string_variables",
    "integer_variables",
    "replace_all_terms",
    "concat_terms",
    "content_re_terms",
    "length_terms",
    "quantified",
)
SUMMARY_FIELDS = (
    "family",
    "total",
    "bytes_median",
    "bytes_p90",
    "bytes_mean",
    "assertions_median",
    "assertions_p90",
    "assertions_mean",
    "assertion_ast_nodes_median",
    "assertion_ast_nodes_p90",
    "assertion_ast_nodes_mean",
    "string_variables_median",
    "string_variables_p90",
    "string_variables_mean",
    "integer_variables_median",
    "integer_variables_p90",
    "integer_variables_mean",
    "replace_all_terms_median",
    "replace_all_terms_p90",
    "replace_all_terms_mean",
    "concat_terms_median",
    "concat_terms_p90",
    "concat_terms_mean",
    "content_re_terms_median",
    "content_re_terms_p90",
    "content_re_terms_mean",
    "length_terms_median",
    "length_terms_p90",
    "length_terms_mean",
    "quantified_formulas",
)


@dataclass(frozen=True)
class Atom:
    kind: str
    value: str


SExpr = Union[Atom, List["SExpr"]]


@dataclass(frozen=True)
class FormulaMetadata:
    formula_id: str
    source_path: str
    source_sha256: str
    family: str


@dataclass(frozen=True)
class FormulaFeatures:
    formula_id: str
    source_path: str
    source_sha256: str
    family: str
    bytes: int
    assertions: int
    assertion_ast_nodes: int
    string_variables: int
    integer_variables: int
    replace_all_terms: int
    concat_terms: int
    content_re_terms: int
    length_terms: int
    quantified: int


def repo_root() -> Path:
    return Path(__file__).resolve().parents[2]


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--expected-formulas", type=int, default=2854)
    return parser.parse_args()


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def tokenize(text: str) -> Iterator[Atom]:
    index = 0
    length = len(text)
    while index < length:
        char = text[index]
        if char.isspace():
            index += 1
            continue
        if char == ";":
            newline = text.find("\n", index + 1)
            index = length if newline < 0 else newline + 1
            continue
        if char in "()":
            yield Atom("paren", char)
            index += 1
            continue
        if char == '"':
            start = index
            index += 1
            while index < length:
                if text[index] != '"':
                    index += 1
                    continue
                if index + 1 < length and text[index + 1] == '"':
                    index += 2
                    continue
                index += 1
                break
            else:
                raise ValueError(f"unterminated string literal at byte {start}")
            yield Atom("string", text[start:index])
            continue
        if char == "|":
            start = index
            index += 1
            escaped = False
            while index < length:
                current = text[index]
                index += 1
                if escaped:
                    escaped = False
                elif current == "\\":
                    escaped = True
                elif current == "|":
                    break
            else:
                raise ValueError(f"unterminated quoted symbol at byte {start}")
            yield Atom("quoted-symbol", text[start:index])
            continue
        start = index
        while index < length and not text[index].isspace() and text[index] not in "();":
            index += 1
        if index == start:
            raise ValueError(f"unexpected character {text[index]!r} at byte {index}")
        yield Atom("symbol", text[start:index])


def parse_sexprs(text: str) -> list[SExpr]:
    roots: list[SExpr] = []
    stack: list[list[SExpr]] = []
    for token in tokenize(text):
        if token.kind != "paren":
            if stack:
                stack[-1].append(token)
            else:
                roots.append(token)
            continue
        if token.value == "(":
            node: list[SExpr] = []
            if stack:
                stack[-1].append(node)
            else:
                roots.append(node)
            stack.append(node)
        else:
            if not stack:
                raise ValueError("unmatched closing parenthesis")
            stack.pop()
    if stack:
        raise ValueError("unclosed parenthesis")
    return roots


def symbol(node: SExpr) -> str:
    return node.value if isinstance(node, Atom) and node.kind == "symbol" else ""


def node_count(node: SExpr) -> int:
    if isinstance(node, Atom):
        return 1
    return 1 + sum(node_count(child) for child in node)


def symbol_count(node: SExpr, target: str) -> int:
    if isinstance(node, Atom):
        return int(node.kind == "symbol" and node.value == target)
    return sum(symbol_count(child, target) for child in node)


def contains_symbol(node: SExpr, targets: set[str]) -> bool:
    if isinstance(node, Atom):
        return node.kind == "symbol" and node.value in targets
    return any(contains_symbol(child, targets) for child in node)


def declared_variable_sort(command: SExpr) -> str:
    if not isinstance(command, list) or not command:
        return ""
    head = symbol(command[0])
    if head == "declare-const" and len(command) == 3:
        return symbol(command[2])
    if (
        head == "declare-fun"
        and len(command) == 4
        and isinstance(command[2], list)
        and not command[2]
    ):
        return symbol(command[3])
    return ""


def characterize(metadata: FormulaMetadata) -> FormulaFeatures:
    path = repo_root() / metadata.source_path
    data = path.read_bytes()
    digest = sha256_bytes(data)
    if digest != metadata.source_sha256:
        raise ValueError(
            f"source hash mismatch for {metadata.formula_id}: "
            f"expected {metadata.source_sha256}, found {digest}"
        )
    roots = parse_sexprs(data.decode("utf-8", errors="strict"))
    commands = [root for root in roots if isinstance(root, list) and root]
    assertions = [
        command[1]
        for command in commands
        if symbol(command[0]) == "assert" and len(command) == 2
    ]
    sorts = [declared_variable_sort(command) for command in commands]
    return FormulaFeatures(
        formula_id=metadata.formula_id,
        source_path=metadata.source_path,
        source_sha256=metadata.source_sha256,
        family=metadata.family,
        bytes=len(data),
        assertions=len(assertions),
        assertion_ast_nodes=sum(node_count(assertion) for assertion in assertions),
        string_variables=sum(sort == "String" for sort in sorts),
        integer_variables=sum(sort == "Int" for sort in sorts),
        # Definitions are semantically part of a benchmark too.  In
        # Transducer+, most replace_all terms occur in define-fun bodies that
        # are subsequently called from assertions.
        replace_all_terms=sum(
            symbol_count(command, "str.replace_all") for command in commands
        ),
        concat_terms=sum(symbol_count(command, "str.++") for command in commands),
        content_re_terms=sum(
            symbol_count(command, target)
            for command in commands
            for target in CONTENT_RE_SYMBOLS
        ),
        length_terms=sum(symbol_count(command, "str.len") for command in commands),
        quantified=int(
            any(contains_symbol(command, {"forall", "exists"}) for command in commands)
        ),
    )


def load_metadata(path: Path) -> list[FormulaMetadata]:
    required = {"formula_id", "source_path", "source_sha256", "family"}
    metadata: dict[str, FormulaMetadata] = {}
    with path.open("r", encoding="utf-8", newline="") as handle:
        reader = csv.DictReader(handle, delimiter="\t")
        missing = sorted(required - set(reader.fieldnames or ()))
        if missing:
            raise ValueError(f"missing input columns: {', '.join(missing)}")
        for row_number, row in enumerate(reader, start=2):
            item = FormulaMetadata(
                formula_id=row.get("formula_id") or "",
                source_path=row.get("source_path") or "",
                source_sha256=row.get("source_sha256") or "",
                family=row.get("family") or "",
            )
            if not item.formula_id or not item.source_path:
                raise ValueError(f"missing formula identity at {path}:{row_number}")
            if item.family not in FAMILIES:
                raise ValueError(f"invalid family at {path}:{row_number}: {item.family!r}")
            if len(item.source_sha256) != 64:
                raise ValueError(f"invalid source hash at {path}:{row_number}")
            prior = metadata.get(item.formula_id)
            if prior is not None and prior != item:
                raise ValueError(f"inconsistent metadata for {item.formula_id}")
            metadata[item.formula_id] = item
    return [metadata[key] for key in sorted(metadata)]


def percentile(values: Sequence[int], fraction: float) -> float:
    if not values:
        raise ValueError("percentile of empty sequence")
    ordered = sorted(values)
    position = (len(ordered) - 1) * fraction
    lower = math.floor(position)
    upper = math.ceil(position)
    if lower == upper:
        return float(ordered[lower])
    weight = position - lower
    return ordered[lower] * (1.0 - weight) + ordered[upper] * weight


def render_number(value: float) -> str:
    return f"{value:.0f}" if value.is_integer() else f"{value:.1f}"


def summary_rows(features: Sequence[FormulaFeatures]) -> list[dict[str, object]]:
    rows: list[dict[str, object]] = []
    metrics = (
        ("bytes", "bytes"),
        ("assertions", "assertions"),
        ("assertion_ast_nodes", "assertion_ast_nodes"),
        ("string_variables", "string_variables"),
        ("integer_variables", "integer_variables"),
        ("replace_all_terms", "replace_all_terms"),
        ("concat_terms", "concat_terms"),
        ("content_re_terms", "content_re_terms"),
        ("length_terms", "length_terms"),
    )
    for family in (*FAMILIES, "Total"):
        selected = (
            list(features)
            if family == "Total"
            else [feature for feature in features if feature.family == family]
        )
        if not selected:
            continue
        row: dict[str, object] = {"family": family, "total": len(selected)}
        for field, prefix in metrics:
            values = [int(getattr(feature, field)) for feature in selected]
            row[f"{prefix}_median"] = render_number(percentile(values, 0.50))
            row[f"{prefix}_p90"] = render_number(percentile(values, 0.90))
            row[f"{prefix}_mean"] = f"{sum(values) / len(values):.1f}"
        row["quantified_formulas"] = sum(feature.quantified for feature in selected)
        rows.append(row)
    return rows


def write_tsv(
    path: Path,
    fields: Sequence[str],
    rows: Iterable[dict[str, object]],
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


def main() -> int:
    args = parse_args()
    output = args.output.expanduser().resolve()
    try:
        if args.expected_formulas <= 0:
            raise ValueError("--expected-formulas must be positive")
        if output.exists():
            raise ValueError(f"refusing to overwrite existing output: {output}")
        metadata = load_metadata(args.input.expanduser().resolve())
        if len(metadata) != args.expected_formulas:
            raise ValueError(
                f"expected {args.expected_formulas} formulas, found {len(metadata)}"
            )
        features = [characterize(item) for item in metadata]
        output.mkdir(parents=True)
        write_tsv(
            output / "corpus-formulas.tsv",
            FORMULA_FIELDS,
            (asdict(feature) for feature in features),
        )
        write_tsv(
            output / "corpus-summary.tsv",
            SUMMARY_FIELDS,
            summary_rows(features),
        )
    except (OSError, UnicodeError, ValueError, csv.Error) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    print(f"[characterize] formulas={len(features)} output={output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
