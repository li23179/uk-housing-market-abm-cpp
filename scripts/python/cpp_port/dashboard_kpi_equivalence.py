#!/usr/bin/env python3
"""Statistical equivalence of the dashboard's KPIs on Java and C++ runs (phase 8 of cpp/VERIFICATION.md).

    python3 -m scripts.python.cpp_port.dashboard_kpi_equivalence <reference_dir> <candidate_dir> [options]

(e.g. cpp/figures/runs/level3/v4.26/java cpp/figures/runs/level3/v4.26/cpp; cpp/figures/regenerate.sh
writes every committed report).

Phase 8 lets the dashboard run the C++ model (DASHBOARD_MODEL_BACKEND=cpp). Its gate is that the
numbers the dashboard shows are equivalent on both models. This takes the Level 3 runs (each
subfolder of a directory is one run, with independent seeds on the two sides) and computes, with the
dashboard's own code (dashboard/server/kpiDumpCli.ts, which calls the Model Results page's
getResultsCompare), every KPI the dashboard offers: mean, CV, P95-P5 range and annualised trend of
each of its 27 indicators, in each of its windows (full, post200, post500, tail120), 432 metrics.
Each metric has one value per run and is compared exactly as in Level 3 (stat_equivalence.py):
TOST with a margin of --margin-sd reference SDs, Holm-corrected Welch tests for DIFFERENT, and the
claim "equivalent on every KPI" holds only if every metric is EQUIVALENT.

CVs are compared on a log scale (--cv-scale log, the default). A CV is SD/|mean| over the window,
and for an indicator whose time mean is near 0 (house price growth, credit growth) a run whose mean
passes close to 0 has an enormous CV: the across-run distribution is so heavy-tailed that a test of
its mean cannot decide, even Java against Java. ln(CV) turns that ratio into a difference of logs,
which is well behaved, and equivalence of ln(CV) within 0.5 SD is equivalence of the CV's
distribution up to a monotone rescaling. This was decided after a first run of the gate with linear
CVs (cpp/VERIFICATION.md, phase 8) and applies to every CV metric; --cv-scale linear reproduces that
first run.

More runs can be pooled into a side with --add-reference and --add-candidate (repeatable): every
directory's runs must be independent of all others (different seeds).

A KPI the dashboard leaves undefined for a run (a CV whose mean is within 1e-12 of 0; on the log
scale also a CV of exactly 0) is dropped from that metric, and the metric's note says how many runs
were dropped; a metric with fewer than two values on a side is SKIPPED and fails the gate.

Exit code: 0 all metrics EQUIVALENT, 1 any DIFFERENT, 2 otherwise (INCONCLUSIVE or SKIPPED present),
3 bad input.
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import subprocess
import sys
import tempfile
from dataclasses import asdict
from pathlib import Path

from scripts.python.cpp_port.stat_equivalence import (
    DEFAULT_ALPHA,
    DEFAULT_MARGIN_SD,
    DIFFERENT,
    EQUIVALENT,
    EXIT_BAD_INPUT,
    EXIT_DIFFERENT,
    EXIT_EQUIVALENT,
    EXIT_INCONCLUSIVE,
    compare_sets,
    print_report,
)

REPO_ROOT = Path(__file__).resolve().parents[3]
DASHBOARD_DIR = REPO_ROOT / "dashboard"
KPI_DUMP_SCRIPT = "server/kpiDumpCli.ts"
MIN_VALUES = 2


def dump_kpis(runs_dir: Path, out: Path) -> None:
    """Run the dashboard's KPI code over every run in runs_dir, writing one CSV row per run."""
    command = ["npx", "tsx", KPI_DUMP_SCRIPT, "--runs", str(runs_dir.resolve()), "--out", str(out.resolve())]
    result = subprocess.run(command, cwd=DASHBOARD_DIR, capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError(f"{' '.join(command)} failed:\n{result.stdout}{result.stderr}")


def read_kpis(path: Path) -> tuple[list[str], dict[str, list[float | None]]]:
    """The runs and, per KPI column, one value per run (None where the dashboard leaves it undefined)."""
    with path.open(newline="", encoding="utf-8") as f:
        reader = csv.reader(f)
        header = next(reader)
        rows = list(reader)
    runs = [row[0] for row in rows]
    metrics = {name: [float(row[i]) if row[i] != "" else None for row in rows]
               for i, name in enumerate(header) if i > 0}
    return runs, metrics


def defined(values: list[float | None]) -> list[float]:
    return [v for v in values if v is not None]


def is_cv(metric: str) -> bool:
    return metric.endswith("/cv")


def to_log_cv(metrics: dict[str, list[float | None]]) -> None:
    """Replace every CV by its natural log, in place; a CV that is not positive becomes undefined."""
    for name, values in metrics.items():
        if is_cv(name):
            metrics[name] = [math.log(v) if v is not None and v > 0 else None for v in values]


def dump_side(directories: list[Path], tmp: Path, label: str) -> tuple[list[str], dict[str, list[float | None]]]:
    """The KPIs of every run in every directory of one side, the directories' runs one after another."""
    runs: list[str] = []
    metrics: dict[str, list[float | None]] = {}
    for index, directory in enumerate(directories):
        out = tmp / f"{label}-{index}.csv"
        dump_kpis(directory, out)
        dir_runs, dir_metrics = read_kpis(out)
        if metrics and set(dir_metrics) != set(metrics):
            raise RuntimeError(f"{directory} has other KPI columns than {directories[0]}")
        runs += [f"{directory}/{run}" for run in dir_runs]
        for name, values in dir_metrics.items():
            metrics.setdefault(name, []).extend(values)
    return runs, metrics


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("reference", type=Path, help="directory of reference runs (e.g. Java)")
    parser.add_argument("candidate", type=Path, help="directory of candidate runs (e.g. C++)")
    parser.add_argument("--add-reference", type=Path, action="append", default=[], metavar="DIR",
                        help="more reference runs, pooled with the first directory (repeatable)")
    parser.add_argument("--add-candidate", type=Path, action="append", default=[], metavar="DIR",
                        help="more candidate runs, pooled with the first directory (repeatable)")
    parser.add_argument("--cv-scale", choices=("log", "linear"), default="log",
                        help="compare CVs as ln(CV) (default) or as they are")
    parser.add_argument("--alpha", type=float, default=DEFAULT_ALPHA)
    parser.add_argument("--margin-sd", type=float, default=DEFAULT_MARGIN_SD,
                        help="equivalence margin in reference across-run SDs")
    parser.add_argument("--json", type=Path, help="also write every result to this JSON file")
    parser.add_argument("--per-run-csv", type=Path,
                        help="also write every run's KPIs as the dashboard computes them (CVs not logged), "
                             "one row per run with its side, to this file")
    parser.add_argument("--verbose", action="store_true", help="list EQUIVALENT metrics too")
    args = parser.parse_args(argv)

    side_dirs = {"reference": [args.reference, *args.add_reference],
                 "candidate": [args.candidate, *args.add_candidate]}
    for directory in (d for dirs in side_dirs.values() for d in dirs):
        if not directory.is_dir():
            print(f"not a directory: {directory}", file=sys.stderr)
            return EXIT_BAD_INPUT
    sides: dict[str, tuple[list[str], dict[str, list[float | None]]]] = {}
    with tempfile.TemporaryDirectory() as tmp:
        for label, directories in side_dirs.items():
            try:
                sides[label] = dump_side(directories, Path(tmp), label)
            except RuntimeError as error:
                print(error, file=sys.stderr)
                return EXIT_BAD_INPUT

    raw_sides = {label: (runs, {name: list(values) for name, values in metrics.items()})
                 for label, (runs, metrics) in sides.items()}
    reference_runs, reference = sides["reference"]
    candidate_runs, candidate = sides["candidate"]
    if args.cv_scale == "log":
        to_log_cv(reference)
        to_log_cv(candidate)
    if set(reference) != set(candidate):
        print("the two sides have different KPI columns", file=sys.stderr)
        return EXIT_BAD_INPUT

    comparable: list[str] = []
    skipped: list[str] = []
    for name in reference:
        if len(defined(reference[name])) >= MIN_VALUES and len(defined(candidate[name])) >= MIN_VALUES:
            comparable.append(name)
        else:
            skipped.append(name)

    results = compare_sets({n: defined(reference[n]) for n in comparable},
                           {n: defined(candidate[n]) for n in comparable}, args.alpha, args.margin_sd)
    for r in results:
        dropped = (len(reference_runs) - r.n_reference, len(candidate_runs) - r.n_candidate)
        notes = [r.note]
        if args.cv_scale == "log" and is_cv(r.metric):
            notes.append("ln(CV)")
        if dropped != (0, 0):
            notes.append(f"undefined in {dropped[0]} reference and {dropped[1]} candidate runs")
        r.note = "; ".join(filter(None, notes))

    for label, runs in (("reference", reference_runs), ("candidate", candidate_runs)):
        print(f"{label}: {', '.join(str(d) for d in side_dirs[label])} ({len(runs)} runs)")
    print(f"CVs compared {'as ln(CV)' if args.cv_scale == 'log' else 'on their own scale'}")
    print()
    print_report(results, args.alpha, args.margin_sd, args.verbose)
    if skipped:
        print(f"{len(skipped)} SKIPPED (fewer than {MIN_VALUES} defined values on a side): {', '.join(sorted(skipped))}")

    if args.json:
        args.json.parent.mkdir(parents=True, exist_ok=True)
        args.json.write_text(json.dumps({
            "reference": [str(d) for d in side_dirs["reference"]],
            "candidate": [str(d) for d in side_dirs["candidate"]],
            "cv_scale": args.cv_scale,
            "n_reference": len(reference_runs), "n_candidate": len(candidate_runs),
            "alpha": args.alpha, "margin_sd": args.margin_sd,
            "skipped": sorted(skipped),
            "results": [asdict(r) for r in results],
        }, indent=1) + "\n", encoding="utf-8")
    if args.per_run_csv:
        args.per_run_csv.parent.mkdir(parents=True, exist_ok=True)
        columns = sorted(reference)
        with args.per_run_csv.open("w", newline="", encoding="utf-8") as f:
            writer = csv.writer(f)
            writer.writerow(["side", "run", *columns])
            for label, (runs, metrics) in raw_sides.items():
                for index, run in enumerate(runs):
                    writer.writerow([label, run, *("" if metrics[c][index] is None else repr(metrics[c][index])
                                                   for c in columns)])

    if any(r.status == DIFFERENT for r in results):
        return EXIT_DIFFERENT
    if skipped or any(r.status != EQUIVALENT for r in results):
        return EXIT_INCONCLUSIVE
    return EXIT_EQUIVALENT


if __name__ == "__main__":
    sys.exit(main())
