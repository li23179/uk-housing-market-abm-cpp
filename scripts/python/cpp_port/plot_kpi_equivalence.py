"""Grid plot of a phase 8 comparison (cpp/VERIFICATION.md): every dashboard KPI's share of its margin.

Reads the JSON that dashboard_kpi_equivalence.py writes with --json and draws one row per indicator
and one column per window and statistic. A cell's shade is how far its 90% confidence interval
reaches towards the equivalence margin: max(|CI low|, |CI high|) / margin, light near 0, dark near 1.
A metric that is not EQUIVALENT is drawn in its reserved status colour with a hatch and a letter
(I inconclusive, D different), so the verdict never rests on colour alone. Cells using at least
80% of the margin carry the number.

    .venv/bin/python -m scripts.python.cpp_port.plot_kpi_equivalence \\
        cpp/figures/dashboard-kpis/v4.26/result.json --title "v4.26"

Writes a PNG next to the JSON unless --out is given. Needs matplotlib (the repository's .venv).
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
    from matplotlib.colors import LinearSegmentedColormap
    from matplotlib.patches import Patch, Rectangle
except ImportError:  # pragma: no cover - depends on the environment
    sys.exit("matplotlib is needed: run with .venv/bin/python (python3 -m venv .venv && "
             ".venv/bin/pip install matplotlib)")

from scripts.python.cpp_port.stat_equivalence import DIFFERENT, EQUIVALENT, INCONCLUSIVE

SURFACE = "#ffffff"
TEXT = "#191919"
TEXT_SECONDARY = "#666666"
# Sequential blue ramp (light = little of the margin used) and reserved status colours.
SEQUENTIAL = ["#cce3fd", "#9dc8f7", "#6aabf1", "#338ced", "#2370cd", "#1757ac"]
STATUS = {INCONCLUSIVE: ("#d28e05", "I"), DIFFERENT: ("#dc3c3d", "D")}
WINDOWS = ["full", "post200", "post500", "tail120"]
STATISTICS = ["mean", "cv", "range", "annualisedTrend"]
STAT_LABELS = {"mean": "mean", "cv": "CV", "range": "range", "annualisedTrend": "trend"}
LABEL_THRESHOLD = 0.8
CELL_IN = 0.34


def share_of_margin(result: dict) -> float | None:
    lo, hi, diff = result["ci_low_in_sd"], result["ci_high_in_sd"], result["diff_in_sd"]
    if lo is None or hi is None:
        return 0.0 if diff == 0 else None
    return max(abs(lo), abs(hi))


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("json", type=Path, help="results from dashboard_kpi_equivalence.py --json")
    parser.add_argument("--out", type=Path, help="PNG to write (default: the JSON's name, .png)")
    parser.add_argument("--title", help="plot title (default: the JSON's file name)")
    args = parser.parse_args(argv)

    data = json.loads(args.json.read_text(encoding="utf-8"))
    margin = data["margin_sd"]
    by_metric = {r["metric"]: r for r in data["results"]}
    indicators = sorted({m.split("/")[1] for m in by_metric},
                        key=lambda i: (not i.startswith("core_"), i.lower()))
    columns = [(w, s) for w in WINDOWS for s in STATISTICS]

    cmap = LinearSegmentedColormap.from_list("share", SEQUENTIAL)
    width = 3.2 + CELL_IN * len(columns)
    height = 2.4 + CELL_IN * len(indicators)
    fig, ax = plt.subplots(figsize=(width, height), dpi=150)
    fig.patch.set_facecolor(SURFACE)
    ax.set_facecolor(SURFACE)

    counts = {EQUIVALENT: 0, INCONCLUSIVE: 0, DIFFERENT: 0}
    for row, indicator in enumerate(indicators):
        for col, (window, stat) in enumerate(columns):
            result = by_metric.get(f"{window}/{indicator}/{stat}")
            x, y = col, len(indicators) - 1 - row
            if result is None:  # skipped: too few defined values
                ax.add_patch(Rectangle((x, y), 1, 1, facecolor=SURFACE, edgecolor=TEXT_SECONDARY,
                                       hatch="//", linewidth=0))
                continue
            counts[result["status"]] += 1
            share = share_of_margin(result)
            share = None if share is None else share / margin
            if result["status"] in STATUS:
                color, letter = STATUS[result["status"]]
                ax.add_patch(Rectangle((x, y), 1, 1, facecolor=color, edgecolor=SURFACE, hatch="xx",
                                       linewidth=2))
                label = f"{letter} {share:.2f}" if share is not None else letter
                ax.text(x + 0.5, y + 0.5, label, ha="center", va="center", fontsize=5.5, color=TEXT,
                        fontweight="bold", bbox=dict(boxstyle="round,pad=0.15", facecolor=SURFACE,
                                                     edgecolor="none"))
            else:
                ax.add_patch(Rectangle((x, y), 1, 1, facecolor=cmap(min(share or 0.0, 1.0)),
                                       edgecolor=SURFACE, linewidth=2))
                if share is not None and share >= LABEL_THRESHOLD:
                    ax.text(x + 0.5, y + 0.5, f"{share:.2f}", ha="center", va="center", fontsize=5.5,
                            color=SURFACE)

    ax.set_xlim(0, len(columns))
    ax.set_ylim(0, len(indicators))
    ax.set_yticks([len(indicators) - 1 - i + 0.5 for i in range(len(indicators))])
    ax.set_yticklabels(indicators, fontsize=7, color=TEXT)
    ax.set_xticks([c + 0.5 for c in range(len(columns))])
    ax.set_xticklabels([STAT_LABELS[s] for _, s in columns], fontsize=6.5, color=TEXT, rotation=90)
    for index, window in enumerate(WINDOWS):
        ax.text(index * len(STATISTICS) + len(STATISTICS) / 2, len(indicators) + 0.4, window,
                ha="center", va="bottom", fontsize=8, color=TEXT, fontweight="bold")
        if index:
            ax.axvline(index * len(STATISTICS), color=TEXT_SECONDARY, linewidth=1)
    ax.tick_params(length=0)
    for spine in ax.spines.values():
        spine.set_visible(False)

    title = args.title or args.json.stem
    n_ref, n_cand = data["n_reference"], data["n_candidate"]
    scale = "CVs as ln(CV)" if data.get("cv_scale", "linear") == "log" else "CVs on their own scale"
    ax.set_title(f"{title}: dashboard KPIs, Java ({n_ref} runs) against C++ ({n_cand} runs)\n"
                 f"shade: how far the 90% CI reaches / margin (±{margin} reference SD); {scale}\n"
                 f"{counts[EQUIVALENT]} EQUIVALENT, {counts[INCONCLUSIVE]} INCONCLUSIVE, "
                 f"{counts[DIFFERENT]} DIFFERENT",
                 fontsize=8, color=TEXT, loc="left", pad=26)

    sm = plt.cm.ScalarMappable(cmap=cmap, norm=plt.Normalize(0, 1))
    bar = fig.colorbar(sm, ax=ax, fraction=0.025, pad=0.02)
    bar.set_label("share of margin used (EQUIVALENT below 1)", fontsize=7, color=TEXT)
    bar.ax.tick_params(labelsize=6, colors=TEXT_SECONDARY)
    bar.outline.set_visible(False)
    legend = [Patch(facecolor=STATUS[s][0], hatch="xx", edgecolor=SURFACE, label=f"{STATUS[s][1]} = {s}")
              for s in (INCONCLUSIVE, DIFFERENT)]
    ax.legend(handles=legend, loc="upper left", bbox_to_anchor=(0, -0.07), ncol=2, frameon=False,
              fontsize=7, labelcolor=TEXT, borderaxespad=0)

    out = args.out or args.json.with_suffix(".png")
    fig.savefig(out, bbox_inches="tight", facecolor=SURFACE)
    print(f"wrote {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
