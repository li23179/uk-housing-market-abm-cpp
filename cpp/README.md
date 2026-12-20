# C++ port of the housing model

A C++20 port of the Java model in [`src/main/java`](../src/main/java). The port aims for the same
model behaviour as Java, checked statistically, not for the same numbers bit for bit: it uses
standard C++ (`std::mt19937_64` and the `<random>` distributions, `<cmath>`) and Boost.Math (for
inverse CDFs, which `<random>` lacks) rather than re-implementing Java's libraries. How it is
verified, level by level and phase by phase, is in [VERIFICATION.md](VERIFICATION.md).
What the Java model takes in, does and writes out, and how the port is validated against it
statistically, are summarised under [The Java model](#the-java-model) and
[Validating the port](#validating-the-port) below.

**Status: Phase 7 (main loop), in progress.** Done so far: command line, Config, utilities, random
numbers and distributions, the input data loaders, the house, payment agreement and market record
objects, the agents (households and their behaviour, the bank, the central bank, the government,
the construction sector and demographics), the sale and rental markets, the statistics
collectors and output files (the same files as Java's, byte for byte), and the main loop: the
executable runs simulations, with the same options and output files as the Java model. Whole-run
comparison with Java (VERIFICATION.md, Level 3): 122 of 122 metrics equivalent for v4.26; v0 and
v4.0 to follow.

```bash
./build/release/housing-model -configFile <config.properties> -outputFolder <folder> -dev
python3 -m scripts.python.cpp_port.run_seeds --model cpp --seeds 1-20 --out tmp/cpp-runs   # from the repository root
```

## Requirements

- CMake 3.25 or newer
- A C++20 compiler: Apple clang 15+, GCC 12+ or Clang 15+
- Internet access on the first configure (CMake downloads Boost.Math 1.93.0 and Catch2 v3.16.1, each
  checked by SHA-256)

## Build and test

Run from this `cpp/` folder:

```bash
cmake --preset release            # configure (once)
cmake --build --preset release    # build
ctest --preset release            # run the tests
./build/release/housing-model -help
```

Every test is labelled with the porting phase it belongs to (`phase1` to `phase7`), and with its
area (`cli`, `config`, `data`, `agents`, `java-reference` and others):

```bash
ctest --preset release -L phase4                        # only phase 4's tests
ctest --preset release -L java-reference                # only the comparisons with Java
ctest --preset release --print-labels                   # list the labels
tests/run_by_phase.sh --preset release                  # every phase, with a heading per phase
./build/release/tests/housing_tests "[phase3]" -s       # the same with Catch2, printing every check
./build/release/tests/housing_tests --list-tests "[phase2]"
```

| Preset | What it is for |
|---|---|
| `release` | Optimised build, the one to run and benchmark |
| `debug` | Debug build, for stepping through with a debugger |
| `ubsan` | Debug build with UndefinedBehaviorSanitizer |
| `asan` | Debug build with AddressSanitizer + UndefinedBehaviorSanitizer (Linux only, see below) |
| `tsan` | Debug build with ThreadSanitizer (Linux only, see below) |
| `ci` | Release build with warnings treated as errors, as CI uses |

Each preset builds into its own folder, `build/<preset>/`.

**macOS note:** with Apple clang 17 on macOS 26, AddressSanitizer and ThreadSanitizer binaries hang or
crash before `main` runs, even for an empty program. The `asan` and `tsan` presets therefore refuse to
configure with Apple clang (override with `-DHOUSING_ALLOW_APPLE_ASAN_TSAN=ON`). They run on Linux in
the [C++ CI workflow](../.github/workflows/cpp-ci.yml).

## Rules

- **Random numbers come straight from the standard library**: a `std::mt19937_64` per run with
  the standard `<random>` distributions, used directly (no wrapper). The same seed reproduces a
  run on the same platform, but not across platforms: the distributions' algorithms differ
  between libc++ (macOS) and libstdc++ (Linux). Compare results across machines statistically, not by seed.
- **CDFs and inverse CDFs come from Boost.Math** (`boost::math::quantile`, `boost::math::cdf`),
  not hand-written code.
- **One generator per simulation run**, never shared between threads.
- **Random decisions take their draws as arguments** in a pure form (`HouseholdBehaviour`'s
  methods with `u`/`z` parameters, yes/no decisions as a probability), with a convenience form
  that draws from the run's generator. The pure form is what the Java comparison checks.
- **No global state**: what Java keeps in static fields (`Model.config`, `Model.bank`, the market
  statistics, the data tables, the house, household and record id counters) is an object owned
  by a run, which hands its agents an `Environment` of references to it.
- **Never use `-ffast-math`**: it breaks the NaN and infinity handling the model relies on.
- **Config files are read strictly**: a bad, missing or unknown parameter stops loading with a
  message listing every problem, where Java prints a warning and runs on with a default.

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
    housing/           model objects (House, payment agreements, market records) and agents
                       (Household, HouseholdBehaviour, Bank, CentralBank, Government,
                       Construction, Demographics), the sale and rental markets
                       (housing_market.hpp); environment.hpp holds what a run shares with
                       its agents; market_interfaces.hpp what agents and markets need from
                       each other and from the collectors
    collectors/        statistics collectors (HousingMarketStats, RentalMarketStats,
                       HouseholdStats, CreditSupply, CoreIndicators) and the output files
                       (Recorder, TransactionRecorder, MicroDataRecorder), with Java's number
                       format (output_format.hpp)
    model/             the main loop (housing.Model): one run's world (Simulation), its
                       monthly step, and the runs of a config (runModel)
    utilities/         BinnedData, Pdf, PriorityQueue2D, CSV and number parsing
  tests/
    cli/ config/ data/ housing/ collectors/ model/ utilities/   tests, mirroring src/
    random/            how the std and Boost.Math distributions are called
    support/           reading the Java reference dumps; goodness-of-fit statistics; a test
                       environment for the agents (recording or real markets, fixed market
                       statistics); the scripted clearing draws the market and collector
                       reference tests replay
    fixtures/java-reference.tar.xz   Java reference dumps (deterministic parts only)
    fixtures/java_help.txt           `housing.Model -help` output captured from Java
```

Phase 8 lets the dashboard and the scripts run the C++ model instead of the Java one.

## The Java model

An agent-based model of the UK housing market: thousands of households, one bank, a central bank
and a construction sector, simulated month by month. Prices, lending and transactions are not
imposed; they emerge from households bidding and selling on a sale market and a rental market.

### Inputs

1. **Command line**: `-configFile <path>` (default `src/main/resources/config.properties`),
   `-outputFolder <path>` (default `Results/<timestamp>/`), `-dev`, `-help`.
2. **`config.properties`**: about 150 parameters. The main ones, with their v4.26 values:

   | Parameter | v4.26 | Meaning |
   |---|---|---|
   | `SEED` | 1 | random seed; run *k* uses `SEED + k − 1` |
   | `N_STEPS` | 2000 | months simulated |
   | `N_SIMS` | 1 | runs per launch |
   | `TARGET_POPULATION` | 10000 | number of households |
   | `TIME_TO_START_RECORDING_TRANSACTIONS` | 1000 | month from which single transactions are logged |

   The rest set behaviour and policy: consumption, price setting, buy-to-let (BTL) decisions, the
   bank's interest rates and LTV/LTI limits, taxes and construction.
3. **Data files** in `input-data-versions/<version>/`, estimated from UK surveys:

   | File | What it gives |
   |---|---|
   | `Age15-FRS-*.csv` | age distribution of households |
   | `AgeGrossIncomeJointDist.csv` | income given age |
   | `GrossIncomeNetWealthJointDist.csv` | wealth given income |
   | `BTLProbabilityPerIncomePercentileBin-*.csv` | chance of becoming a BTL investor, by income |
   | `InitialSaleMarkUpDist.csv`, `InitialRentMarkUpDist.csv` | initial asking-price mark-ups |
   | `TaxRates.csv`, `NationalInsuranceRates.csv` | tax and national insurance bands |

### How a run works

See `Model.java`. At the start of a run the markets, bank and statistics are reset, and every
house quality band gets a reference price. Then, each month, in this order:

1. **Demographics**: new households are born, some die; a dead household's houses are inherited
   or sold.
2. **Construction** builds new houses and offers them for sale.
3. **Each household** receives income and pays tax, consumes, pays its mortgage or rent, and
   decides whether to buy, sell, rent or let. Buyers bid up to what the bank will lend; BTL
   investors decide on expected returns. Decisions become bids and offers on the markets.
4. **The sale market clears**: each bid is matched with the best-quality house it can afford
   (`PriorityQueue2D`); houses with several bidders are bid up.
5. **The rental market clears** the same way.
6. **Statistics are recorded.**
7. **The bank** adjusts its mortgage rate to its lending; **the central bank** step is
   currently empty.

The model starts from an artificial state, so roughly the first 200 months are burn-in and are
left out of any analysis.

### Outputs

Written to the output folder:

| File | Content | When |
|---|---|---|
| `Output-run<k>.csv` | **Main output**: one row per month, about 80 columns (below) | always |
| `coreIndicator-*.csv` | Bank of England core indicators: LTV, LTI, credit growth, house price growth, price to income, rental yield, ... | always |
| `QualityBandPrice-run<k>.csv` | average price per quality band | always |
| `SaleTransactions-run<k>.csv`, `RentalTransactions-run<k>.csv` | every single transaction | from `TIME_TO_START_RECORDING_TRANSACTIONS`, if enabled |
| `HouseholdID-run<k>.csv`, `BankBalance-run<k>.csv`, `HousingWealth-run<k>.csv`, ... | household micro data | if enabled |

`Output-run<k>.csv` columns cover: household counts (homeless, renting, owner-occupiers, BTL,
bankrupt); housing stock and empty houses; the sale market (HPI, annual growth, average bid, offer
and sale prices, months on market, numbers of buyers, sellers and sales, first-time buyers); the
same for the rental market; credit (new mortgages by type, credit stock, interest rate); and
household cash flows and wealth. It is the file the whole-model validation uses.

## Validating the port

The port uses a different random number generator, so a C++ run never reproduces a Java run
number for number. One run is one random outcome; the model defines a *distribution* of outcomes.
The question is therefore whether C++ runs and Java runs come from the same distribution
(*distributional equivalence*, Axtell et al. 1996). The full framework is in
[VERIFICATION.md](VERIFICATION.md); the method in short:

1. **Check every deterministic part exactly first.** Config, data tables, histograms and the
   priority queue are compared value by value with Java dumps, and the samplers' parameters with
   goodness-of-fit tests (KS, chi-square). Whole-model statistics only see bugs larger than
   run-to-run noise; these checks catch the small ones.
2. **Generate independent samples.** Run Java and C++ *n* times each (plan: n = 200) with
   different seeds. **A run is one observation**: months within a run are not independent. Fix
   *n* before looking at results and never drop runs.
3. **Reduce each run to a few numbers.** For every column of `Output-run.csv`, over months
   200–2000 (after burn-in), take the run's **time mean** (level) and **time standard deviation**
   (volatility). Each such summary is a *metric* with one value per run.
4. **Test for equivalence, not difference.** A non-significant t-test proves nothing, since too
   few runs would let a wrong model "pass". TOST (two one-sided tests) reverses the burden of
   proof:
   - null hypothesis: the means differ by at least a margin δ;
   - pass: reject it at α = 0.05, i.e. the 90% confidence interval of the difference lies inside
     ±δ;
   - margin δ = 0.5 × the Java runs' standard deviation, fixed in advance.

   Each metric is **EQUIVALENT** (TOST passes), **DIFFERENT** (a Welch t-test finds a difference
   after Holm correction) or **INCONCLUSIVE** (neither). "Equivalent on every metric" needs every
   TOST to pass; as an intersection-union test its false-pass rate stays at most α however many
   metrics there are. With n = 200 a truly equal metric passes almost always; with n = 30 only
   about 25% of the time.

   ```bash
   python3 -m scripts.python.cpp_port.stat_equivalence <java_runs_dir> <cpp_runs_dir>
   ```
5. **Calibrate with a Java-vs-Java self-check.** Java seeds 1–100 against seeds 101–200 gave
   119 of 122 metrics EQUIVALENT, 3 INCONCLUSIVE and 0 DIFFERENT. So any DIFFERENT for the C++ is
   a real problem, while a few INCONCLUSIVE are expected noise.
6. **Go beyond means** (planned): compare whole distributions of the per-run values (two-sample
   KS or Anderson–Darling), dynamics (autocorrelation at 1, 12 and 24 months), relationships
   between variables (e.g. the correlation of credit growth with house price growth), and policy
   responses: change a policy parameter, such as the LTV limit, in both models and check the
   effect has the same direction and similar size (*relational alignment*).

**Pitfalls**: treating months as samples (inflates *n*), including burn-in months, choosing *n*
or δ after seeing results, reading "no significant difference" as equivalence, and running too
few runs (everything INCONCLUSIVE).

The whole-model comparison (steps 2–6) needs the complete C++ model, so it starts after Phase 7
(main loop). Until then each phase passes the checks of step 1.
