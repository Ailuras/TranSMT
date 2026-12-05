#!/usr/bin/env python3
"""E2 — independent check of the factor-flow constraint system (supplement A.4).

This is a *specification-level* test.  It re-implements Equations (3)-(10) and
the canonical variable assignment of supplement Lemma 2 from the paper text
alone, without reading transmt_extension.cpp, and asks one question:

    does the constraint system ever REJECT the canonical assignment induced by
    a real word?

If it does, the abstraction is over-tight, Proposition 1's necessity claim fails,
and every `learn not-B_pcp` derived from it is unsound.  That is exactly the
one-directional defect the review flagged as undetectable by replay.

Two modes:

  flow    Equations (3)-(9) do not mention the tile images, so they must hold for
          the canonical assignment of ANY word u over the selector alphabet.
          Tested on thousands of random words, including |u| below, at, and far
          above the factor order k.

  output  Equation (10) couples the counts to the tile images and holds only for
          genuine PCP solutions.  Tested on the known-solution instances emitted
          by gen_pcp_known_sat.py.  Also checks the stronger per-side identity
              sum_v beta^h_{q,v} c_v == #_q(h(u))
          which localises a failure to h or g instead of only their difference.

Usage:
    python3 check_factor_flow_spec.py flow   --samples 20000
    python3 check_factor_flow_spec.py output --manifest benchmarks/generated/pcp-known-sat/manifest.tsv
"""

from __future__ import annotations

import argparse
import csv
import itertools
import json
import random
import sys
from pathlib import Path

K_DEFAULT = 4  # transmt_extension.cpp: constexpr unsigned pcp_kgram_order = 4
SELECTOR_COUNT = 3  # |A| = 3


def words(alphabet: tuple[int, ...], length: int):
    return [tuple(w) for w in itertools.product(alphabet, repeat=length)]


def count_factor(word: tuple[int, ...], factor: tuple[int, ...]) -> int:
    """Number of (possibly overlapping) occurrences of `factor` in `word`."""
    if not factor or len(factor) > len(word):
        return 0
    return sum(
        1
        for i in range(len(word) - len(factor) + 1)
        if word[i : i + len(factor)] == factor
    )


def canonical_assignment(u: tuple[int, ...], k: int, alphabet: tuple[int, ...]):
    """Supplement Lemma 2: c_v = #_v(u), p_v = [v prefix u], s_v = [v suffix u], e_v = [u = v]."""
    c = {v: count_factor(u, v) for length in range(1, k + 1) for v in words(alphabet, length)}
    p = {
        v: int(u[: len(v)] == v)
        for length in range(1, k)
        for v in words(alphabet, length)
    }
    s = {
        v: int(u[-len(v) :] == v)
        for length in range(1, k)
        for v in words(alphabet, length)
    }
    e = {
        v: int(u == v)
        for length in range(1, max(k - 1, 1))
        for v in words(alphabet, length)
    }
    return c, p, s, e


def check_flow(u: tuple[int, ...], k: int, alphabet: tuple[int, ...]) -> list[str]:
    """Equations (3)-(9).  Returns a list of violation descriptions (empty = pass)."""
    c, p, s, e = canonical_assignment(u, k, alphabet)
    violations: list[str] = []

    def note(eq: str, detail: str) -> None:
        violations.append(f"u={''.join(map(str, u))} eq({eq}): {detail}")

    # (3) exactly one length-1 prefix and one length-1 suffix
    if sum(p[v] for v in words(alphabet, 1)) != 1:
        note("3", "sum of order-1 prefix indicators != 1")
    if sum(s[v] for v in words(alphabet, 1)) != 1:
        note("3", "sum of order-1 suffix indicators != 1")

    # nonnegativity and nonemptiness
    if any(value < 0 for value in c.values()):
        note("nonneg", "negative occurrence count")
    if sum(c[v] for v in words(alphabet, 1)) < 1:
        note("nonempty", "order-1 occurrence total is zero")

    for length in range(1, max(k - 1, 1)):
        p_here = sum(p[v] for v in words(alphabet, length))
        p_next = sum(p[v] for v in words(alphabet, length + 1))
        s_next = sum(s[v] for v in words(alphabet, length + 1))
        e_here = sum(e[v] for v in words(alphabet, length))

        # (4) prefix indicators are non-increasing in order
        if not p_next <= p_here:
            note("4", f"length={length}: {p_next} > {p_here}")
        # (5) prefix and suffix totals agree at every order
        if s_next != p_next:
            note("5", f"length={length}: suffix {s_next} != prefix {p_next}")
        # (6) the drop between orders is exactly the exact-length indicator
        if e_here + p_next != p_here:
            note("6", f"length={length}: {e_here} + {p_next} != {p_here}")

        # (7)/(8) per-word prefix and suffix flow
        for v in words(alphabet, length):
            extended = sum(p[v + (a,)] for a in alphabet)
            if p[v] != e[v] + extended:
                note("7", f"v={v}: {p[v]} != {e[v]} + {extended}")
            prepended = sum(s[(a,) + v] for a in alphabet)
            if s[v] != e[v] + prepended:
                note("8", f"v={v}: {s[v]} != {e[v]} + {prepended}")

    # (9) occurrence flow: every occurrence either touches a boundary or extends
    for length in range(1, k):
        for v in words(alphabet, length):
            incoming = p[v] + sum(c[(a,) + v] for a in alphabet)
            outgoing = s[v] + sum(c[v + (a,)] for a in alphabet)
            if c[v] != incoming:
                note("9-left", f"v={v}: {c[v]} != {incoming}")
            if c[v] != outgoing:
                note("9-right", f"v={v}: {c[v]} != {outgoing}")

    return violations


def beta(q: str, v: tuple[int, ...], tiles: list[str]) -> int:
    """Occurrences of q inside the image of v that start in v's first tile and end in its last."""
    blocks = [tiles[i] for i in v]
    image = "".join(blocks)
    if len(q) > len(image):
        return 0
    first_end = len(blocks[0])
    last_start = len(image) - len(blocks[-1])
    return sum(
        1
        for pos in range(len(image) - len(q) + 1)
        if image[pos : pos + len(q)] == q
        and pos < first_end
        and pos + len(q) > last_start
    )


def check_output(
    u: tuple[int, ...], top: list[str], bottom: list[str], k: int, alphabet: tuple[int, ...]
) -> list[str]:
    """Equation (10) plus the stronger per-side counting identity."""
    c, _, _, _ = canonical_assignment(u, k, alphabet)
    violations: list[str] = []
    label = "".join(map(str, u))

    top_image = "".join(top[i] for i in u)
    bottom_image = "".join(bottom[i] for i in u)
    if top_image != bottom_image:
        return [f"u={label}: not a solution, images differ (generator bug)"]

    output_alphabet = sorted(set(top_image) | set("".join(top)) | set("".join(bottom)))
    for length in range(1, k + 1):
        for letters in itertools.product(output_alphabet, repeat=length):
            q = "".join(letters)
            span = min(len(q), k)
            top_sum = sum(
                beta(q, v, top) * c[v]
                for size in range(1, span + 1)
                for v in words(alphabet, size)
            )
            bottom_sum = sum(
                beta(q, v, bottom) * c[v]
                for size in range(1, span + 1)
                for v in words(alphabet, size)
            )
            actual_top = sum(
                1
                for i in range(len(top_image) - len(q) + 1)
                if top_image[i : i + len(q)] == q
            )
            actual_bottom = sum(
                1
                for i in range(len(bottom_image) - len(q) + 1)
                if bottom_image[i : i + len(q)] == q
            )
            # per-side identity: the coefficients must count every occurrence once
            if top_sum != actual_top:
                violations.append(
                    f"u={label} q={q}: top coefficient sum {top_sum} != actual {actual_top}"
                )
            if bottom_sum != actual_bottom:
                violations.append(
                    f"u={label} q={q}: bottom coefficient sum {bottom_sum} != actual {actual_bottom}"
                )
            # Equation (10) itself
            if top_sum - bottom_sum != 0:
                violations.append(f"u={label} q={q}: eq(10) residual {top_sum - bottom_sum} != 0")
    return violations


def mode_flow(args) -> int:
    alphabet = tuple(range(SELECTOR_COUNT))
    rng = random.Random(args.seed)
    violations: list[str] = []
    checked = 0

    # exhaustive for short words, random for long ones
    for length in range(1, args.exhaustive_upto + 1):
        for u in words(alphabet, length):
            violations.extend(check_flow(u, args.order, alphabet))
            checked += 1

    for _ in range(args.samples):
        length = rng.randint(args.exhaustive_upto + 1, args.max_length)
        u = tuple(rng.randrange(SELECTOR_COUNT) for _ in range(length))
        violations.extend(check_flow(u, args.order, alphabet))
        checked += 1

    print(f"[flow] k={args.order}, words checked: {checked}")
    print(f"[flow] violations: {len(violations)}")
    for line in violations[:20]:
        print("   ", line)
    return 1 if violations else 0


def mode_output(args) -> int:
    alphabet = tuple(range(SELECTOR_COUNT))
    manifest = Path(args.manifest)
    rows = list(csv.DictReader(manifest.open(), delimiter="\t"))
    violations: list[str] = []

    for row in rows:
        selector_word = row["solution_selector_word"]
        u = tuple("234".index(ch) for ch in selector_word)
        top = json.loads(row["top"])
        bottom = json.loads(row["bottom"])
        violations.extend(check_output(u, top, bottom, args.order, alphabet))

    print(f"[output] k={args.order}, instances checked: {len(rows)}")
    print(f"[output] violations: {len(violations)}")
    for line in violations[:20]:
        print("   ", line)
    return 1 if violations else 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="mode", required=True)

    flow = sub.add_parser("flow", help="Equations (3)-(9) on arbitrary words")
    flow.add_argument("--order", type=int, default=K_DEFAULT)
    flow.add_argument("--samples", type=int, default=20000)
    flow.add_argument("--exhaustive-upto", type=int, default=6)
    flow.add_argument("--max-length", type=int, default=40)
    flow.add_argument("--seed", type=int, default=20260727)
    flow.set_defaults(func=mode_flow)

    output = sub.add_parser("output", help="Equation (10) on known solutions")
    output.add_argument("--order", type=int, default=K_DEFAULT)
    output.add_argument("--manifest", required=True)
    output.set_defaults(func=mode_output)

    args = parser.parse_args()
    status = args.func(args)
    if status == 0:
        print("PASS — the constraint system accepts every canonical assignment tested")
    else:
        print("FAIL — the constraint system rejects a canonical assignment; see above", file=sys.stderr)
    return status


if __name__ == "__main__":
    raise SystemExit(main())
