# An Agent-Based Model of the UK Housing Market, with a C++ port

An agent-based model (ABM) of the UK housing market, intended as a tool to inform central bank
regulatory policy. Households (owner-occupiers, renters and buy-to-let investors) buy, sell, rent
and let houses on a sale market and a rental market, borrow from a bank under a central bank's
limits, and pay tax to a government. Prices, lending and transactions emerge from their decisions.

This repository holds two implementations of the same model:

- **Java** ([`src/main/java`](src/main/java)): the reference model, with the dashboard, the
  Windows app and the calibrated input data.
- **C++** ([`cpp/`](cpp)): a C++20 port. It was 1.2–1.6× faster than Java per run up to 20,000
  households before optimisation, and phase 10 made it about 1.5× faster again (10,000 households).
  It uses about a tenth of Java's memory and can run a launch's simulations on several threads. Its outputs are statistically equivalent to Java's (122 of 122
  metrics on three versions, and the same responses to policy changes), and the dashboard can run
  it in place of Java. See [cpp/README.md](cpp/README.md).

- [Background](#background)
- [Repository map](#repository-map)
- [How to run the model](#how-to-run-the-model)
- [AWS architecture](#aws-architecture)

## Background

The model was improved by [Max Stoddard](https://www.linkedin.com/in/maxstoddard) at Imperial
College London for his BEng Computing final-year project, in collaboration with the Bank of
England (awarded First-Class Honours). The full write-up is in the
[report](docs/beng-project/Project%20Final%20Report.pdf). The original ABM it improved was written
by the Institute for New Economic Thinking at the University of Oxford, also with the Bank of
England ([GitHub](https://github.com/INET-Complexity/housing-model)), and is described in a
[Bank of England Working Paper](https://www.bankofengland.co.uk/working-paper/2016/macroprudential-policy-in-an-agent-based-model-of-the-uk-housing-market)
and the [Original Model Description](docs/old-docs/ModelDescriptionFeb16.pdf).

![ABM architecture diagram](docs/beng-project/abm%20diagram.png)

The BEng project made five contributions:

1. **Validation framework**: 20 housing and mortgage-market indicators, used to compare model
   accuracy and robustness.
2. **Performance**: caching and parallel execution, 6.13× higher throughput and 83.7% shorter
   batch runtime on a student laptop.
3. **Calibration**: Trust Region Bayesian Optimisation (TuRBO), 7.79% lower validation loss with
   99.3% fewer model runs than the original method.
4. **2024 target year**: 59 of the model's 75 parameters recalibrated to 2024 data.
5. **Full-stack application**: a graphical interface, as an AWS-hosted web application and a
   Windows executable, to configure and run experiments, compare model versions and analyse
   results without the command line.

The findings were presented to more than 20 Bank of England policymakers and analysts, and the
improvements are being adopted for policy analysis.

## Repository map

| Folder | What it holds |
|---|---|
| [`src/main/java`](src/main/java) | the Java model (the reference) |
| [`cpp/`](cpp) | the C++ port: [README](cpp/README.md), [architecture](cpp/ARCHITECTURE.md), [outputs and indicators](cpp/OUTPUTS.md), [verification](cpp/VERIFICATION.md) |
| [`dashboard/`](dashboard) | the web dashboard and the Windows desktop app ([README](dashboard/README.md)) |
| [`input-data-versions/`](input-data-versions) | the model versions: a config and input data per version, with calibration evidence |
| [`scripts/python/`](scripts/python) | calibration, validation and the C++ port's comparison tools (`cpp_port/`) |
| [`docs/`](docs) | the BEng reports, the original model description, validation and speed notes |

## How to run the model

### Windows desktop app

For the simplest workflow on 64-bit Windows 10 or 11, download the latest
`UK-Housing-Model-<version>-Setup.exe` from the [GitHub Releases](../../releases) page. It
includes the dashboard, a Java 25 runtime, the model and offline input-data snapshots. Open
**Experiments** to run either a **manual run** (a baseline and model settings) or a
**sensitivity run** (one parameter varied across a range). Results, logs and generated configs
are kept under `%APPDATA%\UK Housing Model\`.

### Local dashboard

From a local clone, the dashboard lets you choose an input-data version, configure an
experiment, monitor it and inspect the results. It needs Node.js 22 and a Java 25 JDK. From the
repository root:

```bash
./run-dashboard.sh
```

Then open http://localhost:5421 and use the Experiments page. The script installs the
dashboard's dependencies when needed, and runs compile and launch the Java model with the
repository's Maven wrapper. To run the C++ model instead, set `DASHBOARD_MODEL_BACKEND=cpp`. See
the [dashboard documentation](dashboard/README.md).

### Command line (C++)

For scripted research runs, build and run the C++ model (CMake 3.25+ and a C++20 compiler):

```bash
cmake --preset release -S cpp && cmake --build cpp/build/release
cpp/build/release/housing-model -configFile src/main/resources/config.properties -outputFolder tmp/my-run -dev
```

[cpp/README.md](cpp/README.md) covers the options, the outputs, running many seeds and comparing
with Java.

## AWS architecture

The project also produced a full-stack application for running experiments on a cloud-hosted
version of the model. It is currently offline for lack of funding. Its deployment automation is
in the [Dashboard CI workflow](.github/workflows/dashboard-ci.yml) and its API container in the
[API Dockerfile](dashboard/Dockerfile.api).

![AWS architecture diagram](docs/beng-project/aws%20architecture%20diagram.png)
