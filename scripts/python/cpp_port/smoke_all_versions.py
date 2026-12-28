#!/usr/bin/env python3
"""Smoke test: run the C++ model briefly on every input-data version.

    python3 -m scripts.python.cpp_port.smoke_all_versions
    python3 -m scripts.python.cpp_port.smoke_all_versions --steps 24 --versions v0,v4.26 --keep tmp/smoke

A version is any folder of input-data-versions/ with a config.properties. Each one runs once, with
its own config and data (paths pointed at its folder, as run_seeds.py does), seed 1, --steps months
(default 12) and only the core indicators recorded. A version passes if every DATA_* path points
into its own folder (none falls back to src/main/resources), and the model exits 0, prints no
exception and writes Output-run1.csv with a header and a row for every month.

This checks that every version loads and runs, not that its results are right: correctness is
checked against Java by Levels 1 and 3 on v0, v4.0 and v4.26 (cpp/VERIFICATION.md).

Exit code 0 if every version passes, 1 otherwise. Run from the repository root with the C++ model
built (default cpp/build/release/housing-model).
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from scripts.python.cpp_port.golden_master import REPO_ROOT, VERSIONS_DIR
from scripts.python.cpp_port.run_seeds import DEFAULT_CPP_BINARY, run_seed, write_config


def version_key(name: str) -> tuple:
    """Natural order: v0, v0o, ..., v1.0, v4.2, v4.10."""
    parts = []
    for piece in filter(None, name.lstrip("v").replace("o", ".o.").split(".")):
        parts.append((0, int(piece), "") if piece.isdigit() else (1, 0, piece))
    return tuple(parts)


def all_versions() -> list[str]:
    names = [p.parent.name for p in VERSIONS_DIR.glob("*/config.properties")]
    return sorted(names, key=version_key)


DATA_PATH = re.compile(r'^\s*(DATA_\w+)\s*=\s*"([^"]+)"', re.MULTILINE)


def foreign_data_paths(config: Path, version: str) -> list[str]:
    """DATA_* entries that do not point into the version's own folder.

    A version folder without one of the data files falls back to src/main/resources (the rule
    run_seeds.py and the dashboard share); that run would not load the version's own data.
    """
    own = (VERSIONS_DIR / version).relative_to(REPO_ROOT).as_posix() + "/"
    return [f"{key} = {value}" for key, value in DATA_PATH.findall(config.read_text(encoding="utf-8"))
            if not value.startswith(own)]


def smoke(version: str, binary: Path, steps: int, root: Path) -> tuple[str, str | None, float]:
    output = root / version
    config = root / "configs" / f"{version}.properties"
    start = time.monotonic()
    try:
        write_config(version, 1, steps, {}, config)
    except Exception as error:  # a config that cannot be prepared fails the version, not the run
        return version, f"could not write config: {error}", 0.0
    foreign = foreign_data_paths(config, version)
    if foreign:
        return version, "data files missing from the version folder:\n  " + "\n  ".join(foreign), 0.0
    command = [str(binary), "-configFile", str(config), "-outputFolder", str(output) + "/", "-dev"]
    return version, run_seed(command, output, steps), time.monotonic() - start


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--steps", type=int, default=12, help="months per run (default 12)")
    parser.add_argument("--versions", help="comma-separated versions (default: all)")
    parser.add_argument("--keep", type=Path, help="keep configs and outputs here (default: a deleted temp dir)")
    parser.add_argument("--workers", type=int, default=max(1, (os.cpu_count() or 2) - 1))
    parser.add_argument("--cpp-binary", type=Path, default=DEFAULT_CPP_BINARY)
    args = parser.parse_args()

    if not args.cpp_binary.exists():
        sys.exit(f"C++ model not found at {args.cpp_binary}: build it with cmake --build --preset release")
    binary = args.cpp_binary.resolve()
    versions = all_versions()
    if args.versions:
        wanted = [v.strip() for v in args.versions.split(",") if v.strip()]
        unknown = sorted(set(wanted) - set(versions))
        if unknown:
            sys.exit(f"Unknown versions: {', '.join(unknown)}")
        versions = [v for v in versions if v in wanted]

    root = args.keep.resolve() if args.keep else Path(tempfile.mkdtemp(prefix="smoke-versions-"))
    print(f"{len(versions)} versions, {args.steps} months each, {args.workers} at a time", flush=True)
    start = time.monotonic()
    try:
        with ThreadPoolExecutor(max_workers=args.workers) as pool:
            results = list(pool.map(lambda v: smoke(v, binary, args.steps, root), versions))
    finally:
        if not args.keep:
            shutil.rmtree(root, ignore_errors=True)

    failures = [(v, e) for v, e, _ in results if e]
    for version, error, seconds in results:
        print(f"  {'FAIL' if error else 'ok  '}  {version:<8} {seconds:5.1f} s")
    for version, error in failures:
        print(f"\n{version} FAILED:\n{error.strip()}")
    print(f"\n{len(results) - len(failures)} of {len(results)} versions passed in {time.monotonic() - start:.0f} s")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
