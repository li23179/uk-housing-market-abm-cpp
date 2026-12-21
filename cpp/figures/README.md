# Figures and results of the C++ port

Plots, reports and summary data behind [VERIFICATION.md](../VERIFICATION.md) and
[ARCHITECTURE.md](../ARCHITECTURE.md). Everything here is committed and small (about 13 MB); the
raw model runs it is made from are in `runs/`, which git ignores (about 4.7 GB).

## Contents

| Folder | What | Result |
|---|---|---|
| [level3/v4.26](level3/v4.26), [level3/v0](level3/v0), [level3/v4.0](level3/v4.0) | Level 3: 200 Java runs (seeds 1–200) against 200 C++ runs (seeds 1001–1200), every output column | 122 of 122 EQUIVALENT each |
| [level3/v4.26-before-tolerance](level3/v4.26-before-tolerance) | Level 3 before the desired-balance tolerance was added to both models: the investor-gate knife-edge | 119 EQUIVALENT, 2 DIFFERENT, 1 INCONCLUSIVE; `result-no-fma.txt` is the C++ build without floating-point contraction |
| [level5/v4.26](level5/v4.26) | Level 5: four policy experiments × 15 core indicators, effects paired by seed | 60 of 60 EQUIVALENT, no opposite sign |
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

# Benchmark (run alone: it times the models, so nothing else should use the CPU)
python3 -m scripts.python.cpp_port.benchmark_population run --out cpp/figures/benchmark --runs-dir cpp/figures/runs/benchmark
```

Then rebuild every report, table and plot here from them (about 4 minutes):

```sh
cpp/figures/regenerate.sh
```

The `v4.26-before-tolerance` runs were made on 2026-12-19 with the phase 7 code before the
tolerance change (it was committed with the change, in `41d379f`), so the current code cannot
reproduce them; they are kept as the record of the knife-edge.
