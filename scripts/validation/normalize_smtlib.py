#!/usr/bin/env python3
"""Rewrite Z3-permissive SMT-LIB into strict SMT-LIB 2.6, for a fairness control.

Fourteen SplitSMT files fail to PARSE in cvc5.  None of the failures is a solving
limitation; all three causes are non-standard encoding that Z3 and Z3-Noodler
accept and cvc5 rejects:

  * `(RegEx String)` used as a sort            -> the standard sort is `RegLan`
  * `(declare/define-fun to_int ...)`          -> shadows the Ints/Reals theory symbol
  * `(declare/define-fun str.to_int ...)`      -> shadows the Strings theory symbol

Reporting those files as cvc5 ERRORs understates the baseline.  This script emits
NORMALISED COPIES (originals are never modified) so the paper can report cvc5 both
as-is and on a parseable encoding.

Usage:
    python3 normalize_smtlib.py --files a.smt2 b.smt2 --out /tmp/normalized
    python3 normalize_smtlib.py --from-tsv errors.tsv --config full-cvc5 --out /tmp/normalized
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import re
from pathlib import Path

SHADOWED = ("str.to_int", "to_int", "str.from_int", "from_int")


def normalize(text: str) -> tuple[str, list[str]]:
    applied: list[str] = []

    # 1. non-standard regular-language sort name
    new = re.sub(r"\(\s*RegEx\s+String\s*\)", "RegLan", text)
    if new != text:
        applied.append("RegEx->RegLan")
        text = new

    # 2. user declarations/definitions that shadow theory symbols
    for symbol in SHADOWED:
        pattern = re.compile(
            r"\(\s*(?:declare|define)-(?:fun|const)\s+" + re.escape(symbol) + r"[\s(]"
        )
        if not pattern.search(text):
            continue
        replacement = "usr_" + symbol.replace(".", "_")
        # rename every standalone occurrence of the symbol
        token = re.compile(r"(?<![\w.\-])" + re.escape(symbol) + r"(?![\w.\-])")
        text = token.sub(replacement, text)
        applied.append(f"{symbol}->{replacement}")

    return text, applied


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--files", nargs="*", default=[])
    parser.add_argument("--from-tsv")
    parser.add_argument("--column", default="source_path")
    parser.add_argument(
        "--config",
        help="with --from-tsv, retain only rows whose config column has this value",
    )
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()

    targets = [Path(f) for f in args.files]
    if args.from_tsv:
        with open(args.from_tsv) as handle:
            rows = list(csv.DictReader(handle, delimiter="\t"))
        if args.config:
            rows = [row for row in rows if row.get("config") == args.config]
        targets += [Path(row[args.column]) for row in rows]
    if not targets:
        parser.error("no input files")

    args.out.mkdir(parents=True, exist_ok=True)
    manifest = []
    for path in targets:
        original_bytes = path.read_bytes()
        text = original_bytes.decode(errors="replace")
        rewritten, applied = normalize(text)
        if path.is_absolute() or ".." in path.parts:
            relative = Path(path.name)
        else:
            relative = Path(*[part for part in path.parts if part not in ("", ".")])
        destination = args.out / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_text(rewritten, encoding="utf-8")
        manifest.append(
            {
                "original": str(path),
                "normalized": relative.as_posix(),
                "rewrites": ";".join(applied) or "(none)",
                "changed": int(bool(applied)),
                "original_sha256": hashlib.sha256(original_bytes).hexdigest(),
                "normalized_sha256": hashlib.sha256(rewritten.encode()).hexdigest(),
            }
        )
        print(f"{path.name:<52} {';'.join(applied) or '(no change needed)'}")

    manifest_path = args.out / "manifest.tsv"
    with manifest_path.open("w", newline="") as handle:
        writer = csv.DictWriter(
            handle,
            fieldnames=list(manifest[0].keys()),
            delimiter="\t",
            lineterminator="\n",
        )
        writer.writeheader()
        writer.writerows(manifest)
    print(f"\n{len(manifest)} files written to {args.out} ({sum(m['changed'] for m in manifest)} rewritten)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
