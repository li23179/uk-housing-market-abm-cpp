#!/usr/bin/env bash
# Runs the tests one porting phase at a time, with a heading before each phase.
#
# Every test carries a CTest label phase1, phase2, ... (Catch2 tags [phaseN], see
# tests/CMakeLists.txt). This script finds those labels and runs `ctest -L ^phaseN$` for each.
#
# Usage, from cpp/:
#   tests/run_by_phase.sh                      # the ci build (default)
#   tests/run_by_phase.sh --preset ubsan       # another preset
#   tests/run_by_phase.sh --preset ci -R bank  # extra arguments go to ctest
# Or through CMake: cmake --build --preset ci --target test-by-phase
set -uo pipefail

cd "$(dirname "$0")/.." || exit 2   # cpp/, where CMakePresets.json is

phase_title() {
  case "$1" in
    1) echo "skeleton and command line" ;;
    2) echo "Config, utilities, random numbers and distributions" ;;
    3) echo "input data and simple model objects" ;;
    4) echo "agents" ;;
    5) echo "markets" ;;
    6) echo "collectors" ;;
    7) echo "main loop" ;;
    8) echo "backend switch" ;;
    9) echo "parallel seeds" ;;
    10) echo "optimisation" ;;
    *) echo "" ;;
  esac
}

args=("$@")
[[ ${#args[@]} -eq 0 ]] && args=(--preset ci)

phases=$(ctest "${args[@]}" --print-labels 2>/dev/null | sed -n 's/^ *phase\([0-9][0-9]*\)$/\1/p' | sort -n)
if [[ -z "$phases" ]]; then
  echo "No phase labels found. Configure and build first, e.g.:" >&2
  echo "  cmake --preset ci && cmake --build --preset ci" >&2
  exit 2
fi

summary=()
failed=0
for n in $phases; do
  title=$(phase_title "$n")
  echo
  echo "=== Phase $n${title:+: $title} ==="
  out=$(ctest "${args[@]}" -L "^phase$n\$" 2>&1)
  status=$?
  # Drop ctest's per-run preamble and footer; keep the test lines and any failure output.
  echo "$out" | grep -v -E '^(Test project |Label Time Summary:|Total Test time| *Start |$)' \
              | grep -v -E '^phase[0-9]+ +=|^[a-z-]+ += +[0-9.]+ sec'
  result=$(echo "$out" | grep -E 'tests passed' | tail -1)
  summary+=("Phase $n: ${result:-no result}")
  [[ $status -ne 0 ]] && failed=1
done

echo
echo "=== Summary ==="
printf '%s\n' "${summary[@]}"
exit $failed
