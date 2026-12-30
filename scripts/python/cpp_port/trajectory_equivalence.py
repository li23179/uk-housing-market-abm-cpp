#!/usr/bin/env python3
"""Trajectory-level equivalence of two sets of model runs (Level 3b of cpp/VERIFICATION.md).

    python3 -m scripts.python.cpp_port.trajectory_equivalence <reference_dir> <candidate_dir> [options]

(e.g. cpp/figures/runs/level3/v4.26/java cpp/figures/runs/level3/v4.26/cpp). --also-reference and
--also-candidate (repeatable) pool the runs of further directories into a side, e.g. to compare
400 runs per side made in two batches.

Level 3 (stat_equivalence.py) reduces every run to each column's time mean and time SD over
months 200-2000. Two models can agree on those and still differ in the *shape* of their paths: how
they leave the initial state, or how persistent and cyclical they are once settled. This tool
reduces every run to trajectory features instead and compares them with the same test.

Features, per numeric column of Output-run*.csv
-----------------------------------------------
Transient (months 0-199, before the Level 3 window): the column's mean over each block of months
in TRANSIENT_BLOCKS. The blocks are short at the start, where the model moves fastest, and longer
later. Metric names: "<column> [T a-b]" for months a <= t < b.

Dynamics (months 200-1999, the Level 3 window): the series is linearly detrended per run, then
  * "<column> [acf1]", "<column> [acf12]": autocorrelation at lags 1 and 12 months (persistence,
    and annual structure), the usual estimator sum x_t x_{t+k} / sum x_t^2;
  * "<column> [share >120m]", "<column> [share <12m]": fraction of the periodogram's variance
    (zero frequency excluded) at periods over 120 months (long swings) and under 12 months
    (month-to-month noise). The 12-120 month band is the remainder.
A column that is constant over the window in any run (zero variance after detrending) has no
autocorrelation or spectrum. Its dynamics metrics are skipped and listed. Level 3's time SD
metric already compares it.

Test
----
Each feature is one metric with one value per run, and every metric goes through
stat_equivalence.compare_sets: TOST with margin --margin-sd reference across-run SDs at --alpha
(EQUIVALENT), and Welch with Holm over all metrics (DIFFERENT). "Equivalent on every metric" is an
intersection-union test, so its false-pass rate is at most alpha however many metrics there are.
With about 60 columns x 13 features there are about 800 metrics. At n = 200 per side and margin
0.5 SD, one metric with no true difference fails TOST with probability about 0.1%, so about 1 in
1,000 metrics comes out INCONCLUSIVE by chance. The Java-against-Java self-check measures the
real rate.

Exit code: 0 all metrics EQUIVALENT, 1 any DIFFERENT, 2 otherwise (INCONCLUSIVE present), 3 bad input.
"""

from __future__ import annotations

import argparse
import csv
import json
import sys
from dataclasses import asdict
from pathlib import Path

import numpy as np

from scripts.python.cpp_port.stat_equivalence import (
    DEFAULT_ALPHA,
    DEFAULT_MARGIN_SD,
    DEFAULT_PATTERN,
    DIFFERENT,
    EXIT_BAD_INPUT,
    EXIT_DIFFERENT,
    EXIT_EQUIVALENT,
    EXIT_INCONCLUSIVE,
    INCONCLUSIVE,
    TIME_COLUMN,
    compare_sets,
    print_report,
)

# Months [a, b) whose mean is one transient metric.
TRANSIENT_BLOCKS = ((0, 1), (1, 5), (5, 10), (10, 20), (20, 40), (40, 70), (70, 100),
                    (100, 150), (150, 200))
DYNAMICS_WINDOW = (200, 2000)
ACF_LAGS = (1, 12)
LONG_PERIOD_MONTHS = 120   # "share >120m": periods longer than this
SHORT_PERIOD_MONTHS = 12   # "share <12m": periods shorter than this
FEATURES = ("transient", "dynamics")


# --------------------------------------------------------------------------------------------
# Reading runs
# --------------------------------------------------------------------------------------------

def read_trajectory(path: Path) -> tuple[list[str], np.ndarray, np.ndarray]:
    """(column names, model times, values with one row per month) for one run's output file."""
    with path.open(encoding="utf-8") as f:
        first = f.readline()
    sep = ";" if ";" in first else ","
    header = [cell.strip() for cell in first.split(sep)]
    values = np.atleast_2d(np.genfromtxt(path, delimiter=sep, skip_header=1, dtype=float))
    if values.shape[1] != len(header):
        raise ValueError(f"{path}: {values.shape[1]} values per row, {len(header)} columns")
    if TIME_COLUMN in header:
        t = header.index(TIME_COLUMN)
        times = values[:, t]
        keep = [i for i in range(len(header)) if i != t]
        return [header[i] for i in keep], times, values[:, keep]
    return header, np.arange(values.shape[0], dtype=float), values


def month_slice(times: np.ndarray, start: int, end: int, path: Path) -> slice:
    """Row range of months start <= t < end. Every one of those months must be present, in order."""
    rows = np.flatnonzero((times >= start) & (times < end))
    expected = np.arange(start, end, dtype=float)
    if rows.size != expected.size or not np.array_equal(times[rows], expected):
        raise ValueError(f"{path}: months {start}-{end - 1} are not all present in order")
    return slice(int(rows[0]), int(rows[-1]) + 1)


# --------------------------------------------------------------------------------------------
# Features
# --------------------------------------------------------------------------------------------

def detrend(x: np.ndarray) -> np.ndarray:
    """x minus its least-squares line in time."""
    t = np.arange(x.size, dtype=float)
    t -= t.mean()
    slope = float(np.dot(t, x - x.mean()) / np.dot(t, t))
    return x - x.mean() - slope * t


def autocorrelation(x: np.ndarray, lag: int) -> float:
    """sum x_t x_{t+lag} / sum x_t^2 of a series with mean zero."""
    return float(np.dot(x[:-lag], x[lag:]) / np.dot(x, x))


def spectral_shares(x: np.ndarray) -> tuple[float, float]:
    """Fractions of the periodogram (zero frequency excluded) at long and at short periods."""
    power = np.abs(np.fft.rfft(x)[1:]) ** 2
    k = np.arange(1, power.size + 1)
    periods = x.size / k
    total = float(power.sum())
    return (float(power[periods > LONG_PERIOD_MONTHS].sum() / total),
            float(power[periods < SHORT_PERIOD_MONTHS].sum() / total))


def dynamics_features(x: np.ndarray) -> dict[str, float] | None:
    """The dynamics metrics of one window, or None when the detrended series is constant."""
    d = detrend(x)
    if not np.any(np.abs(d) > 1e-12 * max(1.0, float(np.max(np.abs(x))))):
        return None
    features = {f"acf{lag}": autocorrelation(d, lag) for lag in ACF_LAGS}
    long_share, short_share = spectral_shares(d)
    features[f"share >{LONG_PERIOD_MONTHS}m"] = long_share
    features[f"share <{SHORT_PERIOD_MONTHS}m"] = short_share
    return features


def run_metrics(path: Path, features: tuple[str, ...]) -> tuple[dict[str, float], set[str]]:
    """One run's metrics ("column [feature]" -> value) and the columns constant in the window."""
    names, times, values = read_trajectory(path)
    metrics: dict[str, float] = {}
    constant: set[str] = set()
    if "transient" in features:
        for a, b in TRANSIENT_BLOCKS:
            rows = month_slice(times, a, b, path)
            means = values[rows].mean(axis=0)
            for name, mean in zip(names, means):
                metrics[f"{name} [T {a}-{b}]"] = float(mean)
    if "dynamics" in features:
        rows = month_slice(times, *DYNAMICS_WINDOW, path)
        for j, name in enumerate(names):
            found = dynamics_features(values[rows, j])
            if found is None:
                constant.add(name)
                continue
            for feature, value in found.items():
                metrics[f"{name} [{feature}]"] = value
    bad = [m for m, v in metrics.items() if not np.isfinite(v)]
    if bad:
        raise ValueError(f"{path}: non-finite metric values: {', '.join(bad[:5])}")
    return metrics, constant


def collect(directories: list[Path], pattern: str, features: tuple[str, ...]
            ) -> tuple[list[tuple[Path, Path]], dict[str, list[float]], set[str]]:
    """(directory, run) pairs, metric name -> one value per run (metrics present in every run),
    and the columns skipped for dynamics."""
    runs = [(d, r) for d in directories for r in sorted(d.rglob(pattern))]
    metrics: dict[str, list[float]] = {}
    constant: set[str] = set()
    for _, run in runs:
        found, run_constant = run_metrics(run, features)
        constant |= run_constant
        for name, value in found.items():
            metrics.setdefault(name, []).append(value)
    return runs, {n: v for n, v in metrics.items() if len(v) == len(runs)}, constant


def column_of(metric: str) -> str:
    return metric.rsplit(" [", 1)[0]


def feature_of(metric: str) -> str:
    return metric.rsplit(" [", 1)[1].rstrip("]")


# --------------------------------------------------------------------------------------------
# Command line
# --------------------------------------------------------------------------------------------

def write_per_run_csv(path: Path, side_runs: dict[str, list[tuple[Path, Path]]],
                      sides: dict[str, dict[str, list[float]]], metrics: list[str]) -> None:
    metrics = sorted(metrics)
    with path.open("w", newline="", encoding="utf-8") as f:
        writer = csv.writer(f)
        writer.writerow(["side", "run", *metrics])
        for label, runs in side_runs.items():
            for i, (directory, run) in enumerate(runs):
                writer.writerow([label, (directory.name / run.parent.relative_to(directory)).as_posix(),
                                 *(repr(sides[label][m][i]) for m in metrics)])


def summary_by_feature(results) -> list[str]:
    """One line per feature: how many metrics, how many EQUIVALENT, worst |CI bound| in SDs."""
    lines = []
    order = [f"T {a}-{b}" for a, b in TRANSIENT_BLOCKS] + [f"acf{lag}" for lag in ACF_LAGS] + [
        f"share >{LONG_PERIOD_MONTHS}m", f"share <{SHORT_PERIOD_MONTHS}m"]
    for feature in order:
        rows = [r for r in results if feature_of(r.metric) == feature]
        if not rows:
            continue
        bounds = [abs(b) for r in rows for b in (r.ci_low_in_sd, r.ci_high_in_sd) if b is not None]
        equivalent = sum(r.status == "EQUIVALENT" for r in rows)
        worst = f"{max(bounds):.3f}" if bounds else "n/a"
        lines.append(f"  {feature:<14} {equivalent:>4}/{len(rows):<4} EQUIVALENT   "
                     f"largest |CI bound| {worst} SD")
    return lines


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("reference", type=Path, help="directory of reference runs (e.g. Java)")
    parser.add_argument("candidate", type=Path, help="directory of candidate runs (e.g. C++)")
    parser.add_argument("--also-reference", type=Path, action="append", default=[],
                        metavar="DIR", help="pool this directory's runs into the reference (repeatable)")
    parser.add_argument("--also-candidate", type=Path, action="append", default=[],
                        metavar="DIR", help="pool this directory's runs into the candidate (repeatable)")
    parser.add_argument("--pattern", default=DEFAULT_PATTERN, help="run file name pattern")
    parser.add_argument("--features", default=",".join(FEATURES),
                        help="which features to compare: transient, dynamics or both")
    parser.add_argument("--columns", help="comma-separated column names to compare (default: all)")
    parser.add_argument("--alpha", type=float, default=DEFAULT_ALPHA)
    parser.add_argument("--margin-sd", type=float, default=DEFAULT_MARGIN_SD,
                        help="equivalence margin in reference across-run SDs")
    parser.add_argument("--json", type=Path, help="also write every result to this JSON file")
    parser.add_argument("--per-run-csv", type=Path,
                        help="also write every run's metric values (one row per run) to this CSV")
    parser.add_argument("--verbose", action="store_true", help="list EQUIVALENT metrics too")
    args = parser.parse_args(argv)

    features = tuple(f.strip() for f in args.features.split(",") if f.strip())
    if not features or any(f not in FEATURES for f in features):
        print(f"--features must be a subset of {','.join(FEATURES)}", file=sys.stderr)
        return EXIT_BAD_INPUT

    sides: dict[str, dict[str, list[float]]] = {}
    side_runs: dict[str, list[tuple[Path, Path]]] = {}
    skipped: set[str] = set()
    for label, directories in (("reference", [args.reference, *args.also_reference]),
                               ("candidate", [args.candidate, *args.also_candidate])):
        where = ", ".join(str(d) for d in directories)
        try:
            runs, metrics, constant = collect(directories, args.pattern, features)
        except ValueError as error:
            print(f"{label}: {error}", file=sys.stderr)
            return EXIT_BAD_INPUT
        if len(runs) < 2:
            print(f"{label}: need at least 2 runs matching {args.pattern} under {where}, "
                  f"found {len(runs)}", file=sys.stderr)
            return EXIT_BAD_INPUT
        print(f"{label}: {len(runs)} runs under {where}")
        sides[label], side_runs[label] = metrics, runs
        skipped |= constant

    # A column constant in any run on either side has no dynamics metrics on either side.
    for label in sides:
        sides[label] = {m: v for m, v in sides[label].items()
                        if not (column_of(m) in skipped and not feature_of(m).startswith("T "))}
    if args.columns:
        wanted = {c.strip() for c in args.columns.split(",")}
        for label in sides:
            sides[label] = {m: v for m, v in sides[label].items() if column_of(m) in wanted}

    only = set(sides["reference"]) ^ set(sides["candidate"])
    if only:
        print(f"warning: {len(only)} metrics exist on one side only and are skipped: "
              f"{', '.join(sorted(only)[:5])}{' ...' if len(only) > 5 else ''}", file=sys.stderr)

    results = compare_sets(sides["reference"], sides["candidate"], args.alpha, args.margin_sd)
    if not results:
        print("no metrics in common", file=sys.stderr)
        return EXIT_BAD_INPUT
    if skipped and "dynamics" in features:
        print(f"dynamics skipped (constant over months {DYNAMICS_WINDOW[0]}-"
              f"{DYNAMICS_WINDOW[1] - 1} in some run): {', '.join(sorted(skipped))}")
    print()
    print_report(results, args.alpha, args.margin_sd, args.verbose)
    print("by feature:")
    print("\n".join(summary_by_feature(results)))

    if args.json:
        args.json.write_text(json.dumps([asdict(r) for r in results], indent=2), encoding="utf-8")
    if args.per_run_csv:
        write_per_run_csv(args.per_run_csv, side_runs, sides, [r.metric for r in results])

    if any(r.status == DIFFERENT for r in results):
        return EXIT_DIFFERENT
    if any(r.status == INCONCLUSIVE for r in results):
        return EXIT_INCONCLUSIVE
    return EXIT_EQUIVALENT


if __name__ == "__main__":
    sys.exit(main())
