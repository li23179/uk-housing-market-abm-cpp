#!/usr/bin/env python3
"""Check that two builds of the C++ model write the same files, byte for byte (phase 10).

    python3 -m scripts.python.cpp_port.same_output --reference <old housing-model> [--candidate <new>] \
        --work tmp/same-output [--versions v0,v4.0,v4.26] [--seeds 1-4] [--steps 2000]

An optimisation that leaves every output file identical cannot change any statistical result, so
the Level 3 and Level 5 verdicts carry over without rerunning them (VERIFICATION.md, Phase 10).
Each (version, seed) runs once per build, with the version's own config and data, seed k,
--steps months and every record* flag on (transactions from month 0, so the transaction files are
compared from the start; micro data are written from month 996). Every file the two runs write is
compared byte for byte; the first difference is reported with its file, line and both lines.

The reference build's runs are kept in <work>/reference and reused while complete, so the old
binary runs only once for a grid. --versions all takes every folder of input-data-versions/.

Exit code 0 if every run is identical, 1 otherwise. Run from the repository root.
"""

from __future__ import annotations

import argparse
import os
import shutil
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from scripts.python.cpp_port.golden_master import VERSIONS_DIR
from scripts.python.cpp_port.run_seeds import DEFAULT_CPP_BINARY, complete, parse_seeds, run_seed, write_config
from scripts.python.cpp_port.smoke_all_versions import all_versions


def record_everything(version: str) -> dict[str, str]:
    text = (VERSIONS_DIR / version / "config.properties").read_text(encoding="utf-8")
    flags = {line.split("=", 1)[0].strip() for line in text.splitlines() if line.strip().startswith("record")}
    return {flag: "true" for flag in flags} | {"TIME_TO_START_RECORDING_TRANSACTIONS": "0"}


def run(binary: Path, version: str, seed: int, steps: int, folder: Path) -> str | None:
    if complete(folder, steps):
        return None
    shutil.rmtree(folder, ignore_errors=True)
    config = folder.parent / f"{folder.name}.properties"
    write_config(version, seed, steps, record_everything(version), config)
    command = [str(binary), "-configFile", str(config), "-outputFolder", str(folder) + "/", "-dev"]
    return run_seed(command, folder, steps)


def first_difference(a: Path, b: Path) -> str | None:
    names_a = sorted(p.name for p in a.iterdir() if p.suffix == ".csv")
    names_b = sorted(p.name for p in b.iterdir() if p.suffix == ".csv")
    if names_a != names_b:
        return f"different files: {sorted(set(names_a) ^ set(names_b))}"
    for name in names_a:
        bytes_a, bytes_b = (a / name).read_bytes(), (b / name).read_bytes()
        if bytes_a == bytes_b:
            continue
        lines_a, lines_b = bytes_a.split(b"\n"), bytes_b.split(b"\n")
        for i, (x, y) in enumerate(zip(lines_a, lines_b)):
            if x != y:
                return f"{name}, line {i + 1}:\n    reference {x[:200]!r}\n    candidate {y[:200]!r}"
        return f"{name}: {len(lines_a)} lines in the reference, {len(lines_b)} in the candidate"
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--reference", type=Path, required=True, help="the build to compare against")
    parser.add_argument("--candidate", type=Path, default=DEFAULT_CPP_BINARY)
    parser.add_argument("--work", type=Path, required=True, help="folder for both builds' runs")
    parser.add_argument("--versions", default="v0,v4.0,v4.26", help="comma-separated, or 'all'")
    parser.add_argument("--seeds", default="1-4")
    parser.add_argument("--steps", type=int, default=2000)
    parser.add_argument("--workers", type=int, default=max(1, (os.cpu_count() or 2) - 1))
    args = parser.parse_args()

    versions = all_versions() if args.versions == "all" else [v.strip() for v in args.versions.split(",") if v.strip()]
    unknown = sorted(set(versions) - set(all_versions()))
    if unknown:
        sys.exit(f"Unknown versions: {', '.join(unknown)}")
    for binary in (args.reference, args.candidate):
        if not binary.exists():
            sys.exit(f"No model at {binary}")
    reference, candidate = args.reference.resolve(), args.candidate.resolve()
    work = args.work.resolve()
    shutil.rmtree(work / "candidate", ignore_errors=True)
    cases = [(v, s) for v in versions for s in parse_seeds(args.seeds)]
    print(f"{len(cases)} runs per build ({len(versions)} versions x {len(cases) // len(versions)} seeds, "
          f"{args.steps} months, every output on)", flush=True)

    def check(case: tuple[str, int]) -> tuple[str, int, str | None]:
        version, seed = case
        ref = work / "reference" / version / f"seed-{seed}"
        cand = work / "candidate" / version / f"seed-{seed}"
        for binary, folder in ((reference, ref), (candidate, cand)):
            error = run(binary, version, seed, args.steps, folder)
            if error:
                return version, seed, f"{'reference' if binary == reference else 'candidate'} run failed: {error}"
        return version, seed, first_difference(ref, cand)

    start = time.monotonic()
    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        results = list(pool.map(check, cases))
    failures = [(v, s, e) for v, s, e in results if e]
    for version, seed, error in failures:
        print(f"\n{version} seed {seed} DIFFERS: {error}")
    print(f"\n{len(results) - len(failures)} of {len(results)} runs identical in {time.monotonic() - start:.0f} s")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
