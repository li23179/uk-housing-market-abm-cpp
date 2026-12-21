#!/usr/bin/env python3
"""Statistical equivalence of two sets of model runs (Level 3 of cpp/VERIFICATION.md).

    python3 -m scripts.python.cpp_port.stat_equivalence <reference_dir> <candidate_dir> [options]

(e.g. cpp/figures/runs/level3/v4.26/java cpp/figures/runs/level3/v4.26/cpp; cpp/figures/regenerate.sh
writes every committed report).

This is how the C++ port is compared with the Java model as a whole: the port draws other random
numbers than Java (std::mt19937_64 and the <random> distributions), so the same seed gives other
runs, and only the distribution of results over many seeds can be compared. Make the runs with
run_seeds.py: e.g. Java seeds 1-200 against C++ seeds 1001-1200, or Java seeds 1-100 against
Java seeds 101-200 as a self-check of the method. Exact comparison (compare_outputs.py) is for
C++ against C++ (Level 4).

Each directory is searched recursively for --pattern (default Output-run*.csv); every match is one
independent run. Use different seeds on the two sides so the runs are independent.

Method
------
For every numeric column, each run is reduced to summary statistics over the post-burn-in window
(months [--window-start, --window-end), the same window the validation KPIs use): its time mean,
and its time standard deviation (volatility). Each summary is one *metric*, with one value per run.

Per metric, with d = mean(candidate) - mean(reference) and s = the reference's across-run SD:

  * EQUIVALENT   TOST (two one-sided Welch t-tests) shows |d| < margin, margin = --margin-sd * s,
                 at level --alpha. Equivalently, the (1 - 2*alpha) confidence interval for d lies
                 inside (-margin, +margin).
  * DIFFERENT    a two-sided Welch t-test shows d != 0 after Holm correction over all metrics.
  * INCONCLUSIVE neither: too few runs, or a true difference close to the margin.

The overall claim "the candidate is equivalent on every metric" is an intersection-union test: it
holds only if every metric's TOST passes, and its error rate is at most --alpha without any
multiple-comparison correction. Adding metrics therefore cannot make a false "equivalent" more
likely; it only makes passing harder. The Holm correction applies only to the DIFFERENT flags.

Power: with n runs per side, equal spreads and no true difference, one metric passes TOST with
probability about 2 * Phi(margin_sd / sqrt(2 / n) - z_(1-alpha)) - 1. At --margin-sd 0.5 and
alpha 0.05 that is about 25% for n = 30, 60% for n = 50, 94% for n = 100 and ~100% for n = 200
(at --margin-sd 1.0: 97% already for n = 30). Every metric must pass, so plan for n = 100-200 runs
per side at the default margin (200 Java runs of 2000 months take ~15 minutes on 9 cores), or compare a chosen set of
key columns (--columns). Decide n and the margin before looking at results, and never drop runs
until things "pass".

Exit code: 0 all metrics EQUIVALENT, 1 any DIFFERENT, 2 otherwise (INCONCLUSIVE present), 3 bad input.
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import statistics
import sys
from dataclasses import asdict, dataclass
from pathlib import Path

from scripts.python.helpers.common.abm_policy_sweep import (
    KPI_WINDOW_END_INDEX,
    KPI_WINDOW_START_INDEX,
)

DEFAULT_PATTERN = "Output-run*.csv"
DEFAULT_ALPHA = 0.05
DEFAULT_MARGIN_SD = 0.5
TIME_COLUMN = "Model time"
SUMMARY_STATS = ("mean", "sd")

EQUIVALENT = "EQUIVALENT"
DIFFERENT = "DIFFERENT"
INCONCLUSIVE = "INCONCLUSIVE"
STATUS_ORDER = {DIFFERENT: 0, INCONCLUSIVE: 1, EQUIVALENT: 2}

EXIT_EQUIVALENT = 0
EXIT_DIFFERENT = 1
EXIT_INCONCLUSIVE = 2
EXIT_BAD_INPUT = 3

# Continued-fraction settings for the incomplete beta function (Numerical Recipes, betacf).
_BETACF_MAX_ITERATIONS = 300
_BETACF_EPSILON = 3.0e-16
_BETACF_TINY = 1.0e-300
# Bisection settings for the t quantile.
_QUANTILE_BRACKET = 1.0e6
_QUANTILE_ITERATIONS = 200


# --------------------------------------------------------------------------------------------
# Student t distribution (stdlib only: the repository's tooling does not require scipy)
# --------------------------------------------------------------------------------------------

def _betacf(a: float, b: float, x: float) -> float:
    """Continued fraction for the regularized incomplete beta function (modified Lentz)."""
    qab, qap, qam = a + b, a + 1.0, a - 1.0
    c, d = 1.0, 1.0 - qab * x / qap
    d = 1.0 / (d if abs(d) > _BETACF_TINY else _BETACF_TINY)
    h = d
    for m in range(1, _BETACF_MAX_ITERATIONS + 1):
        m2 = 2 * m
        aa = m * (b - m) * x / ((qam + m2) * (a + m2))
        d = 1.0 + aa * d
        d = 1.0 / (d if abs(d) > _BETACF_TINY else _BETACF_TINY)
        c = 1.0 + aa / c
        c = c if abs(c) > _BETACF_TINY else _BETACF_TINY
        h *= d * c
        aa = -(a + m) * (qab + m) * x / ((a + m2) * (qap + m2))
        d = 1.0 + aa * d
        d = 1.0 / (d if abs(d) > _BETACF_TINY else _BETACF_TINY)
        c = 1.0 + aa / c
        c = c if abs(c) > _BETACF_TINY else _BETACF_TINY
        delta = d * c
        h *= delta
        if abs(delta - 1.0) < _BETACF_EPSILON:
            break
    return h


def regularized_incomplete_beta(a: float, b: float, x: float) -> float:
    """I_x(a, b) for a, b > 0 and 0 <= x <= 1."""
    if x <= 0.0:
        return 0.0
    if x >= 1.0:
        return 1.0
    log_front = (math.lgamma(a + b) - math.lgamma(a) - math.lgamma(b)
                 + a * math.log(x) + b * math.log1p(-x))
    front = math.exp(log_front)
    if x < (a + 1.0) / (a + b + 2.0):
        return front * _betacf(a, b, x) / a
    return 1.0 - front * _betacf(b, a, 1.0 - x) / b


def t_cdf(t: float, df: float) -> float:
    """P(T <= t) for Student's t with df degrees of freedom (df may be fractional)."""
    if math.isinf(t):
        return 1.0 if t > 0 else 0.0
    tail = 0.5 * regularized_incomplete_beta(df / 2.0, 0.5, df / (df + t * t))
    return 1.0 - tail if t > 0 else tail


def t_quantile(p: float, df: float) -> float:
    """Inverse of t_cdf by bisection (accurate to double precision; speed is irrelevant here)."""
    lo, hi = -_QUANTILE_BRACKET, _QUANTILE_BRACKET
    for _ in range(_QUANTILE_ITERATIONS):
        mid = 0.5 * (lo + hi)
        if t_cdf(mid, df) < p:
            lo = mid
        else:
            hi = mid
    return 0.5 * (lo + hi)


# --------------------------------------------------------------------------------------------
# Reading runs
# --------------------------------------------------------------------------------------------

def read_run(path: Path, window_start: int, window_end: int) -> dict[str, list[float]]:
    """Column name -> finite values inside the window, for every numeric column of one run."""
    lines = [line for line in path.read_text(encoding="utf-8").splitlines() if line.strip()]
    if not lines:
        raise ValueError(f"{path}: empty file")
    sep = ";" if ";" in lines[0] else ","
    header = [cell.strip() for cell in lines[0].split(sep)]
    body = [[cell.strip() for cell in line.split(sep)] for line in lines[1:]]
    if TIME_COLUMN in header:
        time_index = header.index(TIME_COLUMN)
        body = [row for row in body if window_start <= float(row[time_index]) < window_end]
    else:
        body = body[window_start:window_end]

    columns: dict[str, list[float]] = {}
    for index, name in enumerate(header):
        if name == TIME_COLUMN:
            continue
        values = []
        numeric = True
        for row in body:
            try:
                value = float(row[index])
            except (ValueError, IndexError):
                numeric = False
                break
            if math.isfinite(value):
                values.append(value)
        if numeric and values:
            columns[name] = values
    return columns


def summarise(values: list[float]) -> dict[str, float]:
    return {
        "mean": statistics.fmean(values),
        "sd": statistics.stdev(values) if len(values) > 1 else 0.0,
    }


def collect_metrics(directory: Path, pattern: str, window_start: int, window_end: int,
                    stats: tuple[str, ...]) -> tuple[list[Path], dict[str, list[float]]]:
    """Metric name ("column [stat]") -> one value per run."""
    runs = sorted(directory.rglob(pattern))
    metrics: dict[str, list[float]] = {}
    for run in runs:
        for column, values in read_run(run, window_start, window_end).items():
            summary = summarise(values)
            for stat in stats:
                metrics.setdefault(f"{column} [{stat}]", []).append(summary[stat])
    # Keep only metrics present in every run, so the samples line up.
    return runs, {name: v for name, v in metrics.items() if len(v) == len(runs)}


# --------------------------------------------------------------------------------------------
# Tests
# --------------------------------------------------------------------------------------------

@dataclass
class MetricResult:
    metric: str
    status: str
    n_reference: int
    n_candidate: int
    mean_reference: float
    mean_candidate: float
    sd_reference: float
    sd_candidate: float
    margin: float
    diff_in_sd: float | None
    ci_low_in_sd: float | None
    ci_high_in_sd: float | None
    p_tost: float
    p_difference: float
    p_difference_holm: float = float("nan")
    note: str = ""


def compare_metric(name: str, reference: list[float], candidate: list[float],
                   alpha: float, margin_sd: float) -> MetricResult:
    n1, n2 = len(reference), len(candidate)
    m1, m2 = statistics.fmean(reference), statistics.fmean(candidate)
    s1, s2 = statistics.stdev(reference), statistics.stdev(candidate)
    diff = m2 - m1
    margin = margin_sd * s1
    se = math.sqrt(s1 * s1 / n1 + s2 * s2 / n2)

    def in_sd(x: float) -> float | None:
        return x / s1 if s1 > 0 else None

    base = dict(metric=name, n_reference=n1, n_candidate=n2, mean_reference=m1, mean_candidate=m2,
                sd_reference=s1, sd_candidate=s2, margin=margin, diff_in_sd=in_sd(diff))

    if se == 0.0:
        # Both sides constant: equal constants are equivalent, unequal ones are different.
        same = diff == 0.0
        return MetricResult(**base, status=EQUIVALENT if same else DIFFERENT,
                            ci_low_in_sd=None, ci_high_in_sd=None,
                            p_tost=0.0 if same else 1.0, p_difference=1.0 if same else 0.0,
                            note="constant on both sides")

    # Welch–Satterthwaite degrees of freedom.
    df = se ** 4 / ((s1 * s1 / n1) ** 2 / (n1 - 1) + (s2 * s2 / n2) ** 2 / (n2 - 1))
    p_lower = 1.0 - t_cdf((diff + margin) / se, df)   # H0: diff <= -margin
    p_upper = t_cdf((diff - margin) / se, df)         # H0: diff >= +margin
    p_tost = max(p_lower, p_upper)
    p_difference = 2.0 * (1.0 - t_cdf(abs(diff) / se, df))
    half_width = t_quantile(1.0 - alpha, df) * se

    note = "reference constant: margin is 0, equivalence cannot be shown" if s1 == 0.0 else ""
    return MetricResult(**base, status=EQUIVALENT if p_tost < alpha else INCONCLUSIVE,
                        ci_low_in_sd=in_sd(diff - half_width), ci_high_in_sd=in_sd(diff + half_width),
                        p_tost=p_tost, p_difference=p_difference, note=note)


def holm_adjust(p_values: list[float]) -> list[float]:
    """Holm step-down adjusted p-values, in the input order."""
    order = sorted(range(len(p_values)), key=lambda i: p_values[i])
    adjusted = [0.0] * len(p_values)
    running = 0.0
    for rank, i in enumerate(order):
        running = max(running, min(1.0, (len(p_values) - rank) * p_values[i]))
        adjusted[i] = running
    return adjusted


def compare_sets(reference: dict[str, list[float]], candidate: dict[str, list[float]],
                 alpha: float, margin_sd: float) -> list[MetricResult]:
    names = sorted(set(reference) & set(candidate))
    results = [compare_metric(n, reference[n], candidate[n], alpha, margin_sd) for n in names]
    for result, adjusted in zip(results, holm_adjust([r.p_difference for r in results])):
        result.p_difference_holm = adjusted
        if adjusted < alpha:
            result.status = DIFFERENT
    results.sort(key=lambda r: (STATUS_ORDER[r.status], r.metric))
    return results


# --------------------------------------------------------------------------------------------
# Command line
# --------------------------------------------------------------------------------------------

def _fmt(x: float | None) -> str:
    return "     n/a" if x is None else f"{x:+8.3f}"


def print_report(results: list[MetricResult], alpha: float, margin_sd: float, verbose: bool) -> None:
    counts = {s: sum(r.status == s for r in results) for s in STATUS_ORDER}
    print(f"{'metric':<52} {'status':<12} {'diff/sd':>8} {'CI low':>8} {'CI high':>8}  note")
    for r in results:
        if r.status == EQUIVALENT and not verbose:
            continue
        print(f"{r.metric:<52} {r.status:<12} {_fmt(r.diff_in_sd)} {_fmt(r.ci_low_in_sd)} "
              f"{_fmt(r.ci_high_in_sd)}  {r.note}")
    if not verbose and counts[EQUIVALENT]:
        print(f"... {counts[EQUIVALENT]} EQUIVALENT metrics hidden (use --verbose)")
    print()
    print(f"margin ±{margin_sd} reference SD, alpha {alpha}, "
          f"{int(round((1 - 2 * alpha) * 100))}% CI in reference-SD units")
    print(f"{len(results)} metrics: {counts[EQUIVALENT]} EQUIVALENT, "
          f"{counts[INCONCLUSIVE]} INCONCLUSIVE, {counts[DIFFERENT]} DIFFERENT")


def write_per_run_csv(path: Path, sides: dict[str, dict[str, list[float]]],
                      side_runs: dict[str, tuple[Path, list[Path]]], metrics: list[str]) -> None:
    """One row per run: its side, its folder relative to the side's directory, every metric."""
    metrics = sorted(metrics)
    with path.open("w", newline="", encoding="utf-8") as f:
        writer = csv.writer(f)
        writer.writerow(["side", "run", *metrics])
        for label, (directory, runs) in side_runs.items():
            for index, run in enumerate(runs):
                writer.writerow([label, run.parent.relative_to(directory).as_posix(),
                                 *(repr(sides[label][m][index]) for m in metrics)])


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("reference", type=Path, help="directory of reference runs (e.g. Java)")
    parser.add_argument("candidate", type=Path, help="directory of candidate runs (e.g. C++)")
    parser.add_argument("--pattern", default=DEFAULT_PATTERN, help="run file name pattern")
    parser.add_argument("--window-start", type=int, default=KPI_WINDOW_START_INDEX)
    parser.add_argument("--window-end", type=int, default=KPI_WINDOW_END_INDEX)
    parser.add_argument("--stats", default=",".join(SUMMARY_STATS),
                        help="per-run summaries to compare: mean, sd or both")
    parser.add_argument("--columns", help="comma-separated column names to compare (default: all)")
    parser.add_argument("--alpha", type=float, default=DEFAULT_ALPHA)
    parser.add_argument("--margin-sd", type=float, default=DEFAULT_MARGIN_SD,
                        help="equivalence margin in reference across-run SDs")
    parser.add_argument("--json", type=Path, help="also write every result to this JSON file")
    parser.add_argument("--per-run-csv", type=Path,
                        help="also write every run's metric values (one row per run) to this CSV")
    parser.add_argument("--verbose", action="store_true", help="list EQUIVALENT metrics too")
    args = parser.parse_args(argv)

    stats = tuple(s.strip() for s in args.stats.split(",") if s.strip())
    if not stats or any(s not in SUMMARY_STATS for s in stats):
        print(f"--stats must be a subset of {','.join(SUMMARY_STATS)}", file=sys.stderr)
        return EXIT_BAD_INPUT

    sides = {}
    side_runs = {}
    for label, directory in (("reference", args.reference), ("candidate", args.candidate)):
        runs, metrics = collect_metrics(directory, args.pattern, args.window_start,
                                        args.window_end, stats)
        if len(runs) < 2:
            print(f"{label}: need at least 2 runs matching {args.pattern} under {directory}, "
                  f"found {len(runs)}", file=sys.stderr)
            return EXIT_BAD_INPUT
        print(f"{label}: {len(runs)} runs under {directory}")
        sides[label] = metrics
        side_runs[label] = (directory, runs)

    if args.columns:
        wanted = {c.strip() for c in args.columns.split(",")}
        for label in sides:
            sides[label] = {k: v for k, v in sides[label].items() if k.rsplit(" [", 1)[0] in wanted}

    only = set(sides["reference"]) ^ set(sides["candidate"])
    if only:
        print(f"warning: {len(only)} metrics exist on one side only and are skipped: "
              f"{', '.join(sorted(only)[:5])}{' ...' if len(only) > 5 else ''}", file=sys.stderr)

    results = compare_sets(sides["reference"], sides["candidate"], args.alpha, args.margin_sd)
    if not results:
        print("no metrics in common", file=sys.stderr)
        return EXIT_BAD_INPUT
    print()
    print_report(results, args.alpha, args.margin_sd, args.verbose)

    if args.json:
        args.json.write_text(json.dumps([asdict(r) for r in results], indent=2), encoding="utf-8")
    if args.per_run_csv:
        write_per_run_csv(args.per_run_csv, sides, side_runs, [r.metric for r in results])

    if any(r.status == DIFFERENT for r in results):
        return EXIT_DIFFERENT
    if any(r.status == INCONCLUSIVE for r in results):
        return EXIT_INCONCLUSIVE
    return EXIT_EQUIVALENT


if __name__ == "__main__":
    sys.exit(main())
