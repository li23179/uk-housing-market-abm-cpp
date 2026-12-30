#!/usr/bin/env bash
# Rebuild every report, summary table and plot in cpp/figures from the raw runs in
# cpp/figures/runs (which git ignores; see README.md here for how to make them).
#
#     cpp/figures/regenerate.sh          # from the repository root
#
# Needs the repository's .venv with matplotlib (python3 -m venv .venv && .venv/bin/pip install
# matplotlib numpy). A comparison's exit code says whether it passed; this script records the
# report either way and only stops on bad input.
set -euo pipefail
cd "$(dirname "$0")/../.."

FIG=cpp/figures
RUNS=$FIG/runs
PY=.venv/bin/python

compare() {  # compare <command...>: run a comparison, accept exit codes 0-2 (pass, fail, inconclusive)
    local code=0
    "$@" || code=$?
    if [ "$code" -gt 2 ]; then echo "failed: $*" >&2; exit "$code"; fi
}

# Level 3: Java seeds 1-200 against C++ seeds 1001-1200, every output column.
level3() {  # level3 <name> <java dir> <cpp dir> <title>
    local out=$FIG/level3/$1
    mkdir -p "$out"
    compare python3 -m scripts.python.cpp_port.stat_equivalence "$2" "$3" \
        --json "$out/result.json" --per-run-csv "$out/per-run.csv" > "$out/result.txt"
    $PY -m scripts.python.cpp_port.plot_equivalence "$out/result.json" --out "$out/equivalence.png" --title "$4"
    $PY -m scripts.python.cpp_port.plot_distributions "$2" "$3" --out "$out/distributions" --title "$4"
}
for version in v4.26 v0 v4.0; do
    level3 "$version" "$RUNS/level3/$version/java" "$RUNS/level3/$version/cpp" \
        "$version: Java seeds 1-200 against C++ seeds 1001-1200"
done
$PY -m scripts.python.cpp_port.plot_distributions "$RUNS/level3/v4.0/java" "$RUNS/level3/v4.0/cpp" \
    --columns nBTLOwnerOccupier --out "$FIG/level3/v4.0/nBTLOwnerOccupier" --title "v4.0"

# Level 3 before the desired-balance tolerance (VERIFICATION.md, Level 3): the knife-edge.
before=$RUNS/level3/v4.26-before-tolerance
level3 v4.26-before-tolerance "$before/java" "$before/cpp" \
    "v4.26 before the desired-balance tolerance: Java seeds 1-200 against C++ seeds 1001-1200"
$PY -m scripts.python.cpp_port.plot_distributions "$before/java" "$before/cpp" --stats mean \
    --columns "nBTLOwnerOccupier,Rental AvBidPrice,nNewBTLMortgages" \
    --out "$FIG/level3/v4.26-before-tolerance/failing" --title "v4.26 before the tolerance"
compare python3 -m scripts.python.cpp_port.stat_equivalence "$before/java" "$before/cpp-nofma" \
    > "$FIG/level3/v4.26-before-tolerance/result-no-fma.txt"

# Level 3b: trajectory features. Self-checks on v0 first, then Java against C++ at n = 200 (the Level
# 3 runs) and n = 400 (with 200 more seeds per side, the pass result).
L3B=$FIG/level3b
mkdir -p "$L3B/self-check"
compare python3 -m scripts.python.cpp_port.trajectory_equivalence "$RUNS/level3/v0/java" \
    "$RUNS/dashboard-kpis/v0/java" --json "$L3B/self-check/v0-java.json" > "$L3B/self-check/v0-java.txt"
compare python3 -m scripts.python.cpp_port.trajectory_equivalence "$RUNS/level3/v0/cpp" \
    "$RUNS/dashboard-kpis/v0/cpp" --json "$L3B/self-check/v0-cpp.json" > "$L3B/self-check/v0-cpp.txt"
compare python3 -m scripts.python.cpp_port.trajectory_equivalence "$RUNS/level3/v0/cpp" \
    "$RUNS/level3b/v0/cpp" --also-reference "$RUNS/dashboard-kpis/v0/cpp" \
    --json "$L3B/self-check/v0-cpp-n400.json" > "$L3B/self-check/v0-cpp-n400.txt"
for version in v4.26 v0 v4.0; do
    mkdir -p "$L3B/$version" "$L3B/$version-n400"
    compare python3 -m scripts.python.cpp_port.trajectory_equivalence "$RUNS/level3/$version/java" \
        "$RUNS/level3/$version/cpp" --json "$L3B/$version/result.json" > "$L3B/$version/result.txt"
done
compare python3 -m scripts.python.cpp_port.trajectory_equivalence "$RUNS/level3/v0/java" "$RUNS/level3/v0/cpp" \
    --also-reference "$RUNS/dashboard-kpis/v0/java" --also-candidate "$RUNS/dashboard-kpis/v0/cpp" \
    --json "$L3B/v0-n400/result.json" > "$L3B/v0-n400/result.txt"
for version in v4.26 v4.0; do
    compare python3 -m scripts.python.cpp_port.trajectory_equivalence "$RUNS/level3/$version/java" \
        "$RUNS/level3/$version/cpp" --also-reference "$RUNS/level3b/$version/java" \
        --also-candidate "$RUNS/level3b/$version/cpp" \
        --json "$L3B/$version-n400/result.json" > "$L3B/$version-n400/result.txt"
done

# Level 5: policy effects, Java seeds 1-200 against C++ seeds 1001-1200.
out=$FIG/level5/v4.26
mkdir -p "$out"
compare python3 -m scripts.python.cpp_port.relational_alignment compare "$RUNS/level5/v4.26" \
    --json "$out/result.json" --per-seed-csv "$out/per-seed.csv" > "$out/result.txt"
$PY -m scripts.python.cpp_port.plot_relational "$out/result.json" --out-dir "$out" --title "v4.26"

# Phase 8: the dashboard's KPIs on the Level 3 runs (v0 with 200 more seeds per side). linear-cv/ is
# the first run of the gate, before CVs were compared on a log scale (VERIFICATION.md, phase 8).
# The per-run KPIs (12 MB) are not kept: --per-run-csv recomputes them from the runs in a minute.
dashboard_kpis() {  # dashboard_kpis <version> <title> [extra options...]
    local version=$1 title=$2 out=$FIG/dashboard-kpis/$1
    shift 2
    mkdir -p "$out/linear-cv"
    local sides=("$RUNS/level3/$version/java" "$RUNS/level3/$version/cpp")
    compare python3 -m scripts.python.cpp_port.dashboard_kpi_equivalence "${sides[@]}" --cv-scale linear \
        --json "$out/linear-cv/result.json" > "$out/linear-cv/result.txt"
    $PY -m scripts.python.cpp_port.plot_kpi_equivalence "$out/linear-cv/result.json" \
        --out "$out/linear-cv/equivalence.png" --title "$version, first run (linear CVs)"
    compare python3 -m scripts.python.cpp_port.dashboard_kpi_equivalence "${sides[@]}" "$@" \
        --json "$out/result.json" > "$out/result.txt"
    $PY -m scripts.python.cpp_port.plot_kpi_equivalence "$out/result.json" --out "$out/equivalence.png" \
        --title "$title"
}
dashboard_kpis v4.26 "v4.26"
dashboard_kpis v4.0 "v4.0"
dashboard_kpis v0 "v0, Java seeds 1-400 and C++ seeds 1001-1400" \
    --add-reference "$RUNS/dashboard-kpis/v0/java" --add-candidate "$RUNS/dashboard-kpis/v0/cpp"

# Run time and memory against population.
$PY -m scripts.python.cpp_port.benchmark_population plot --out "$FIG/benchmark" > "$FIG/benchmark/summary.txt"

# Figures for the MSc report (cpp/figures/report/README.md).
$PY -m scripts.python.cpp_port.report_figures --out "$FIG/report"

echo "done: $FIG"
