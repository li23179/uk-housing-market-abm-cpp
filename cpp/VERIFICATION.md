# Verification of the C++ port

The Java model in `src/main/java` is the reference. The C++ port in `cpp/` is correct when, for
the same config, **its runs cannot be told apart statistically from Java's runs**, and every
deterministic calculation returns what Java returns.

This document says what "the same" means, how each kind of sameness is checked, and which check
must pass before each porting phase is done.

---

## 1. Replication standards

Replications of agent-based models are judged against three standards, from strictest to
loosest (Axtell, Axelrod, Epstein & Cohen 1996, "Aligning simulation models: a case study and
results", the "docking" study):

| Standard | Meaning | Example |
|---|---|---|
| **Numerical identity** | the same numbers, for the same inputs | the same house price index, month by month, for seed 1 |
| **Distributional equivalence** | results that cannot be told apart statistically | over 200 seeds, mean house price growth agrees within a set margin |
| **Relational alignment** | the same qualitative relationships between inputs and outputs | tightening the LTV limit lowers house prices and credit growth in both models |

Each standard is stronger than the next: numerical identity implies distributional equivalence,
which implies relational alignment.

### What this port aims for

**The whole model targets distributional equivalence, not numerical identity** (decided on
2026-12-17). Matching Java number for number would mean re-implementing Java's library internals
(commons-math's MersenneTwister and samplers, `FastMath`, fdlibm for `java.lang.Math`, the
iteration order of Java's collections) instead of using standard C++. That was done for Phase 2
and worked, but every later phase would need more of it, and parallel execution would break it
anyway. So the C++ uses `std::mt19937_64`, the `<random>` distributions, Boost.Math and the
standard containers, and its random numbers differ from Java's.

**Numerical identity still applies to everything that is not random**: reading configs and data
files, and every deterministic calculation given its inputs. A wrong number there is a bug, not
noise, so those parts are compared with Java value by value.

### How each standard is verified

| Standard | Applies to | Verified by | Phases | Status |
|---|---|---|---|---|
| **Numerical identity**, C++ against Java | deterministic parts: command line, config, data loading, utilities, and later decisions given their random draws, mortgage maths, taxes, market clearing on fixed bids, output format | **Level 1**: Java reference dumps, exact (values read from files) or within 1e-13 relative (computed values) | 1, 2, 3, 4, 5, 6 | done for phases 1–6 |
| **Numerical identity**, C++ against itself | whole runs on one platform | **Level 4**: repeatability, run isolation, thread-count invariance | 7, 9 | done for phases 7 and 9 |
| **Distributional equivalence**, components | each random draw: which distribution and parameters | **Level 2**: KS and chi-square tests at fixed seeds | 2, 4, 5 | done for phases 2, 4 and 5 |
| **Distributional equivalence**, whole model | every output metric | **Level 3**: TOST equivalence test, 200 Java runs against 200 C++ runs | 7, 8, 10 | v4.26, v0 and v4.0: 122 of 122 EQUIVALENT each (after the desired-balance tolerance, see Level 3) |
| **Distributional equivalence**, trajectories | the burn-in path and the settled dynamics of every output column | **Level 3b**: the Level 3 test on trajectory features (burn-in block means, autocorrelation, spectral shares) | — | v4.26, v0 and v4.0: 789 of 789 EQUIVALENT each at 400 runs per side |
| **Relational alignment** | responses to policy and parameter changes | **Level 5**: the same experiment in both models gives effects of the same sign and size | 7, 10 | v4.26: 60 of 60 EQUIVALENT, no opposite sign (4 policy experiments × 15 core indicators) |

Level 0 (build hygiene) is not a replication standard. It is a precondition for all of them:
undefined behaviour or a data race makes every comparison meaningless.

**Level 3 is the gate that says "the port is correct".** Levels 1 and 2 catch most bugs earlier
and point to the faulty component, which Level 3 cannot do: it only says that some output
drifted.

---

## 2. The levels

| Level | Question | Tool | Pass rule |
|---|---|---|---|
| 0. Build hygiene | Is the code free of undefined behaviour and data races? | CMake presets `ci`, `ubsan`, `asan`, `tsan` | 0 warnings; all tests pass under each sanitizer |
| 1. Deterministic parts against Java | Given the same inputs, does each function return what Java returns? | Catch2 tests against Java reference dumps | exact for values read from files; 1e-13 relative for computed values (1e-9 for numerical integration) |
| 2. Random parts, statistically | Does each draw come from the right distribution? | Catch2 tests at fixed seeds: Kolmogorov–Smirnov, chi-square | below the α = 0.001 critical value |
| 3. Whole model against Java | Are the C++ model's outputs equivalent in distribution to Java's? | `stat_equivalence.py` (TOST) | every metric EQUIVALENT |
| 3b. Trajectories against Java | Do the burn-in path and the settled dynamics match too? | `trajectory_equivalence.py` (TOST) | every metric EQUIVALENT |
| 4. C++ against itself | Does a run depend only on its config and seed? | `compare_outputs.py --rtol 0 --atol 0` | identical output |
| 5. Relational alignment | Do both models respond the same way to the same change? | `relational_alignment.py` (paired TOST) | every effect EQUIVALENT, none of opposite sign |

### Level 0: build hygiene

Runs on every build and in CI (`.github/workflows/cpp-ci.yml`):

```bash
cd cpp
cmake --preset ci && cmake --build --preset ci && ctest --preset ci     # warnings are errors
cmake --preset ubsan && cmake --build --preset ubsan && ctest --preset ubsan
# asan and tsan: Linux CI only (Apple clang's ASan/TSan do not run on current macOS)
```

### Level 1: deterministic parts against Java (numerical identity)

Programs in `src/test/java/reference/` (and in `src/test/java/housing/`, for those that need the
agents' and markets' package-private methods) run the Java code and write its results to CSV
dumps, packed into `cpp/tests/fixtures/java-reference.tar.xz` (committed, about 2.5 MB,
extracted by CMake). The C++ tests replay the same inputs and compare.

```bash
python3 -m scripts.python.cpp_port.java_reference_fixture           # rebuild after a Java change
python3 -m scripts.python.cpp_port.java_reference_fixture --check   # fails if the fixture is stale
```

| Dump | Contents | Rows | Test |
|---|---|---|---|
| `config/config_values.csv` | every field, derived parameter and constant of `housing.Config`, for all 54 `input-data-versions/*/config.properties` | 6,588 | `tests/config/config_test.cpp` |
| `utilities/binned_data.csv` | `BinnedDataDouble` edges and lookups, `Pdf` density and inverse CDF, for the binned input files of v0, v4.0 and v4.26 | 35,904 | `tests/utilities/utilities_test.cpp` |
| `utilities/priority_queue_2d.csv` | `PriorityQueue2D` operations with their inputs and Java's results, replayed by C++ | 47,761 | `tests/utilities/utilities_test.cpp` |
| `data/<version>.csv` (v0, v4.0, v4.26) | `data.Demographics` monthly age distribution and expected households per band; `EmploymentIncome` on 401 ages × 20 percentiles; `Wealth` on 801 incomes × 20 propensities; `Government` tax and national insurance bands and rates; `HouseSaleMarket` reference sale and rental prices | about 26,000 per version | `tests/data/data_test.cpp` |
| `agents/<version>.csv` (v0, v4.0, v4.26) | `Government` income tax and national insurance; `Bank` maximum price and every field of `requestApproval` for 252 borrowers × home/buy-to-let × 3 prices × 3 down payments, and a 7-month scenario of LTI limits, loans and interest rates; `HouseholdBehaviour`: the constructor, consumption, desired purchase price and rent, initial sale and rent prices, down payments, and the probabilities to buy rather than rent, to sell or buy an investment property, and price cuts, all given their random draws | about 32,000 per version | `tests/housing/agents_reference_test.cpp` |
| `markets/<version>.csv` (v0, v4.0, v4.26) | the sale and rental markets on 4 scripted scenarios each (ordinary months; few price levels, so ties everywhere; over 100 and over 1,000 bids on one offer; every bid at the list price), 2 or 3 months per scenario: each offer's record id, yield and buy-to-let flag, each bid's id, the number on the market after every price change and withdrawal, and for every clearing the random draws it made, every transaction (offer, winning bid, price, in order), the bid-up counts and both queues left afterwards | about 9,300 per version | `tests/housing/markets_reference_test.cpp` |
| `collectors/<version>.csv` and `collectors/<version>/` (v0, v4.0, v4.26) | the collectors on a scripted world of 80 households, a bank and both markets, 30 months, 2 runs: every operation (households, houses built, offers, price changes, bids, clearings with their draws and both queues before them), every value the five collectors report each month, and the 31 output files Java's `Recorder`, `TransactionRecorder` and `MicroDataRecorder` wrote | about 38,000 values and 31 files per version | `tests/collectors/collectors_reference_test.cpp` (files byte for byte) |
| `format/format.csv` | `java.util.Formatter`'s output (`Locale.ROOT`) for `%.2f`, `%.4f`, `%.6f` and `%.4e` on 10,088 numbers: special values, exact half-way decimals, carries to a new digit, and pseudo-random numbers over 20 orders of magnitude | 40,352 | `tests/collectors/output_format_test.cpp` (string for string) |
| `tests/fixtures/java_help.txt` | output of `housing.Model -help` | 1 file | `tests/cli/command_line_test.cpp` (byte for byte) |

Every test also asserts how many rows it compared, so a test that silently compares nothing
fails.

**Why tolerances.** Values read from files must match exactly. Computed values may differ in the
last bits, because the compiler may evaluate `a*b + c` with one rounding instead of Java's two and
the maths libraries differ. Each tolerance is set from the largest difference actually observed:

| Values | Tolerance | Largest seen |
|---|---|---|
| Config derived parameters, monthly age densities | 1e-13 relative | 6.5e-14 |
| `Pdf` inverse CDF on raw input files (262,144-step integration) | 1e-9 relative | not recorded |
| incomes and wealth (`Pdf` inverse CDF, then `exp`) | 1e-11 relative | 3.8e-13 |
| reference prices (Java: commons-math's solver, which stops at 1e-9 absolute; C++: Boost.Math) | 1e-8 absolute | 1.3e-9 |
| taxes, bank calculations, purchase and rent prices, investment sale probability | 1e-12 relative (1e-9 absolute near 0) | 5.0e-13 (sale probability 0.0011, where 1 - sigma^(1/12) cancels) |
| consumption, mark-up prices, down payments, rent-or-buy and investment probabilities (they go through a `Pdf` or log-normal inverse CDF) | 1e-11 relative (1e-9 absolute near 0) | 7.0e-12 (rent-or-buy probability 3e-14, an absolute difference of 2e-25) |
| collector statistics (they use the reference prices and rents, so carry their solver error: up to 2e-12 relative on a rent of 600) | 1e-10 relative, or 1e-9 absolute for growth rates, which are differences of HPIs | 4e-12 relative (rental prices); 2e-12 absolute (rental annual HPA) and 2e-10 (rental quarterly growth, in percent) |
| output files | byte for byte | identical |

The `data` and `agents` dumps are made once per version: Java's data classes load `Model.config`
in static initialisers, and `HouseholdBehaviour` copies `Model`'s objects into static fields, so
each JVM can hold only one config. The C++ classes take a `Config` (and an `Environment`) instead.

**How the agent dump makes decisions deterministic.** `AgentReferenceDump` sets up a minimal
`Model`: the config, a central bank, a fresh bank, and stubs for the market statistics with fixed
values that the C++ test repeats (`tests/support/agent_world.hpp`). `Model.prng` is a scripted
generator that returns the numbers the dump gives it, so every decision is a function of its
inputs and draws. A yes/no decision is "u < p" for one uniform draw u; the dump records p itself,
found by bisecting on u (the smallest u that answers no, which is p exactly). The C++ decisions
have a pure form that takes the draws (and returns p for yes/no decisions), which the test calls
with the same values. `Bank.requestApproval` stops the JVM when a down payment is unaffordable,
so the dump asks only for prices up to the bank's own maximum.

The data tests were checked by deliberately breaking the code: dropping the clamp of negative
age densities, dropping the income floor, moving the wealth clamp or the reference-price quantiles
are each detected.

The agent tests were checked the same way, with 16 deliberate bugs. 14 are detected, among them:
the central bank's LTV limit ignored, the ICR rule or the base-rate floor dropped, the rolling LTI
window losing a month, the personal allowance taper changed, the HPA expectation constant dropped,
the top-quality price cap or a property investor's sale rules changed, the price-cut floor moved,
a strategy's coefficient swapped, an heir not receiving the balance, construction aiming at the
wrong stock, and half the deaths. (The first runs missed four; the dump's inputs were widened until
only equivalent bugs remained.) The two undetected change nothing the model can see: `<` for `<=`
at the exact age where both give the same mortgage term, and not telling a landlord after the
final rent payment (the tenancy ends in the same month, which tells the landlord anyway).

**How the market dump makes clearing deterministic.** `MarketReferenceDump` generates its scenarios
from fixed seeds and writes them out operation by operation, so the C++ test replays exactly the
same offers, bids, price changes and withdrawals. The markets' generator records what clearing
draws from it: a uniform for each bid-up count (commons-math samples `GeometricDistribution` by
inverting its CDF at `nextDouble()`) and the bound and result of each `nextInt(n)` that picks
among winning bids. The C++ markets take their draws from a `ClearingDraws` object; the test's
gives back Java's choices, turning each uniform into a count with Boost.Math's geometric CDF (the
smallest k with P(X ≤ k) ≥ u, as commons-math does), and fails if the C++ asks for a different
kind of draw or a choice among a different number of bids. Transactions are recorded instead of
completed on both sides, so the dump checks the mechanism; completing them is agent code, checked
by `tests/housing/markets_test.cpp`. Everything compared matches Java exactly: ids, yields and
prices, including bid-up prices (`price × BIDUP^n`).

The market test was checked with 16 deliberate bugs, and detects all 16: a household buying its
own house, `>` for `>=` against the bid-up price, buy-to-let bids using the quality queue, no
log10 rescaling of the number of bids, failed bids dropped or only some retried, the price set
before the offer leaves the queues, the highest bid not paying its own price, the winner's index
not offset, single matches not counted, bid-up counts not reset each month, the yield queue not
sorted or left stale by a price change, rental offers keeping a buy-to-let flag, the bid-up
exponent off by one, and `MONTHS_UNDER_OFFER` ignored.

**How the collector dump makes a world deterministic.** `CollectorReferenceDump` runs the real
Java collectors on real Java code: households with given profiles (as the agent dump), houses
built by the construction sector, a real bank lending to the buyers, and the real markets clearing
bids and completing transactions (moving households, signing mortgages and tenancies). It follows
`Model.modelStep`'s order for the collectors each month (credit counters, sale statistics before
and after clearing, the same for rentals, household and credit statistics, the bank's step, the
month's output), from month 984 so that micro data are sampled (months 996 and 1008), with every
output switched on. Whatever would be random is scripted and written out: what is built, offered,
repriced and bid for, at which prices; the draws of every clearing (as the market dump); and the
rent of a house put on the rental market while a transaction completes (an investor's purchase, or
a house a tenant left), which the landlord prices at random: the dump withdraws it and offers it
again at a scripted rent. Tenancy lengths are random too and differ between Java and C++, but no
collector reads them and none ends within the 30 months. The C++ test is an interpreter of the
dump's operations, on the same world with the C++ collectors; it compares every reported value,
both offer queues before each clearing, and the output files, byte for byte.

Scripted prices are multiples of the average prices that are never exactly 1. A price exactly at
an average is compared with `>=` (bids above the average price, the market's bid against offer),
and the C++ averages may differ from Java's in the last bits (the reference prices above), which
made one bid count differently and, in another run, one offer get two bids instead of three.

The number format is Java's, not `std::format`'s (`src/collectors/output_format.hpp`): Java rounds
the shortest decimal that identifies the double (with at least two digits, as `Double.toString`)
half up, where `std::format` rounds the exact binary value (`String.format("%.2f", 1.005)` is
`1.01`, `std::format` gives `1.00`), and Java writes `NaN` and `Infinity`. The formatter takes
`std::to_chars`'s shortest decimal and rounds it half up; the format dump checks it on 40,352
conversions.

The collector tests were checked with 20 deliberate bugs, and detect all 20: buy-to-let buyers
counted without a home, new sellers by the wrong month, the HPI inverted, the HPI record one month
too long, the HPA's earlier quarter wrong, prices relaxed towards the wrong values, the occupancy
formula, buy-to-let LTVs over the down payment, credit growth against the wrong month, active
investors counted from one house, housing wealth ignoring the mortgage, bids strictly above the
average, Java's integer mean replaced by a real one, the median one place off, an output column
with three decimals, a trailing line break in the core indicator files, the ICR for the wrong
loans, a construction-sector seller with a column missing, a line break before the first micro
data row, and rounding half-way digits down. (The first round missed two: the price relaxation,
where swapping `decay` and `1 - decay` changes nothing at these configs' decay of 0.5, so a
different bug was planted; and `>=` against the average price, which the scripted prices avoid,
so a unit test now covers it.)

**For later phases: separate the randomness from the logic.** Most model code is "draw a random
number, then decide". Write the C++ (and the Java dump) so that the decision takes the draw as an
argument. The decision is then deterministic and is checked here, exactly, while only the drawing
is left to Level 2. Phases 4 and 5 did this for the agents and the markets, and phase 6 for a
scripted world of both (above). From phase 7 the whole model runs, and is compared with Java
statistically (Level 3).

### Level 2: random parts, statistically (distributional equivalence, components)

Nothing random is hand-written. Random numbers come straight from the standard library: one
`std::mt19937_64` per run, sampled with the `<random>` distributions
(`std::uniform_real_distribution`, `std::normal_distribution`, `std::lognormal_distribution`,
`std::geometric_distribution`, `std::uniform_int_distribution`, `std::shuffle`). The CDFs and
inverse CDFs that `<random>` lacks, which the model needs for reference prices and downpayments
(commons-math's `LogNormalDistribution.inverseCumulativeProbability`), come from
[Boost.Math](https://www.boost.org/doc/libs/release/libs/math/) (`boost::math::quantile`,
`boost::math::cdf`): header-only, pinned to 1.93.0 and fetched by CMake.

The libraries themselves are not re-tested. `tests/random/distributions_test.cpp` checks that they
are called with the same meaning as the Java classes, which is where a port can silently go wrong:

| Test | Checks | Method |
|---|---|---|
| normal quantiles | Boost.Math agrees with an independent implementation (Python's `NormalDist`) | to 1e-14 |
| log-normal quantile | Boost.Math `lognormal(scale, shape)` = commons-math `LogNormalDistribution(scale, shape)` | formula and round trip, to 1e-13 |
| log-normal draws | `std::lognormal_distribution(scale, shape)` samples that same distribution | KS, 200,000 draws |
| geometric draws | `std::geometric_distribution(p)` counts failures before the first success, like commons-math | chi-square, 200,000 draws |
| uniform on [0, 1) (`utilities::uniform01`, for every agent's uniform draw) | uniform, and never 1.0 | KS, 200,000 draws |
| tenancy lengths (`tests/housing/agents_test.cpp`) | uniform over [TENANCY_LENGTH_MIN, TENANCY_LENGTH_MAX], both ends included, like Java's `MIN + nextInt(MAX - MIN + 1)` | chi-square, 100,000 draws |
| clearing draws (`RandomClearingDraws`, `tests/housing/markets_test.cpp`) | bid-ups geometric at p = 0.9 (100 to 999 bids), none and no draw at p = 1, saturating at the smallest p; winners uniform over the n candidates, like Java's `nextInt(n)` | chi-square, 200,000 draws each |

The tests use fixed seeds, so they never fail at random.

Differences from Java to handle when porting:

- `std::geometric_distribution` needs 0 < p < 1, but Java's market clearing uses p = 1 whenever
  an offer has fewer than 100 bids. The draw is then always 0: handle p = 1 before sampling.
- `std::uniform_real_distribution(0, 1)` can return exactly 1.0 on some standard libraries (LWG
  issue 2524). Redraw where [0, 1) matters: `utilities::uniform01` does, and every agent uses it.
- `boost::math::quantile` throws `std::overflow_error` for p = 1, where commons-math returns
  +infinity. The model never asks for p = 1, so a throw there is a real bug.

The distributions' algorithms differ between standard libraries, so libc++ (macOS) and libstdc++
(Linux) draw different values from the same seed. The tests check distributions, never specific
values, and pass on both.

### Level 3: whole model against Java (distributional equivalence, whole model)

Run the Java model and the C++ model many times each on the same config, with different seeds,
and compare them with a two one-sided tests (TOST) equivalence test:

```bash
python3 -m scripts.python.cpp_port.stat_equivalence <java_runs_dir> <cpp_runs_dir>
```

Per metric (each numeric output column's time mean and time SD over months 200–2000, the same
window as the validation KPIs) the verdict is:

- **EQUIVALENT**: TOST shows that the difference in means is smaller than the margin (default
  ±0.5 of Java's seed-to-seed SD) at α = 0.05.
- **DIFFERENT**: a Welch t-test finds a difference, after Holm correction.
- **INCONCLUSIVE**: neither; usually too few runs.

"Equivalent on every metric" is an intersection–union test, so it needs no multiple-comparison
correction: a false "equivalent" has probability at most α however many metrics are compared. A
p-value above 0.05 on an ordinary t-test is **not** evidence of equivalence; only TOST is.

Rules:

1. Fix the number of runs and the margin **before** looking at results: **200 runs per side** at
   the default margin (one metric passes TOST with probability about 94% at 100 runs and close to
   100% at 200).
2. Use disjoint seeds for the two sides.
3. Investigate every DIFFERENT. Re-run INCONCLUSIVE metrics with more runs. Never drop metrics or
   runs, or widen the margin, to make the result pass.
4. Run the self-check whenever the method or margin changes: Java against Java with disjoint
   seeds must come out EQUIVALENT, otherwise the test itself is miscalibrated.

**Self-check, 2026-12-17** (Java seeds 1–100 against 101–200, v4.26, 2000 months, about 15
minutes on 9 cores): 122 metrics, **119 EQUIVALENT, 3 INCONCLUSIVE, 0 DIFFERENT**. The three were
`Sale nNewSellers` (mean and SD) and `mortgagePrincipalPayment` (mean), whose 90% intervals reach
just past ±0.5 SD: the metrics to watch, and the reason for 200 runs per side.

**First C++ comparison, 2026-12-20** (v4.26, 2000 months; Java seeds 1–200 against C++ seeds
1001–1200, made with `run_seeds.py`): 122 metrics, **119 EQUIVALENT, 1 INCONCLUSIVE, 2 DIFFERENT**,
so the phase 7 gate is **not met**:

| Metric | C++ − Java, in Java SDs (90% CI) | Relative to the mean |
|---|---|---|
| `nBTLOwnerOccupier` (investors owning only their home) | +0.57 (+0.41, +0.73), DIFFERENT | +1.2% |
| `Rental AvBidPrice` | −0.36 (−0.52, −0.20), DIFFERENT | −0.1% |
| `nNewBTLMortgages` | −0.35 (−0.52, −0.19), INCONCLUSIVE | −1% |

Investigation. Every step on an investor's path was compared with Java line by line (the monthly
step, the rent-or-buy and investment decisions, the bank's maximum price, purchase and sale
completion, inheritance, births and deaths, construction, offer yields, the desired bank
balance); no difference was found. The cause is a knife-edge in the model itself:

- The consumption rule moves a household's bank balance B halfway to its desired balance D every
  month (B' = (B + D) / 2), so balances converge onto D to the last bits.
- An investor owning only its home buys an investment property whenever `B < D` is false. That
  comparison is therefore often decided by rounding: in three runs of 600 months, about a third
  of the ~900,000 evaluations were within 1e-9 relative of a tie, in both Java and C++ (7.8% and
  8.1% exactly equal, which passes).
- Moving the comparison by 1e-12 relative in the C++ (`B < D (1 ∓ 1e-12)`, 200 seeds each) moves
  `nBTLOwnerOccupier` by −10 or +22 Java SDs and makes 105 to 108 of the 122 metrics DIFFERENT.
  The Java–C++ gap of 0.57 SD is a few percent of that: the size expected from Java and C++
  rounding the same arithmetic differently (maths library, operation order).
- Compiling without floating-point contraction (`-ffp-contract=off`, seeds 2001–2200) gives
  121 EQUIVALENT and `nBTLOwnerOccupier` still DIFFERENT (+0.59), so it is not only fused
  multiply-adds.

This is a property of the Java model, not a porting bug: its buy-to-let results depend on
last-bit rounding at this comparison, and a port without bit-identical arithmetic cannot be
expected to reproduce them.

**Model change, 2026-12-20** (decided by the model's owner): the gate now treats a balance within
a relative 1e-9 of the desired balance as reached, `B < D (1 − 1e-9)`, in both models (Java
`HouseholdBehaviour.DESIRED_BALANCE_TOLERANCE`, C++ `kDesiredBalanceTolerance`). This changes the
Java model's own results: the new Java runs against the old ones give 107 of 122 metrics
DIFFERENT, so results from before this change are not comparable with those after it. The Java
reference fixture was regenerated.

**Comparison after the change, 2026-12-20** (the same seeds, Java 1–200 against C++ 1001–1200,
runs in `cpp/figures/runs/level3/v4.26/`, report and plots in [figures/level3/v4.26](figures/level3/v4.26)): **122 of 122 EQUIVALENT**, so Level 3 passes for v4.26. The
metrics that failed before:

| Metric | C++ − Java, in Java SDs (90% CI) |
|---|---|
| `nBTLOwnerOccupier` | −0.02 (−0.18, +0.15) |
| `Rental AvBidPrice` | +0.07 (−0.10, +0.25) |
| `nNewBTLMortgages` | −0.16 (−0.33, +0.01) |

This also confirms the diagnosis: with the knife-edge removed, the two models agree on every
metric.

**v0 and v4.0, 2026-12-20** (with the tolerance; the same seeds and settings, runs in
`cpp/figures/runs/level3/v0/` and `v4.0/`, reports and plots in [figures/level3](figures/level3)):

| Version | Result | Largest difference, in Java SDs (90% CI) |
|---|---|---|
| v4.26 | 122 of 122 EQUIVALENT | `Sale AvOfferPrice` mean +0.27 (+0.11, +0.43) |
| v0 | 122 of 122 EQUIVALENT | `newHMCredit` mean −0.31 (−0.48, −0.14) |
| v4.0 | 122 of 122 EQUIVALENT | `nBTL` sd +0.24 (+0.06, +0.42) |

Level 3 therefore passes for all three versions.

Run the comparison for every config version the port supports: at least v4.26, plus v0 and v4.0
to cover older parameterisations. The Java golden master (`golden_master.py`) remains a fixed
record of Java's output, but its 8 seeds per case are too few for Level 3.

### Level 3b: trajectories against Java (distributional equivalence, whole model)

Level 3 reduces each run to time means and time SDs over months 200–2000. Two models can agree on
those and still differ in the shape of their paths: how they leave the initial state, or how
persistent and cyclical they are once settled. Level 3b compares trajectory features instead:

```bash
python3 -m scripts.python.cpp_port.trajectory_equivalence <java_runs_dir> <cpp_runs_dir>
```

Method, fixed on 2026-12-29 **before any result was looked at**. For every numeric column of
`Output-run1.csv`, each run gives:

- **Transient** (months 0–199, which Level 3 never sees): the column's mean over each of 9 blocks
  of months, [0,1), [1,5), [5,10), [10,20), [20,40), [40,70), [70,100), [100,150) and [150,200).
  The blocks are short at the start, where the model moves fastest.
- **Dynamics** (months 200–1999, the Level 3 window, linearly detrended per run): autocorrelation
  at lags 1 and 12, and the share of the periodogram's variance at periods over 120 months and
  under 12 months. A column that is constant in the window in any run has no dynamics metrics.
  They are skipped and listed, and Level 3's time SD covers that column.

Every feature is a metric with one value per run, tested exactly as in Level 3
(`stat_equivalence.compare_sets`: TOST, margin 0.5 Java SD, α = 0.05; DIFFERENT by Welch with Holm
correction over all metrics). The runs are the Level 3 runs (Java seeds 1–200 against C++ seeds
1001–1200), so no new runs are needed.

Pass rule: every metric EQUIVALENT, for v4.26, v0 and v4.0. There are about 800 metrics per
version. With no true difference, one metric fails TOST with probability about 0.1% at n = 200,
so an INCONCLUSIVE metric or two can occur by chance. As in Level 3, an INCONCLUSIVE version is
rerun with 200 more seeds per side (n = 400; v0 already has them, in
`cpp/figures/runs/dashboard-kpis/v0/`). Every DIFFERENT is investigated. No metric, run or block
is dropped and the margin is not widened.

Self-checks, run before the C++ comparisons: Java seeds 1–200 against Java seeds 201–400 (v0), and
C++ seeds 1001–1200 against 1201–1400 (v0). Both must pass, or the method is miscalibrated.

**Results, 2026-12-29** (reports in [figures/level3b](figures/level3b); `HousingStock` has no
dynamics metrics, being constant after month 200 in some runs, so each version has 789 metrics):

| Comparison | n per side | Result | Largest 90% CI bound |
|---|---|---|---|
| Self-check, Java against Java (v0) | 200 | 789 of 789 EQUIVALENT | 0.48 SD |
| Self-check, C++ against C++ (v0) | 200 | 786 EQUIVALENT, 3 INCONCLUSIVE | `nBTLBankrupt`, months 1–20, 0.55 SD |
| the same, rerun with more seeds (C++ 1001–1400 against 1401–1800) | 400 | 789 of 789 EQUIVALENT | 0.36 SD |
| Java against C++, v4.26 | 200 | 788 EQUIVALENT, 1 INCONCLUSIVE | `nonHousingConsumption`, months 20–39, 0.50 SD |
| Java against C++, v0 | 200 | 788 EQUIVALENT, 1 INCONCLUSIVE | `nonHousingConsumption`, month 0, 0.50 SD |
| Java against C++, v4.0 | 200 | 788 EQUIVALENT, 1 INCONCLUSIVE | `Sale AvBidPrice`, months 5–9, 0.50 SD |
| Java against C++, v4.26 (Java 1–400, C++ 1001–1400) | 400 | **789 of 789 EQUIVALENT** | 0.35 SD |
| Java against C++, v0 (the same seeds) | 400 | **789 of 789 EQUIVALENT** | 0.39 SD |
| Java against C++, v4.0 (the same seeds) | 400 | **789 of 789 EQUIVALENT** | 0.34 SD |

The C++ self-check's three INCONCLUSIVE metrics were one chance event in a zero-inflated count
(35–43% of runs have no buy-to-let bankruptcy in months 1–20, and the mean of a set of 200 runs
varies by about 0.3 SD between seed sets, Java's included). At n = 400 it is +0.07 to +0.09 SD.
The rule set before the results was followed: INCONCLUSIVE at n = 200 led to n = 400, with the
method unchanged. **Level 3b passes for v4.26, v0 and v4.0.** No autocorrelation or spectral-share
metric came near the margin in any version, so the settled dynamics (persistence, cycle lengths)
agree.

Worth watching: C++ non-housing consumption is above Java's in every one of the 9 burn-in blocks
in all three versions (27 of 27 positive). At n = 400 the difference is +0.01 to +0.21 SD (0.1–0.2%
of the level), largest in the first months and inside the margin; after month 200 its sign differs
between versions (Level 3). Level 1 shows that the consumption rule matches Java exactly given its
inputs, so the likely source is an input that depends on random draws, such as initial wealth or
income. Not investigated yet.

Runs: the Level 3 runs, plus Java seeds 201–400 and C++ seeds 1201–1400 for v4.26 and v4.0 in
`cpp/figures/runs/level3b/<version>/`, the Phase 8 v0 runs in `cpp/figures/runs/dashboard-kpis/v0/`,
and C++ v0 seeds 1401–1800 in `cpp/figures/runs/level3b/v0/cpp/`.

### Level 4: C++ against itself (numerical identity within the port)

Exact comparison, C++ against C++, byte for byte (`compare_outputs.py --rtol 0 --atol 0` does
the same for folders of runs):

- **Repeatability**: the same config and seed twice gives identical output.
- **Run isolation**: `N_SIMS = 3` in one process equals three separate processes with the per-run
  seeds.
- **Thread-count invariance** (phase 9): a batch of runs with 1, 2 and N threads (`-threads`)
  gives identical files for every run. Each run owns its world and generator, so running runs in
  parallel must never change any run's result.
- **Not across platforms**: the same seed on macOS and Linux gives different output, by design,
  because the `<random>` distributions differ between standard libraries. Results from different
  platforms are compared statistically (Level 3), never by seed.

Phase 7 checks (label `phase7`):

| Check | How | Test |
|---|---|---|
| Repeatability | v4.26, 2,000 households, 1,010 months with every output on (so micro data are written), run twice: all 31 files identical, with a row per month and two bid-up rows per month | `tests/model/model_test.cpp` |
| Run isolation, in one process | `N_SIMS = 3` from seed 7 against single runs with seeds 7, 8 and 9: every file identical (each core indicator file line by line) | `tests/model/model_test.cpp` |
| Run isolation, in separate processes | the executable with `N_SIMS = 3` against three separate processes, 120 months, every output on | `executable_runs_are_isolated` (`tests/check_run_isolation.cmake`) |
| A consistent world | 400 months, checked after every month: every house has an owner and is among its owner's houses, residents live in the house, no household pays for a house it neither owns nor rents, houses on the markets match the markets' offers, the housing stock matches the houses built; the population ends within 5% of its target | `tests/model/model_test.cpp` |
| The executable | runs a 24-month simulation, writes Java's header and one row per month, copies the config | `executable_runs_a_simulation`, `executable_wrote_its_output` |

These were checked with 7 deliberate bugs, and detect all 7: a run's seed ignoring its number,
a generator shared between runs (each check of isolation on its own), the bid-up counts not
written, the rental market never cleared, the last month not run, an evicted tenant keeping its
tenancy, and a house keeping its evicted resident. One planted change was equivalent and is not
counted: not closing a run's micro data files, which their destructors close. The first round also
showed that the end-to-end test's regular expression matched without the last month; it was
replaced by a script that checks every row.

Phase 9 checks (label `phase9`). Phase 9 runs a launch's `N_SIMS` runs on up to `-threads N`
threads (default 1). Each run builds its own world and generator, and the only things the runs
share are read-only input data, the progress stream (behind a lock) and the core indicator files,
which hold a line per run. Java writes those lines month by month as one run follows another;
here each run keeps its lines and `CoreIndicatorFiles` writes them in run order when they are
complete, so the files are the same whatever order the runs end in.

| Check | How | Test |
|---|---|---|
| Thread-count invariance | 4 runs of v4.26, 1,000 households, 200 months, every output on, at 1, 2, 4 and 7 threads (more threads than runs): all 79 files identical to the one-thread run's, and the 4 runs differ from each other | `tests/model/model_test.cpp` |
| The same, through the executable | the isolation config of phase 7 (120 months, every output on) with `N_SIMS = 4` at `-threads 1`, `2` and `4` | `executable_output_independent_of_threads` (`tests/check_thread_invariance.cmake`) |
| Core indicator lines in run order | runs handed over in reverse order give the same files as in order; a run given twice, or a run missing at the end, is an error | `tests/model/model_test.cpp` |
| Progress lines | the same lines at 1 and 3 threads, apart from their order, never mixed | `tests/model/model_test.cpp` |
| Errors | a run that fails inside a worker thread reaches the caller, at 1 and 3 threads; 0 threads is refused | `tests/model/model_test.cpp`, `executable_rejects_zero_threads` |
| The option | `-threads` takes a whole number of at least 1; the help text is Java's, byte for byte, followed by the lines for `-threads` | `tests/cli/command_line_test.cpp` |
| No data races | every test under ThreadSanitizer (the `tsan` preset, Linux CI) | all |

Result (2026-12-28): all 80 tests pass in the `ci` build (no warnings), under UBSan, and under
TSan with no race reported (Linux, arm64, in Docker; CI runs it again on x86-64). At full scale,
v4.26 with 10,000 households, 2,000 months and 8 runs with transactions and quality-band prices
recorded gives the same 48 files, byte for byte, at 1, 2, 4 and 8 threads, and each run's main
output equals a separate process with its seed. Single runs (`run_seeds.py`, `N_SIMS = 1`) are
unchanged: seeds 1001, 1100 and 1200 of the Level 3 runs, rerun for v4.26, v0 and v4.0, give the
stored files byte for byte, so the Level 3, Level 5 and Phase 8 results still apply.

The checks were tested with 6 deliberate bugs, and detect all 6: core indicator lines written in
the order runs end; one generator shared by all runs; a run's error swallowed by its thread; the
progress stream written without its lock (a data race, which only TSan reports: 2 reports, 2
failing tests); the last run never started; a run's files named after its thread. The first
round missed the swallowed error, because the test's missing output folder made the shared core
indicator files fail before any run started; the test now fails inside a run.

Not checked by any test: that `-threads N` really runs N runs at once. The output cannot show it,
by design. The timing does: 8 full-length runs take 80 s on 1 thread and 34 s on 8 (Apple M4,
4 performance and 6 efficiency cores), using 47 and 125 MB at most. Eight separate processes take
28 s, so threads are not yet as fast as processes; that is for phase 10.

### Level 5: relational alignment

Level 3 shows that the two models agree at the parameters tested. Level 5 shows that they also
respond the same way when parameters change, which is what the model is used for: policy
experiments. It belongs at phase 7, once the whole model runs, and again at phase 10. The tool is
`scripts/python/cpp_port/relational_alignment.py`; the method below was fixed on 2026-12-21,
before any Level 5 result was looked at.

**Experiments**, each a change to the v4.26 baseline config:

| Experiment | Change |
|---|---|
| `ftb-ltv-0.75` | `CENTRAL_BANK_LTV_HARD_MAX_FTB` 0.95 → 0.75 |
| `lti-soft-3.5` | `CENTRAL_BANK_LTI_SOFT_MAX_FTB` and `_HM` 4.5 → 3.5 |
| `base-rate+1pp` | `CENTRAL_BANK_INITIAL_BASE_RATE` and `BANK_INITIAL_RATE` +0.01 (the initial spread over the base rate is unchanged; raising only the base rate would start the run with a negative spread) |
| `btl-probability-x2` | `BTL_PROBABILITY_MULTIPLIER` 1.76 → 3.52 |

**Indicators**: the 15 core indicator files (`coreIndicator-*.csv`) that the dashboard's policy
experiments use: house price growth, price to income, transactions, mortgage approvals, advances
to FTB, HM and BTL, credit growth, debt to income (all and owner-occupier), owner-occupier LTV and
LTI, BTL LTV, rental yield and interest rate spread. Each run is reduced to its time mean over
months 200 to 2000, the Level 3 window.

**Effect**: each model runs the baseline and every experiment with the same seeds (Java 1-200,
C++ 1001-1200, as in Level 3); a seed's effect is its experiment value minus its baseline value.
Pairing by seed removes the part of the run-to-run noise that the two configs share.

**Pass**, for every experiment and indicator (60 comparisons):

1. *Equivalent*: the Level 3 TOST (`stat_equivalence.compare_metric`) on the 200 Java against the
   200 C++ effects, with margin 0.5 SD of the Java per-seed effects, at alpha 0.05. DIFFERENT if a
   Welch t-test finds a difference after Holm correction over the 60 comparisons.
2. *Same sign*: never OPPOSITE, i.e. not both mean effects nonzero (two-sided t-test at 0.05) with
   opposite signs. An effect indistinguishable from zero has no sign to compare.

With 200 seeds per side one comparison passes the TOST with probability about 99.9% when the
models agree, so all 60 pass with probability about 95%. The report also gives each Java effect
in baseline across-run SDs, which shows whether an experiment moves an indicator at all.

```sh
python3 -m scripts.python.cpp_port.relational_alignment run     --out cpp/figures/runs/level5/v4.26   # ~2 h
python3 -m scripts.python.cpp_port.relational_alignment compare cpp/figures/runs/level5/v4.26
```

**Result (v4.26, 2026-12-21): passed.** 60 of 60 comparisons EQUIVALENT, none DIFFERENT, no
OPPOSITE sign. Every experiment moves the indicators it should, most of them strongly: the Java
effects reach 57 baseline SDs (owner-occupier debt to income under `ftb-ltv-0.75`), so the test
compares real responses, not noise. The largest difference between the C++ and Java effects is
0.26 effect SDs (owner-occupier LTI under `base-rate+1pp`), and every 90% CI lies within
±0.44, inside the ±0.5 margin. In 11 of the 60 comparisons the CI excludes zero (about 6 are
expected by chance); 6 of them are in `ftb-ltv-0.75` and 5 in `base-rate+1pp`, all smaller than
0.26 effect SDs. These are small, detectable differences in response within the margin, not
failures; they are worth watching when Level 5 is repeated at phase 10. The only effects without
a sign are two under `base-rate+1pp` (house price growth, mortgage approvals) that are
indistinguishable from zero in at least one model. Runs: `cpp/figures/runs/level5/v4.26`; report, per-seed data
and plots: [figures/level5/v4.26](figures/level5/v4.26).

### Phase 8: the dashboard's KPIs

Phase 8 lets the dashboard run the C++ model: `DASHBOARD_MODEL_BACKEND=cpp` makes its local
manual and sensitivity runs build and launch `cpp/build/release/housing-model` in place of the
Java model (Java stays the default; the desktop app and the AWS runner are unchanged; see
`dashboard/README.md`). The C++ model takes the same arguments and writes the same files, so the
switch is a launcher (`createCppModelLauncher` in `dashboard/server/lib/modelLauncher.ts`), its
runtime check and its entry in run manifests. Two checks make the gate:

1. **The dashboard works on the C++ backend.** The dashboard smoke tests (`npm run test:smoke`)
   cover the launcher's command, its refusal of JVM options and the backend setting. By hand
   (2026-12-21), with `DASHBOARD_MODEL_BACKEND=cpp`: a v4.26 manual run through the API built and
   ran the C++ model (2000 months in 12 s), the Model Results page parsed all 16 of its indicator
   files, and its manifest records the C++ executable and its SHA-256; a sensitivity experiment
   on the initial base rate ran 30 C++ runs over 4 workers.
2. **Its KPIs are equivalent on both models.** The KPIs are the numbers the dashboard shows:
   mean, CV, P95–P5 range and annualised trend of each of its 27 indicators (15 core indicator
   files, 12 `Output-run1.csv` columns) in each of its four windows (full, months 200+, 500+,
   last 120), 432 per version. `dashboard/server/kpiDumpCli.ts` computes them with the Model
   Results page's own code (`getResultsCompare`) for every Level 3 run, and
   `scripts/python/cpp_port/dashboard_kpi_equivalence.py` compares Java with C++ exactly as Level 3
   does (TOST, margin 0.5 reference SD, alpha 0.05, every metric must be EQUIVALENT).

```sh
python3 -m scripts.python.cpp_port.dashboard_kpi_equivalence \
    cpp/figures/runs/level3/v4.26/java cpp/figures/runs/level3/v4.26/cpp
```

**First result, linear CVs (2026-12-21): not passed.** On the Level 3 runs (200 per side), 1289
of 1296 KPIs were EQUIVALENT, none DIFFERENT and 7 INCONCLUSIVE: 431, 428 and 430 of 432 for
v4.26, v0 and v4.0. Five were CVs of house price growth or credit growth. Their time mean is
near 0, so a run whose mean passes close to 0 has a CV of up to 10⁴ (medians agree: 10.71 against
10.79 in v4.26); the across-run distribution is so heavy-tailed that a test of its mean cannot
decide. The other two were v0's BTL LTV CV and range over months 500+, +0.35 SD. Splitting the
Java runs 100 against 100 gives the same kinds of failure, including v0's BTL LTV volatility at
+0.40 SD, so neither looked like a port difference.

**Revised method.** Decided after the first result and before any rerun: every CV (all 108, not
just the failing ones) is compared as ln(CV), which turns the ratio into a difference of logs and
removes the heavy tail (`--cv-scale log`, now the default; `--cv-scale linear` reproduces the first
result); and v0, the version with the near-margin BTL LTV difference, gets 200 more seeds per side
(Java 201–400, C++ 1201–1400) to settle it at 400 runs per side. Nothing else changed.

**Result (2026-12-21): passed.** 432 of 432 KPIs EQUIVALENT for each of v4.26 and v4.0 (200
runs per side) and v0 (400 per side), no runs dropped, nothing skipped. The former failures are
now well inside the margin: house price growth CV +0.16 SD (v4.26, last 120 months), credit
growth CV +0.12 SD (v0, months 200+), v0's BTL LTV CV and range over months 500+ +0.19 and
+0.21 SD (CI up to +0.33). The 90% CI that reaches furthest is 0.45 SD (v4.26, mean rental average
sale price over the last 120 months). Worth watching at phase 10: in v0 over the last 120
months, housing transactions, mortgage approvals and advances to BTL are 0.26–0.28 SD lower in
C++, with CIs that exclude 0. These are three measures of the same credit flow, so this is one
small difference, not three. Report and plots: [figures/dashboard-kpis](figures/dashboard-kpis) (the
first result in each version's `linear-cv/`).

### Phase 10: optimisation leaves the output unchanged

Phase 10 makes the model faster without changing what it computes. Rerunning Level 3 and Level 5
after every change would take hours each time, so each change must instead leave every output file
byte-identical to the phase 9 build. Identical files cannot change a statistical result, so
Levels 3 and 5, the Phase 8 KPIs and the calibration's validation loss all still apply. A future
change that cannot keep the output identical (for example one that reorders floating-point sums)
must pass Level 3 and Level 5 again instead.

```bash
python3 -m scripts.python.cpp_port.same_output --reference <phase 9 housing-model> --work tmp/same-output
```

Each of v0, v4.0 and v4.26 runs with seeds 1 to 4 for 2,000 months on both builds, with its own
config and data and every `record*` flag on (transactions from month 0, micro data from month
996). Every file the two runs write is compared byte for byte, and the first difference is
reported with its file, line and both lines.

The changes it covers: faster deaths (one pass that compacts the household list instead of
erasing each death from the middle) and market clearing (each round sorts only the offers it
matched into queue order, instead of walking every offer on the market), a kind field on payment
agreements in place of `dynamic_cast`, link-time optimisation, a sorted vector for each
household's payments in place of a map, the split into layers (ARCHITECTURE.md, Layers), and the
removal of unused code with shorter comments.

Result (2026-12-29): **12 of 12 runs identical** to the phase 9 build, after each change and again
on the final code; all 81 tests pass, including the layer check. The check was tested with two
planted faults, both detected: one digit changed in the last month of the main output (reported
with the line), and an output file missing. The layer check detects 3 planted includes that go
against the layers.

Speed (Apple M4; v4.26, 10,000 households, 8 runs of 2,000 months; medians of 3 on the same machine):

| | phase 9 | phase 10 |
|---|---|---|
| 1 thread | 77.7 s | 52.1 s |
| 8 threads | 26.9 s | 20.5 s |
| 8 processes | 23.4 s | 17.4 s |

Left for later: the run time at 50,000 households was not measured again, and threads still trail
processes. The profile shows no lock contention but about 20% more CPU time on threads, from the
runs sharing one heap. Next steps, if wanted: one process per seed, a flatter data layout
(indices in place of pointers), and profile-guided optimisation.

### Every input-data version: a smoke test

Levels 1 and 3 check the C++ against Java on three versions, v0, v4.0 and v4.26. These are enough
for correctness, because every version goes through the same loaders and model code. They cover
three of the age-distribution files and both names of the BTL probability file, and phase 2
checks the config loader on every version. But the 54 version folders hold 6 different sets of
data files, so a smoke test checks that the C++ model at least loads and runs on every version:

```bash
python3 -m scripts.python.cpp_port.smoke_all_versions             # 12 months each, about 2 s
python3 -m scripts.python.cpp_port.smoke_all_versions --steps 2000 # full length, about 2.5 min
```

Each version runs once (seed 1, its own config, only the core indicators recorded). It passes if
every `DATA_*` path points into its own folder (a missing file would otherwise fall back to
`src/main/resources` without anyone noticing), and the model exits 0, prints no exception and
writes a row for every month. The test does not check results.

Result (2026-12-28): **54 of 54 versions pass**, at 12 months and at 2,000 months. The test was
checked with three planted faults, all detected: a data file missing from a version folder, a
data file with a non-numeric row, and an output file one month short.

---

## 3. Phase gates

A phase is done when every check in its row passes.

| Phase | Gate | Standards |
|---|---|---|
| 1 Skeleton | Level 0; `-help` output byte-identical to Java (since phase 9, followed by the lines for `-threads`); CLI errors match commons-cli | numerical identity (CLI) |
| 2 RNG, distributions, utilities, Config | Level 0; Level 1 for Config (all 54 versions), BinnedData, Pdf, PriorityQueue2D; Level 2 for the std and Boost.Math distributions | numerical identity (deterministic parts); distributional equivalence (components) |
| 3 Data and simple objects | Level 1 for data loaders (demographics, income, wealth, tax bands, reference prices) for v0, v4.0, v4.26; unit tests of House, the payment agreements and the market records and their orderings | numerical identity |
| 4 Agents | Level 1 for taxes, bank calculations and household decisions given their draws (v0, v4.0, v4.26); Level 2 for the new samplers; unit tests of what happens between agents (buying, letting, selling, inheriting, construction, demographics) | numerical identity; distributional equivalence (components) |
| 5 Markets | Level 1 for clearing and queue order on recorded bids and offers | numerical identity |
| 6 Collectors and output | Level 1 for every collector value and every output file (byte for byte) on a scripted world, for v0, v4.0, v4.26; the number format against `java.util.Formatter` | numerical identity (values and format) |
| 7 Main loop | **Level 3 against Java, 200 runs per side, every metric EQUIVALENT**; Level 4 repeatability and run isolation; Level 5 | distributional equivalence (whole model); numerical identity within C++; relational alignment |
| 8 Backend switch | the dashboard runs the C++ model (local mode); its KPIs pass the Level 3 test (Phase 8 above) | distributional equivalence |
| 9 Parallel seeds | Level 4 thread-count invariance; TSan clean | numerical identity within C++ |
| 10 Optimisation | every output file byte-identical to the phase 9 build (`same_output.py`, Phase 10 above), which carries over Levels 3 and 5, the Phase 8 KPIs and the calibration's validation loss; a change that cannot keep the output identical needs Level 3 and Level 5 again, and the validation loss within its seed-to-seed noise | numerical identity within C++ (or distributional equivalence; relational alignment) |

Current status: phases 1 to 6 pass their gates. Phase 7 passes Level 4 and Level 3 for v4.26,
v0 and v4.0 (122 of 122 EQUIVALENT each, after the desired-balance tolerance was added to both
models, see Level 3) and Level 5 for v4.26 (60 of 60 EQUIVALENT): phase 7 passes its gate.
Phase 8 passes: the dashboard runs the C++ model, and its 432 KPIs are EQUIVALENT on Java and C++
runs for v4.26, v0 and v4.0, after a revision of how CVs are compared (Phase 8 above).
Phase 9 passes: the output is identical at any number of threads, and TSan reports no race
(Level 4, phase 9 checks). Phase 10 passes: every output file is byte-identical to the phase 9
build's (Phase 10 above).

---

## 4. When a check fails

1. **Level 1** (deterministic): the failure names the row, its inputs and both values. Reproduce
   it in a focused test, fix the C++, keep the test.
2. **Level 2** (sampler): check the parameters against the distribution's definition in both
   libraries; compare a histogram of draws with the exact probabilities.
3. **Level 3** (whole model): look at which metrics are DIFFERENT and in which direction, find the
   components that drive them, and check those with Level 1 tests on recorded inputs. Plot the
   per-month means of both samples to see when they separate.
4. **Level 5** (relational): if levels agree but effects do not, look for a parameter the C++
   ignores or reads differently (Level 1 config test), or a decision whose sensitivity differs.
5. Never loosen a tolerance, widen the equivalence margin or regenerate a Java reference to make a
   check pass.

---

## 5. Recipes

Run one Java simulation: `./run-java.sh --help`.

Java sample for Level 3 (here the self-check: seeds 1–100 against 101–200):

```bash
./mvnw -q -DskipTests compile
export S=cpp/figures/runs/stat-selfcheck; mkdir -p $S/configs
# exported, not pasted into the xargs command: the classpath is too long for xargs -I
export CP=$(./mvnw -q -Dexec.classpathScope=runtime -Dexec.executable=echo -Dexec.args='%classpath' exec:exec | tail -1)
for seed in $(seq 1 200); do
  sed -e 's#"src/main/resources/#"input-data-versions/v4.26/#' -e "s/^SEED *=.*/SEED = $seed/" \
      -e 's/^\(record[A-Za-z]*\) *=.*/\1 = false/' \
      input-data-versions/v4.26/config.properties > $S/configs/seed-$seed.properties
done
seq 1 200 | xargs -P 8 -I{} sh -c 'side=$([ {} -le 100 ] && echo a || echo b);
  java -cp "$CP" housing.Model -configFile "$S/configs/seed-{}.properties" -outputFolder "$S/$side/seed-{}" -dev >/dev/null'
python3 -m scripts.python.cpp_port.stat_equivalence $S/a $S/b
```

Tool tests: `python3 -m unittest scripts.python.tests.test_stat_equivalence`.
