# UK Housing Market ABM: a verified C++ port

A C++20 port of an agent-based model (ABM) of the UK housing market built with the Bank of England,
together with the evidence that it behaves like the original Java model. This is an MSc individual
project.

In the model, households (owner-occupiers, renters and buy-to-let investors) buy, sell, rent and
let houses on a sale market and a rental market. They borrow from a bank under a central bank's
limits and pay tax to a government. Prices, lending and transactions emerge from their decisions.

| | Java (reference) | C++ (this project) |
|---|---|---|
| Code | [`src/main/java`](src/main/java) | [`cpp/`](cpp) |
| Speed | baseline | 1.2–1.6× faster per run before optimisation, then about 1.5× faster again (10,000 households) |
| Memory | baseline | about a tenth of Java's |
| Parallel runs | one per process | `-threads N` runs a launch's simulations in parallel |
| Output | | the same files and columns; statistically equivalent results |

## Contents

- [Results](#results)
- [Quick start](#quick-start)
- [Repository map](#repository-map)
- [Background](#background)
- [Other ways to run the model](#other-ways-to-run-the-model)

## Results

The C++ port draws different random numbers from Java, so the same seed gives a different run. It
is therefore verified statistically, on hundreds of runs per side, as well as against Java's own
numbers wherever no randomness is involved:

| Level | What it checks | Result |
|---|---|---|
| 0. Build hygiene | no undefined behaviour or data races (warnings as errors, UBSan, ASan, TSan) | passes in CI |
| 1. Deterministic parts | each function returns what Java returns for the same inputs | exact, or within 1e-13 relative |
| 2. Random draws | each draw comes from the same distribution (KS and chi-square tests) | passes |
| 3. Whole model | the mean and volatility of every output are equivalent (TOST, ±0.5 SD, 200 runs per side) | 122 of 122 equivalent for v4.26, v0 and v4.0 |
| 3b. Trajectories | the burn-in path and the settled dynamics match (400 runs per side) | 789 of 789 equivalent for v4.26, v0 and v4.0 |
| 4. C++ against itself | a run depends only on its config and seed, whatever the thread count | identical output |
| 5. Policy responses | four policy changes move the 15 core indicators the same way in both models | 60 of 60 equivalent, none of opposite sign |

The tests were shown to catch errors by planting bugs on purpose. The method, every result and the
one real discrepancy found (and fixed) are in [cpp/VERIFICATION.md](cpp/VERIFICATION.md). The
figures are in [cpp/figures/](cpp/figures), with a set prepared for the report in
[cpp/figures/report/](cpp/figures/report).

## Quick start

Needs CMake 3.25+ and a C++20 compiler (Apple clang 15+, GCC 12+ or Clang 15+). From the repository
root:

```bash
cmake -S cpp --preset release && cmake --build cpp/build/release      # build
ctest --test-dir cpp/build/release                                      # test (about a minute)
cpp/build/release/housing-model -configFile src/main/resources/config.properties -outputFolder tmp/my-run -dev
```

A run of 2,000 months with 10,000 households takes about 9 seconds. To run many seeds of a model
version, with parameters changed on the command line:

```bash
python3 -m scripts.python.cpp_port.run_seeds --model cpp --version v4.26 --seeds 1-50 \
    --out tmp/my-batch --set CENTRAL_BANK_LTV_HARD_MAX_FTB=0.75
```

[cpp/README.md](cpp/README.md) covers the options, the outputs, the tests and the comparison with
Java.

## Repository map

| Folder | What it holds |
|---|---|
| [`cpp/`](cpp) | the C++ port: [README](cpp/README.md), [architecture](cpp/ARCHITECTURE.md), [outputs and core indicators](cpp/OUTPUTS.md), [verification](cpp/VERIFICATION.md), [figures](cpp/figures) |
| [`scripts/python/cpp_port/`](scripts/python/cpp_port) | the tools that run both models and compare them (`run_seeds`, `stat_equivalence`, `trajectory_equivalence`, `relational_alignment`, `report_figures`, …) |
| [`src/main/java`](src/main/java) | the Java model, the reference implementation |
| [`src/main/resources`](src/main/resources) | the default config and input data |
| [`input-data-versions/`](input-data-versions) | the model versions: a config and input data per version, with calibration evidence |
| [`dashboard/`](dashboard) | the web dashboard and Windows desktop app ([README](dashboard/README.md)); it can run either model |
| [`scripts/python/`](scripts/python) | calibration, validation and experiment scripts from the earlier projects |
| [`docs/`](docs) | the original model description, the BEng reports, validation and Java speed notes |

## Background

The original model was written by the Institute for New Economic Thinking at the University of
Oxford, with the Bank of England ([GitHub](https://github.com/INET-Complexity/housing-model)). It is
described in a
[Bank of England Working Paper](https://www.bankofengland.co.uk/working-paper/2016/macroprudential-policy-in-an-agent-based-model-of-the-uk-housing-market)
and the [Original Model Description](docs/old-docs/ModelDescriptionFeb16.pdf).

![ABM architecture diagram](docs/beng-project/abm%20diagram.png)

This repository builds on [Max Stoddard](https://www.linkedin.com/in/maxstoddard)'s BEng Computing
final-year project at Imperial College London, also with the Bank of England
([report](docs/beng-project/Project%20Final%20Report.pdf)). That project added:

1. **Validation framework**: 20 housing and mortgage-market indicators to measure accuracy and
   robustness.
2. **Java performance**: caching and parallel execution, 6.13× higher throughput.
3. **Calibration**: Trust Region Bayesian Optimisation (TuRBO), 7.79% lower validation loss with
   99.3% fewer model runs.
4. **2024 target year**: 59 of the 75 parameters recalibrated to 2024 data.
5. **Full-stack application**: a dashboard, as an AWS web application and a Windows executable, to
   configure and run experiments without the command line.

The C++ port keeps all of this: it reads the same configs and input data, so the calibrated
versions and the validation carry over, and the dashboard can run it in place of Java.

## Other ways to run the model

### Windows desktop app

On 64-bit Windows 10 or 11, download the latest `UK-Housing-Model-<version>-Setup.exe` from
[GitHub Releases](../../releases). It includes the dashboard, a Java 25 runtime, the model and
offline input data. Open **Experiments** for a **manual run** (a baseline and model settings) or a
**sensitivity run** (one parameter varied across a range). Results, logs and generated configs are
kept under `%APPDATA%\UK Housing Model\`.

### Local dashboard

Needs Node.js 22 and a Java 25 JDK. From the repository root:

```bash
./run-dashboard.sh                                  # Java model
DASHBOARD_MODEL_BACKEND=cpp ./run-dashboard.sh      # C++ model
```

Then open http://localhost:5421 and use the Experiments page. See the
[dashboard documentation](dashboard/README.md).

### Java from the command line

Needs a Java 25 JDK. The script compiles with the Maven wrapper and points the version's data
paths at its folder:

```bash
./run-java.sh --version v4.26 --seed 7 --steps 300 --set TARGET_POPULATION=5000
./run-java.sh --help                                # every option
```

### AWS

The BEng project also deployed the dashboard on AWS. It is offline for lack of funding. Its
deployment automation is in the [Dashboard CI workflow](.github/workflows/dashboard-ci.yml) and its
API container in the [API Dockerfile](dashboard/Dockerfile.api).

![AWS architecture diagram](docs/beng-project/aws%20architecture%20diagram.png)
