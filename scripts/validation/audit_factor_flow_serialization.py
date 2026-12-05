#!/usr/bin/env python3
"""Compare submitted factor-flow queries with equations reconstructed from tiles.

This is a structural, coefficient-level audit, not SMT equivalence checking.
Expected equations are written from supplement A.3. Only the specification
checker's beta() definition is reused; solver code is not imported. The decoder
uses the emitter's documented variable allocation convention: c, p, s, e groups,
each ordered by factor length and then lexicographic/base-three selector code.
Source tile maps are read from the benchmark assertions and replacement chains.
The audit does not validate complete support guards, recognizer completeness,
SAT/UNSAT verdicts, or arbitrary inputs outside the submitted replay corpus.
"""

from __future__ import annotations

import argparse
from collections import Counter
import csv
import hashlib
import importlib.util
import itertools
import json
from pathlib import Path
import re
import sys

sys.setrecursionlimit(20000)
sys.dont_write_bytecode = True  # Keep the submitted specification script read-only.
ROOT = Path(__file__).resolve().parents[2]
REPLAY = ROOT / "experiment-results/03-soundness-validation/pcp-lia-replay"
SPEC = ROOT / "scripts/validation/check_factor_flow_spec.py"
EMITTER = ROOT / "transmt/src/smt/theory_str_noodler/transmt_extension.cpp"
MODULE = importlib.util.spec_from_file_location("factor_flow_spec", SPEC)
spec = importlib.util.module_from_spec(MODULE)
MODULE.loader.exec_module(spec)


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def digest(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True).encode()).hexdigest()


def sexprs(text):
    """Small SMT-LIB data parser; quoted strings stay distinguishable from symbols."""
    tokens = re.findall(r';[^\n]*|"(?:[^\"]|"")*"|\|[^|]*\||[()]|[^\s();]+', text)
    roots, stack = [], []
    for tok in tokens:
        if tok.startswith(";"):
            continue
        if tok == "(":
            stack.append([])
        elif tok == ")":
            if not stack:
                raise ValueError("unbalanced closing parenthesis")
            value = tuple(stack.pop())
            (stack[-1] if stack else roots).append(value)
        else:
            (stack[-1] if stack else roots).append(tok)
    if stack:
        raise ValueError("unbalanced opening parenthesis")
    return roots


def string_value(atom):
    if isinstance(atom, str) and atom.startswith('"') and atom.endswith('"'):
        # Submitted tile strings are ASCII 0/1. Reject unsupported escapes.
        value = atom[1:-1].replace('""', '"')
        if "\\" in value:
            raise ValueError("escaped source strings are outside this corpus auditor")
        return value
    raise ValueError(f"not a string literal: {atom!r}")


def source_tiles(path):
    """Extract the unique pair of complete three-selector output chains."""
    assertions = [x[1] for x in sexprs(path.read_text()) if x[0] == "assert"]
    aliases, constants, definitions = {}, {}, {}
    equalities = []

    def root(x):
        while x in aliases:
            x = aliases[x]
        return x

    for atom in assertions:
        if not isinstance(atom, tuple) or atom[0] != "=" or len(atom) != 3:
            continue
        lhs, rhs = atom[1:]
        equalities.append((lhs, rhs))
        if isinstance(lhs, str) and isinstance(rhs, str):
            if rhs.startswith('"'):
                constants[lhs] = string_value(rhs)
            elif lhs.startswith('"'):
                constants[rhs] = string_value(lhs)
            elif root(lhs) != root(rhs):
                aliases[root(lhs)] = root(rhs)
        for out, term in ((lhs, rhs), (rhs, lhs)):
            if isinstance(out, str) and isinstance(term, tuple) and term[0] == "str.replace_all":
                if out in definitions:
                    raise ValueError("multiple definitions for a replacement output")
                definitions[out] = term

    def tile(x):
        return constants[x] if x in constants else string_value(x)

    def chain(out):
        seq, seen = [], set()
        while isinstance(out, str) and out in definitions:
            if out in seen:
                raise ValueError("cyclic replacement chain")
            seen.add(out)
            _, inp, pat, repl = definitions[out]
            seq.append((string_value(pat), tile(repl)))
            out = inp
        return root(out) if isinstance(out, str) else out, tuple(reversed(seq))

    matches = []
    for lhs, rhs in equalities:
        if not isinstance(lhs, str) or not isinstance(rhs, str):
            continue
        src1, top = chain(lhs)
        src2, bot = chain(rhs)
        if len(top) == len(bot) == 3 and src1 == src2:
            patterns = tuple(x[0] for x in top)
            if patterns != tuple(x[0] for x in bot) or len(set(patterns)) != 3:
                raise ValueError("selector mismatch")
            if any(len(p) != 1 for p in patterns):
                raise ValueError("not a single-character selector")
            top_tiles, bot_tiles = [x[1] for x in top], [x[1] for x in bot]
            if any(not t for t in top_tiles + bot_tiles):
                raise ValueError("empty tile")
            if set(patterns) & set("".join(top_tiles + bot_tiles)):
                raise ValueError("tile reintroduces a selector")
            matches.append((patterns, top_tiles, bot_tiles))
    if len(matches) != 1:
        raise ValueError(f"expected one source chain pair, got {len(matches)}")
    return matches[0]


def factors(length):
    return list(itertools.product(range(3), repeat=length))


def var(family, word):
    return family + ":" + "".join(map(str, word))


def decode_names(declarations, k):
    kinds = {"occ": ("c", k), "prefix": ("p", k - 1),
             "suffix": ("s", k - 1), "exact": ("e", k - 2)}
    grouped = {kind: [] for kind in kinds}
    for decl in declarations:
        if len(decl) != 4 or decl[2:] != ((), "Int"):
            raise ValueError(f"unexpected declaration: {decl}")
        match = re.fullmatch(r"transmt_pcp_(occ|prefix|suffix|exact)!(\d+)", decl[1])
        if not match:
            raise ValueError(f"unknown serialized variable: {decl[1]}")
        grouped[match[1]].append((int(match[2]), decl[1]))
    decoded, allocated = {}, []
    for kind, (family, maxlen) in kinds.items():
        names = sorted(grouped[kind])
        words = [w for length in range(1, maxlen + 1) for w in factors(length)]
        if len(names) != len(words):
            raise ValueError(f"wrong {kind} declaration count: {len(names)}")
        for (_, name), word in zip(names, words):
            if name in decoded:
                raise ValueError("duplicate declaration")
            decoded[name] = var(family, word)
        allocated.extend(i for i, _ in names)
    if allocated != list(range(allocated[0], allocated[0] + len(allocated))):
        raise ValueError("nonconsecutive or reordered fresh-variable families")
    return decoded


def expand(node, env=None):
    env = {} if env is None else env
    while isinstance(node, tuple) and node and node[0] == "let":
        additions = {name: expand(value, env) for name, value in node[1]}
        env = {**env, **additions}  # simultaneous SMT-LIB let binding
        node = node[2]
    if isinstance(node, str):
        return env.get(node, node)
    return tuple(expand(x, env) for x in node)


def flatten_and(node):
    if node[0] == "and":
        return [atom for child in node[1:] for atom in flatten_and(child)]
    return [node]


def add_poly(a, b, scale=1):
    result = dict(a)
    for name, coefficient in b.items():
        result[name] = result.get(name, 0) + scale * coefficient
    return {name: value for name, value in result.items() if value}


def linear(node, names):
    if isinstance(node, str):
        if re.fullmatch(r"-?\d+", node):
            return {"": int(node)} if int(node) else {}
        if node not in names:
            raise ValueError(f"unknown linear symbol: {node}")
        return {names[node]: 1}
    op, *args = node
    if op in ("+", "-"):
        if op == "-" and len(args) == 1:
            return {key: -value for key, value in linear(args[0], names).items()}
        result = linear(args[0], names)
        for term in args[1:]:
            result = add_poly(result, linear(term, names), 1 if op == "+" else -1)
        return result
    if op == "*" and len(args) == 2:
        lhs, rhs = [linear(x, names) for x in args]
        if set(lhs) <= {""}:
            return {key: lhs.get("", 0) * value for key, value in rhs.items() if lhs.get("", 0) * value}
        if set(rhs) <= {""}:
            return {key: rhs.get("", 0) * value for key, value in lhs.items() if rhs.get("", 0) * value}
    raise ValueError(f"unsupported/nonlinear arithmetic: {node}")


def canonical(op, poly):
    poly = {name: value for name, value in poly.items() if value}
    if op == ">=":
        poly = {name: -value for name, value in poly.items()}
        op = "<="
    if op not in ("=", "<="):
        raise ValueError(f"unsupported relation {op}")
    ordered = tuple(sorted(poly.items()))
    if op == "=" and ordered and ordered[0][1] < 0:
        ordered = tuple((name, -value) for name, value in ordered)
    return (op, ordered)


def normalize(atom, names):
    if not isinstance(atom, tuple) or len(atom) != 3:
        raise ValueError(f"unexpected conjunct {atom}")
    return canonical(atom[0], add_poly(linear(atom[1], names), linear(atom[2], names), -1))


def parse_query(text, k):
    roots = sexprs(text)
    declarations = [x for x in roots if x[0] == "declare-fun"]
    names = decode_names(declarations, k)
    atoms = [a for x in roots if x[0] == "assert" for a in flatten_and(expand(x[1]))]
    return Counter(normalize(a, names) for a in atoms), atoms, names, declarations


def expected_constraints(top, bottom, k):
    """Direct transcription of A.3's variable domains and named equations."""
    result, labels = Counter(), {}

    def put(family, tag, op, poly):
        key = canonical(op, poly)
        result[key] += 1
        labels.setdefault(key, []).append((family, tag))

    def total(family, length):
        return {var(family, w): 1 for w in factors(length)}

    for family, maxlen in (("c", k), ("p", k - 1), ("s", k - 1), ("e", k - 2)):
        for length in range(1, maxlen + 1):
            for word in factors(length):
                v = var(family, word)
                put("domain", v + ">=0", ">=", {v: 1})
                if family != "c":
                    put("domain", v + "<=1", "<=", {v: 1, "": -1})
    for family in ("p", "s"):
        put("boundary", family + "-one", "=", add_poly(total(family, 1), {"": -1}))
    for length in range(1, k - 1):
        p_here, p_next = total("p", length), total("p", length + 1)
        s_next, e_here = total("s", length + 1), total("e", length)
        put("boundary", f"prefix-sums-{length}", "<=", add_poly(p_next, p_here, -1))
        put("boundary", f"boundary-match-{length}", "=", add_poly(s_next, p_next, -1))
        put("boundary", f"exact-sum-{length}", "=", add_poly(add_poly(e_here, p_next), p_here, -1))
        for w in factors(length):
            prefix = {var("p", w): 1, var("e", w): -1}
            suffix = {var("s", w): 1, var("e", w): -1}
            for a in range(3):
                prefix[var("p", w + (a,))] = -1
                suffix[var("s", (a,) + w)] = -1
            put("boundary", "prefix-refine-" + str(w), "=", prefix)
            put("boundary", "suffix-refine-" + str(w), "=", suffix)
    for length in range(1, k):
        for w in factors(length):
            incoming = {var("c", w): 1, var("p", w): -1}
            outgoing = {var("c", w): 1, var("s", w): -1}
            for a in range(3):
                incoming[var("c", (a,) + w)] = -1
                outgoing[var("c", w + (a,))] = -1
            put("occurrence-flow", "incoming-" + str(w), "=", incoming)
            put("occurrence-flow", "outgoing-" + str(w), "=", outgoing)
    alphabet = sorted(set("".join(top + bottom)))
    output_coefficients = []
    for length in range(1, k + 1):
        for letters in itertools.product(alphabet, repeat=length):
            q = "".join(letters)
            poly = {}
            for span in range(1, length + 1):
                for w in factors(span):
                    value = spec.beta(q, w, top) - spec.beta(q, w, bottom)
                    if value:
                        poly[var("c", w)] = value
            output_coefficients.append((q, sorted(poly.items())))
            # A.3's 0=0 equations impose no restriction and are not serialized.
            if poly:
                put("output-balance", q, "=", poly)
    return result, labels, output_coefficients


def describe_diff(expected, actual):
    return {"missing": sum((expected - actual).values()),
            "extra": sum((actual - expected).values()),
            "missing_examples": [repr(x) for x in list(expected - actual)[:3]],
            "extra_examples": [repr(x) for x in list(actual - expected)[:3]]}


def render(node):
    return "(" + " ".join(render(x) for x in node) + ")" if isinstance(node, tuple) else node


def negative_controls(expected, labels, atoms, names, declarations, k):
    """Mutate in-memory query text, then rerun parser and full comparison."""
    keys = [normalize(atom, names) for atom in atoms]

    def select(family, tag=None):
        return next(i for i, key in enumerate(keys) if any(
            fam == family and (tag is None or tag in label) for fam, label in labels.get(key, [])))

    out, flow, boundary = select("output-balance"), select("occurrence-flow"), select("boundary", "prefix-refine")
    upper = select("domain", "p:0<=1")
    output_variable = next(name for name, decoded in names.items() if decoded in dict(keys[out][1]))
    mutated_output = ("=", ("+", atoms[out][1], output_variable), atoms[out][2])
    variants = [
        ("change_one_output_coefficient", out, mutated_output),
        ("remove_output_equation", out, None),
        ("remove_occurrence_flow", flow, None),
        ("remove_prefix_refinement", boundary, None),
        ("relax_prefix_binary_upper_bound", upper, ("<=", atoms[upper][1], "2")),
    ]
    results = []
    for name, index, replacement in variants:
        changed = list(atoms)
        if replacement is None:
            del changed[index]
        else:
            changed[index] = replacement
        text = "\n".join(render(x) for x in declarations) + "\n" + render(("assert", ("and", *changed)))
        actual, _, _, _ = parse_query(text, k)
        results.append({"mutation": name, "detected": actual != expected,
                        "mutant_text_sha256": hashlib.sha256(text.encode()).hexdigest(),
                        **describe_diff(expected, actual)})
    if not all(x["detected"] for x in results):
        raise AssertionError("negative control was not detected")
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", type=Path, default=REPLAY / "manifest.tsv")
    parser.add_argument("--out", type=Path, default=ROOT / "experiment-results/07-additional-experiments/factor-flow-structural-audit")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    entries = list(csv.DictReader(args.manifest.open(), delimiter="\t"))
    if len(entries) != 254 or len({x["formula_id"] for x in entries}) != 254:
        raise ValueError("expected all 254 unique submitted replay entries")
    rows, details, controls = [], [], None
    for entry in entries:
        source = ROOT / entry["source_path"]
        query = args.manifest.parent / entry["query_path"]
        source_sha, query_sha = sha(source), sha(query)
        if source_sha != entry["source_sha256"] or query_sha != entry["query_sha256"]:
            raise ValueError(f"manifest hash mismatch: {entry['formula_id']}")
        k = int(entry["factor_order"])
        if k != 4 or entry["export_profile"] != "no-parikh":
            raise ValueError("unexpected export profile/order")
        patterns, top, bottom = source_tiles(source)
        expected, labels, coefficients = expected_constraints(top, bottom, k)
        actual, atoms, names, declarations = parse_query(query.read_text(), k)
        difference = describe_diff(expected, actual)
        families = Counter(family for label in labels.values() for family, _ in label)
        row = {"formula_id": entry["formula_id"], "source_sha256": source_sha,
               "query_sha256": query_sha, "order": k, "variables": len(names),
               "expected_conjuncts": sum(expected.values()), "actual_conjuncts": sum(actual.values()),
               **{family.replace("-", "_") + "_conjuncts": count for family, count in families.items()},
               "output_factor_rows_including_zero": len(coefficients),
               "nonzero_output_coefficients": sum(len(row) for _, row in coefficients),
               "missing": difference["missing"], "extra": difference["extra"],
               "status": "PASS" if expected == actual else "FAIL",
               "expected_normalized_sha256": digest(sorted(expected.items())),
               "actual_normalized_sha256": digest(sorted(actual.items())),
               "coefficient_table_sha256": digest(coefficients)}
        rows.append(row)
        details.append({"formula_id": entry["formula_id"], "selectors": patterns,
                        "top": top, "bottom": bottom, **difference})
        if controls is None and expected == actual:
            controls = {"base_formula_id": entry["formula_id"],
                        "base_query_sha256": query_sha,
                        "controls": negative_controls(expected, labels, atoms, names, declarations, k)}
    with (args.out / "factor-flow-structural-results.tsv").open("w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=list(rows[0]), delimiter="\t", lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    summary = {"audited_queries": len(rows), "matched_queries": sum(x["status"] == "PASS" for x in rows),
               "expected_conjuncts": sum(x["expected_conjuncts"] for x in rows),
               "actual_conjuncts": sum(x["actual_conjuncts"] for x in rows),
               "conjuncts_by_family": {family: sum(x[family + "_conjuncts"] for x in rows)
                   for family in ("domain", "boundary", "occurrence_flow", "output_balance")},
               "nonzero_output_coefficients": sum(x["nonzero_output_coefficients"] for x in rows),
               "negative_controls": controls,
               "input_and_auditor_sha256": {
                   "manifest": sha(args.manifest), "auditor": sha(__file__),
                   "specification_checker": sha(SPEC),
                   "emitter_reference_for_name_decoding_only": sha(EMITTER)},
               "scope": "Exact normalized linear-conjunct multiset comparison, including variable domains, boundary constraints, occurrence flow, and output-factor coefficients, for the 254 submitted order-four no-parikh exports.",
               "normalization": "Flatten let/and, collect linear terms, move RHS to LHS, orient >= as <= and equality sign canonically; retain duplicate conjuncts and coefficient magnitudes. Omit only identically-zero expected output equations, as serialization does.",
               "decoder_dependency": "Uses C++ emitter allocation convention (c,p,s,e families; factors in length/lexicographic order) only to assign semantic names. Source maps come from benchmark assertions. Expected equations come from supplement A.3; beta is reused from the Python specification checker, not from C++.",
               "excluded": "No solver calls or whole-query SMT equivalence; no proof of universal soundness; no full support-guard validation, rejected-recognition checks, or end-to-end learned-clause validation."}
    (args.out / "factor-flow-structural-summary.json").write_text(json.dumps(summary, indent=2) + "\n")
    (args.out / "factor-flow-structural-source-maps.json").write_text(json.dumps(details, indent=2) + "\n")
    print(json.dumps({key: summary[key] for key in ("audited_queries", "matched_queries", "expected_conjuncts", "actual_conjuncts", "nonzero_output_coefficients")}, indent=2))
    return 0 if summary["matched_queries"] == len(rows) else 1


if __name__ == "__main__":
    raise SystemExit(main())
