# C++ port of the housing model

A C++20 port of the Java model in [`src/main/java`](../src/main/java). It aims for the same model
behaviour as Java, checked statistically, not for the same numbers bit for bit. How the code
works and how it passes each verification gate is summarised in [ARCHITECTURE.md](ARCHITECTURE.md);
the full method and results are in [VERIFICATION.md](VERIFICATION.md).

**Status:** phases 1 to 9 are done: the executable runs whole simulations with the same options
and output files as the Java model. Compared with Java over 200 runs per side, 122 of 122 output
metrics are equivalent for each of v4.26, v0 and v4.0, and four policy experiments move the 15
core indicators by equivalent amounts in both models (Level 5). The dashboard can run it in place
of Java (`DASHBOARD_MODEL_BACKEND=cpp`, see [the dashboard README](../dashboard/README.md)), and
all 432 KPIs it shows are equivalent on both models. Several runs of a launch can run at once
(`-threads N`), with the same output as one after the other. Next: phase 10, optimisation.

- [Requirements](#requirements)
- [Build](#build)
- [Run the model](#run-the-model)
- [Run the tests](#run-the-tests)
- [Compare with Java](#compare-with-java)
- [How the model works](#how-the-model-works)
- [Rules](#rules) and [Layout](#layout)

## Requirements

- CMake 3.25 or newer
- A C++20 compiler: Apple clang 15+, GCC 12+ or Clang 15+
- Internet access on the first configure (CMake downloads Boost.Math 1.93.0 and Catch2 v3.16.1,
  each checked by SHA-256)
- For comparing with Java: Python 3, JDK 25 (`JAVA_HOME`), and matplotlib for the plots (see
  [Compare with Java](#compare-with-java))

## Build

From this `cpp/` folder:

```bash
cmake --preset release            # configure (once)
cmake --build --preset release    # build: writes build/release/housing-model
```

Rebuild after every change to the code: neither the tests nor the scripts below build anything
themselves.

| Preset | What it is for |
|---|---|
| `release` | Optimised build, the one to run and benchmark |
| `debug` | Debug build, for stepping through with a debugger |
| `ci` | Release build with warnings treated as errors, as CI uses |
| `ubsan` | Debug build with UndefinedBehaviorSanitizer |
| `asan` | Debug build with AddressSanitizer + UndefinedBehaviorSanitizer (Linux only) |
| `tsan` | Debug build with ThreadSanitizer (Linux only) |

Each preset builds into its own folder, `build/<preset>/`. On macOS 26 with Apple clang 17,
AddressSanitizer and ThreadSanitizer binaries hang before `main` runs, so the `asan` and `tsan`
presets refuse to configure there (override with `-DHOUSING_ALLOW_APPLE_ASAN_TSAN=ON`); they run on
Linux in the [C++ CI workflow](../.github/workflows/cpp-ci.yml).

## Run the model

From the **repository root**, because the configs give their data files relative to it:

```bash
cpp/build/release/housing-model -configFile src/main/resources/config.properties -outputFolder tmp/my-run -dev
```

| Option | Meaning |
|---|---|
| `-configFile <path>` | the parameters (default `src/main/resources/config.properties`); each version's config is in `input-data-versions/<version>/config.properties` |
| `-outputFolder <path>` | where the results go (default `Results/<timestamp>/`) |
| `-dev` | write into an existing output folder without asking and without erasing it (files of the same name are overwritten). Without it, an existing folder triggers a prompt to erase its content, as in Java |
| `-help` | list the options |
| `-threads <n>` | run up to *n* of the `N_SIMS` runs at once, each on its own thread (default 1; C++ only). The output files are the same for any *n* |

A 2000-month run with 10,000 households takes about 25 s. Progress is printed every 100 months
("Simulation: 1, time: 100"), and the computing time at the end. The exit code is 0 on success and
1 on a bad option, a bad config or an error.

The main settings in the config:

| Parameter | Default | Meaning |
|---|---|---|
| `SEED` | 1 | random seed; run *k* uses `SEED + k − 1` |
| `N_STEPS` | 2000 | months simulated |
| `N_SIMS` | 1 | runs per launch |
| `TARGET_POPULATION` | 10000 | number of households |
| `TIME_TO_START_RECORDING_TRANSACTIONS` | 1000 | month from which single transactions are logged |
| `record...` | | which optional files to write (transactions, micro data, ...) |

For a quick try, copy the config and lower `N_STEPS` and `TARGET_POPULATION`. The config is read
strictly: a bad, missing or unknown parameter stops the run with a list of every problem.

**Output**, in the output folder (with a copy of the config):

| File | Content | When |
|---|---|---|
| `Output-run<k>.csv` | **main output**: one row per month, about 60 columns: household counts, housing stock, sale and rental market prices and volumes, credit, cash flows and wealth | always |
| `coreIndicator-*.csv` | Bank of England core indicators: LTV, LTI, credit growth, house price growth, price to income, rental yield, ... | if `recordCoreIndicators` |
| `QualityBandPrice-run<k>.csv` | average price per quality band | if enabled |
| `SaleTransactions-run<k>.csv`, `RentalTransactions-run<k>.csv` | every transaction | from `TIME_TO_START_RECORDING_TRANSACTIONS`, if enabled |
| `HouseholdID-run<k>.csv`, `BankBalance-run<k>.csv`, ... | household micro data | if enabled |

The first ~200 months are burn-in (the model starts from an artificial state) and are left out
of any analysis.

## Run the tests

From this `cpp/` folder, after building:

```bash
ctest --preset release                       # every test (about a minute)
tests/run_by_phase.sh --preset release       # every test, phase by phase, with a heading per phase
```

Every test carries the porting phase it belongs to (`phase1` to `phase7`, and `phase9`) and its area (`cli`,
`config`, `data`, `agents`, `java-reference`, `model`, ...):

```bash
ctest --preset release -L phase7                       # only phase 7: the main loop
ctest --preset release -L java-reference               # only the comparisons with Java's dumps
ctest --preset release --print-labels                  # list the labels
./build/release/tests/housing_tests "[phase4]"         # the same with Catch2 directly
./build/release/tests/housing_tests "[phase4]" -s      # ... printing every passing check
./build/release/tests/housing_tests --list-tests "[phase2]"
```

The `ci` and `ubsan` presets run the same tests: `cmake --preset ci && cmake --build --preset ci
&& ctest --preset ci`.

What the phases test:

| Phase | Tests |
|---|---|
| 1 | the command line and the executable's options |
| 2 | Config, utilities, random numbers and distributions |
| 3 | the input data and the simple model objects |
| 4 | the agents: households, bank, central bank, government, construction, demographics |
| 5 | the sale and rental markets |
| 6 | the statistics collectors and output files (byte for byte against Java) |
| 7 | the main loop: repeatability, run isolation, a consistent world every month, the executable end to end |
| 9 | runs on several threads: the same output at any thread count, core indicator lines in run order, errors, the `-threads` option |

The tests compare the deterministic parts exactly with dumps from the Java model, kept in
`tests/fixtures/java-reference.tar.xz`. After changing the Java model, regenerate them from the
repository root with `python3 -m scripts.python.cpp_port.java_reference_fixture` (`--check` only
checks they are up to date).

To check that the C++ model loads and runs on every input-data version (54 of them, 12 months
each, about 2 seconds), from the repository root: `python3 -m scripts.python.cpp_port.smoke_all_versions`
(`--steps 2000` for full-length runs). It checks that each version runs, not that its results are right.

## Compare with Java

The C++ uses a different random number generator, so a C++ run never reproduces a Java run number
for number. Instead, many runs of each are compared statistically (Level 3 of
[VERIFICATION.md](VERIFICATION.md)). From the repository root, with JDK 25:

```bash
export JAVA_HOME=$(ls -d ~/Library/Java/JavaVirtualMachines/*/Contents/Home | head -1)

# 1. 200 runs of each model, with different seeds (about 11 and 14 minutes)
python3 -m scripts.python.cpp_port.run_seeds --model cpp  --seeds 1001-1200 --out cpp/figures/runs/level3/v4.26/cpp
python3 -m scripts.python.cpp_port.run_seeds --model java --seeds 1-200     --out cpp/figures/runs/level3/v4.26/java

# 2. The equivalence test: Java first (the reference), C++ second
python3 -m scripts.python.cpp_port.stat_equivalence cpp/figures/runs/level3/v4.26/java cpp/figures/runs/level3/v4.26/cpp
```

- `run_seeds` runs several seeds at once (one per CPU core but one; `--workers` to change),
  skips seeds already finished, and takes `--version v0` (default `v4.26`), `--steps` and
  `--set KEY=VALUE`.
- `stat_equivalence` reduces each run to the mean and the SD of every output column over months
  200–2000 (122 metrics) and calls each EQUIVALENT, DIFFERENT or INCONCLUSIVE, with a ±0.5 SD
  margin. It ends with a count, e.g. `122 metrics: 122 EQUIVALENT, 0 INCONCLUSIVE, 0 DIFFERENT`;
  `--verbose` lists every metric, `--json <file>` saves the numbers.

**Plots** need matplotlib. Homebrew's Python does not allow installing into it, so set up a local
environment once (`.venv` is not committed):

```bash
python3 -m venv .venv && .venv/bin/pip install matplotlib numpy
```

```bash
# Forest plot: every metric's difference with its CI against the margin, with p-values
python3 -m scripts.python.cpp_port.stat_equivalence cpp/figures/runs/level3/v4.26/java cpp/figures/runs/level3/v4.26/cpp \
    --json cpp/figures/level3/v4.26/result.json
.venv/bin/python -m scripts.python.cpp_port.plot_equivalence cpp/figures/level3/v4.26/result.json --title "v4.26"

# Histograms of the per-run values, Java against C++ (all metrics, or one with --columns)
.venv/bin/python -m scripts.python.cpp_port.plot_distributions cpp/figures/runs/level3/v4.26/java cpp/figures/runs/level3/v4.26/cpp \
    --columns nBTLOwnerOccupier --out cpp/figures/level3/v4.26/nBTLOwnerOccupier --title "v4.26"
```

Run outputs go in `cpp/figures/runs/` (ignored by git); reports and plots in `cpp/figures/`.
[cpp/figures/README.md](figures/README.md) lists every committed result and plot, and
`cpp/figures/regenerate.sh` rebuilds them all from the runs.

## How the model works

An agent-based model of the UK housing market: thousands of households, one bank, a central bank
and a construction sector, simulated month by month. Prices, lending and transactions are not
imposed; they emerge from households bidding and selling on a sale market and a rental market.
Each month, in this order (`model/model.cpp`, Java's `Model.java`):

1. **Demographics**: households are born and die; a dead household's houses are inherited or sold.
2. **Construction** builds houses and offers them for sale.
3. **Each household** receives income and pays tax, consumes, pays its mortgage or rent, and
   decides whether to buy, sell, rent or let. Buyers bid up to what the bank will lend; BTL
   investors decide on expected returns.
4. **The sale market clears**: each bid gets the best-quality house it can afford; houses with
   several bidders are bid up.
5. **The rental market clears** the same way.
6. **Statistics are recorded.**
7. **The bank** adjusts its mortgage rate to its lending. **The central bank** holds the
   regulator's limits (LTV, LTI, affordability, base rate); its monthly policy step receives the
   core indicators but is empty, as in Java, so the limits stay at their config values.

The input data (age, income and wealth distributions, BTL probabilities, mark-ups, tax bands) are
in `input-data-versions/<version>/`, estimated from UK surveys.

## Rules

- **Random numbers come straight from the standard library**: a `std::mt19937_64` per run with
  the standard `<random>` distributions, used directly. The same seed reproduces a run on the
  same platform, but not across platforms (libc++ and libstdc++ implement the distributions
  differently): compare results across machines statistically, not by seed.
- **CDFs and inverse CDFs come from Boost.Math**, not hand-written code.
- **One generator per simulation run**, never shared between threads.
- **Random decisions take their draws as arguments** in a pure form (`HouseholdBehaviour`'s
  methods with `u`/`z` parameters, yes/no decisions as a probability), with a convenience form
  that draws from the run's generator. The pure form is what the Java comparison checks.
- **No global state**: what Java keeps in static fields is an object owned by a run, which hands
  its agents an `Environment` of references to it.
- **Never use `-ffast-math`**: it breaks the NaN and infinity handling the model relies on.

## Layout

```
cpp/
  CMakeLists.txt       build definition
  CMakePresets.json    the presets above
  src/
    main.cpp           entry point (same options and exit codes as housing.Model)
    cli/               command-line parsing
    config/            Config (all model parameters) and the .properties reader
    data/              input data: demographics, income, wealth, tax bands, reference prices
    housing/           model objects (House, payment agreements, market records), the agents
                       (Household, HouseholdBehaviour, Bank, CentralBank, Government,
                       Construction, Demographics) and the sale and rental markets
    collectors/        statistics collectors and the output files, with Java's number format
    model/             the main loop: one run's world (Simulation), its monthly step, and the
                       runs of a config (runModel)
    utilities/         BinnedData, Pdf, PriorityQueue2D, CSV and number parsing
  tests/
    cli/ config/ data/ housing/ collectors/ model/ utilities/   tests, mirroring src/
    random/            how the std and Boost.Math distributions are called
    support/           helpers: reading the Java dumps, goodness-of-fit statistics, test environments
    fixtures/          Java reference dumps and Java's -help output
    run_by_phase.sh    runs the tests phase by phase
```

The comparison scripts are in [`scripts/python/cpp_port/`](../scripts/python/cpp_port/).
