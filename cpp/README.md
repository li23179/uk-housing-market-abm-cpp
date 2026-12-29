# C++ port of the housing model

A C++20 port of the Java model in [`src/main/java`](../src/main/java). It takes the same options,
reads the same configs and writes the same files as Java. It aims for the same model behaviour,
checked statistically, not for the same numbers bit for bit (it uses a different random number
generator).

**Status.** Phases 0–9 are done. Over 200 runs per side, 122 of 122 output metrics are equivalent
to Java's for each of v4.26, v0 and v4.0. Four policy experiments move the 15 core indicators by
equivalent amounts in both models, and all 432 dashboard KPIs are equivalent. The dashboard can run
it in place of Java, and `-threads N` runs a launch's simulations in parallel. Phase 10
(optimisation) is in progress: single runs are now about 1.5× faster than at phase 9, with
byte-identical output.

| Document | What it covers |
|---|---|
| this README | building, running, testing and comparing with Java |
| [ARCHITECTURE.md](ARCHITECTURE.md) | how a run works, the code's layers, and how each verification gate is passed |
| [OUTPUTS.md](OUTPUTS.md) | every output file and column, and how each indicator is computed |
| [VERIFICATION.md](VERIFICATION.md) | the full verification method and every result |
| [figures/README.md](figures/README.md) | the committed results and plots, and how to regenerate them |

- [Quick start](#quick-start)
- [Requirements](#requirements)
- [Build](#build)
- [Run the model](#run-the-model)
- [Test](#test)
- [Compare with Java](#compare-with-java)
- [Code layout](#code-layout)
- [Rules for changing the code](#rules-for-changing-the-code)

## Quick start

From the repository root:

```bash
cmake -S cpp --preset release && cmake --build cpp/build/release      # build
cpp/build/release/housing-model -configFile src/main/resources/config.properties -outputFolder tmp/my-run -dev
ctest --test-dir cpp/build/release                                      # test
```

## Requirements

- CMake 3.25 or newer
- A C++20 compiler: Apple clang 15+, GCC 12+ or Clang 15+
- Internet access on the first configure: CMake downloads Boost.Math 1.93.0 and Catch2 v3.16.1,
  each checked by SHA-256
- To compare with Java: Python 3, JDK 25 (`JAVA_HOME`) and, for the plots, matplotlib

## Build

From this `cpp/` folder:

```bash
cmake --preset release            # configure (once)
cmake --build --preset release    # build: writes build/release/housing-model
```

Rebuild after every change: neither the tests nor the scripts build anything themselves.

| Preset | What it is for |
|---|---|
| `release` | optimised, with link-time optimisation; the one to run and benchmark |
| `debug` | for stepping through with a debugger |
| `ci` | release with warnings as errors, as CI uses |
| `ubsan` | debug with UndefinedBehaviorSanitizer |
| `asan` | debug with AddressSanitizer and UBSan (Linux only) |
| `tsan` | debug with ThreadSanitizer (Linux only) |

Each preset builds into `build/<preset>/`. Link-time optimisation can be turned off with
`-DHOUSING_LTO=OFF`. On macOS 26 with Apple clang 17, ASan and TSan binaries hang before `main`,
so those presets refuse to configure there (override with `-DHOUSING_ALLOW_APPLE_ASAN_TSAN=ON`);
they run on Linux in the [C++ CI workflow](../.github/workflows/cpp-ci.yml).

## Run the model

From the **repository root**, because configs name their data files relative to it:

```bash
cpp/build/release/housing-model -configFile src/main/resources/config.properties -outputFolder tmp/my-run -dev
```

| Option | Meaning |
|---|---|
| `-configFile <path>` | the parameters (default `src/main/resources/config.properties`) |
| `-outputFolder <path>` | where the results go (default `Results/<timestamp>/`) |
| `-dev` | write into an existing folder without asking or erasing it (without it, an existing folder triggers a prompt to erase it, as in Java) |
| `-threads <n>` | run up to *n* of the `N_SIMS` runs at once (default 1; C++ only); the output is the same for any *n* |
| `-help` | list the options |

A run of 2,000 months with 10,000 households takes about 9 s. Progress is printed every 100
months, and the computing time at the end. The exit code is 0 on success, 1 on a bad option, a
bad config or an error.

**Model versions.** Each version's config is in `input-data-versions/<version>/config.properties`.
Its data paths point to `src/main/resources/`, so run it through `run_seeds` (below), which
rewrites them to the version's own folder.

**Main settings** in the config:

| Parameter | Default | Meaning |
|---|---|---|
| `SEED` | 1 | random seed; run *k* uses `SEED + k − 1` |
| `N_STEPS` | 2000 | months simulated |
| `N_SIMS` | 1 | runs per launch |
| `TARGET_POPULATION` | 10000 | number of households |
| `TIME_TO_START_RECORDING_TRANSACTIONS` | 1000 | first month whose transactions are written |
| `record…` | | which optional files to write |

The config is read strictly: a bad, missing or unknown parameter stops the run with a list of
every problem. For a quick try, copy the config and lower `N_STEPS` and `TARGET_POPULATION`.

**Output.** The main file is `Output-run<k>.csv`, one row per month with 61 statistics. Core
indicators, prices by quality band, transactions, bid-up counts and household micro data are
optional. [OUTPUTS.md](OUTPUTS.md) describes every file and column. The first ~200 months are
burn-in (the model starts from an artificial state); leave them out of any analysis.

## Test

From this `cpp/` folder, after building:

```bash
ctest --preset release                        # every test (about a minute)
tests/run_by_phase.sh --preset release        # the same, phase by phase, with a heading per phase
```

Every test carries a label for its porting phase and its area (`cli`, `config`, `data`, `agents`,
`java-reference`, `model`, `layers`, …):

```bash
ctest --preset release -L phase7                       # one phase
ctest --preset release -L java-reference               # only the comparisons with Java's dumps
ctest --preset release --print-labels                  # list the labels
./build/release/tests/housing_tests "[phase4]" -s      # Catch2 directly, printing every check
```

| Phase | What its tests check |
|---|---|
| 1 | the command line, the executable's options, and that no file includes a higher layer (`source_layers_respected`) |
| 2 | Config, utilities, random numbers and distributions |
| 3 | the input data and the simple model objects |
| 4 | the agents |
| 5 | the sale and rental markets |
| 6 | the statistics collectors and output files, byte for byte against Java |
| 7 | the main loop: repeatability, run isolation, a consistent world every month, the executable end to end |
| 9 | runs on several threads: the same output at any thread count, errors, the `-threads` option |

The `ci` and `ubsan` presets run the same tests (`cmake --preset ci && cmake --build --preset ci &&
ctest --preset ci`).

Three more checks run from the repository root:

| Command | What it checks |
|---|---|
| `python3 -m scripts.python.cpp_port.java_reference_fixture` | regenerates the Java dumps the tests compare with (`tests/fixtures/java-reference.tar.xz`) after a change to the Java model; `--check` only checks they are up to date |
| `python3 -m scripts.python.cpp_port.smoke_all_versions` | the model loads and runs on all 54 input-data versions (12 months each, about 2 s; `--steps 2000` for full runs) |
| `python3 -m scripts.python.cpp_port.same_output --reference <old housing-model> --work tmp/same-output` | two builds write byte-identical files (v0, v4.0, v4.26 × 4 seeds, every output on). Use it for any change meant not to alter results: if it passes, the statistical results still apply |

## Compare with Java

A C++ run never reproduces a Java run number for number, so many runs of each are compared
statistically (Level 3 of [VERIFICATION.md](VERIFICATION.md)). From the repository root, with
JDK 25:

```bash
export JAVA_HOME=$(ls -d ~/Library/Java/JavaVirtualMachines/*/Contents/Home | head -1)

# 1. 200 runs of each model, with different seeds
python3 -m scripts.python.cpp_port.run_seeds --model cpp  --seeds 1001-1200 --out cpp/figures/runs/level3/v4.26/cpp
python3 -m scripts.python.cpp_port.run_seeds --model java --seeds 1-200     --out cpp/figures/runs/level3/v4.26/java

# 2. The equivalence test: Java first (the reference), C++ second
python3 -m scripts.python.cpp_port.stat_equivalence cpp/figures/runs/level3/v4.26/java cpp/figures/runs/level3/v4.26/cpp
```

- `run_seeds` runs one seed per CPU core but one (`--workers` to change), skips seeds already
  finished, and takes `--version` (default `v4.26`), `--steps` and `--set KEY=VALUE`.
- `stat_equivalence` reduces each run to the mean and SD of every output column over months
  200–2000 (122 metrics) and calls each EQUIVALENT, DIFFERENT or INCONCLUSIVE against a ±0.5 SD
  margin, ending with a count such as `122 metrics: 122 EQUIVALENT, 0 INCONCLUSIVE, 0 DIFFERENT`.
  `--verbose` lists every metric; `--json <file>` saves the numbers.

**Plots** need matplotlib. Homebrew's Python does not allow installing into it, so set up a local
environment once (`.venv` is not committed):

```bash
python3 -m venv .venv && .venv/bin/pip install matplotlib numpy

# Forest plot: each metric's difference with its CI against the margin
python3 -m scripts.python.cpp_port.stat_equivalence cpp/figures/runs/level3/v4.26/java cpp/figures/runs/level3/v4.26/cpp \
    --json cpp/figures/level3/v4.26/result.json
.venv/bin/python -m scripts.python.cpp_port.plot_equivalence cpp/figures/level3/v4.26/result.json --title "v4.26"

# Histograms of the per-run values, Java against C++ (all metrics, or one with --columns)
.venv/bin/python -m scripts.python.cpp_port.plot_distributions cpp/figures/runs/level3/v4.26/java cpp/figures/runs/level3/v4.26/cpp \
    --columns nBTLOwnerOccupier --out cpp/figures/level3/v4.26/nBTLOwnerOccupier --title "v4.26"
```

Runs go in `cpp/figures/runs/` (ignored by git); reports and plots in `cpp/figures/`, listed in
[figures/README.md](figures/README.md). `cpp/figures/regenerate.sh` rebuilds them all from the
runs. Policy experiments (Level 5) use `relational_alignment.py`, and the dashboard KPIs
`dashboard_kpi_equivalence.py`; both are described in VERIFICATION.md.

## Code layout

Each folder of `src/` is a layer, built as its own library, that may use only the layers below
it. The test `source_layers_respected` enforces this. [ARCHITECTURE.md](ARCHITECTURE.md) explains
the layers and how a run works.

```
cpp/
  CMakeLists.txt, CMakePresets.json   build definition and presets
  src/
    main.cpp            entry point: same options and exit codes as Java's housing.Model
    utilities/          BinnedData, Pdf, PriorityQueue2D, CSV and number parsing
    cli/                command-line parsing
    config/             Config (every model parameter) and the .properties reader
    data/               input data: demographics, income, wealth, tax bands, reference prices
    housing/
      contracts/        House, payment agreements (mortgages, tenancies), a household's payments
      markets/          the sale and rental markets, their records, the interfaces agents use
      agents/           Household, HouseholdBehaviour, Bank, CentralBank, Government,
                        Construction, Demographics, and the Environment they share
    collectors/         statistics and output files, in Java's number format
    model/              the main loop: one run's world (Simulation) and the runs of a launch
  tests/                Catch2 tests mirroring src/, plus random/ (distributions), support/
                        (test helpers), fixtures/ (Java dumps), check_layers.cmake, run_by_phase.sh
  figures/              committed results and plots
```

The comparison scripts are in [`scripts/python/cpp_port/`](../scripts/python/cpp_port/).

## Rules for changing the code

- **Random numbers come straight from the standard library**: one `std::mt19937_64` per run,
  never shared between threads, with the `<random>` distributions. CDFs and inverse CDFs come
  from Boost.Math, not hand-written code. The same seed reproduces a run on the same platform but
  not across platforms (libc++ and libstdc++ differ), so compare across machines statistically.
- **Random decisions take their draws as arguments** in a pure form (`HouseholdBehaviour`'s
  methods with `u`/`z` parameters), with a convenience form that draws them. The pure form is
  what the Java comparison checks.
- **No global state**: what Java keeps in static fields belongs to a run, which hands its agents
  an `Environment` of references.
- **Respect the layers**: include only headers of the same or a lower layer. A new folder must be
  added to `tests/check_layers.cmake`.
- **Keep Java's quirks** that the comments mark as kept: they make results match.
- **Changes meant not to alter results** (refactoring, optimisation) must pass `same_output.py`
  against the previous build. Changes that alter results need Level 3 and Level 5 again.
- **Never use `-ffast-math`**: it breaks the NaN and infinity handling the model relies on.
