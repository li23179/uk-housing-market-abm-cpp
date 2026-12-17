# C++ port of the housing model

A C++20 port of the Java model in [`src/main/java`](../src/main/java), verified against the Java
golden master (see [`scripts/python/cpp_port`](../scripts/python/cpp_port) and the git tag
`java-reference-v1`).

**Status: Phase 1 (project skeleton).** The executable accepts the same command-line options as the
Java model, but does not run the simulation yet.

## Requirements

- CMake 3.25 or newer
- A C++20 compiler: Apple clang 15+, GCC 12+ or Clang 15+
- Internet access on the first configure (CMake downloads Catch2 v3.16.1, checked by SHA-256)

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

## Rules that keep results identical to Java

- **`-ffp-contract=off` must stay** (set in `CMakeLists.txt`). Without it, clang fuses `a*b + c` into a
  single-rounding fused multiply-add, which Java never does, and results differ in the last bit.
  `tests/java_semantics_test.cpp` fails if this is lost.
- **Never use `-ffast-math`** or anything that lets the compiler reorder floating-point operations.
- **Never use the `<random>` distributions** (`uniform_real_distribution`, `normal_distribution`, ...).
  They differ from commons-math3 and between standard libraries. Only the raw `std::mt19937` stream
  matches Java (for non-negative seeds).

## Layout

```
cpp/
  CMakeLists.txt       build definition
  CMakePresets.json    the presets above
  src/
    main.cpp           entry point (same options and exit codes as housing.Model)
    cli/               command-line parsing
  tests/
    cli/               command-line tests
    java_semantics_test.cpp   guards for Java-identical arithmetic
    fixtures/java_help.txt    `housing.Model -help` output captured from Java
```

Later phases add `src/rng`, `src/utilities`, `src/data`, `src/housing` and `src/collectors`,
mirroring the Java packages.
