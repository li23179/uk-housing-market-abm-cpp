"""Plots of a Level 5 comparison (cpp/VERIFICATION.md): Java and C++ policy effects.

Reads the JSON that relational_alignment.py writes with --json and draws two figures in --out-dir:

* equivalence.png: one panel per experiment, one row per core indicator. Each row shows the C++
  minus Java effect in Java per-seed effect SDs (dot) with its confidence interval (bar), against
  the equivalence margin (grey band); beside it, the Java effect in baseline across-run SDs, which
  says how strongly the policy moves that indicator.
* effects.png: every experiment and indicator as one point, the Java effect against the C++
  effect, both in Java baseline across-run SDs. Points on the diagonal respond identically.

    python3 -m scripts.python.cpp_port.relational_alignment compare cpp/figures/runs/level5/v4.26 \\
        --json cpp/figures/level5/v4.26/result.json
    .venv/bin/python -m scripts.python.cpp_port.plot_relational cpp/figures/level5/v4.26/result.json \\
        --out-dir cpp/figures/level5/v4.26 --title "v4.26"

Needs matplotlib (the repository's .venv). --margin-sd and --alpha only label the plots: pass the
values the comparison used (the defaults are relational_alignment.py's).
"""

from __future__ import annotations

import argparse
import json
import math
import os
import sys
import tempfile
from pathlib import Path

os.environ.setdefault("MPLCONFIGDIR", str(Path(tempfile.gettempdir()) / "uk-housing-matplotlib"))

try:
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.lines import Line2D
    from matplotlib.patches import Patch
except ImportError:  # pragma: no cover - depends on the environment
    sys.exit("matplotlib is needed: run with .venv/bin/python (python3 -m venv .venv && "
             ".venv/bin/pip install matplotlib)")

from scripts.python.cpp_port.plot_equivalence import (GRID, MARGIN_BAND, STYLE, SURFACE, TEXT,
                                                      TEXT_SECONDARY)
from scripts.python.cpp_port.relational_alignment import DEFAULT_ALPHA, DEFAULT_MARGIN_SD
from scripts.python.cpp_port.stat_equivalence import DIFFERENT, EQUIVALENT, INCONCLUSIVE

OPPOSITE_COLOR = "#dc3c3d"
# One marker per experiment in effects.png, so the experiments are told apart without colour.
EXPERIMENT_MARKERS = ("o", "s", "^", "D", "v", "P", "X")
EXPERIMENT_COLORS = ("#257de0", "#d28e05", "#2a9d5c", "#8a4fd3", "#c2410c", "#0f766e", "#6b7280")


def draw_panel(ax, rows: list[dict], experiment: str, margin_sd: float, x_limit: float) -> None:
    n = len(rows)
    ax.set_facecolor(SURFACE)
    ax.axvspan(-margin_sd, margin_sd, color=MARGIN_BAND, zorder=0)
    ax.axvline(0.0, color=TEXT_SECONDARY, linewidth=0.8, zorder=1)
    for x in (-margin_sd, margin_sd):
        ax.axvline(x, color=TEXT_SECONDARY, linewidth=0.8, linestyle=(0, (3, 3)), zorder=1)

    for i, row in enumerate(rows):
        y = n - 1 - i
        e = row["equivalence"]
        style = STYLE[row["status"]]
        d, lo, hi = e["diff_in_sd"], e["ci_low_in_sd"], e["ci_high_in_sd"]
        if lo is not None and hi is not None:
            ax.plot([max(lo, -x_limit), min(hi, x_limit)], [y, y], color=style["color"],
                    linewidth=2, solid_capstyle="round", zorder=2)
        if d is not None:
            ax.plot([max(min(d, x_limit), -x_limit)], [y], marker=style["marker"], markersize=5,
                    color=style["color"], markeredgecolor=SURFACE, markeredgewidth=0.8, zorder=3)

    ax.set_ylim(-0.7, n - 0.3)
    ax.set_xlim(-x_limit, x_limit)
    ax.set_yticks(range(n))
    ax.set_yticklabels([r["indicator"] for r in reversed(rows)], fontsize=8, color=TEXT)
    ax.tick_params(axis="y", length=0)
    ax.tick_params(axis="x", labelsize=8, colors=TEXT_SECONDARY)
    ax.grid(axis="x", color=GRID, linewidth=0.6, zorder=0)
    for side in ("top", "right", "left"):
        ax.spines[side].set_visible(False)
    ax.spines["bottom"].set_color(TEXT_SECONDARY)
    ax.set_title(experiment, fontsize=11, color=TEXT, loc="left", fontweight="bold")
    ax.set_xlabel("C++ − Java effect, in Java effect SDs (dot), with CI (bar)", fontsize=8,
                  color=TEXT_SECONDARY)

    # Java effect size and sign agreement to the right of the plot area.
    transform = ax.get_yaxis_transform()
    ax.text(1.04, n - 0.2, "Java effect\n(baseline SD)", transform=transform, fontsize=7,
            color=TEXT_SECONDARY, ha="left", va="bottom", fontweight="bold")
    for i, row in enumerate(rows):
        y = n - 1 - i
        size = row["effect_java_in_baseline_sd"]
        ax.text(1.04, y, "n/a" if size is None else f"{size:+.2f}", transform=transform, fontsize=7,
                color=TEXT, ha="left", va="center")
        word = STYLE[row["status"]]["word"] or ("OPPOSITE" if row["sign"] == "OPPOSITE" else "")
        if word:
            ax.text(1.30, y, word, transform=transform, fontsize=7, color=TEXT, ha="left",
                    va="center", fontweight="bold")


def plot_equivalence(results: list[dict], experiments: list[str], title: str, margin_sd: float,
                     alpha: float, out: Path) -> None:
    largest = max((abs(v) for r in results for v in (r["equivalence"]["ci_low_in_sd"],
                                                     r["equivalence"]["ci_high_in_sd"])
                   if v is not None), default=0)
    x_limit = max(1.0, margin_sd * 2, round(largest + 0.25, 1))
    columns = 2
    grid_rows = math.ceil(len(experiments) / columns)
    per_panel = max(sum(r["experiment"] == e for r in results) for e in experiments)
    height = grid_rows * (per_panel * 0.24 + 1.1) + 1.4
    fig, axes = plt.subplots(grid_rows, columns, figsize=(14, height), squeeze=False)
    fig.patch.set_facecolor(SURFACE)
    for k, ax in enumerate(axes.flat):
        if k >= len(experiments):
            ax.set_visible(False)
            continue
        rows = sorted((r for r in results if r["experiment"] == experiments[k]),
                      key=lambda r: r["indicator"].lower())
        draw_panel(ax, rows, experiments[k], margin_sd, x_limit)

    counts = {s: sum(r["status"] == s for r in results) for s in STYLE}
    opposite = sum(r["sign"] == "OPPOSITE" for r in results)
    ci = int(round((1 - 2 * alpha) * 100))
    summary = (f"{len(results)} comparisons: {counts[EQUIVALENT]} EQUIVALENT, "
               f"{counts[INCONCLUSIVE]} INCONCLUSIVE, {counts[DIFFERENT]} DIFFERENT, "
               f"{opposite} OPPOSITE signs   ·   margin ±{margin_sd} Java effect SD (grey band), "
               f"{ci}% CI, alpha {alpha}")
    fig.suptitle(title, x=0.01, ha="left", fontsize=13, color=TEXT, fontweight="bold")
    fig.text(0.01, 1 - 0.6 / height, summary, ha="left", fontsize=9, color=TEXT_SECONDARY)

    legend = [Line2D([], [], color=s["color"], marker=s["marker"], linewidth=2, markersize=5,
                     markeredgecolor=SURFACE, label=status) for status, s in STYLE.items()]
    legend.append(Patch(facecolor=MARGIN_BAND, edgecolor=TEXT_SECONDARY, linestyle="--",
                        label=f"equivalence margin ±{margin_sd}"))
    fig.legend(handles=legend, loc="lower left", ncol=len(legend), frameon=False, fontsize=8,
               bbox_to_anchor=(0.01, 0.0))
    fig.text(0.99, 0.008, "Effect = experiment − baseline, per seed (same seeds).  "
             "Java effect (baseline SD): how far the policy moves the indicator.",
             ha="right", va="bottom", fontsize=7, color=TEXT_SECONDARY)
    fig.subplots_adjust(left=0.12, right=0.92, top=1 - 1.0 / height, bottom=0.8 / height,
                        wspace=0.65, hspace=0.45)
    out.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out, dpi=150, facecolor=SURFACE)
    plt.close(fig)


def plot_effects(results: list[dict], experiments: list[str], title: str, out: Path) -> None:
    fig, ax = plt.subplots(figsize=(8, 7.4))
    fig.patch.set_facecolor(SURFACE)
    ax.set_facecolor(SURFACE)
    points = [(r["effect_java"] / r["baseline_sd_java"], r["effect_cpp"] / r["baseline_sd_java"])
              for r in results if r["baseline_sd_java"] > 0]
    limit = max(abs(v) for p in points for v in p) * 1.15
    ax.plot([-limit, limit], [-limit, limit], color=TEXT_SECONDARY, linewidth=0.8,
            linestyle=(0, (3, 3)), zorder=1, label="C++ effect = Java effect")
    for k, experiment in enumerate(experiments):
        rows = [r for r in results if r["experiment"] == experiment and r["baseline_sd_java"] > 0]
        ax.scatter([r["effect_java"] / r["baseline_sd_java"] for r in rows],
                   [r["effect_cpp"] / r["baseline_sd_java"] for r in rows],
                   marker=EXPERIMENT_MARKERS[k % len(EXPERIMENT_MARKERS)],
                   color=EXPERIMENT_COLORS[k % len(EXPERIMENT_COLORS)], s=34,
                   edgecolors=SURFACE, linewidths=0.6, zorder=3, label=experiment)
        for r in rows:
            if r["sign"] == "OPPOSITE" or r["status"] != EQUIVALENT:
                ax.annotate(r["indicator"], (r["effect_java"] / r["baseline_sd_java"],
                                             r["effect_cpp"] / r["baseline_sd_java"]),
                            fontsize=7, color=OPPOSITE_COLOR, xytext=(4, 4), textcoords="offset points")
    # Symmetric log axes: effects range from a fraction of an SD to tens of SDs.
    for axis in (ax.set_xscale, ax.set_yscale):
        axis("symlog", linthresh=1.0)
    ax.set_xlim(-limit, limit)
    ax.set_ylim(-limit, limit)
    ax.set_aspect("equal")
    ax.axhline(0, color=GRID, linewidth=0.8, zorder=0)
    ax.axvline(0, color=GRID, linewidth=0.8, zorder=0)
    ax.grid(color=GRID, linewidth=0.6, zorder=0)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    ax.tick_params(labelsize=8, colors=TEXT_SECONDARY)
    ax.set_xlabel("Java effect, in Java baseline SDs (symmetric log scale)", fontsize=9, color=TEXT_SECONDARY)
    ax.set_ylabel("C++ effect, in Java baseline SDs (symmetric log scale)", fontsize=9, color=TEXT_SECONDARY)
    ax.set_title(title, loc="left", fontsize=12, color=TEXT, fontweight="bold")
    ax.legend(frameon=False, fontsize=8, loc="upper left")
    fig.tight_layout()
    out.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out, dpi=150, facecolor=SURFACE)
    plt.close(fig)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("json", type=Path, help="results from relational_alignment.py compare --json")
    parser.add_argument("--out-dir", type=Path, help="folder for the PNGs (default: the JSON's folder)")
    parser.add_argument("--title", default="Level 5", help="title prefix")
    parser.add_argument("--margin-sd", type=float, default=DEFAULT_MARGIN_SD)
    parser.add_argument("--alpha", type=float, default=DEFAULT_ALPHA)
    args = parser.parse_args(argv)

    results = json.loads(args.json.read_text(encoding="utf-8"))
    if not isinstance(results, list) or not results or "baseline_sd_java" not in results[0]:
        print(f"{args.json}: expected the JSON of relational_alignment.py compare --json", file=sys.stderr)
        return 3
    experiments = list(dict.fromkeys(r["experiment"] for r in results))
    out_dir = args.out_dir or args.json.parent
    plot_equivalence(results, experiments, f"{args.title}: C++ − Java policy effect", args.margin_sd,
                     args.alpha, out_dir / "equivalence.png")
    plot_effects(results, experiments, f"{args.title}: policy effects, Java against C++",
                 out_dir / "effects.png")
    print(f"wrote {out_dir / 'equivalence.png'} and {out_dir / 'effects.png'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
