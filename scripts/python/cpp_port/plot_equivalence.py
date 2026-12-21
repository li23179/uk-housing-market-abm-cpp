"""Forest plot of a Level 3 comparison (cpp/VERIFICATION.md): every metric's difference with its CI.

Reads the JSON that stat_equivalence.py writes with --json and draws one row per output column,
the per-run mean on the left and the per-run SD on the right. Each row shows the candidate minus
reference difference in reference SDs (dot) with its confidence interval (bar), against the
equivalence margin (grey band). Beside each row: the TOST p-value (equivalent when below alpha),
the two-sided Welch p-value of a difference, and that p-value after the Holm correction (DIFFERENT
when below alpha).

    python3 -m scripts.python.cpp_port.stat_equivalence cpp/figures/runs/level3/v4.0/java \\
        cpp/figures/runs/level3/v4.0/cpp --json cpp/figures/level3/v4.0/result.json
    .venv/bin/python -m scripts.python.cpp_port.plot_equivalence cpp/figures/level3/v4.0/result.json \\
        --title "v4.0: Java seeds 1-200 against C++ seeds 1001-1200"

Writes a PNG next to the JSON unless --out is given. Needs matplotlib (the repository's .venv).
--margin-sd and --alpha only label the plot: pass the values the comparison used (the defaults
are stat_equivalence.py's).
"""

from __future__ import annotations

import argparse
import json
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

from scripts.python.cpp_port.stat_equivalence import (DEFAULT_ALPHA, DEFAULT_MARGIN_SD, DIFFERENT,
                                                       EQUIVALENT, INCONCLUSIVE)

# Colours: one series colour for the verdict that is expected, reserved status colours for the
# others, each also told apart by marker shape and a status word, never by colour alone.
SURFACE = "#ffffff"
TEXT = "#191919"
TEXT_SECONDARY = "#666666"
GRID = "#e6e6e6"
MARGIN_BAND = "#efefef"
STYLE = {
    EQUIVALENT: dict(color="#257de0", marker="o", word=""),
    INCONCLUSIVE: dict(color="#d28e05", marker="D", word="INCONCLUSIVE"),
    DIFFERENT: dict(color="#dc3c3d", marker="s", word="DIFFERENT"),
}
ROW_HEIGHT_IN = 0.2


def split_metric(name: str) -> tuple[str, str]:
    """'nBTL [mean]' -> ('nBTL', 'mean')."""
    column, _, stat = name.rpartition(" [")
    return (column, stat.rstrip("]")) if column else (name, "")


def fmt_p(p: float | None) -> str:
    if p is None:
        return "n/a"
    if p == 0.0:
        return "0"
    if p < 1e-3:
        return f"{p:.0e}"
    return f"{p:.3f}" if p < 0.995 else "1"


def draw_panel(ax, rows: list[dict | None], columns: list[str], stat: str, margin_sd: float,
               x_limit: float, show_labels: bool) -> None:
    n = len(columns)
    ax.set_facecolor(SURFACE)
    ax.axvspan(-margin_sd, margin_sd, color=MARGIN_BAND, zorder=0)
    ax.axvline(0.0, color=TEXT_SECONDARY, linewidth=0.8, zorder=1)
    for x in (-margin_sd, margin_sd):
        ax.axvline(x, color=TEXT_SECONDARY, linewidth=0.8, linestyle=(0, (3, 3)), zorder=1)

    for i, row in enumerate(rows):
        y = n - 1 - i
        if row is None:
            continue
        style = STYLE[row["status"]]
        d, lo, hi = row["diff_in_sd"], row["ci_low_in_sd"], row["ci_high_in_sd"]
        if lo is not None and hi is not None:
            ax.plot([max(lo, -x_limit), min(hi, x_limit)], [y, y], color=style["color"],
                    linewidth=2, solid_capstyle="round", zorder=2)
        if d is not None:
            ax.plot([max(min(d, x_limit), -x_limit)], [y], marker=style["marker"], markersize=5,
                    color=style["color"], markeredgecolor=SURFACE, markeredgewidth=0.8, zorder=3)

    ax.set_ylim(-0.7, n - 0.3)
    ax.set_xlim(-x_limit, x_limit)
    ax.set_yticks(range(n))
    ax.set_yticklabels(list(reversed(columns)) if show_labels else [], fontsize=7, color=TEXT)
    ax.tick_params(axis="y", length=0)
    ax.tick_params(axis="x", labelsize=8, colors=TEXT_SECONDARY)
    ax.grid(axis="x", color=GRID, linewidth=0.6, zorder=0)
    for side in ("top", "right", "left"):
        ax.spines[side].set_visible(False)
    ax.spines["bottom"].set_color(TEXT_SECONDARY)
    ax.set_title(f"per-run {stat}", fontsize=10, color=TEXT, loc="left")
    ax.set_xlabel("C++ − Java, in Java SDs (dot), with CI (bar)", fontsize=8, color=TEXT_SECONDARY)

    # p-value columns to the right of the plot area, in axes-x / data-y coordinates.
    transform = ax.get_yaxis_transform()
    headers = (("p TOST", 1.04), ("p diff", 1.19), ("p Holm", 1.34))
    for text, x in headers:
        ax.text(x, n - 0.2, text, transform=transform, fontsize=7, color=TEXT_SECONDARY,
                ha="left", va="bottom", fontweight="bold")
    for i, row in enumerate(rows):
        if row is None:
            continue
        y = n - 1 - i
        values = (row["p_tost"], row["p_difference"], row.get("p_difference_holm"))
        for (_, x), value in zip(headers, values):
            ax.text(x, y, fmt_p(value), transform=transform, fontsize=7, color=TEXT,
                    ha="left", va="center")
        word = STYLE[row["status"]]["word"] or ("constant" if row.get("note") else "")
        if word:
            ax.text(1.49, y, word, transform=transform, fontsize=7, color=TEXT,
                    ha="left", va="center", fontweight="bold" if row["status"] != EQUIVALENT else None)


def plot(results: list[dict], title: str, margin_sd: float, alpha: float, out: Path) -> None:
    by_stat: dict[str, dict[str, dict]] = {}
    for r in results:
        column, stat = split_metric(r["metric"])
        by_stat.setdefault(stat, {})[column] = r
    stats = [s for s in ("mean", "sd") if s in by_stat] + sorted(set(by_stat) - {"mean", "sd"})
    columns = sorted({c for per in by_stat.values() for c in per}, key=str.lower)

    largest = max((abs(v) for r in results for v in (r["ci_low_in_sd"], r["ci_high_in_sd"],
                                                     r["diff_in_sd"]) if v is not None), default=0)
    x_limit = max(1.0, margin_sd * 2, round(largest + 0.25, 1))

    counts = {s: sum(r["status"] == s for r in results) for s in STYLE}
    height = len(columns) * ROW_HEIGHT_IN + 2.2
    fig, axes = plt.subplots(1, len(stats), figsize=(7.2 * len(stats) + 2.4, height),
                             squeeze=False)
    fig.patch.set_facecolor(SURFACE)
    for k, (ax, stat) in enumerate(zip(axes[0], stats)):
        rows = [by_stat[stat].get(c) for c in columns]
        draw_panel(ax, rows, columns, stat, margin_sd, x_limit, show_labels=(k == 0))

    ci = int(round((1 - 2 * alpha) * 100))
    summary = (f"{len(results)} metrics: {counts[EQUIVALENT]} EQUIVALENT, "
               f"{counts[INCONCLUSIVE]} INCONCLUSIVE, {counts[DIFFERENT]} DIFFERENT   ·   "
               f"margin ±{margin_sd} Java SD (grey band), {ci}% CI, alpha {alpha}")
    fig.suptitle(title, x=0.01, ha="left", fontsize=13, color=TEXT, fontweight="bold")
    fig.text(0.01, 1 - 0.55 / height, summary, ha="left", fontsize=9, color=TEXT_SECONDARY)

    legend = [Line2D([], [], color=s["color"], marker=s["marker"], linewidth=2, markersize=5,
                     markeredgecolor=SURFACE, label=status)
              for status, s in STYLE.items()]
    legend.append(Patch(facecolor=MARGIN_BAND, edgecolor=TEXT_SECONDARY, linestyle="--",
                        label=f"equivalence margin ±{margin_sd}"))
    fig.legend(handles=legend, loc="lower left", ncol=len(legend), frameon=False, fontsize=8,
               bbox_to_anchor=(0.01, 0.0))
    fig.text(0.99, 0.005, "p TOST: equivalent when < alpha.  p diff: Welch two-sided.  "
             "p Holm: p diff after Holm correction; DIFFERENT when < alpha.",
             ha="right", va="bottom", fontsize=7, color=TEXT_SECONDARY)

    fig.subplots_adjust(left=0.13, right=0.83, top=1 - 0.95 / height, bottom=0.75 / height,
                        wspace=0.75)
    out.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out, dpi=150, facecolor=SURFACE)
    plt.close(fig)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("json", type=Path, help="results from stat_equivalence.py --json")
    parser.add_argument("--out", type=Path, help="PNG to write (default: the JSON's name, .png)")
    parser.add_argument("--title", help="plot title (default: the JSON's file name)")
    parser.add_argument("--margin-sd", type=float, default=DEFAULT_MARGIN_SD)
    parser.add_argument("--alpha", type=float, default=DEFAULT_ALPHA)
    args = parser.parse_args(argv)

    results = json.loads(args.json.read_text(encoding="utf-8"))
    if not isinstance(results, list) or not results:
        print(f"{args.json}: expected a non-empty list of results", file=sys.stderr)
        return 3
    out = args.out or args.json.with_suffix(".png")
    plot(results, args.title or args.json.stem, args.margin_sd, args.alpha, out)
    print(f"wrote {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
