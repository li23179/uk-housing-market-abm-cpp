#!/usr/bin/env python3
"""Relational alignment of the Java and C++ models (Level 5 of cpp/VERIFICATION.md).

    python3 -m scripts.python.cpp_port.relational_alignment run     --out cpp/figures/runs/level5/v4.26
    python3 -m scripts.python.cpp_port.relational_alignment compare cpp/figures/runs/level5/v4.26 \
        --json cpp/figures/level5/v4.26/result.json --per-seed-csv cpp/figures/level5/v4.26/per-seed.csv

Level 3 shows that the two models agree at the parameters tested. Level 5 shows that they also
respond the same way when a policy changes, which is what the model is used for. Each experiment
below is a change to the baseline config; both models run the baseline and every experiment.

Layout: <out>/<experiment>/<model>/seed-<k>/, with <experiment> "baseline" or a name from
EXPERIMENTS and <model> "java" or "cpp". `run` calls run_seeds.py for each pair, so an interrupted
batch resumes where it stopped.

Method (fixed before any results were looked at)
------------------------------------------------
* Indicators: the 15 core indicator files (coreIndicator-*.csv) that the dashboard's policy
  experiments use. Each run is reduced to its time mean over months [--window-start, --window-end),
  the same post-burn-in window as Level 3.
* Effect per seed: each model runs the baseline and the experiment with the same seed (Java seeds
  1-200, C++ seeds 1001-1200, as in Level 3), and the seed's effect is experiment minus baseline.
  The seeds of one model are independent, so its effects are an independent sample.
* Equivalence: per experiment and indicator, the Java effects against the C++ effects with the
  Level 3 test (stat_equivalence.compare_metric): TOST with margin --margin-sd times the SD of the
  Java per-seed effects, at level --alpha; DIFFERENT after Holm correction over all comparisons.
* Sign: OPPOSITE if both mean effects differ from 0 (two-sided t-test at --alpha) with opposite
  signs. An effect that is indistinguishable from 0 has no sign to compare.

The experiment set passes if every comparison is EQUIVALENT and no sign is OPPOSITE. With 200
seeds per side the TOST passes one comparison with probability ~99.9% when the models agree, so
all 60 (4 experiments x 15 indicators) pass with probability ~95%.

Exit code: 0 pass, 1 any DIFFERENT or OPPOSITE, 2 otherwise (INCONCLUSIVE present), 3 bad input.
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import statistics
import subprocess
import sys
from dataclasses import asdict, dataclass
from pathlib import Path

from scripts.python.cpp_port.golden_master import REPO_ROOT, VERSIONS_DIR
from scripts.python.cpp_port.stat_equivalence import (
    DIFFERENT,
    EQUIVALENT,
    EXIT_BAD_INPUT,
    EXIT_DIFFERENT,
    EXIT_EQUIVALENT,
    EXIT_INCONCLUSIVE,
    INCONCLUSIVE,
    MetricResult,
    compare_metric,
    holm_adjust,
    t_quantile,
)
from scripts.python.helpers.common.abm_policy_sweep import (
    KPI_WINDOW_END_INDEX,
    KPI_WINDOW_START_INDEX,
    load_core_indicator_values,
)

BASELINE = "baseline"
MODELS = ("java", "cpp")
DEFAULT_SEEDS = {"java": "1-200", "cpp": "1001-1200"}
DEFAULT_ALPHA = 0.05
DEFAULT_MARGIN_SD = 0.5
INDICATOR_PATTERN = "coreIndicator-*.csv"

# Experiment name -> {config key: (operation, operand)}. Operations apply to the version's own
# baseline value: "set" replaces it, "add" adds to it, "mul" multiplies it.
EXPERIMENTS: dict[str, dict[str, tuple[str, float]]] = {
    # Tighter first-time-buyer LTV limit. The binding limit is min(bank, central bank).
    "ftb-ltv-0.75": {"CENTRAL_BANK_LTV_HARD_MAX_FTB": ("set", 0.75)},
    # Tighter LTI soft limit for both first-time buyers and home movers.
    "lti-soft-3.5": {"CENTRAL_BANK_LTI_SOFT_MAX_FTB": ("set", 3.5),
                     "CENTRAL_BANK_LTI_SOFT_MAX_HM": ("set", 3.5)},
    # Base rate +1 percentage point. The bank's initial mortgage rate moves with it, so the
    # initial spread over the base rate is unchanged (raising only the base rate would start the
    # run with a negative spread).
    "base-rate+1pp": {"CENTRAL_BANK_INITIAL_BASE_RATE": ("add", 0.01),
                      "BANK_INITIAL_RATE": ("add", 0.01)},
    # Twice the probability of a household being a buy-to-let investor.
    "btl-probability-x2": {"BTL_PROBABILITY_MULTIPLIER": ("mul", 2.0)},
}


# --------------------------------------------------------------------------------------------
# Running
# --------------------------------------------------------------------------------------------

def config_value(version: str, key: str) -> float:
    """The value of one key in input-data-versions/<version>/config.properties."""
    for line in (VERSIONS_DIR / version / "config.properties").read_text(encoding="utf-8").splitlines():
        name, sep, value = line.partition("=")
        if sep and not line.lstrip().startswith("#") and name.strip() == key:
            return float(value.strip())
    raise KeyError(f"{key} not in {version}/config.properties")


def experiment_overrides(version: str, experiment: str) -> dict[str, str]:
    """Config key -> new value for one experiment ({} for the baseline)."""
    if experiment == BASELINE:
        return {}
    overrides = {}
    for key, (operation, operand) in EXPERIMENTS[experiment].items():
        base = config_value(version, key)
        value = {"set": operand, "add": base + operand, "mul": base * operand}[operation]
        overrides[key] = repr(round(value, 12))
    return overrides


def run(args: argparse.Namespace) -> int:
    experiments = [BASELINE, *EXPERIMENTS] if not args.experiments else args.experiments.split(",")
    failures = 0
    for experiment in experiments:
        if experiment != BASELINE and experiment not in EXPERIMENTS:
            sys.exit(f"Unknown experiment {experiment!r}; known: {', '.join(EXPERIMENTS)}")
        overrides = experiment_overrides(args.version, experiment)
        for model in args.models.split(","):
            seeds = getattr(args, f"{model}_seeds")
            print(f"== {experiment} / {model} {seeds} "
                  f"{' '.join(f'{k}={v}' for k, v in overrides.items())}", flush=True)
            command = [sys.executable, "-m", "scripts.python.cpp_port.run_seeds",
                       "--model", model, "--seeds", seeds, "--version", args.version,
                       "--steps", str(args.steps), "--out", str(args.out / experiment / model)]
            if args.workers:
                command += ["--workers", str(args.workers)]
            for key, value in overrides.items():
                command += ["--set", f"{key}={value}"]
            failures += subprocess.run(command, cwd=REPO_ROOT, check=False).returncode != 0
    return 1 if failures else 0


# --------------------------------------------------------------------------------------------
# Comparing
# --------------------------------------------------------------------------------------------

def read_runs(directory: Path, window_start: int, window_end: int) -> dict[int, dict[str, float]]:
    """Seed -> indicator -> time mean over the window, for every seed-<k> folder."""
    runs: dict[int, dict[str, float]] = {}
    for seed_dir in sorted(directory.glob("seed-*")):
        indicators = {}
        for path in sorted(seed_dir.glob(INDICATOR_PATTERN)):
            values = [v for v in load_core_indicator_values(path)[window_start:window_end]
                      if math.isfinite(v)]
            if values:
                indicators[path.stem.removeprefix("coreIndicator-")] = statistics.fmean(values)
        if indicators:
            runs[int(seed_dir.name.removeprefix("seed-"))] = indicators
    return runs


def seed_effects(baseline: dict[int, dict[str, float]],
                 changed: dict[int, dict[str, float]]) -> dict[str, list[float]]:
    """Indicator -> experiment minus baseline, one value per seed run under both."""
    if set(baseline) != set(changed):
        missing = sorted(set(baseline) ^ set(changed))
        raise ValueError(f"seeds run on only one side: {missing[:10]}{' ...' if len(missing) > 10 else ''}")
    effects: dict[str, list[float]] = {}
    for seed in sorted(baseline):
        for indicator in sorted(set(baseline[seed]) & set(changed[seed])):
            effects.setdefault(indicator, []).append(changed[seed][indicator] - baseline[seed][indicator])
    return {k: v for k, v in effects.items() if len(v) == len(baseline)}


def mean_and_ci(values: list[float], alpha: float) -> tuple[float, float, float]:
    """Mean and its two-sided (1 - alpha) t confidence interval."""
    mean = statistics.fmean(values)
    half = t_quantile(1.0 - alpha / 2.0, len(values) - 1) * statistics.stdev(values) / math.sqrt(len(values))
    return mean, mean - half, mean + half


def sign_of(low: float, high: float) -> int:
    """+1 or -1 if the confidence interval excludes 0, else 0."""
    return 1 if low > 0 else -1 if high < 0 else 0


@dataclass
class EffectResult:
    experiment: str
    indicator: str
    status: str
    sign: str
    effect_java: float
    effect_cpp: float
    effect_java_in_baseline_sd: float | None
    baseline_sd_java: float
    equivalence: MetricResult


def compare(args: argparse.Namespace) -> int:
    root: Path = args.root
    sides: dict[tuple[str, str], dict[int, dict[str, float]]] = {}
    for experiment in [BASELINE, *EXPERIMENTS]:
        for model in MODELS:
            directory = root / experiment / model
            if not directory.is_dir():
                print(f"missing {directory}", file=sys.stderr)
                return EXIT_BAD_INPUT
            sides[(experiment, model)] = read_runs(directory, args.window_start, args.window_end)

    baseline_java = sides[(BASELINE, "java")]
    results: list[EffectResult] = []
    for experiment in EXPERIMENTS:
        try:
            effects = {m: seed_effects(sides[(BASELINE, m)], sides[(experiment, m)]) for m in MODELS}
        except ValueError as error:
            print(f"{experiment}: {error}", file=sys.stderr)
            return EXIT_BAD_INPUT
        print(f"{experiment}: {len(next(iter(effects['java'].values())))} Java and "
              f"{len(next(iter(effects['cpp'].values())))} C++ seed pairs")
        for indicator in sorted(set(effects["java"]) & set(effects["cpp"])):
            java, cpp = effects["java"][indicator], effects["cpp"][indicator]
            equivalence = compare_metric(f"{experiment} {indicator}", java, cpp, args.alpha, args.margin_sd)
            (mj, lj, hj), (mc, lc, hc) = mean_and_ci(java, args.alpha), mean_and_ci(cpp, args.alpha)
            sj, sc = sign_of(lj, hj), sign_of(lc, hc)
            sign = "OPPOSITE" if sj * sc < 0 else "same" if sj == sc != 0 else "-"
            level_sd = statistics.stdev([run[indicator] for run in baseline_java.values()])
            results.append(EffectResult(experiment, indicator, equivalence.status, sign, mj, mc,
                                        mj / level_sd if level_sd > 0 else None, level_sd, equivalence))

    for result, adjusted in zip(results, holm_adjust([r.equivalence.p_difference for r in results])):
        result.equivalence.p_difference_holm = adjusted
        if adjusted < args.alpha:
            result.status = result.equivalence.status = DIFFERENT

    print_report(results, args.alpha, args.margin_sd)
    if args.json:
        args.json.write_text(json.dumps([asdict(r) for r in results], indent=2), encoding="utf-8")
    if args.per_seed_csv:
        write_per_seed_csv(args.per_seed_csv, sides)

    if any(r.status == DIFFERENT or r.sign == "OPPOSITE" for r in results):
        return EXIT_DIFFERENT
    if any(r.status == INCONCLUSIVE for r in results):
        return EXIT_INCONCLUSIVE
    return EXIT_EQUIVALENT


def write_per_seed_csv(path: Path, sides: dict[tuple[str, str], dict[int, dict[str, float]]]) -> None:
    """One row per experiment, model, seed and indicator: baseline, experiment and effect."""
    with path.open("w", newline="", encoding="utf-8") as f:
        writer = csv.writer(f)
        writer.writerow(["experiment", "model", "seed", "indicator", "baseline", "changed", "effect"])
        for experiment in EXPERIMENTS:
            for model in MODELS:
                baseline, changed = sides[(BASELINE, model)], sides[(experiment, model)]
                for seed in sorted(baseline):
                    for indicator in sorted(set(baseline[seed]) & set(changed[seed])):
                        b, c = baseline[seed][indicator], changed[seed][indicator]
                        writer.writerow([experiment, model, seed, indicator, repr(b), repr(c), repr(c - b)])


def _fmt(x: float | None, width: int = 8) -> str:
    return f"{'n/a':>{width}}" if x is None else f"{x:+{width}.3f}"


def print_report(results: list[EffectResult], alpha: float, margin_sd: float) -> None:
    print()
    print(f"{'experiment':<20} {'indicator':<20} {'status':<12} {'sign':<8} "
          f"{'Java eff':>10} {'C++ eff':>10} {'eff/bSD':>8} {'diff/eSD':>8} {'CI low':>7} {'CI high':>7}")
    for r in results:
        e = r.equivalence
        print(f"{r.experiment:<20} {r.indicator:<20} {r.status:<12} {r.sign:<8} "
              f"{r.effect_java:>10.4g} {r.effect_cpp:>10.4g} {_fmt(r.effect_java_in_baseline_sd)} "
              f"{_fmt(e.diff_in_sd)} {_fmt(e.ci_low_in_sd, 7)} {_fmt(e.ci_high_in_sd, 7)}")
    counts = {s: sum(r.status == s for r in results) for s in (EQUIVALENT, INCONCLUSIVE, DIFFERENT)}
    opposite = sum(r.sign == "OPPOSITE" for r in results)
    print()
    print("eff/bSD: Java effect in Java baseline across-run SDs (how much the policy moves it)")
    print(f"diff/eSD and CI: C++ minus Java effect in Java per-seed effect SDs; margin ±{margin_sd}, "
          f"alpha {alpha}, {int(round((1 - 2 * alpha) * 100))}% CI")
    print(f"{len(results)} comparisons: {counts[EQUIVALENT]} EQUIVALENT, {counts[INCONCLUSIVE]} INCONCLUSIVE, "
          f"{counts[DIFFERENT]} DIFFERENT; {opposite} OPPOSITE signs")


# --------------------------------------------------------------------------------------------
# Command line
# --------------------------------------------------------------------------------------------

def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)

    run_parser = commands.add_parser("run", help="run the baseline and every experiment in both models")
    run_parser.add_argument("--out", type=Path, required=True)
    run_parser.add_argument("--version", default="v4.26")
    run_parser.add_argument("--steps", type=int, default=2000)
    run_parser.add_argument("--models", default=",".join(MODELS))
    run_parser.add_argument("--experiments", help=f"comma-separated subset of {BASELINE},{','.join(EXPERIMENTS)}")
    run_parser.add_argument("--java-seeds", default=DEFAULT_SEEDS["java"])
    run_parser.add_argument("--cpp-seeds", default=DEFAULT_SEEDS["cpp"])
    run_parser.add_argument("--workers", type=int, help="passed to run_seeds.py")

    compare_parser = commands.add_parser("compare", help="compare the Java and C++ policy effects")
    compare_parser.add_argument("root", type=Path)
    compare_parser.add_argument("--window-start", type=int, default=KPI_WINDOW_START_INDEX)
    compare_parser.add_argument("--window-end", type=int, default=KPI_WINDOW_END_INDEX)
    compare_parser.add_argument("--alpha", type=float, default=DEFAULT_ALPHA)
    compare_parser.add_argument("--margin-sd", type=float, default=DEFAULT_MARGIN_SD,
                                help="equivalence margin in Java per-seed effect SDs")
    compare_parser.add_argument("--json", type=Path, help="also write every result to this JSON file")
    compare_parser.add_argument("--per-seed-csv", type=Path,
                                help="also write every seed's baseline, experiment and effect to this CSV")

    args = parser.parse_args(argv)
    return run(args) if args.command == "run" else compare(args)


if __name__ == "__main__":
    sys.exit(main())
