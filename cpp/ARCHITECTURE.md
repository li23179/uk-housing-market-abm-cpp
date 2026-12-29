# How the C++ model works, and how it is verified

This is a guide to the C++ port of the UK housing market agent-based model: what the code does,
how it is organised, and how it passes each verification gate. [README.md](README.md) explains how
to build and run it; [VERIFICATION.md](VERIFICATION.md) holds the full verification method and
every result. [OUTPUTS.md](OUTPUTS.md) describes every output file and how each indicator
is computed.

---

## 1. What the program does

The model simulates the UK housing market as a population of households, by default 10,000, each
an agent with its own age, income, bank balance, home and (for buy-to-let investors) rental
properties. Prices, rents, lending and the housing stock are not set by equations. They emerge
from what the households decide each month: whether to buy, sell, rent or invest, at what price,
and how much to borrow from a bank constrained by the central bank's limits.

One **run** (a simulation) uses one seed and steps months 0 to `N_STEPS` (2,000 by default). A
launch makes `N_SIMS` runs with seeds `SEED`, `SEED + 1`, and so on. The output is one row per
month of 61 market and household statistics, plus optional files: core indicators, every
transaction, bid-up counts and per-household micro data.

The C++ code is a port of the Java model in `src/main/java`. The Java model remains the reference:
the C++ is correct when its runs cannot be told apart statistically from Java's (section 4).

## 2. Code map

| Folder | Java package | What it holds | Phase |
|---|---|---|---|
| `src/cli` | `housing.Model` (arguments) | command-line options, `-help` text, default output folder | 1 |
| `src/config` | `housing.Config` | the `.properties` reader, every setting, derived parameters | 2 |
| `src/utilities` | `utilities` | CSV reader, binned data, `Pdf` (density with inverse CDF), the 2-D priority queue the markets use | 2 |
| `src/data` | `data` | input data loaders: age distribution, income given age, wealth given income, tax bands, reference prices | 3 |
| `src/housing/contracts` | `housing` | what agents and markets exchange: `House`, the seller interface `IHouseOwner`, payment agreements (mortgages, tenancies) and a household's `HousePayments` | 3 |
| `src/housing/markets` | `housing` | the sale and rental markets, their offer and bid records, and `market_interfaces.hpp`: what agents need from the markets and the statistics | 5 |
| `src/housing/agents` | `housing` | the agents (`Household`, `HouseholdBehaviour`, `Bank`, `CentralBank`, `Government`, `Construction`, `Demographics`) and the `Environment` that hands them the run's shared objects | 4 |
| `src/collectors` | `collectors` | statistics (`HousingMarketStats`, `RentalMarketStats`, `HouseholdStats`, `CreditSupply`, `CoreIndicators`) and output files (`Recorder`, `TransactionRecorder`, `MicroDataRecorder`), with Java's number format | 6 |
| `src/model` | `housing.Model` (main loop) | `ModelData` (inputs read once), `Simulation` (one run's world), `runModel` | 7 |
| `tests/` | `src/test/java` | Catch2 tests, tagged by phase, and the Java reference fixture | all |

Every function in `src/` has a `///` comment in its header (internal helpers in their `.cpp`).

### Layers

Each folder is a layer, built as its own library, and may use only the layers below it:

```
utilities → config → data → housing (contracts, markets, agents) → collectors → model → main
                                                                    cli ────────────────┘
```

| Library | Folders | Links |
|---|---|---|
| `housing_utilities` | `src/utilities` | — |
| `housing_cli` | `src/cli` | — |
| `housing_config` | `src/config` | utilities |
| `housing_data` | `src/data` | config, Boost.Math |
| `housing_world` | `src/housing/{contracts,markets,agents}` | data |
| `housing_collectors` | `src/collectors` | world, threads |
| `housing_model` | `src/model` | collectors |
| `housing_core` | all of the above (what the tests link) | model, cli |

Inside `housing/`, `contracts` includes no other part of `housing/` (one of its functions,
`RentalAgreement::invalidateLandlordRentalIncome`, is defined in `agents/household.cpp`, because
it calls the landlord). Markets and agents call each
other: households bid through `markets/market_interfaces.hpp`, and a market completes each sale or
letting on the buying `Household`. That is why they share one library. Only market `.cpp` files
may include agent headers, so the cycle stays in one place. A small buyer interface, like
`IHouseOwner` for sellers, would remove it.

The test `source_layers_respected` (`tests/check_layers.cmake`, labels `phase1` and `layers`)
reads every file in `src/` and fails if any `#include` goes to a higher layer, or if a market
header includes an agent header. A new folder must be added to the script before it passes.

## 3. How a run works

### Building a run's world

`runModel` reads the input data once (`ModelData`), then for each run builds a `Simulation`: the
run's whole world, constructed in dependency order (see the member list in `model.hpp`). It holds
the run's only random number generator (`std::mt19937_64`, seeded with the run's seed), the
government and central bank, the statistics collectors, the bank, both markets, the construction
sector, the demographics and the run's output files.

Agents reach the world through an `Environment`: references to the config, the input data, the
generator, the bank, both markets and the statistics they read. Java uses static fields of `Model`
for this; passing references instead means two runs share nothing but read-only input data, so
runs are independent and can run on separate threads (phase 9): `-threads N` runs up to N of a
launch's runs at once. The runs share only the read-only input data, the progress stream (behind
a lock) and the core indicator files, which hold a line per run: each run keeps its lines and
`CoreIndicatorFiles` writes them in run order, so the files do not depend on the thread count.

### One month (`Simulation::step`)

1. **Demographics.** Every household ages a month. Each monthly age band is brought towards its
   expected number of households: missing households are born, with a random age inside the band;
   surplus households die, each leaving its houses and savings to a random household.
2. **Construction.** The sector builds enough houses to keep the stock at its target ratio of
   houses per household. Each new house, of random quality, goes to a random household as if
   inherited.
3. **Households.** Each household, in order:
   - receives its income less tax, national insurance, essential consumption and housing
     payments (rent or mortgage);
   - consumes half of whatever its balance exceeds its desired balance (so balances converge on
     the desired balance);
   - manages the houses it owns: cuts the price of unsold houses, decides whether to sell, and
     reprices empty rental properties;
   - makes its housing decision: a household without a home, or at the end of a tenancy, bids on
     the sale market or the rental market (a logistic choice between the cost of renting and of
     owning); an investor who owns a home may bid for an investment property.
4. **Market clearing**, sale market then rental market. In rounds, every bid is matched with the
   best offer it can afford (highest quality, or highest yield for buy-to-let bids). An offer with
   one bid sells at its price. An offer with several bids is bid up by a random number of steps;
   a random bid at or above the new price wins (or the highest bid, at its own price), and the
   losing bids try again in the next round. Rounds continue until no bids or no offers are left.
   Each completed sale moves the household, signs the mortgage with the bank and is reported to
   the statistics.
5. **Statistics and policy.** The collectors record the month (prices, house price index and its
   growth, counts of households by tenure, credit, yields), the bank adjusts its interest rate to
   the change in credit demand, and the central bank's policy step runs (empty, as in Java).
6. **Output.** The `Recorder` writes the month's row (and core indicators if enabled).

### Design decisions that matter for verification

- **Randomness is separated from logic.** Every random decision in `HouseholdBehaviour` has a pure
  form that takes its draws as arguments (`u` uniform, `z` normal) and a form that draws them.
  Market clearing takes its two kinds of draw from a `ClearingDraws` object. This lets tests
  replay Java's exact draws and compare the decisions number for number.
- **Standard C++ for randomness.** `std::mt19937_64` and the `<random>` distributions replace
  commons-math; Boost.Math supplies the quantiles `<random>` lacks. The C++ therefore draws
  different numbers from Java for the same seed, which is why the whole model is compared
  statistically rather than by seed.
- **Ownership is explicit.** The construction sector owns every house, each market owns its
  records, and payment agreements are shared (`std::shared_ptr`) between borrower and bank or
  tenant and landlord. Java leaves all this to its garbage collector.
- **Java's output format.** Numbers are formatted as `java.util.Formatter` does (half-up rounding
  of the shortest decimal), not as `std::format` does, so output files can be compared byte for
  byte.

## 4. How the code passes each verification gate

Replications of agent-based models are judged against three standards (Axtell et al., 1996):
**numerical identity** (the same numbers), **distributional equivalence** (results that cannot be
told apart statistically) and **relational alignment** (the same responses to the same changes).
Bit-for-bit identity with Java would mean re-implementing Java's random number generator,
samplers and maths library, so on 2026-12-17 the port's target was set as: distributional
equivalence for the whole model, and numerical identity for everything that is not random. The
checks are organised into six levels.

| Level | Question | Pass rule | Result |
|---|---|---|---|
| 0 Build hygiene | Free of undefined behaviour and data races? | 0 warnings (as errors), all tests pass under UBSan, ASan and TSan | passes on macOS (Clang); Linux (GCC, ASan, TSan) runs in CI |
| 1 Deterministic parts | Given the same inputs, does each function return what Java returns? | exact for values read from files; 1e-13 to 1e-8 for computed values, set from the largest difference observed | passes, phases 1–6 |
| 2 Random parts | Does each draw come from the right distribution? | KS and chi-square tests below the α = 0.001 critical value | passes, phases 2, 4, 5 |
| 3 Whole model | Are the outputs equivalent in distribution to Java's? | every metric EQUIVALENT by TOST, 200 runs per side | 122 of 122 EQUIVALENT for v4.26, v0 and v4.0 |
| 4 C++ against itself | Does a run depend only on its config and seed? | identical output | passes |
| 5 Relational alignment | Do both models respond the same way to a policy change? | same sign; effect sizes equivalent | 60 of 60 EQUIVALENT, none of opposite sign (v4.26: 4 policy experiments × 15 core indicators) |

### Level 0: build hygiene

Every build treats warnings as errors (`-Wall -Wextra -Wpedantic -Wshadow` and others), and CI
builds on Ubuntu with GCC and on macOS with Clang, and runs the tests under AddressSanitizer and
ThreadSanitizer on Linux. UBSan runs locally. Building with two compilers matters: GCC's
`-Wshadow` caught two constructors whose parameters shadowed members, which Clang accepts.

### Level 1: deterministic parts, number for number against Java

Java programs in `src/test/java` run the real Java code on fixed inputs and write every result to
CSV dumps, packed into `tests/fixtures/java-reference.tar.xz`. The C++ tests replay the same
inputs and compare:

- **Config** (phase 2): every setting and derived parameter of all 54 config versions.
- **Utilities** (phase 2): binned data lookups, `Pdf` densities and inverse CDFs, and 47,761
  priority-queue operations replayed against Java's results.
- **Data** (phase 3): incomes on 401 ages × 20 percentiles, wealth on 801 incomes × 20
  propensities, tax bands, age distributions and reference prices, for versions v0, v4.0 and
  v4.26.
- **Agents** (phase 4): taxes; every field of the bank's mortgage approval for 252 borrowers ×
  home or buy-to-let × 3 prices × 3 down payments; every household decision given its draws. The
  Java dump uses a scripted generator, so each decision is a function of its inputs. For yes/no
  decisions it records the probability itself, found by bisection on the draw.
- **Markets** (phase 5): four scripted scenarios per version (ordinary months, ties everywhere,
  over 1,000 bids on one offer, every bid at the list price), with Java's random draws fed to the
  C++ through `ClearingDraws`. Every transaction, price and queue state must match exactly.
- **Collectors and output** (phase 6): a scripted world of 80 households over 30 months, with
  every collector value compared and all 31 output files compared byte for byte.

**Why tolerances.** Values read from files match exactly. Computed values may differ in the last
bits, because compilers may fuse a multiply and an add into one rounding and maths libraries
differ; each tolerance is the largest difference actually observed, rounded up.

**The tests were tested.** Deliberate bugs were planted to check the tests catch them: 14 of 16 in
the agents (the two missed change nothing observable), 16 of 16 in the markets, 20 of 20 in the
collectors and 7 of 7 in the main loop.

### Level 2: random parts, statistically

The C++ does not hand-write samplers; it calls `<random>` and Boost.Math. The tests check that
each is called with the same meaning as the Java class it replaces, which is where a port goes
wrong silently: the log-normal's parameterisation, the geometric distribution counting failures
before the first success, uniform draws never returning 1.0, tenancy lengths including both ends,
and the market's bid-up and winner draws. Each is a Kolmogorov–Smirnov or chi-square test on
100,000 to 200,000 draws at a fixed seed, so the tests never fail at random.

### Level 3: the whole model against Java (the main gate)

**Method** (`scripts/python/cpp_port/stat_equivalence.py`):

1. Run Java 200 times (seeds 1–200) and C++ 200 times (seeds 1001–1200, disjoint), 2,000 months
   each, on the same config.
2. Reduce each run to two numbers per output column: its time mean and time standard deviation
   over months 200–2000 (after burn-in). That gives 122 metrics (61 columns × 2), each with 200
   values per side.
3. For each metric, with Java as the reference, d = mean(C++) − mean(Java), and
   s = Java's standard deviation across runs. The equivalence margin is ±0.5 s, fixed before
   looking at results.
4. **TOST** (two one-sided Welch t-tests, Welch–Satterthwaite degrees of freedom) tests
   H₀: d ≤ −margin and H₀: d ≥ +margin. Their larger p-value is p_TOST. If p_TOST < 0.05, the
   metric is **EQUIVALENT**. This is the same as the 90% confidence interval of d lying inside
   ±margin.
5. A two-sided Welch t-test gives p for "d ≠ 0". After Holm correction over all 122 metrics, a
   metric with adjusted p < 0.05 is **DIFFERENT** (even if within the margin). A metric that is
   neither is **INCONCLUSIVE**.

Welch's test is used because it does not assume equal variances in the two models. "Every metric
EQUIVALENT" is an intersection–union test, so it needs no multiple-comparison correction: the
chance of wrongly declaring the models equivalent is at most 5% however many metrics are compared.
With 200 runs per side and a true difference of zero, each metric passes with probability close to
100%, against about 94% with 100 runs, which is why 200 was chosen.

**The test was calibrated first.** Java against Java (seeds 1–100 against 101–200) gave 119
EQUIVALENT, 3 INCONCLUSIVE and 0 DIFFERENT, so the method does not flag a model as different from
itself.

**First comparison: 119 EQUIVALENT, 1 INCONCLUSIVE, 2 DIFFERENT** (v4.26). The two DIFFERENT
metrics were the number of investors who own only their home (+0.57 Java SDs) and the average
rental bid (−0.36 SDs). Every step on an investor's path was compared line by line with Java and
no porting error was found. The cause was a knife-edge in the model itself:

- consumption moves a household's balance B halfway to its desired balance D each month, so B
  converges onto D to the last bits of a double;
- an investor buys a property only if `B < D` is false, so about a third of these comparisons
  were decided by rounding, in Java and C++ alike;
- nudging the comparison by one part in 10¹² moved the key metric by 10 to 22 Java SDs, so the
  0.57 SD gap was the size expected from two languages rounding the same arithmetic differently.

The fix, agreed with the model's owner, treats a balance within one part in 10⁹ of the target as
reached (`B < D(1 − 10⁻⁹)`), in **both** models. It changes Java's own results (old against new
Java: 107 of 122 DIFFERENT), so all comparisons were rerun with the new Java.

**Result after the fix: 122 of 122 EQUIVALENT** for v4.26, and also for the older
parameterisations v0 and v4.0. The largest remaining differences are 0.24 to 0.31 Java SDs, inside
the 0.5 SD margin with their whole 90% intervals.

### Level 4: C++ against itself

- **Repeatability:** the same config and seed twice gives identical files (2,000 households,
  1,010 months, every output on).
- **Run isolation:** three runs in one process equal three separate runs with the same seeds,
  file for file, both inside the test program and as separate processes.
- **A consistent world:** for 400 months, checked after every month, every house has an owner and
  is among its owner's houses, residents live where they pay rent or a mortgage, and the markets'
  records match the houses on them.

The same check was used for the code tidy of 2026-12-21: two runs of 1,100 months with every
output on gave the same 48 files, byte for byte, before and after.

- **Any number of threads:** 4 runs at 1, 2, 4 and 7 threads give the same files, in the test
  program and through the executable; at full scale, 8 runs of v4.26 at 1, 2, 4 and 8 threads give
  the same 48 files. ThreadSanitizer reports no race. Six planted bugs (lines out of run order, a
  shared generator, a swallowed error, an unlocked progress stream, a missing run, files named by
  thread) are all caught.

Results are not compared across platforms by seed: macOS and Linux standard libraries implement
the `<random>` distributions differently, so the same seed gives different (but equally valid)
runs. Across platforms, Level 3 applies.

### Level 5: relational alignment

Level 3 shows the models agree at fixed parameters; Level 5 shows they respond the same way to a
policy change, by applying the Level 3 test to effects (changed minus baseline, paired by seed)
instead of levels. Four experiments on v4.26 (first-time-buyer LTV limit 0.75, LTI soft limit
3.5, base rate +1 point, BTL probability ×2), 200 seeds per model, 15 core indicators each: 60
of 60 EQUIVALENT and no effect of opposite sign
(`scripts/python/cpp_port/relational_alignment.py`).

### Phase 8: the dashboard on the C++ model

The dashboard starts model runs through a `ModelLauncher` (`dashboard/server/lib/modelLauncher.ts`).
Because the C++ executable takes the same arguments and writes the same files as the Java model,
the switch is one more launcher: `createCppModelLauncher` builds the release preset with CMake on
its first run (as the Maven launcher compiles Java) and runs the binary with the Java arguments.
`DASHBOARD_MODEL_BACKEND=cpp` selects it for local manual and sensitivity runs; Java stays the
default. The gate compares the numbers the dashboard shows, computed by its own code, on the
Level 3 runs: 432 KPIs per version, all EQUIVALENT for v4.26, v0 and v4.0, with CVs compared on
a log scale (`scripts/python/cpp_port/dashboard_kpi_equivalence.py`; VERIFICATION.md, Phase 8).

## 5. Status

| Phase | Gate | Status |
|---|---|---|
| 1 Skeleton | `-help` identical to Java | passed |
| 2 Config, random numbers, utilities | Level 1 and Level 2 | passed |
| 3 Data and simple objects | Level 1 | passed |
| 4 Agents | Level 1 and Level 2 | passed |
| 5 Markets | Level 1 | passed |
| 6 Collectors and output | Level 1, files byte for byte | passed |
| 7 Main loop | Level 3, Level 4, Level 5 | passed |
| 8 Backend switch | dashboard (local mode) on the C++ model; its KPIs EQUIVALENT | passed |
| 9 Parallel seeds | Level 4 with 1, 2 and N threads; TSan clean | passed |
| 10 Optimisation | output byte-identical to phase 9 (`same_output.py`), so Levels 3 and 5 carry over; otherwise Levels 3 and 5 again | passed |

Before any optimisation the C++ model is 1.2 to 1.6 times faster than Java for 1,000 to 20,000
households over 2,000 months and uses a fifth to a tenth of the memory; at 50,000 households its
run time grows faster with population than Java's and the two are level, which is the first target
for phase 10 (`scripts/python/cpp_port/benchmark_population.py`). With `-threads 8`, 8 full runs
take 34 s instead of 80 s; 8 separate processes take 28 s, so threads in one process are the
second target.

Phase 10 (faster deaths and market clearing, no `dynamic_cast` on payment agreements,
link-time optimisation, a sorted vector for each household's payments) leaves every output file
byte-identical and makes 8 full runs take about 52 s on 1 thread (77.7 s for the phase 9 build on the
same machine), about 20.5 s on 8 threads and about 17.4 s as 8 processes. Threads still trail
processes: the profile shows no lock contention but about 20% more CPU time, from the runs
sharing one heap. Phase 10 also split the code into layers (above). It closed with these gains;
the 50,000-household scaling and the gap between threads and processes are left for later
(VERIFICATION.md, Phase 10).
