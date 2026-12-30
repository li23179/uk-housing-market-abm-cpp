"""Figures for the MSc report on the C++ port: vector PDFs sized for an A4 LaTeX page.

    .venv/bin/python -m scripts.python.cpp_port.report_figures [--out cpp/figures/report] [--only NAME,...]

Each figure answers one question of the report. They are made from the committed results in
cpp/figures and from the raw runs in cpp/figures/runs (git-ignored; cpp/figures/README.md says how
to make them):

  trajectories     what runs of the two models look like: one seed of each takes its own path,
                   while the spread over 200 seeds is the same (fan charts, v4.26)
  distributions    what "equivalent" means for one metric: the per-run values, Java against C++
  level3           Level 3, every metric of three versions: difference and 90% CI against the margin
  calibration      the Java-C++ differences next to the differences between two sets of Java
                   seeds (v0), for the Level 3 and Level 3b metrics
  knife_edge       the one real discrepancy found (the investor gate), before and after the fix
  level3b          Level 3b: the largest CI bound per trajectory feature and version
  consumption      Level 3b: C++ consumption slightly above Java's during the burn-in
  level5           policy effects in both models, one panel per experiment
  performance      run time and memory against households, threads against processes

Text is Computer Modern at 9 pt (matplotlib's bundled cmr10, maths in its "cm" set), so the figures
match a 10-11 pt LaTeX report and need no LaTeX installed. cmr10 lacks some characters (minus,
en dash, Delta, plus-minus, pound sign): labels write them in maths mode or avoid them. Width
15.5 cm (A4 with 2.5 cm margins): include with \\includegraphics[width=\\linewidth]{<name>.pdf}.
"""

from __future__ import annotations

import argparse
import csv
import json
import os
import tempfile
from pathlib import Path

os.environ.setdefault("MPLCONFIGDIR", str(Path(tempfile.gettempdir()) / "uk-housing-matplotlib"))

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
from matplotlib.colors import LinearSegmentedColormap
from matplotlib.patches import Patch
from matplotlib.ticker import FuncFormatter

from scripts.python.cpp_port.stat_equivalence import collect_metrics, compare_sets

FIG = Path("cpp/figures")
RUNS = FIG / "runs"
VERSIONS = ("v4.26", "v0", "v4.0")
MARGIN_SD = 0.5

# The two models are slots 1 and 2 of the validated reference palette (an adjacent pair that
# passes the colour-vision-deficiency checks); everything else is neutral ink.
JAVA = "#257de0"
CPP = "#f47230"
INK = "#191919"
INK_2 = "#666666"
GRID = "#e6e6e6"
BAND = "#efefef"
BLUE_LIGHT, BLUE_DARK = "#84b9f3", "#1b64be"   # ordinal pair from the blue ramp (older, newer)

WIDTH = 15.5 / 2.54   # inches
MINUS = "$-$"
DIFF_LABEL = f"C++ {MINUS} Java (Java SD)"


def style() -> None:
    plt.rcParams.update({
        "font.family": "serif",
        "font.serif": ["cmr10"],
        "mathtext.fontset": "cm",
        "axes.formatter.use_mathtext": True,   # minus signs on ticks come from the maths font
        "font.size": 9,
        "axes.titlesize": 9,
        "axes.labelsize": 9,
        "legend.fontsize": 8,
        "xtick.labelsize": 8,
        "ytick.labelsize": 8,
        "axes.edgecolor": INK_2,
        "axes.labelcolor": INK,
        "axes.linewidth": 0.6,
        "axes.spines.top": False,
        "axes.spines.right": False,
        "axes.grid": True,
        "grid.color": GRID,
        "grid.linewidth": 0.5,
        "axes.axisbelow": True,
        "xtick.color": INK_2,
        "ytick.color": INK_2,
        "xtick.major.width": 0.6,
        "ytick.major.width": 0.6,
        "legend.frameon": False,
        "lines.linewidth": 1.2,
        "savefig.bbox": "tight",
        "savefig.pad_inches": 0.03,
        "pdf.fonttype": 42,
    })


def save(fig, out: Path, name: str) -> None:
    path = out / f"{name}.pdf"
    fig.savefig(path)
    plt.close(fig)
    print(f"wrote {path}")


def load_json(path: Path):
    return json.loads(path.read_text(encoding="utf-8"))


def signed(x: float) -> str:
    """+0.12 or $-$0.12 (cmr10 has no minus sign)."""
    return f"{MINUS}{abs(x):.2f}" if x < 0 else f"+{x:.2f}"


def plain_number(x: float, _pos=None) -> str:
    return f"{x:,.0f}" if x >= 1 else f"{x:g}"


def difference_text(result: dict) -> str:
    return (f"$\\Delta$ = {signed(result['diff_in_sd'])} SD\n"
            f"90% CI [{signed(result['ci_low_in_sd'])}, {signed(result['ci_high_in_sd'])}]")


def legend_below(fig, handles, labels, ncol: int, y: float = 0.0) -> None:
    fig.legend(handles, labels, loc="upper center", ncol=ncol, bbox_to_anchor=(0.5, y),
               handlelength=1.8, columnspacing=1.6)


# --------------------------------------------------------------------------------------------
# Reading runs
# --------------------------------------------------------------------------------------------

def read_columns(directory: Path, columns: list[str]) -> dict[str, np.ndarray]:
    """Column -> array (runs x months) from every Output-run1.csv under directory."""
    files = sorted(directory.rglob("Output-run1.csv"))
    header = [h.strip() for h in files[0].read_text().split("\n", 1)[0].split(";")]
    index = [header.index(c) for c in columns]
    stacked = np.stack([np.genfromtxt(f, delimiter=";", skip_header=1, usecols=index) for f in files])
    return {c: stacked[:, :, i] for i, c in enumerate(columns)}


def read_per_run(path: Path) -> dict[str, dict[str, np.ndarray]]:
    """side -> metric -> values, from a per-run.csv written by the comparison tools."""
    with path.open(encoding="utf-8") as f:
        rows = list(csv.DictReader(f))
    sides: dict[str, dict[str, list[float]]] = {}
    for row in rows:
        side = sides.setdefault(row["side"], {})
        for key, value in row.items():
            if key not in ("side", "run"):
                side.setdefault(key, []).append(float(value))
    return {s: {k: np.array(v) for k, v in m.items()} for s, m in sides.items()}


def histogram_pair(ax, java: np.ndarray, cpp: np.ndarray, bins: int = 22) -> None:
    edges = np.histogram_bin_edges(np.concatenate([java, cpp]), bins=bins)
    for values, colour, name in ((java, JAVA, "Java"), (cpp, CPP, "C++")):
        ax.hist(values, bins=edges, color=colour, alpha=0.2, lw=0)
        ax.hist(values, bins=edges, color=colour, histtype="step", lw=1.1, label=name)
    ax.set_yticks([])
    ax.spines["left"].set_visible(False)
    ax.grid(False)


def model_handles():
    return [Patch(facecolor=JAVA + "33", edgecolor=JAVA, lw=1.1),
            Patch(facecolor=CPP + "33", edgecolor=CPP, lw=1.1)], ["Java", "C++"]


# --------------------------------------------------------------------------------------------
# Figures
# --------------------------------------------------------------------------------------------

TRAJECTORY_COLUMNS = [("Sale HPI", "House price index", 1.0),
                      ("Sale nSales", "House sales per month", 1.0),
                      ("nRenting", "Renting households", 1.0),
                      ("creditStock", "Mortgage credit stock (billion)", 1e-9)]


def fig_trajectories(out: Path) -> None:
    columns = [c for c, _, _ in TRAJECTORY_COLUMNS]
    sides = {"Java": read_columns(RUNS / "level3/v4.26/java", columns),
             "C++": read_columns(RUNS / "level3/v4.26/cpp", columns)}
    n_runs = len(sides["Java"][columns[0]])
    months = np.arange(sides["Java"][columns[0]].shape[1])
    fig, axes = plt.subplots(2, 2, figsize=(WIDTH, 0.6 * WIDTH), sharex=True)
    for ax, (column, label, scale) in zip(axes.flat, TRAJECTORY_COLUMNS):
        ax.axvspan(0, 200, color=BAND, lw=0)
        top, bottom = -np.inf, np.inf
        for name, colour in (("Java", JAVA), ("C++", CPP)):
            x = sides[name][column] * scale
            lo, med, hi = np.percentile(x, [5, 50, 95], axis=0)
            ax.fill_between(months, lo, hi, color=colour, alpha=0.16, lw=0)
            ax.plot(months, med, color=colour, lw=1.1)
            ax.plot(months, x[0], color=colour, lw=0.35, alpha=0.55)  # one seed
            top = max(top, float(np.max(hi[1:])), float(np.max(x[0][1:])))
            bottom = min(bottom, float(np.min(lo[1:])), float(np.min(x[0][1:])))
        pad = 0.06 * (top - bottom)
        ax.set_ylim(bottom - pad, top + pad)   # month 0 (the initial state) can sit far outside
        ax.set_title(label, loc="left")
        ax.set_xlim(0, months[-1])
        ax.yaxis.set_major_formatter(FuncFormatter(
            lambda v, _p: f"{v:,.0f}" if float(v).is_integer() or abs(v) >= 10 else f"{v:,.1f}"))
    for ax in axes[1]:
        ax.set_xlabel("Month")
    handles = [Patch(facecolor=JAVA, alpha=0.3, lw=0), Patch(facecolor=CPP, alpha=0.3, lw=0),
               plt.Line2D([], [], color=INK_2, lw=1.1), plt.Line2D([], [], color=INK_2, lw=0.35),
               Patch(facecolor=BAND, lw=0)]
    labels = ["Java", "C++", f"median of {n_runs} seeds, band 5th to 95th percentile",
              "one seed", "burn-in"]
    legend_below(fig, handles, labels, ncol=5, y=0.02)
    fig.tight_layout(rect=(0, 0.04, 1, 1))
    save(fig, out, "trajectories")


DISTRIBUTION_METRICS = [("Sale HPI [mean]", "House price index, mean"),
                        ("Sale nSales [mean]", "Sales per month, mean"),
                        ("nRenting [mean]", "Renting households, mean"),
                        ("nBTL [sd]", "Landlords, time SD")]


def fig_distributions(out: Path) -> None:
    per_run = read_per_run(FIG / "level3/v4.26/per-run.csv")
    results = {r["metric"]: r for r in load_json(FIG / "level3/v4.26/result.json")}
    fig, axes = plt.subplots(1, 4, figsize=(WIDTH, 0.29 * WIDTH))
    for ax, (metric, label) in zip(axes, DISTRIBUTION_METRICS):
        histogram_pair(ax, per_run["reference"][metric], per_run["candidate"][metric])
        ax.set_title(label, loc="left", fontsize=8)
        ax.text(0.0, 0.99, difference_text(results[metric]), transform=ax.transAxes, va="top",
                fontsize=7, color=INK_2)
        ax.set_ylim(top=ax.get_ylim()[1] * 1.5)
        ax.tick_params(axis="x", labelsize=7)
        ax.xaxis.set_major_formatter(FuncFormatter(lambda v, _p: f"{v:g}"))
    handles, labels = model_handles()
    legend_below(fig, handles, labels, ncol=2, y=0.04)
    fig.tight_layout(rect=(0, 0.08, 1, 1))
    save(fig, out, "distributions")


def ci_strip(ax, results: list[dict]) -> None:
    """Every metric's difference (dot) and 90% CI (bar), sorted, against the margin band."""
    rows = sorted((r for r in results if r["diff_in_sd"] is not None), key=lambda r: r["diff_in_sd"])
    x = np.arange(len(rows))
    ax.axhspan(-MARGIN_SD, MARGIN_SD, color=BAND, lw=0)
    ax.axhline(0, color=INK_2, lw=0.5)
    for m in (-MARGIN_SD, MARGIN_SD):
        ax.axhline(m, color=INK_2, lw=0.6, ls=(0, (3, 2)))
    ax.vlines(x, [r["ci_low_in_sd"] for r in rows], [r["ci_high_in_sd"] for r in rows], color=INK_2, lw=0.6)
    ax.plot(x, [r["diff_in_sd"] for r in rows], "o", ms=2.2, color=INK, mew=0)
    ax.set_xlim(-1, len(rows))
    ax.set_ylim(-0.72, 0.72)
    ax.set_yticks([-0.5, 0, 0.5])
    ax.set_xticks([])
    ax.grid(axis="x", visible=False)


def fig_level3(out: Path) -> None:
    fig, axes = plt.subplots(3, 1, figsize=(WIDTH, 0.6 * WIDTH), sharey=True)
    for ax, version in zip(axes, VERSIONS):
        results = load_json(FIG / f"level3/{version}/result.json")
        ci_strip(ax, results)
        passed = sum(r["status"] == "EQUIVALENT" for r in results)
        ax.set_title(f"{version}: {passed} of {len(results)} metrics equivalent", loc="left")
    axes[0].text(1.0, 0.86, "margin $\\pm$0.5 SD", transform=axes[0].transAxes, ha="right",
                 va="bottom", fontsize=7, color=INK_2)
    axes[-1].set_xlabel("Metric (time mean or time SD of an output column over months 200 to 2000), "
                        "sorted by difference")
    fig.supylabel(DIFF_LABEL, fontsize=9)
    fig.tight_layout()
    save(fig, out, "level3")


def level3_self_check_v0() -> list[dict]:
    """Level 3 on Java seeds 1-200 against Java seeds 201-400 (v0), computed once and cached."""
    cache = FIG / "report" / "data" / "level3-v0-java-vs-java.json"
    if cache.exists():
        return load_json(cache)
    _, ref = collect_metrics(RUNS / "level3/v0/java", "Output-run*.csv", 200, 2000, ("mean", "sd"))
    _, cand = collect_metrics(RUNS / "dashboard-kpis/v0/java", "Output-run*.csv", 200, 2000, ("mean", "sd"))
    results = [vars(r) for r in compare_sets(ref, cand, 0.05, MARGIN_SD)]
    cache.parent.mkdir(parents=True, exist_ok=True)
    cache.write_text(json.dumps(results, indent=1), encoding="utf-8")
    return results


def fig_calibration(out: Path) -> None:
    panels = [("Level 3 (time means and SDs)", level3_self_check_v0(), load_json(FIG / "level3/v0/result.json")),
              ("Level 3b (trajectory features)", load_json(FIG / "level3b/self-check/v0-java.json"),
               load_json(FIG / "level3b/v0/result.json"))]
    fig, axes = plt.subplots(1, 2, figsize=(WIDTH, 0.33 * WIDTH))
    bins = np.linspace(-0.45, 0.45, 25)
    grid = np.linspace(-0.45, 0.45, 300)
    sigma = np.sqrt(2 / 200)
    for ax, (title, java_java, java_cpp) in zip(axes, panels):
        for results, colour, y in ((java_java, JAVA, 0.95), (java_cpp, CPP, 0.84)):
            d = np.array([r["diff_in_sd"] for r in results if r["diff_in_sd"] is not None])
            ax.hist(d, bins=bins, density=True, color=colour, alpha=0.18, lw=0)
            ax.hist(d, bins=bins, density=True, histtype="step", color=colour, lw=1.1)
            ax.text(0.99, y, f"SD {np.std(d):.3f}", color=INK, transform=ax.transAxes, ha="right",
                    va="top", fontsize=7)
            ax.plot([0.78], [y - 0.035], "s", color=colour, ms=4, transform=ax.transAxes, clip_on=False)
        ax.plot(grid, np.exp(-0.5 * (grid / sigma) ** 2) / (sigma * np.sqrt(2 * np.pi)),
                color=INK_2, lw=0.8, ls=(0, (3, 2)))
        ax.set_title(f"{title}, {len(java_cpp)} metrics", loc="left", fontsize=8)
        ax.set_xlabel("Difference between the two sets (reference SD)")
        ax.set_yticks([])
        ax.spines["left"].set_visible(False)
        ax.grid(False)
    handles = [Patch(facecolor=JAVA + "2e", edgecolor=JAVA), Patch(facecolor=CPP + "2e", edgecolor=CPP),
               plt.Line2D([], [], color=INK_2, lw=0.8, ls=(0, (3, 2)))]
    labels = ["Java seeds 1 to 200 vs Java 201 to 400", "Java 1 to 200 vs C++ 1001 to 1200",
              "pure sampling noise (normal, SD 0.1)"]
    legend_below(fig, handles, labels, ncol=3, y=0.04)
    fig.tight_layout(rect=(0, 0.07, 1, 1))
    save(fig, out, "calibration")


def fig_knife_edge(out: Path) -> None:
    metric = "nBTLOwnerOccupier [mean]"
    panels = [("Before the fix", "level3/v4.26-before-tolerance"), ("After the fix", "level3/v4.26")]
    fig, axes = plt.subplots(1, 2, figsize=(WIDTH, 0.3 * WIDTH))
    for ax, (title, folder) in zip(axes, panels):
        per_run = read_per_run(FIG / folder / "per-run.csv")
        result = {r["metric"]: r for r in load_json(FIG / folder / "result.json")}[metric]
        histogram_pair(ax, per_run["reference"][metric], per_run["candidate"][metric])
        ax.set_title(f"{title}: {result['status'].lower()}", loc="left")
        ax.text(1.0, 0.99, difference_text(result), transform=ax.transAxes, ha="right", va="top",
                fontsize=7, color=INK_2)
        ax.set_ylim(top=ax.get_ylim()[1] * 1.35)
        ax.set_xlabel("Buy-to-let owner-occupiers, mean per run")
    handles, labels = model_handles()
    legend_below(fig, handles, labels, ncol=2, y=0.03)
    fig.tight_layout(rect=(0, 0.07, 1, 1))
    save(fig, out, "knife_edge")


TRANSIENT_BLOCKS = [("T 0-1", "0"), ("T 1-5", "1-4"), ("T 5-10", "5-9"), ("T 10-20", "10-19"),
                    ("T 20-40", "20-39"), ("T 40-70", "40-69"), ("T 70-100", "70-99"),
                    ("T 100-150", "100-149"), ("T 150-200", "150-199")]


def two_lines(label: str) -> str:
    """'100-149' -> '100-\n149', so block labels fit under narrow heatmap cells."""
    return label.replace("-", "-\n", 1) if "-" in label else label
DYNAMICS = [("acf1", "ACF\nlag 1"), ("acf12", "ACF\nlag 12"),
            ("share >120m", "share\n$>$120"), ("share <12m", "share\n$<$12")]


def level3b_folders(spec: str) -> dict[str, tuple[str, int]]:
    folders = {}
    for item in spec.split(","):
        version, rest = item.split("=")
        folder, n = rest.rsplit(":", 1)
        folders[version] = (folder, int(n))
    return folders


def fig_level3b(out: Path, folders: dict[str, tuple[str, int]]) -> None:
    features = TRANSIENT_BLOCKS + DYNAMICS
    worst = np.zeros((len(VERSIONS), len(features)))
    counts = []
    for i, v in enumerate(VERSIONS):
        results = load_json(FIG / folders[v][0] / "result.json")
        counts.append((sum(r["status"] == "EQUIVALENT" for r in results), len(results)))
        for j, (feature, _) in enumerate(features):
            worst[i, j] = max(abs(b) for r in results if r["metric"].endswith(f"[{feature}]")
                              for b in (r["ci_low_in_sd"], r["ci_high_in_sd"]) if b is not None)
    fig, ax = plt.subplots(figsize=(WIDTH, 0.3 * WIDTH))
    cmap = LinearSegmentedColormap.from_list("blue", ["#ffffff", BLUE_LIGHT, BLUE_DARK])
    image = ax.imshow(worst, cmap=cmap, vmin=0, vmax=0.6, aspect="auto")
    for i in range(worst.shape[0]):
        for j in range(worst.shape[1]):
            over = worst[i, j] >= MARGIN_SD
            ax.text(j, i, f"{worst[i, j]:.2f}" + ("*" if over else ""), ha="center", va="center",
                    fontsize=7, color="white" if worst[i, j] > 0.4 else INK)
    ax.set_yticks(range(len(VERSIONS)),
                  [f"{v}, $n$ = {folders[v][1]}: {e}/{t}" for v, (e, t) in zip(VERSIONS, counts)], fontsize=8)
    ax.set_xticks(range(len(features)), [two_lines(label) for _, label in TRANSIENT_BLOCKS]
                  + [label for _, label in DYNAMICS], fontsize=6.5)
    ax.tick_params(length=0)
    ax.axvline(len(TRANSIENT_BLOCKS) - 0.5, color="white", lw=3)
    ax.text(0.0, 1.05, "Transient: block means over months", transform=ax.transAxes, fontsize=8)
    ax.text(1.0, 1.05, "Dynamics, months 200 to 1999", transform=ax.transAxes, ha="right", fontsize=8)
    ax.grid(False)
    for s in ax.spines.values():
        s.set_visible(False)
    bar = fig.colorbar(image, ax=ax, fraction=0.03, pad=0.015)
    bar.ax.tick_params(labelsize=7)
    bar.ax.axhline(MARGIN_SD, color=INK, lw=0.8)
    bar.set_label("largest $|$90% CI bound$|$ (Java SD)", fontsize=7)
    fig.tight_layout()
    save(fig, out, "level3b")


def fig_consumption(out: Path, folders: dict[str, tuple[str, int]]) -> None:
    fig, axes = plt.subplots(1, 3, figsize=(WIDTH, 0.33 * WIDTH), sharey=True)
    for ax, v in zip(axes, VERSIONS):
        by_metric = {r["metric"]: r for r in load_json(FIG / folders[v][0] / "result.json")}
        rows = [by_metric[f"nonHousingConsumption [{f}]"] for f, _ in TRANSIENT_BLOCKS]
        x = np.arange(len(rows))
        ax.axhspan(-MARGIN_SD, MARGIN_SD, color=BAND, lw=0)
        ax.axhline(0, color=INK_2, lw=0.5)
        ax.vlines(x, [r["ci_low_in_sd"] for r in rows], [r["ci_high_in_sd"] for r in rows], color=CPP, lw=1.0)
        ax.plot(x, [r["diff_in_sd"] for r in rows], "o", color=CPP, ms=3.5, mew=0)
        ax.set_ylim(-0.6, 0.6)
        ax.set_xticks(x, [label for _, label in TRANSIENT_BLOCKS], fontsize=6.5, rotation=50, ha="right",
                      rotation_mode="anchor")
        ax.set_title(f"{v} ($n$ = {folders[v][1]})", loc="left")
        ax.grid(axis="x", visible=False)
    axes[0].set_ylabel(DIFF_LABEL)
    fig.supxlabel("Block of months in the burn-in (non-housing consumption, block mean; bar: 90% CI)",
                  fontsize=8, y=0.02)
    fig.tight_layout()
    save(fig, out, "consumption")


EXPERIMENT_TITLES = {"ftb-ltv-0.75": "FTB LTV limit 0.75", "lti-soft-3.5": "LTI soft limit 3.5",
                     "base-rate+1pp": "Base rate +1 pp", "btl-probability-x2": "BTL probability $\\times$2"}


def fig_level5(out: Path) -> None:
    results = load_json(FIG / "level5/v4.26/result.json")
    values = [abs(r[k] / r["baseline_sd_java"]) for r in results for k in ("effect_java", "effect_cpp")]
    lim = 1.5 * max(values)
    fig, axes = plt.subplots(1, 4, figsize=(WIDTH, 0.31 * WIDTH), sharex=True, sharey=True)
    ticks = [-10, -1, 0, 1, 10]
    tick_labels = [f"{MINUS}10", f"{MINUS}1", "0", "1", "10"]
    for ax, (experiment, title) in zip(axes, EXPERIMENT_TITLES.items()):
        rows = [r for r in results if r["experiment"] == experiment]
        x = np.array([r["effect_java"] / r["baseline_sd_java"] for r in rows])
        y = np.array([r["effect_cpp"] / r["baseline_sd_java"] for r in rows])
        ax.plot([-lim, lim], [-lim, lim], color=INK_2, lw=0.6, ls=(0, (3, 2)))
        ax.plot(x, y, "o", color=CPP, ms=3.6, mew=0.5, mec="white")
        ax.set_xscale("symlog", linthresh=1)
        ax.set_yscale("symlog", linthresh=1)
        ax.set_xlim(-lim, lim)
        ax.set_ylim(-lim, lim)
        ax.set_xticks(ticks, tick_labels)
        ax.set_yticks(ticks, tick_labels)
        ax.minorticks_off()
        passed = sum(r["status"] == "EQUIVALENT" for r in rows)
        ax.set_title(f"{title}\n{passed}/{len(rows)} equivalent", loc="left", fontsize=8)
    axes[0].set_ylabel("C++ effect (baseline SD)")
    fig.supxlabel("Java effect (in Java baseline SD, symmetric log scale); dashed line: C++ = Java",
                  fontsize=8, y=0.02)
    fig.tight_layout()
    save(fig, out, "level5")


# Phase 9 and phase 10 timings, from VERIFICATION.md (Phase 10): Apple M4, v4.26, 10,000
# households, 8 runs of 2,000 months, medians of 3.
PARALLEL_TIMINGS = {"1 thread": (77.7, 52.1), "8 threads": (26.9, 20.5), "8 processes": (23.4, 17.4)}


def fig_performance(out: Path) -> None:
    with (FIG / "benchmark/results.csv").open(encoding="utf-8") as f:
        rows = list(csv.DictReader(f))
    fig, axes = plt.subplots(1, 3, figsize=(WIDTH, 0.33 * WIDTH))
    for model, colour, name in (("java", JAVA, "Java"), ("cpp", CPP, "C++")):
        sizes = sorted({int(r["households"]) for r in rows if r["model"] == model})
        for ax, key in ((axes[0], "wall_s"), (axes[1], "peak_mb")):
            means = [np.mean([float(r[key]) for r in rows
                              if r["model"] == model and int(r["households"]) == s]) for s in sizes]
            ax.plot(sizes, means, "o-", color=colour, ms=3.5, lw=1.2, label=name)
    for ax, title in ((axes[0], "Time for one run (s)"), (axes[1], "Peak memory (MB)")):
        ax.set_xscale("log")
        ax.set_yscale("log")
        ax.set_xlabel("Households (phase 7 build)")
        ax.set_title(title, loc="left")
        ax.xaxis.set_major_formatter(FuncFormatter(plain_number))
        ax.yaxis.set_major_formatter(FuncFormatter(plain_number))
        ax.yaxis.set_minor_formatter(FuncFormatter(lambda v, _p: ""))
        ax.tick_params(axis="x", labelsize=7)
    axes[0].legend(loc="upper left")
    axes[1].set_yticks([40, 100, 200, 400])
    axes[1].set_yticks([], minor=True)

    ax = axes[2]
    labels = list(PARALLEL_TIMINGS)
    x = np.arange(len(labels))
    w = 0.38
    for k, (phase, colour) in enumerate((("phase 9", BLUE_LIGHT), ("phase 10", BLUE_DARK))):
        values = [PARALLEL_TIMINGS[label][k] for label in labels]
        bars = ax.bar(x + (k - 0.5) * (w + 0.03), values, w, color=colour, label=phase)
        for b, v in zip(bars, values):
            ax.text(b.get_x() + b.get_width() / 2, v + 1.5, f"{v:.0f}", ha="center", fontsize=6.5, color=INK)
    ax.set_xticks(x, labels, fontsize=7)
    ax.set_ylim(0, 90)
    ax.set_title("C++, 8 runs of 10,000 households (s)", loc="left", fontsize=8)
    ax.grid(axis="x", visible=False)
    ax.legend(loc="upper right")
    fig.tight_layout()
    save(fig, out, "performance")


# --------------------------------------------------------------------------------------------

def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--out", type=Path, default=FIG / "report")
    parser.add_argument("--only", help="comma-separated figure names (default: all)")
    parser.add_argument("--level3b", default="v4.26=level3b/v4.26-n400:400,v0=level3b/v0-n400:400,v4.0=level3b/v4.0-n400:400",
                        help="result folder (under cpp/figures) and n per version, for level3b and consumption")
    args = parser.parse_args()

    style()
    args.out.mkdir(parents=True, exist_ok=True)
    folders = level3b_folders(args.level3b)
    figures = {
        "trajectories": lambda: fig_trajectories(args.out),
        "distributions": lambda: fig_distributions(args.out),
        "level3": lambda: fig_level3(args.out),
        "calibration": lambda: fig_calibration(args.out),
        "knife_edge": lambda: fig_knife_edge(args.out),
        "level3b": lambda: fig_level3b(args.out, folders),
        "consumption": lambda: fig_consumption(args.out, folders),
        "level5": lambda: fig_level5(args.out),
        "performance": lambda: fig_performance(args.out),
    }
    for name in (args.only.split(",") if args.only else figures):
        figures[name]()


if __name__ == "__main__":
    main()
