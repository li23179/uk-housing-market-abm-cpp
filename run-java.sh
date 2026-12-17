#!/usr/bin/env bash
# Run one simulation of the Java housing model from the command line.
#
# The configs in input-data-versions/<version>/config.properties point at
# "src/main/resources/..." for their data files, which holds older data. This
# script writes a copy of the chosen config whose data paths point at
# input-data-versions/<version>/ instead, applies any overrides given on the
# command line, compiles the model and runs housing.Model with that copy.
#
# Examples:
#   ./run-java.sh                                   # v4.26, seed 1, 2000 steps
#   ./run-java.sh --version v4.20 --seed 7 --steps 300
#   ./run-java.sh --sims 3 --output Results/three-runs
#   ./run-java.sh --set TARGET_POPULATION=5000 --set recordTransactions=false
set -euo pipefail

repo_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "${repo_dir}"

# The pom compiles with <maven.compiler.release>25</maven.compiler.release>.
readonly required_java_major=25

version="v4.26"
output=""
compile=true
overwrite=false
overrides=()

usage() {
  cat <<'EOF'
usage: ./run-java.sh [options]

  --version VERSION   input-data-versions/VERSION is used (default: v4.26)
  --seed N            SEED in the config (default: the config's value)
  --steps N           N_STEPS in the config (default: the config's value)
  --sims N            N_SIMS in the config (default: the config's value)
  --set KEY=VALUE     override any other config key (repeatable)
  --output DIR        results folder (default: Results/VERSION-seedSEED)
  --overwrite         replace DIR if it already exists
  --no-compile        skip "./mvnw compile" (use the existing target/classes)
  -h, --help          show this help
EOF
}

die() {
  echo "run-java: $*" >&2
  exit 1
}

# Takes the value of an option, failing clearly when it is missing.
need_value() {
  [[ $# -ge 2 && -n "$2" ]] || die "missing value for $1"
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --version)    need_value "$@"; version="$2"; shift 2 ;;
    --seed)       need_value "$@"; overrides+=("SEED=$2"); shift 2 ;;
    --steps)      need_value "$@"; overrides+=("N_STEPS=$2"); shift 2 ;;
    --sims)       need_value "$@"; overrides+=("N_SIMS=$2"); shift 2 ;;
    --set)        need_value "$@"; overrides+=("$2"); shift 2 ;;
    --output)     need_value "$@"; output="$2"; shift 2 ;;
    --overwrite)  overwrite=true; shift ;;
    --no-compile) compile=false; shift ;;
    -h|--help)    usage; exit 0 ;;
    *)            usage >&2; die "unknown option: $1" ;;
  esac
done

version_dir="input-data-versions/${version}"
source_config="${version_dir}/config.properties"
[[ -f "${source_config}" ]] || die "no config at ${source_config}"

# --- Java version check -------------------------------------------------------
command -v java >/dev/null || die "java not found; install JDK ${required_java_major} and set JAVA_HOME"
java_major="$(java -XshowSettings:properties -version 2>&1 \
  | sed -n 's/^ *java\.specification\.version = //p' | cut -d. -f1)"
[[ "${java_major}" == "${required_java_major}" ]] \
  || die "JDK ${required_java_major} required, found ${java_major:-unknown} (check JAVA_HOME)"

# --- Build the run config -----------------------------------------------------
config_dir="tmp/run-java"
mkdir -p "${config_dir}"
run_config="${config_dir}/${version}.properties"

sed "s#\"src/main/resources/#\"${version_dir}/#" "${source_config}" > "${run_config}"

for pair in ${overrides[@]+"${overrides[@]}"}; do
  [[ "${pair}" == *=* ]] || die "override must be KEY=VALUE: ${pair}"
  key="${pair%%=*}"
  value="${pair#*=}"
  [[ "${key}" =~ ^[A-Za-z_][A-Za-z0-9_]*$ ]] || die "bad config key: ${key}"
  grep -q "^${key} *=" "${run_config}" || die "config has no key ${key}"
  # Replace the whole line so the value keeps the config's "KEY = VALUE" form.
  KEY="${key}" VALUE="${value}" awk '
    BEGIN { key = ENVIRON["KEY"]; value = ENVIRON["VALUE"] }
    $0 ~ "^" key " *=" { print key " = " value; next }
    { print }
  ' "${run_config}" > "${run_config}.new"
  mv "${run_config}.new" "${run_config}"
done

# Reads a value back from the run config (after overrides).
config_value() {
  sed -n "s/^$1 *= *//p" "${run_config}" | head -1 | tr -d '[:space:]'
}
seed="$(config_value SEED)"

# Name the config after the run so several runs keep their own copies.
final_config="${config_dir}/${version}-seed${seed}.properties"
mv "${run_config}" "${final_config}"
run_config="${final_config}"

# --- Output folder --------------------------------------------------------------
[[ -n "${output}" ]] || output="Results/${version}-seed${seed}"
output="${output%/}/"
if [[ -e "${output}" ]]; then
  ${overwrite} || die "${output} exists; pass --overwrite or choose another --output"
fi

# --- Compile and resolve the classpath --------------------------------------
if ${compile}; then
  echo "[run-java] Compiling..."
  ./mvnw -q -DskipTests compile
fi
[[ -d target/classes/housing ]] || die "target/classes is missing; run without --no-compile"

echo "[run-java] Resolving classpath..."
classpath="$(./mvnw -q -Dexec.classpathScope=runtime -Dexec.executable=echo \
  -Dexec.args='%classpath' exec:exec | tail -1)"
[[ -n "${classpath}" ]] || die "could not resolve the classpath"

# --- Run ----------------------------------------------------------------------
echo "[run-java] Version: ${version}  Seed: ${seed}  Steps: $(config_value N_STEPS)  Sims: $(config_value N_SIMS)"
echo "[run-java] Config:  ${run_config}"
echo "[run-java] Output:  ${output}"

# -dev makes the model replace an existing output folder without prompting;
# the check above already asked for --overwrite in that case.
java -cp "${classpath}" housing.Model -configFile "${run_config}" -outputFolder "${output}" -dev

echo "[run-java] Done. Main results: ${output}Output-run1.csv"
