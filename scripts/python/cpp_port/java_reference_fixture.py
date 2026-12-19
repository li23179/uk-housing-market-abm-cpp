#!/usr/bin/env python3
"""Build the Java reference fixture that the C++ unit tests compare against.

    python3 -m scripts.python.cpp_port.java_reference_fixture            # writes cpp/tests/fixtures/java-reference.tar.xz
    python3 -m scripts.python.cpp_port.java_reference_fixture --check    # rebuild and fail if it would change

It runs Java programs from src/test/java/reference (and src/test/java/housing) with the repository root as working
directory, so every file path recorded in the dumps is repository-relative:

  utilities/  UtilitiesReferenceDump: BinnedDataDouble and Pdf on the 1-D input files of the
              --versions configs, and a replayable PriorityQueue2D operation trace
  config/     ConfigReferenceDump: every field of housing.Config for every
              input-data-versions/*/config.properties
  data/       DataReferenceDump, once per --versions config (the data classes load one config
              per JVM): demographics, income given age, wealth given income, tax and national
              insurance bands, reference prices
  agents/     housing.AgentReferenceDump, once per --versions config: taxes, the bank's mortgage
              calculations and limits, and every household decision given its random draws
  markets/    housing.MarketReferenceDump, once per --versions config: the sale and rental markets
              on scripted offers and bids, with the draws their clearing made
  collectors/ housing.CollectorReferenceDump, once per --versions config: the collectors on a
              scripted world of households, a bank and both markets (<version>.csv), and the
              output files they wrote (<version>/)
  format/     reference.FormatReferenceDump: java.util.Formatter's output for the conversions
              the output files use, on a spread of numbers

Only deterministic code is dumped (decisions are dumped given their draws, from a scripted
generator). The C++ port does not reproduce Java's random numbers or maths
library (see cpp/VERIFICATION.md), so random streams are checked statistically instead.

The archive is deterministic (sorted entries, zero timestamps and owners), so rebuilding from the
same Java code gives the same bytes, and --check can prove the committed fixture is current.
"""

from __future__ import annotations

import argparse
import io
import json
import re
import sys
import tarfile
import tempfile
from pathlib import Path

from scripts.python.cpp_port.golden_master import (
    REPO_ROOT,
    REQUIRED_JAVA_MAJOR,
    VERSIONS_DIR,
    build_and_classpath,
    git_state,
    java_bin,
    java_major,
    java_version,
    run,
)

FIXTURE = REPO_ROOT / "cpp" / "tests" / "fixtures" / "java-reference.tar.xz"
DEFAULT_VERSIONS = ("v0", "v4.0", "v4.26")
DEFAULT_QUEUE_STEPS = 5_000
# 1-D binned input files that utilities.BinnedDataDouble / Pdf read directly
BINNED_KEYS = ("DATA_AGE_DISTRIBUTION", "DATA_INITIAL_SALE_MARKUP_DIST", "DATA_INITIAL_RENT_MARKUP_DIST",
               "DATA_BTL_PROBABILITY")
RESOURCE_VALUE = re.compile(r'^\s*(\w+)\s*=\s*"src/main/resources/([^"]+)"', re.MULTILINE)


def binned_files(version: str) -> list[str]:
    """Repository-relative paths of the version's 1-D binned input files."""
    text = (VERSIONS_DIR / version / "config.properties").read_text(encoding="utf-8")
    files = []
    for key, name in RESOURCE_VALUE.findall(text):
        candidate = VERSIONS_DIR / version / name
        if key in BINNED_KEYS and candidate.exists():
            files.append(candidate.relative_to(REPO_ROOT).as_posix())
    return files


def java(classpath: str, main_class: str, *args: str) -> None:
    result = run([java_bin(), "-cp", classpath, main_class, *args])
    if result.returncode != 0:
        sys.exit(f"{main_class} failed:\n{result.stdout}\n{result.stderr}")


def build_tree(stage: Path, classpath: str, versions: list[str], steps: int) -> list[list[str]]:
    commands = []

    util_args = [str(stage / "utilities"), "--steps", str(steps)]
    for version in versions:
        for path in binned_files(version):
            util_args += ["--binned", path]
    java(classpath, "reference.UtilitiesReferenceDump", *util_args)
    commands.append(["reference.UtilitiesReferenceDump", *util_args[1:]])

    for version in versions:
        data_args = [str(stage / "data" / f"{version}.csv"),
                     (VERSIONS_DIR / version / "config.properties").relative_to(REPO_ROOT).as_posix(),
                     (VERSIONS_DIR / version).relative_to(REPO_ROOT).as_posix()]
        java(classpath, "reference.DataReferenceDump", *data_args)
        commands.append(["reference.DataReferenceDump", f"data/{version}.csv", *data_args[1:]])
        agent_args = [str(stage / "agents" / f"{version}.csv"), *data_args[1:]]
        java(classpath, "housing.AgentReferenceDump", *agent_args)
        commands.append(["housing.AgentReferenceDump", f"agents/{version}.csv", *agent_args[1:]])
        market_args = [str(stage / "markets" / f"{version}.csv"), *data_args[1:]]
        java(classpath, "housing.MarketReferenceDump", *market_args)
        commands.append(["housing.MarketReferenceDump", f"markets/{version}.csv", *market_args[1:]])
        collector_args = [str(stage / "collectors" / f"{version}.csv"), str(stage / "collectors" / version),
                          *data_args[1:]]
        java(classpath, "housing.CollectorReferenceDump", *collector_args)
        commands.append(["housing.CollectorReferenceDump", f"collectors/{version}.csv", f"collectors/{version}",
                         *data_args[1:]])

    java(classpath, "reference.FormatReferenceDump", str(stage / "format" / "format.csv"))
    commands.append(["reference.FormatReferenceDump", "format/format.csv"])

    configs = sorted(p.relative_to(REPO_ROOT).as_posix() for p in VERSIONS_DIR.glob("*/config.properties"))
    java(classpath, "reference.ConfigReferenceDump", str(stage / "config" / "config_values.csv"), *configs)
    commands.append(["reference.ConfigReferenceDump", "config/config_values.csv", *configs])
    return commands


def pack(stage: Path) -> bytes:
    """Deterministic tar.xz of the staging directory."""
    buffer = io.BytesIO()
    with tarfile.open(fileobj=buffer, mode="w:xz", format=tarfile.PAX_FORMAT) as tar:
        for path in sorted(p for p in stage.rglob("*") if p.is_file()):
            info = tarfile.TarInfo(path.relative_to(stage).as_posix())
            data = path.read_bytes()
            info.size = len(data)
            info.mtime = 0
            info.mode = 0o644
            info.uid = info.gid = 0
            info.uname = info.gname = ""
            tar.addfile(info, io.BytesIO(data))
    return buffer.getvalue()


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--versions", default=",".join(DEFAULT_VERSIONS))
    parser.add_argument("--queue-steps", type=int, default=DEFAULT_QUEUE_STEPS)
    parser.add_argument("--output", type=Path, default=FIXTURE)
    parser.add_argument("--check", action="store_true", help="fail if the fixture would change")
    parser.add_argument("--allow-any-java", action="store_true", help=f"skip the JDK {REQUIRED_JAVA_MAJOR} check")
    args = parser.parse_args(argv)

    version_text = java_version()
    if java_major(version_text) != REQUIRED_JAVA_MAJOR and not args.allow_any_java:
        sys.exit(f"JDK {REQUIRED_JAVA_MAJOR} required, found: {version_text.splitlines()[0]}")

    versions = [v.strip() for v in args.versions.split(",") if v.strip()]
    classpath = build_and_classpath()
    with tempfile.TemporaryDirectory() as tmp:
        stage = Path(tmp)
        commands = build_tree(stage, classpath, versions, args.queue_steps)
        manifest = {
            "java": version_text.splitlines(),
            "git": git_state(),
            "versions": versions,
            "commands": commands,
        }
        # The manifest is informational and excluded from --check (it names the commit).
        (stage / "MANIFEST.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        data = pack(stage)

    if args.check:
        if not args.output.exists():
            sys.exit(f"{args.output} does not exist")
        if not same_payload(args.output.read_bytes(), data):
            print(f"{args.output} is out of date: rebuild it with this script", file=sys.stderr)
            return 1
        print(f"{args.output} is up to date")
        return 0

    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(data)
    print(f"wrote {args.output.relative_to(REPO_ROOT)} ({len(data) / 1e6:.2f} MB)")
    return 0


def same_payload(a: bytes, b: bytes) -> bool:
    """Compare two fixtures' files, ignoring MANIFEST.json."""

    def files(blob: bytes) -> dict[str, bytes]:
        with tarfile.open(fileobj=io.BytesIO(blob), mode="r:xz") as tar:
            return {m.name: tar.extractfile(m).read() for m in tar.getmembers()
                    if m.isfile() and m.name != "MANIFEST.json"}

    return files(a) == files(b)


if __name__ == "__main__":
    sys.exit(main())
