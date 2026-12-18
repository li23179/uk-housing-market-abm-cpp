# C++ port of the housing model

A C++20 port of the Java model in [`src/main/java`](../src/main/java). The port aims for the same
model behaviour as Java, checked statistically, not for the same numbers bit for bit: it uses
standard C++ (`std::mt19937_64` and the `<random>` distributions, `<cmath>`) and Boost.Math (for
inverse CDFs, which `<random>` lacks) rather than
re-implementing Java's libraries. How it is
verified, level by level and phase by phase, is in [VERIFICATION.md](VERIFICATION.md).

**Status: Phase 2 (random numbers, distributions, utilities, Config).** The executable accepts the
same command-line options as the Java model, but does not run the simulation yet.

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
    utilities/         BinnedData, Pdf, PriorityQueue2D, CSV and number parsing
  tests/
    cli/ config/ utilities/   tests, mirroring src/
    random/            how the std and Boost.Math distributions are called
    support/           reading the Java reference dumps; goodness-of-fit statistics
    fixtures/java-reference.tar.xz   Java reference dumps (deterministic parts only)
    fixtures/java_help.txt           `housing.Model -help` output captured from Java
```

Later phases add `src/data`, `src/housing` and `src/collectors`, mirroring the Java packages.
