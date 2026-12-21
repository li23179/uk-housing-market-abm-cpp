"""Time the Java and the C++ model against the number of households.

    python3 -m scripts.python.cpp_port.benchmark_population run --out cpp/figures/benchmark \
        --runs-dir cpp/figures/runs/benchmark
    .venv/bin/python -m scripts.python.cpp_port.benchmark_population plot --out cpp/figures/benchmark

`run` runs both models one process at a time (never in parallel, so they do not compete for the
CPU, caches or memory bandwidth) for each household count (TARGET_POPULATION) and seed, with the
config otherwise as run_seeds.py writes it: v4.26, 2000 months, only the core indicators recorded.
Sizes and seeds are interleaved and the two models alternate, so a slow spell of the machine does
not fall on one model or one size. Each run's wall time, CPU time (user + system, all threads) and
peak memory are measured on the model process itself and appended to <out>/results.csv; runs
already there are skipped, so an interrupted benchmark can be resumed. Each run's config and
output go under --runs-dir (default <out>), in configs/ and runs/.

`plot` writes <out>/scaling.png (time and memory against households, log-log, with the fitted
scaling exponent) and prints the medians. It needs matplotlib (the repository's .venv).

Java's time includes starting the JVM and compiling hot code, about a second per run.
"""

from __future__ import annotations

import argparse
import csv
import os
import statistics
import subprocess
import sys
import time
from pathlib import Path

from scripts.python.cpp_port.golden_master import REPO_ROOT, build_and_classpath, java_bin
from scripts.python.cpp_port.run_seeds import DEFAULT_CPP_BINARY, complete, write_config

FIELDS = ["model", "households", "seed", "steps", "wall_s", "cpu_s", "peak_mb"]
MODELS = ("cpp", "java")


def measure(command: list[str]) -> tuple[float, float, float, int]:
    """Run a command; return its wall time, CPU time, peak memory (MB) and exit code."""
    start = time.perf_counter()
    process = subprocess.Popen(command, cwd=REPO_ROOT, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    _, status, usage = os.wait4(process.pid, 0)  # the resource usage of this process alone
    wall = time.perf_counter() - start
    process.returncode = os.waitstatus_to_exitcode(status)
    process.stderr.close()
    # ru_maxrss is in bytes on macOS and in kilobytes on Linux.
    peak_mb = usage.ru_maxrss / (1024 * 1024 if sys.platform == "darwin" else 1024)
    return wall, usage.ru_utime + usage.ru_stime, peak_mb, process.returncode


def read_results(path: Path) -> list[dict]:
    if not path.exists():
        return []
    with path.open(newline="") as f:
        return list(csv.DictReader(f))


def run(args: argparse.Namespace) -> int:
    if not args.cpp_binary.exists():
        sys.exit(f"C++ model not found at {args.cpp_binary}: build it with cmake --build --preset release")
    commands = {"cpp": [str(args.cpp_binary.resolve())],
                "java": [java_bin(), "-cp", build_and_classpath(), "housing.Model"]}

    out = args.out.resolve()
    runs_dir = (args.runs_dir or args.out).resolve()
    results_path = out / "results.csv"
    done = {(r["model"], int(r["households"]), int(r["seed"])) for r in read_results(results_path)}
    plan = [(model, n, seed) for seed in args.seeds for n in args.households
            for model in (MODELS if (n + seed) % 2 == 0 else MODELS[::-1])
            if (model, n, seed) not in done]
    print(f"{len(plan)} runs to do ({len(done)} already in {results_path})", flush=True)

    new_file = not results_path.exists()
    out.mkdir(parents=True, exist_ok=True)
    with results_path.open("a", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=FIELDS)
        if new_file:
            writer.writeheader()
        for i, (model, n, seed) in enumerate(plan, 1):
            config = runs_dir / "configs" / f"{n}-{seed}.properties"
            write_config(args.version, seed, args.steps, {"TARGET_POPULATION": str(n)}, config)
            output = runs_dir / "runs" / f"{model}-{n}-{seed}"
            output.mkdir(parents=True, exist_ok=True)
            wall, cpu, peak, code = measure(commands[model] + ["-configFile", str(config),
                                                               "-outputFolder", str(output) + "/", "-dev"])
            if code != 0 or not complete(output, args.steps):
                print(f"{model} {n} seed {seed} FAILED (exit {code})", flush=True)
                return 1
            writer.writerow({"model": model, "households": n, "seed": seed, "steps": args.steps, "wall_s": f"{wall:.3f}",
                             "cpu_s": f"{cpu:.3f}", "peak_mb": f"{peak:.1f}"})
            f.flush()
            print(f"[{i}/{len(plan)}] {model:4} {n:>6} households, seed {seed}: {wall:7.1f} s wall, "
                  f"{cpu:7.1f} s CPU, {peak:6.0f} MB", flush=True)
    return 0


def medians(rows: list[dict]) -> dict[tuple[str, int], dict[str, float]]:
    groups: dict[tuple[str, int], list[dict]] = {}
    for r in rows:
        groups.setdefault((r["model"], int(r["households"])), []).append(r)
    return {key: {field: statistics.median(float(r[field]) for r in group)
                  for field in ("wall_s", "cpu_s", "peak_mb")} | {"runs": len(group)}
            for key, group in groups.items()}


def scaling_exponent(sizes: list[int], times: list[float]) -> float:
    """Slope of log(time) against log(households): 1 is linear."""
    import numpy as np
    return float(np.polyfit(np.log(sizes), np.log(times), 1)[0])


def plot(args: argparse.Namespace) -> int:
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    rows = read_results(args.out / "results.csv")
    if not rows:
        sys.exit(f"no results in {args.out / 'results.csv'}: run the benchmark first")
    med = medians(rows)
    sizes = sorted({n for _, n in med})
    colours = {"cpp": "#f47230", "java": "#257de0"}
    names = {"cpp": "C++", "java": "Java"}

    print(f"{'households':>10} {'C++ wall s':>11} {'Java wall s':>12} {'Java / C++':>11} "
          f"{'C++ MB':>8} {'Java MB':>8}")
    for n in sizes:
        c, j = med.get(("cpp", n)), med.get(("java", n))
        ratio = f"{j['wall_s'] / c['wall_s']:.2f}" if c and j else "-"
        print(f"{n:>10} {c['wall_s'] if c else float('nan'):>11.1f} {j['wall_s'] if j else float('nan'):>12.1f} "
              f"{ratio:>11} {c['peak_mb'] if c else float('nan'):>8.0f} {j['peak_mb'] if j else float('nan'):>8.0f}")

    fig, (ax_time, ax_ratio, ax_mem) = plt.subplots(1, 3, figsize=(16, 5))
    for model in MODELS:
        ns = [n for n in sizes if (model, n) in med]
        if not ns:
            continue
        walls = [med[(model, n)]["wall_s"] for n in ns]
        label = names[model] + (f" (slope {scaling_exponent(ns, walls):.2f})" if len(ns) > 1 else "")
        ax_time.plot(ns, walls, "o-", color=colours[model], label=label)
        ax_time.scatter([int(r["households"]) for r in rows if r["model"] == model],
                        [float(r["wall_s"]) for r in rows if r["model"] == model],
                        color=colours[model], alpha=0.3, s=12)
        ax_mem.plot(ns, [med[(model, n)]["peak_mb"] for n in ns], "o-", color=colours[model], label=names[model])
    both = [n for n in sizes if ("cpp", n) in med and ("java", n) in med]
    ax_ratio.plot(both, [med[("java", n)]["wall_s"] / med[("cpp", n)]["wall_s"] for n in both], "o-", color="#444444")
    ax_ratio.axhline(1.0, color="#999999", linestyle="--", linewidth=1)

    steps = rows[0]["steps"]
    ax_time.set(xscale="log", yscale="log", xlabel="Households (TARGET_POPULATION)",
                ylabel="Wall time per run (s)", title=f"Time per {steps}-month run (median; dots: each run)")
    ax_ratio.set(xscale="log", xlabel="Households", ylabel="Java time / C++ time",
                 title="Speed-up of C++ over Java")
    ax_mem.set(xscale="log", yscale="log", xlabel="Households", ylabel="Peak memory (MB)",
               title="Peak memory of the model process")
    for ax in (ax_time, ax_ratio, ax_mem):
        ax.grid(alpha=0.3, which="both")
    ax_time.legend()
    ax_mem.legend()
    fig.suptitle("Java against C++ by number of households (v4.26, one run at a time)")
    fig.tight_layout()
    path = args.out / "scaling.png"
    fig.savefig(path, dpi=130)
    print(f"wrote {path}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = parser.add_subparsers(dest="command", required=True)
    run_parser = sub.add_parser("run", help="run the benchmark")
    run_parser.add_argument("--out", type=Path, required=True, help="folder of results.csv")
    run_parser.add_argument("--runs-dir", type=Path, help="folder for the runs' configs and output (default --out)")
    run_parser.add_argument("--households", default="1000,2000,5000,10000,20000,50000",
                            type=lambda s: [int(x) for x in s.split(",")])
    run_parser.add_argument("--seeds", default="1,2,3", type=lambda s: [int(x) for x in s.split(",")])
    run_parser.add_argument("--steps", type=int, default=2000)
    run_parser.add_argument("--version", default="v4.26")
    run_parser.add_argument("--cpp-binary", type=Path, default=DEFAULT_CPP_BINARY)
    plot_parser = sub.add_parser("plot", help="plot and summarise the results")
    plot_parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    return run(args) if args.command == "run" else plot(args)


if __name__ == "__main__":
    sys.exit(main())
