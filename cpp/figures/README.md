# Figures and results of the C++ port

Plots, reports and summary data behind [VERIFICATION.md](../VERIFICATION.md) and
[ARCHITECTURE.md](../ARCHITECTURE.md). Everything here is committed and small (about 16 MB); the
raw model runs it is made from are in `runs/`, which git ignores (about 5.1 GB).

## Contents

| Folder | What | Result |
|---|---|---|
| [level3/v4.26](level3/v4.26), [level3/v0](level3/v0), [level3/v4.0](level3/v4.0) | Level 3: 200 Java runs (seeds 1–200) against 200 C++ runs (seeds 1001–1200), every output column | 122 of 122 EQUIVALENT each |
| [level3/v4.26-before-tolerance](level3/v4.26-before-tolerance) | Level 3 before the desired-balance tolerance was added to both models: the investor-gate knife-edge | 119 EQUIVALENT, 2 DIFFERENT, 1 INCONCLUSIVE; `result-no-fma.txt` is the C++ build without floating-point contraction |
| [level3b](level3b) | Level 3b: trajectory features (burn-in block means, autocorrelation, spectral shares) of every output column; `self-check/` Java against Java and C++ against C++ (v0); `<version>/` at 200 runs per side, `<version>-n400/` at 400 (Java 1–400, C++ 1001–1400). Per-run values are not kept (4 MB each): `--per-run-csv` recomputes them | n = 400: 789 of 789 EQUIVALENT each (n = 200: 788 of 789 each) |
| [report](report) | Figures for the MSc report (vector PDF) and where each goes: [report/README.md](report/README.md) | |
| [level5/v4.26](level5/v4.26) | Level 5: four policy experiments × 15 core indicators, effects paired by seed | 60 of 60 EQUIVALENT, no opposite sign |
| [dashboard-kpis/v4.26](dashboard-kpis/v4.26), [dashboard-kpis/v0](dashboard-kpis/v0), [dashboard-kpis/v4.0](dashboard-kpis/v4.0) | Phase 8: the dashboard's 432 KPIs (mean, CV, range, trend of 27 indicators in 4 windows) on the Level 3 runs, CVs as ln(CV); v0 with 200 more seeds per side. `linear-cv/` is the first run, before CVs were logged | 432 of 432 EQUIVALENT each (first run: 431, 428, 430) |
| [benchmark](benchmark) | Run time and peak memory against number of households, Java and C++, 3 seeds each | C++ 1.2–1.6× faster up to 20,000 households, level at 50,000 |

Files in each comparison folder:

- `result.txt`: the report printed by the comparison tool.
- `result.json`: every comparison with its statistics (input to the plots).
- `per-run.csv` (Level 3): one row per run, its time mean and SD of every output column over months
  200–2000.
- `per-seed.csv` (Level 5): one row per experiment, model, seed and indicator, with the baseline
  value, the experiment value and the effect.
- `equivalence.png`: each difference with its 90% CI against the equivalence margin.
- `distributions-mean.png`, `distributions-sd.png` (Level 3): the Java and C++ distributions of
  every metric across runs.
- `effects.png` (Level 5): the Java effect against the C++ effect for every experiment and
  indicator.
- `equivalence.png` (phase 8): a grid of indicators by window and statistic, each cell shaded by
  how far its 90% CI reaches towards the margin. The per-run KPIs are not kept (12 MB): pass
  `--per-run-csv` to `dashboard_kpi_equivalence.py` to recompute them from the runs.

## Reproducing

The raw runs come from these commands (each takes about 25 minutes per version for Level 3 and
2 hours for Level 5 on 10 cores); see [README.md](../README.md#compare-with-java) for the
requirements:

```sh
# Level 3, for each version (v4.26, v0, v4.0)
python3 -m scripts.python.cpp_port.run_seeds --model java --seeds 1-200     --version v4.26 --out cpp/figures/runs/level3/v4.26/java
python3 -m scripts.python.cpp_port.run_seeds --model cpp  --seeds 1001-1200 --version v4.26 --out cpp/figures/runs/level3/v4.26/cpp

# Level 5
python3 -m scripts.python.cpp_port.relational_alignment run --out cpp/figures/runs/level5/v4.26

# Level 3b: 200 more seeds per side for v4.26 and v4.0 (v0 uses the Phase 8 runs), and 400 more C++ v0 seeds for the self-check
python3 -m scripts.python.cpp_port.run_seeds --model java --seeds 201-400   --version v4.26 --out cpp/figures/runs/level3b/v4.26/java
python3 -m scripts.python.cpp_port.run_seeds --model cpp  --seeds 1201-1400 --version v4.26 --out cpp/figures/runs/level3b/v4.26/cpp
python3 -m scripts.python.cpp_port.run_seeds --model java --seeds 201-400   --version v4.0  --out cpp/figures/runs/level3b/v4.0/java
python3 -m scripts.python.cpp_port.run_seeds --model cpp  --seeds 1201-1400 --version v4.0  --out cpp/figures/runs/level3b/v4.0/cpp
python3 -m scripts.python.cpp_port.run_seeds --model cpp  --seeds 1401-1800 --version v0    --out cpp/figures/runs/level3b/v0/cpp

# Phase 8: 200 more v0 seeds per side, for the dashboard KPIs (the rest reuses the Level 3 runs)
python3 -m scripts.python.cpp_port.run_seeds --model java --seeds 201-400   --version v0 --out cpp/figures/runs/dashboard-kpis/v0/java
python3 -m scripts.python.cpp_port.run_seeds --model cpp  --seeds 1201-1400 --version v0 --out cpp/figures/runs/dashboard-kpis/v0/cpp

# Benchmark (run alone: it times the models, so nothing else should use the CPU)
python3 -m scripts.python.cpp_port.benchmark_population run --out cpp/figures/benchmark --runs-dir cpp/figures/runs/benchmark
```

Then rebuild every report, table and plot here from them (about 7 minutes):

```sh
cpp/figures/regenerate.sh
```

The `v4.26-before-tolerance` runs were made on 2026-12-19 with the phase 7 code before the
tolerance change (it was committed with the change, in `41d379f`), so the current code cannot
reproduce them; they are kept as the record of the knife-edge.
