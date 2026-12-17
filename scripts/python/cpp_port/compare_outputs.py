#!/usr/bin/env python3
"""Compare model output CSVs numerically, e.g. Java golden master vs C++ port.

    python3 -m scripts.python.cpp_port.compare_outputs <reference_dir> <candidate_dir> [--rtol 1e-9] [--atol 1e-12]

Both directories are walked recursively and CSVs are paired by relative path, so this works on a
single run folder or on a whole golden-master tree (compare model/short/v4.26 with its C++ twin).
Values are compared as numbers, so formatting differences ("1.0E7" vs "1e+07") don't matter.
Non-numeric cells (headers, true/false) must match exactly. Use --rtol 0 --atol 0 for exact equality.

For each file it reports OK, MISSING, EXTRA or the first divergence (row, column, and the model
month when the file's first column is the time). Exit code 1 if anything differs.
"""

from __future__ import annotations

import argparse
import math
import sys
from pathlib import Path


def parse(path: Path) -> list[list[str]]:
    rows = []
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        sep = ";" if ";" in line else ","
        rows.append([cell.strip() for cell in line.split(sep)])
    return rows


def to_float(cell: str) -> float | None:
    try:
        return float(cell)
    except ValueError:
        return None


def cells_match(a: str, b: str, rtol: float, atol: float) -> bool:
    if a == b:
        return True
    x, y = to_float(a), to_float(b)
    if x is None or y is None:
        return False
    if math.isnan(x) and math.isnan(y):
        return True
    return abs(x - y) <= atol + rtol * abs(x)


def is_header(row: list[str]) -> bool:
    return any(cell and to_float(cell) is None for cell in row)


def first_divergence(ref: list[list[str]], cand: list[list[str]], rtol: float, atol: float) -> str | None:
    header = ref[0] if ref and is_header(ref[0]) else None
    time_column = bool(header) and header[0].lower().startswith("model time")
    for i, (r_row, c_row) in enumerate(zip(ref, cand)):
        where = f"row {i}" + (f" (model time {r_row[0]})" if time_column and i > 0 else "")
        if len(r_row) != len(c_row):
            return f"{where}: {len(r_row)} vs {len(c_row)} columns"
        for j, (a, b) in enumerate(zip(r_row, c_row)):
            if not cells_match(a, b, rtol, atol):
                column = header[j] if header and j < len(header) else f"column {j}"
                return f"{where}, {column}: {a} vs {b}"
    if len(ref) != len(cand):
        return f"{len(ref)} vs {len(cand)} rows"
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("reference", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--rtol", type=float, default=1e-9)
    parser.add_argument("--atol", type=float, default=1e-12)
    parser.add_argument("--quiet", action="store_true", help="only print files that differ")
    args = parser.parse_args()

    ref_files = {p.relative_to(args.reference).as_posix(): p for p in args.reference.rglob("*.csv")}
    cand_files = {p.relative_to(args.candidate).as_posix(): p for p in args.candidate.rglob("*.csv")}
    if not ref_files:
        print(f"No CSV files under {args.reference}", file=sys.stderr)
        return 2

    failed = 0
    for rel in sorted(set(ref_files) | set(cand_files)):
        if rel not in cand_files:
            print(f"MISSING  {rel}")
            failed += 1
        elif rel not in ref_files:
            print(f"EXTRA    {rel}")
            failed += 1
        else:
            problem = first_divergence(parse(ref_files[rel]), parse(cand_files[rel]), args.rtol, args.atol)
            if problem:
                print(f"DIFF     {rel}: {problem}")
                failed += 1
            elif not args.quiet:
                print(f"OK       {rel}")

    total = len(set(ref_files) | set(cand_files))
    print(f"\n{failed} of {total} file(s) differ" if failed else f"\nAll {total} files match")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
