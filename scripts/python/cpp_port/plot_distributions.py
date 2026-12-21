"""Histograms of each metric over the runs, Java against C++ (Level 3 of cpp/VERIFICATION.md).

Each run gives one value per metric: the mean (or SD) of an output column over months 200-2000.
This draws, for every metric, the histogram of those values for Java and for C++, with the
p-values of the same test stat_equivalence.py runs.

    .venv/bin/python -m scripts.python.cpp_port.plot_distributions cpp/figures/runs/level3/v4.0/java \\
        cpp/figures/runs/level3/v4.0/cpp --out cpp/figures/level3/v4.0/distributions --title "v4.0" [--columns nBTL,"Sale HPI"] [--stats mean]

Writes <out>-mean.png and <out>-sd.png. One column gives a single plot, several give a grid.
"""

from __future__ import annotations

import argparse
import math
from pathlib import Path

import matplotlib

matplotlib.use("Agg")  # draw to files, no window
import matplotlib.pyplot as plt
import numpy as np

from scripts.python.cpp_port.stat_equivalence import (DEFAULT_ALPHA, DEFAULT_MARGIN_SD,
                                                       DEFAULT_PATTERN, EQUIVALENT,
                                                       KPI_WINDOW_END_INDEX,
                                                       KPI_WINDOW_START_INDEX, SUMMARY_STATS,
                                                       collect_metrics, compare_sets)

JAVA_COLOUR = "#257de0"
CPP_COLOUR = "#f47230"
BINS = 24
GRID_COLUMNS = 6


def format_p(p: float) -> str:
    if p == 0.0:
        return "0"
    return f"{p:.0e}" if p < 1e-3 else f"{p:.3f}"


def draw_histograms(ax, java: list[float], cpp: list[float], with_legend: bool) -> None:
    """Java and C++ histograms on the same bins, each with a dashed line at its mean."""
    edges = np.histogram_bin_edges(java + cpp, bins=BINS)
    for name, values, colour in (("Java", java, JAVA_COLOUR), ("C++", cpp, CPP_COLOUR)):
        mean = float(np.mean(values))
        ax.hist(values, bins=edges, color=colour, alpha=0.45, edgecolor=colour,
                label=f"{name} ({len(values)} runs)")
        ax.axvline(mean, color=colour, linestyle="--", linewidth=1.8, label=f"{name} mean {mean:.6g}")
    if with_legend:
        ax.legend(loc="upper right", fontsize=9)


def plot_one(metric: str, java: list[float], cpp: list[float], result, title: str, out: Path) -> None:
    """A single metric: one plot with axis labels, legend and a box of test results."""
    fig, ax = plt.subplots(figsize=(9, 5.5))
    draw_histograms(ax, java, cpp, with_legend=True)

    ax.set_title(f"{title}: {metric}\n{len(java)} Java runs against {len(cpp)} C++ runs, "
                 f"margin ±{DEFAULT_MARGIN_SD} Java SD", fontsize=10)
    ax.set_xlabel(f"{metric}, one value per run")
    ax.set_ylabel("Number of runs")
    ax.grid(alpha=0.3)

    lines = [f"status: {result.status}",
             f"p TOST = {format_p(result.p_tost)}",
             f"p diff = {format_p(result.p_difference)} (Holm {format_p(result.p_difference_holm)})"]
    if result.diff_in_sd is not None:
        lines.append(f"Δ = {result.diff_in_sd:+.3f} Java SD")
    if result.ci_low_in_sd is not None:
        lines.append(f"CI = ({result.ci_low_in_sd:+.3f}, {result.ci_high_in_sd:+.3f})")
    ax.text(0.02, 0.97, "\n".join(lines), transform=ax.transAxes, va="top", family="monospace",
            fontsize=9, bbox=dict(boxstyle="round", facecolor="white", alpha=0.85))
    save(fig, out)


def plot_grid(metrics: list[str], java: dict, cpp: dict, results: dict, title: str, out: Path) -> None:
    """Several metrics: one small plot each, with the p-values in its title."""
    columns = min(len(metrics), GRID_COLUMNS)
    rows = math.ceil(len(metrics) / columns)
    fig, axes = plt.subplots(rows, columns, figsize=(3.4 * columns, 2.6 * rows + 1), squeeze=False)

    for ax, metric in zip(axes.flat, metrics):
        result = results[metric]
        draw_histograms(ax, java[metric], cpp[metric], with_legend=False)
        status = "" if result.status == EQUIVALENT else f"   {result.status}"
        ax.set_title(f"{metric}{status}\np TOST {format_p(result.p_tost)} · "
                     f"p diff {format_p(result.p_difference)}", fontsize=8,
                     color="black" if not status else "#dc3c3d")
        ax.tick_params(labelsize=7)
        ax.set_yticks([])
    for ax in axes.flat[len(metrics):]:
        ax.axis("off")

    handles, labels = axes.flat[0].get_legend_handles_labels()
    fig.legend(handles[::2], ["Java", "C++"], loc="upper right")  # the histograms, not the means
    fig.suptitle(f"{title}: histogram of one value per run (dashed: mean over runs)", x=0.01,
                 ha="left", fontsize=12)
    fig.tight_layout(rect=(0, 0, 1, 0.97))
    save(fig, out)


def save(fig, out: Path) -> None:
    out.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out, dpi=130)
    plt.close(fig)
    print(f"wrote {out}")


def read_runs(directory: Path) -> dict[str, list[float]]:
    """Every metric ('<column> [mean]' and '<column> [sd]') -> its value in each run."""
    runs, metrics = collect_metrics(directory, DEFAULT_PATTERN, KPI_WINDOW_START_INDEX,
                                    KPI_WINDOW_END_INDEX, SUMMARY_STATS)
    if len(runs) < 2:
        raise SystemExit(f"need at least 2 runs under {directory}, found {len(runs)}")
    return metrics


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("java", type=Path, help="directory of Java runs (the reference)")
    parser.add_argument("cpp", type=Path, help="directory of C++ runs (the candidate)")
    parser.add_argument("--out", type=Path, required=True, help="writes <out>-mean.png, <out>-sd.png")
    parser.add_argument("--title", default="Java against C++")
    parser.add_argument("--columns", help="comma-separated columns to draw (default: all)")
    parser.add_argument("--stats", default="mean,sd", help="mean, sd or both")
    args = parser.parse_args()

    java, cpp = read_runs(args.java), read_runs(args.cpp)
    # Test every metric, whatever is drawn, so the Holm correction and the statuses are the same
    # as in stat_equivalence.py's report.
    results = {r.metric: r for r in compare_sets(java, cpp, DEFAULT_ALPHA, DEFAULT_MARGIN_SD)}

    wanted = {c.strip() for c in args.columns.split(",")} if args.columns else None
    for stat in args.stats.split(","):
        metrics = sorted((m for m in results if m.endswith(f" [{stat.strip()}]")
                          and (wanted is None or m.rpartition(" [")[0] in wanted)), key=str.lower)
        out = args.out.with_name(f"{args.out.name}-{stat.strip()}.png")
        if not metrics:
            print(f"no {stat} metrics match --columns")
        elif len(metrics) == 1:
            plot_one(metrics[0], java[metrics[0]], cpp[metrics[0]], results[metrics[0]], args.title, out)
        else:
            plot_grid(metrics, java, cpp, results, args.title, out)


if __name__ == "__main__":
    main()
