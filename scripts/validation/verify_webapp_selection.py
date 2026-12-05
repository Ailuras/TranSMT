#!/usr/bin/env python3
"""Audit the CAV 2026 WebApp corpus against TranSMT's submitted 255 files.

Reads only the ZIP directory and WebApp payloads using HTTP Range requests.
No solver runs, full artifact downloads, or archive extraction are performed.
Run from any directory; outputs are written beside this script by default.
"""

import argparse
import collections
import csv
import hashlib
import json
from pathlib import Path
import re
import struct
import urllib.request
import zlib


RECORD_URL = "https://zenodo.org/api/records/19814331"
ARCHIVE_URL = RECORD_URL + "/files/artifact.zip/content"
PREFIX = "artifact/formulae/QF_SLIA/20230403-webapp/"
LOCAL_REL = "benchmarks/SMTLIB-String/replace-all/QF_SLIA/20230403-webapp"
EXPECTED_SIZE = 244883104
EXPECTED_METADATA_CHECKSUM = "md5:c86ac3122a13d8bcbf120b374bde4584"


def fetch_range(start, end, size):
    request = urllib.request.Request(
        ARCHIVE_URL,
        headers={"Range": f"bytes={start}-{end}", "Accept-Encoding": "identity"},
    )
    with urllib.request.urlopen(request, timeout=60) as response:
        expected = f"bytes {start}-{end}/{size}"
        if response.status != 206 or response.headers.get("Content-Range") != expected:
            raise RuntimeError("Server did not honor the requested byte range")
        data = response.read()
    if len(data) != end - start + 1:
        raise RuntimeError("Truncated byte-range response")
    return data


def read_directory(size):
    tail = fetch_range(max(0, size - 65557), size - 1, size)
    marker = tail.rfind(b"PK\x05\x06")
    if marker < 0:
        raise RuntimeError("ZIP end-of-directory record not found")
    end = struct.unpack("<4s4H2LH", tail[marker:marker + 22])
    if end[1] or end[2] or end[3] != end[4] or end[4] == 65535:
        raise RuntimeError("Multi-disk or ZIP64 archives are not supported")
    directory = fetch_range(end[6], end[6] + end[5] - 1, size)
    rows = []
    offset = 0
    while directory[offset:offset + 4] == b"PK\x01\x02":
        values = struct.unpack("<4s6H3L5H2L", directory[offset:offset + 46])
        name_len, extra_len, comment_len = values[10:13]
        name = directory[offset + 46:offset + 46 + name_len].decode("utf-8")
        rows.append({
            "name": name, "method": values[4], "crc32": values[7],
            "compressed": values[8], "uncompressed": values[9], "offset": values[-1],
        })
        offset += 46 + name_len + extra_len + comment_len
    if len(rows) != end[4]:
        raise RuntimeError("ZIP directory entry count mismatch")
    return rows


def application_symbols(source):
    """Return operator tokens, excluding comments, strings, and quoted symbols."""
    tokens = re.findall(r';[^\n]*|"(?:[^"]|"")*"|\|[^|]*\||[()]|[^\s();]+', source)
    previous = None
    result = set()
    for token in tokens:
        if token.startswith(";"):
            continue
        if previous == "(" and not token.startswith(('"', "|")):
            result.add(token)
        previous = token
    return result


def write_tsv(path, rows):
    with path.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]), delimiter="\t", lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument("--output", type=Path, default=Path(__file__).resolve().parents[2] / "experiment-results/07-additional-experiments/webapp-selection-audit")
    args = parser.parse_args()
    with urllib.request.urlopen(RECORD_URL, timeout=60) as response:
        metadata = json.load(response)
    archive = next(row for row in metadata["files"] if row["key"] == "artifact.zip")
    if archive["size"] != EXPECTED_SIZE or archive["checksum"] != EXPECTED_METADATA_CHECKSUM:
        raise RuntimeError("The upstream archive metadata differs from the audited version")
    directory = read_directory(archive["size"])
    selected = [row for row in directory if row["name"].startswith(PREFIX) and row["name"].endswith(".smt2")]
    first = min(row["offset"] for row in selected)
    last = max(row["offset"] for row in selected)
    following = min(row["offset"] for row in directory if row["offset"] > last)
    payload = fetch_range(first, following - 1, archive["size"])
    counts = collections.Counter()
    matched, excluded = [], []
    for row in sorted(selected, key=lambda item: item["name"]):
        offset = row["offset"] - first
        header = struct.unpack("<4s5H3L2H", payload[offset:offset + 30])
        if header[0] != b"PK\x03\x04" or header[2] & 1:
            raise RuntimeError("Invalid or encrypted local ZIP entry")
        name_len, extra_len = header[-2:]
        start = offset + 30 + name_len + extra_len
        data = payload[start:start + row["compressed"]]
        if row["method"] == 8:
            data = zlib.decompress(data, -15)
        elif row["method"] != 0:
            raise RuntimeError("Unsupported compression method")
        if len(data) != row["uncompressed"] or zlib.crc32(data) != row["crc32"]:
            raise RuntimeError("ZIP entry size or CRC mismatch")
        symbols = application_symbols(data.decode("utf-8"))
        literal = "str.replace_all" in symbols
        regex = bool({"str.replace_re", "str.replace_re_all"} & symbols)
        category = "literal_and_regex" if literal and regex else "literal_only" if literal else "regex_only" if regex else "neither"
        counts[category] += 1
        relative = row["name"][len(PREFIX):]
        digest = hashlib.sha256(data).hexdigest()
        if literal:
            local_path = args.repo / LOCAL_REL / relative
            local_hash = hashlib.sha256(local_path.read_bytes()).hexdigest()
            if digest != local_hash:
                raise RuntimeError(f"Content mismatch: {relative}")
            matched.append({"relative_path": relative, "sha256": digest, "category": category})
        else:
            excluded.append({"relative_path": relative, "sha256": digest, "category": category})
    actual_paths = {str(path.relative_to(args.repo / LOCAL_REL)) for path in (args.repo / LOCAL_REL).rglob("*.smt2")}
    if actual_paths != {row["relative_path"] for row in matched}:
        raise RuntimeError("Selected artifact paths do not equal the local submission paths")
    expected = {"literal_only": 243, "literal_and_regex": 12, "regex_only": 85}
    if dict(counts) != expected or len(matched) != 255 or len(selected) != 340:
        raise RuntimeError(f"Unexpected category counts: {counts}")
    args.output.mkdir(parents=True, exist_ok=True)
    write_tsv(args.output / "webapp-matched-255.tsv", matched)
    write_tsv(args.output / "webapp-excluded-85.tsv", excluded)
    summary = {
        "source_record": "https://zenodo.org/records/19814331",
        "source_archive": ARCHIVE_URL,
        "archive_size_bytes": archive["size"],
        "archive_checksum_from_metadata": archive["checksum"],
        "checksum_scope": "Whole-archive checksum is recorded, not reverified; each fetched entry passed ZIP CRC and size validation.",
        "artifact_prefix": PREFIX,
        "local_submission_directory": LOCAL_REL,
        "artifact_webapp_count": len(selected),
        "operator_categories": dict(sorted(counts.items())),
        "literal_replace_all_count": len(matched),
        "exact_local_path_and_sha256_matches": len(matched),
        "path_set_equal": True,
        "selection": "Include exactly files with a str.replace_all application; regex-only replacements are excluded.",
    }
    (args.output / "webapp-selection-audit.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(summary, indent=2))


if __name__ == "__main__":
    main()
