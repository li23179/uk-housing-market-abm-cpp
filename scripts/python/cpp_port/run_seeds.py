#!/usr/bin/env python3
"""Run the Java or the C++ model for many seeds in parallel, one process per seed.

    python3 -m scripts.python.cpp_port.run_seeds --model cpp  --seeds 1001-1200 --out cpp/figures/runs/level3/v4.26/cpp
    python3 -m scripts.python.cpp_port.run_seeds --model java --seeds 1-200     --out cpp/figures/runs/level3/v4.26/java

Each seed's results go to <out>/seed-<k>/; its config is written to <out>/configs/seed-<k>.properties.
The config is input-data-versions/<version>/config.properties with its data paths pointed at that
version's folder (as golden_master.py does), then the defaults below, then any --set overrides:

    SEED = <k>, N_SIMS = 1, N_STEPS = --steps (default 2000), every record* flag off except
    recordCoreIndicators (the aggregate outputs that stat_equivalence.py compares).

A seed whose output folder already holds a complete Output-run1.csv is skipped, so an interrupted
batch can be resumed. Exit code 1 if any run failed.

Run from the repository root. --model java needs JDK 25 (JAVA_HOME); --model cpp needs the C++
model built (default cpp/build/release/housing-model).
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

from scripts.python.cpp_port.golden_master import (
    REPO_ROOT,
    VERSIONS_DIR,
    build_and_classpath,
    java_bin,
    record_overrides,
    rewrite_resource_paths,
)
from scripts.python.helpers.common.abm_policy_sweep import apply_property_overrides

DEFAULT_CPP_BINARY = REPO_ROOT / "cpp" / "build" / "release" / "housing-model"


def parse_seeds(text: str) -> list[int]:
    """'1-200', '1,5,9' or '1-3,10'."""
    seeds: list[int] = []
    for part in text.split(","):
        part = part.strip()
        if not part:
            continue
        if "-" in part:
            lo, hi = (int(x) for x in part.split("-", 1))
            seeds.extend(range(lo, hi + 1))
        else:
            seeds.append(int(part))
    return seeds


def parse_overrides(items: list[str]) -> dict[str, str]:
    overrides: dict[str, str] = {}
    for item in items:
        key, sep, value = item.partition("=")
        if not sep:
            sys.exit(f"--set expects KEY=VALUE, got {item!r}")
        overrides[key.strip()] = value.strip()
    return overrides


def write_config(version: str, seed: int, steps: int, overrides: dict[str, str], path: Path) -> None:
    text = rewrite_resource_paths((VERSIONS_DIR / version / "config.properties").read_text(encoding="utf-8"), version)
    settings = {"SEED": str(seed), "N_SIMS": "1", "N_STEPS": str(steps),
                **record_overrides(version, False, keep_on=("recordCoreIndicators",)), **overrides}
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(apply_property_overrides(text, settings), encoding="utf-8")


def complete(output: Path, steps: int) -> bool:
    """True if Output-run1.csv has the header and every month 0..steps."""
    path = output / "Output-run1.csv"
    if not path.exists():
        return False
    with path.open(encoding="utf-8") as f:
        return sum(1 for line in f if line.strip()) == steps + 2


def run_seed(command: list[str], output: Path, steps: int) -> str | None:
    output.mkdir(parents=True, exist_ok=True)
    result = subprocess.run(command, cwd=REPO_ROOT, text=True, capture_output=True, check=False)
    if result.returncode != 0 or "Exception" in result.stderr or not complete(output, steps):
        return f"exit {result.returncode}\n{result.stdout[-1000:]}\n{result.stderr[-2000:]}"
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--model", choices=("cpp", "java"), required=True)
    parser.add_argument("--seeds", required=True, help="e.g. 1-200 or 1,2,3")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--version", default="v4.26")
    parser.add_argument("--steps", type=int, default=2000)
    parser.add_argument("--set", action="append", default=[], metavar="KEY=VALUE", help="config override (repeatable)")
    parser.add_argument("--workers", type=int, default=max(1, (os.cpu_count() or 2) - 1))
    parser.add_argument("--cpp-binary", type=Path, default=DEFAULT_CPP_BINARY)
    args = parser.parse_args()

    if not (VERSIONS_DIR / args.version / "config.properties").exists():
        sys.exit(f"Unknown version: {args.version}")
    seeds = parse_seeds(args.seeds)
    overrides = parse_overrides(args.set)
    out = args.out.resolve()

    if args.model == "cpp":
        if not args.cpp_binary.exists():
            sys.exit(f"C++ model not found at {args.cpp_binary}: build it with cmake --build --preset release")
        prefix = [str(args.cpp_binary.resolve())]
    else:
        prefix = [java_bin(), "-cp", build_and_classpath(), "housing.Model"]

    jobs = []
    for seed in seeds:
        output = out / f"seed-{seed}"
        if complete(output, args.steps):
            continue
        config = out / "configs" / f"seed-{seed}.properties"
        write_config(args.version, seed, args.steps, overrides, config)
        command = prefix + ["-configFile", str(config), "-outputFolder", str(output) + "/", "-dev"]
        jobs.append((seed, command, output))

    print(f"{args.model}: {len(jobs)} of {len(seeds)} seeds to run, {args.workers} at a time", flush=True)
    start = time.monotonic()
    failures = 0
    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        futures = {pool.submit(run_seed, command, output, args.steps): seed for seed, command, output in jobs}
        for done, future in enumerate(as_completed(futures), 1):
            error = future.result()
            if error:
                failures += 1
                print(f"seed {futures[future]} FAILED: {error}", flush=True)
            if done % 10 == 0 or done == len(jobs):
                print(f"  {done}/{len(jobs)} done, {time.monotonic() - start:.0f} s", flush=True)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
