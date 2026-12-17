#!/usr/bin/env python3
"""Generate the Java golden master that the C++ port is verified against.

Run from the repository root with JDK 25 active:

    python3 -m scripts.python.cpp_port.golden_master
    python3 -m scripts.python.cpp_port.golden_master --check-against tmp/golden-master

It builds the Java model, then writes into --output-dir (default tmp/golden-master/):

  model/short/<version>/seed-<k>/   300 steps, every record* output on, transactions from month 0
  model/long/<version>/seed-<k>/    2000 steps, aggregate outputs only (Output-run1 + core indicators)
  model/multisim/<version>/seed-1/  N_SIMS=3 in one process, 300 steps, every output on
  rng/                              RngReferenceDump output (MersenneTwister, distributions, math functions)
  configs/                          the exact config files that were run
  MANIFEST.json                     git commit, Java version, cases and commands
  SHA256SUMS                        checksum of every generated file

Config data paths are rewritten to repository-relative paths, so the outputs (including the copy of
the config the model writes into each output folder) are identical on every machine.

--check-against DIR regenerates and compares checksums with an earlier golden master: this is the
"the golden master can be recreated exactly" check.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor, as_completed
from dataclasses import asdict, dataclass, field
from datetime import datetime, timezone
from pathlib import Path

from scripts.python.helpers.common.abm_policy_sweep import apply_property_overrides

REPO_ROOT = Path(__file__).resolve().parents[3]
VERSIONS_DIR = REPO_ROOT / "input-data-versions"
DEFAULT_VERSIONS = ("v0", "v4.0", "v4.26")
DEFAULT_SEEDS = tuple(range(1, 9))
SHORT_STEPS = 300
LONG_STEPS = 2000
MULTISIM_VERSION = "v4.26"
MULTISIM_N_SIMS = 3
REQUIRED_JAVA_MAJOR = 25
RESOURCE_PATH_PATTERN = re.compile(r'"src/main/resources/([^"]+)"')
RECORD_KEY_PATTERN = re.compile(r"^(record\w+)\s*=", re.MULTILINE)


@dataclass
class Case:
    tier: str
    version: str
    seed: int
    overrides: dict[str, str]
    config_path: Path = field(default=Path())
    output_dir: Path = field(default=Path())


def run(cmd: list[str], **kwargs) -> subprocess.CompletedProcess:
    return subprocess.run(cmd, cwd=REPO_ROOT, text=True, capture_output=True, check=False, **kwargs)


def java_bin() -> str:
    home = os.environ.get("JAVA_HOME")
    return str(Path(home) / "bin" / "java") if home else "java"


def java_version() -> str:
    result = run([java_bin(), "-version"])
    return (result.stderr or result.stdout).strip()


def java_major(version_text: str) -> int | None:
    match = re.search(r'version "(\d+)', version_text)
    return int(match.group(1)) if match else None


def git_state() -> dict[str, object]:
    commit = run(["git", "rev-parse", "HEAD"]).stdout.strip()
    status = run(["git", "status", "--porcelain", "--", "src", "pom.xml", "input-data-versions"]).stdout.strip()
    return {"commit": commit, "dirty": bool(status), "dirtyFiles": status.splitlines()}


def build_and_classpath() -> str:
    mvnw = str(REPO_ROOT / "mvnw")
    build = run([mvnw, "-q", "-DskipTests", "test-compile"])
    if build.returncode != 0:
        sys.exit(f"Maven build failed:\n{build.stdout}\n{build.stderr}")
    cp = run([mvnw, "-q", "-Dexec.classpathScope=test", "-Dexec.executable=echo",
              "-Dexec.args=%classpath", "exec:exec"])
    lines = [line for line in cp.stdout.splitlines() if ".jar" in line]
    if cp.returncode != 0 or not lines:
        sys.exit(f"Failed to resolve classpath:\n{cp.stdout}\n{cp.stderr}")
    return lines[-1].strip()


def rewrite_resource_paths(config_text: str, version: str) -> str:
    """Same rule as abm_policy_sweep.rewrite_version_resource_paths, but repo-relative."""

    def replace(match: re.Match[str]) -> str:
        candidate = VERSIONS_DIR / version / match.group(1)
        if candidate.exists():
            return f'"{candidate.relative_to(REPO_ROOT).as_posix()}"'
        return match.group(0)

    return RESOURCE_PATH_PATTERN.sub(replace, config_text)


def materialize_config(case: Case, configs_dir: Path) -> Path:
    source = (VERSIONS_DIR / case.version / "config.properties").read_text(encoding="utf-8")
    text = rewrite_resource_paths(source, case.version)
    text = apply_property_overrides(text, case.overrides)
    path = configs_dir / case.tier / case.version / f"seed-{case.seed}" / "config.properties"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")
    return path


def record_overrides(version: str, enabled: bool, keep_on: tuple[str, ...] = ()) -> dict[str, str]:
    text = (VERSIONS_DIR / version / "config.properties").read_text(encoding="utf-8")
    keys = RECORD_KEY_PATTERN.findall(text)
    return {key: "true" if (enabled or key in keep_on) else "false" for key in keys}


def build_cases(versions: list[str], seeds: list[int]) -> list[Case]:
    cases: list[Case] = []
    for version in versions:
        for seed in seeds:
            short = {"SEED": str(seed), "N_STEPS": str(SHORT_STEPS), "N_SIMS": "1",
                     "TIME_TO_START_RECORDING_TRANSACTIONS": "0", **record_overrides(version, True)}
            cases.append(Case("short", version, seed, short))
            long = {"SEED": str(seed), "N_STEPS": str(LONG_STEPS), "N_SIMS": "1",
                    **record_overrides(version, False, keep_on=("recordCoreIndicators",))}
            cases.append(Case("long", version, seed, long))
    if MULTISIM_VERSION in versions:
        multisim = {"SEED": "1", "N_STEPS": str(SHORT_STEPS), "N_SIMS": str(MULTISIM_N_SIMS),
                    "TIME_TO_START_RECORDING_TRANSACTIONS": "0", **record_overrides(MULTISIM_VERSION, True)}
        cases.append(Case("multisim", MULTISIM_VERSION, 1, multisim))
    return cases


def run_case(case: Case, classpath: str) -> tuple[Case, str | None]:
    case.output_dir.mkdir(parents=True, exist_ok=True)
    cmd = [java_bin(), "-cp", classpath, "housing.Model",
           "-configFile", case.config_path.relative_to(REPO_ROOT).as_posix(),
           "-outputFolder", case.output_dir.as_posix() + "/", "-dev"]
    result = run(cmd)
    if result.returncode != 0 or "Exception" in result.stderr:
        return case, f"exit {result.returncode}\n{result.stdout[-2000:]}\n{result.stderr[-4000:]}"
    return case, None


def sha256_tree(root: Path) -> dict[str, str]:
    sums: dict[str, str] = {}
    for path in sorted(p for p in root.rglob("*") if p.is_file()):
        rel = path.relative_to(root).as_posix()
        if rel in ("SHA256SUMS", "MANIFEST.json"):
            continue
        sums[rel] = hashlib.sha256(path.read_bytes()).hexdigest()
    return sums


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--output-dir", type=Path, default=REPO_ROOT / "tmp" / "golden-master")
    parser.add_argument("--versions", default=",".join(DEFAULT_VERSIONS))
    parser.add_argument("--seeds", default=",".join(map(str, DEFAULT_SEEDS)))
    parser.add_argument("--workers", type=int, default=max(1, min(8, (os.cpu_count() or 2) - 1)))
    parser.add_argument("--rng-count", type=int, default=10_000)
    parser.add_argument("--check-against", type=Path, help="compare checksums with an earlier golden master")
    parser.add_argument("--allow-any-java", action="store_true", help=f"skip the JDK {REQUIRED_JAVA_MAJOR} check")
    parser.add_argument("--force", action="store_true", help="overwrite a non-empty output directory")
    args = parser.parse_args()

    out: Path = args.output_dir.resolve()
    versions = [v.strip() for v in args.versions.split(",") if v.strip()]
    seeds = [int(s) for s in args.seeds.split(",") if s.strip()]
    for version in versions:
        if not (VERSIONS_DIR / version / "config.properties").exists():
            sys.exit(f"Unknown version: {version}")

    jv = java_version()
    if java_major(jv) != REQUIRED_JAVA_MAJOR and not args.allow_any_java:
        sys.exit(f"JDK {REQUIRED_JAVA_MAJOR} required (set JAVA_HOME), found:\n{jv}")
    git = git_state()
    if git["dirty"]:
        print("WARNING: model sources have uncommitted changes; the golden master will not match any commit.")

    if out.exists() and any(out.iterdir()):
        if not args.force:
            sys.exit(f"{out} is not empty (use --force to overwrite)")
        shutil.rmtree(out)
    out.mkdir(parents=True)

    print("Building Java model ...")
    classpath = build_and_classpath()

    cases = build_cases(versions, seeds)
    for case in cases:
        case.config_path = materialize_config(case, out / "configs")
        case.output_dir = out / "model" / case.tier / case.version / f"seed-{case.seed}"

    print(f"Running {len(cases)} model cases with {args.workers} workers ...")
    failures: list[str] = []
    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        futures = [pool.submit(run_case, case, classpath) for case in cases]
        for done, future in enumerate(as_completed(futures), 1):
            case, error = future.result()
            label = f"{case.tier}/{case.version}/seed-{case.seed}"
            print(f"  [{done}/{len(cases)}] {label}: {'FAILED' if error else 'ok'}")
            if error:
                failures.append(f"{label}: {error}")
    if failures:
        print("\n".join(failures), file=sys.stderr)
        return 1

    print("Writing RNG reference dump ...")
    rng_cmd = [java_bin(), "-cp", classpath, "reference.RngReferenceDump", str(out / "rng"),
               "--count", str(args.rng_count)]
    for version in versions:
        rng_cmd += ["--config", (VERSIONS_DIR / version / "config.properties").relative_to(REPO_ROOT).as_posix()]
    rng = run(rng_cmd)
    if rng.returncode != 0:
        sys.exit(f"RNG dump failed:\n{rng.stdout}\n{rng.stderr}")

    sums = sha256_tree(out)
    (out / "SHA256SUMS").write_text("".join(f"{h}  {p}\n" for p, h in sums.items()), encoding="utf-8")
    manifest = {
        "createdAt": datetime.now(timezone.utc).isoformat(timespec="seconds"),
        "git": git,
        "java": jv.splitlines(),
        "versions": versions,
        "seeds": seeds,
        "rngCount": args.rng_count,
        "cases": [
            {**{k: v for k, v in asdict(c).items() if k not in ("config_path", "output_dir")},
             "config": c.config_path.relative_to(out).as_posix(),
             "output": c.output_dir.relative_to(out).as_posix()}
            for c in cases
        ],
        "fileCount": len(sums),
    }
    (out / "MANIFEST.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Golden master written to {out} ({len(sums)} files)")

    if args.check_against:
        ref_file = args.check_against.resolve() / "SHA256SUMS"
        reference = dict(reversed(line.split("  ", 1)) for line in ref_file.read_text().splitlines() if line)
        reference = {path.strip(): digest for path, digest in reference.items()}
        differing = sorted(p for p in set(sums) | set(reference) if sums.get(p) != reference.get(p))
        if differing:
            print(f"CHECK FAILED: {len(differing)} file(s) differ from {ref_file.parent}:")
            for path in differing[:50]:
                print(f"  {path}")
            return 1
        print(f"CHECK PASSED: all {len(sums)} files identical to {ref_file.parent}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
