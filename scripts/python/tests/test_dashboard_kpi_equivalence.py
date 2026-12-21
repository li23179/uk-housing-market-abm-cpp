from __future__ import annotations

import csv
import io
import json
import math
import random
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from unittest import mock

from scripts.python.cpp_port import dashboard_kpi_equivalence as tool
from scripts.python.cpp_port.stat_equivalence import (
    DIFFERENT,
    EQUIVALENT,
    EXIT_DIFFERENT,
    EXIT_EQUIVALENT,
    EXIT_INCONCLUSIVE,
)

SEED = 2026
RUNS = 200
CV = "post200/core_housePriceGrowth/cv"
MEAN = "post200/core_ooLTV/mean"


def heavy_tailed_cv(rng: random.Random) -> float:
    """SD / |mean| with the mean near 0: occasionally enormous, as for house price growth."""
    return abs(rng.gauss(1.0, 0.1) / rng.gauss(0.1, 0.1))


def write_table(path: Path, rows: list[dict[str, float | None]]) -> None:
    columns = list(rows[0])
    with path.open("w", newline="", encoding="utf-8") as f:
        writer = csv.writer(f)
        writer.writerow(["run", *columns])
        for index, row in enumerate(rows):
            writer.writerow([f"seed-{index}", *("" if row[c] is None else repr(row[c]) for c in columns)])


class FakeDashboard:
    """Stands in for the dashboard's KPI dump: each run directory maps to a prepared table."""

    def __init__(self, tables: dict[Path, list[dict[str, float | None]]]) -> None:
        self.tables = tables

    def __call__(self, runs_dir: Path, out: Path) -> None:
        write_table(out, self.tables[runs_dir])


class DashboardKpiEquivalenceTest(unittest.TestCase):
    def setUp(self) -> None:
        self.rng = random.Random(SEED)
        self.tmp = tempfile.TemporaryDirectory()
        root = Path(self.tmp.name)
        self.dirs = {name: root / name for name in ("java", "cpp", "java-extra", "cpp-extra")}
        for directory in self.dirs.values():
            directory.mkdir()

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def sample(self, n: int, mean_shift: float = 0.0) -> list[dict[str, float | None]]:
        return [{CV: heavy_tailed_cv(self.rng), MEAN: self.rng.gauss(80.0 + mean_shift, 1.0)} for _ in range(n)]

    def run_tool(self, tables: dict[str, list[dict[str, float | None]]], *extra: str) -> tuple[int, dict]:
        fake = FakeDashboard({self.dirs[name]: rows for name, rows in tables.items()})
        out = Path(self.tmp.name) / "result.json"
        args = [str(self.dirs["java"]), str(self.dirs["cpp"]), "--json", str(out), *extra]
        with mock.patch.object(tool, "dump_kpis", fake), redirect_stdout(io.StringIO()):
            code = tool.main(args)
        return code, json.loads(out.read_text(encoding="utf-8"))

    def status(self, result: dict, metric: str) -> str:
        return next(r["status"] for r in result["results"] if r["metric"] == metric)

    def test_log_scale_settles_a_heavy_tailed_cv(self) -> None:
        tables = {"java": self.sample(RUNS), "cpp": self.sample(RUNS)}
        code, result = self.run_tool(tables)
        self.assertEqual(code, EXIT_EQUIVALENT)
        self.assertEqual(self.status(result, CV), EQUIVALENT)
        self.assertEqual(result["cv_scale"], "log")
        note = next(r["note"] for r in result["results"] if r["metric"] == CV)
        self.assertIn("ln(CV)", note)

    def test_log_scale_compares_logs(self) -> None:
        metrics = {CV: [math.e, 0.0, None], MEAN: [2.0, None, 3.0]}
        tool.to_log_cv(metrics)
        self.assertEqual(metrics[CV], [1.0, None, None])
        self.assertEqual(metrics[MEAN], [2.0, None, 3.0])

    def test_a_shifted_mean_is_different(self) -> None:
        tables = {"java": self.sample(RUNS), "cpp": self.sample(RUNS, mean_shift=1.0)}
        code, result = self.run_tool(tables)
        self.assertEqual(code, EXIT_DIFFERENT)
        self.assertEqual(self.status(result, MEAN), DIFFERENT)

    def test_undefined_values_are_dropped_and_counted(self) -> None:
        java, cpp = self.sample(RUNS), self.sample(RUNS)
        java[0][CV] = None
        cpp[1][CV] = None
        cpp[2][CV] = None
        code, result = self.run_tool({"java": java, "cpp": cpp})
        self.assertEqual(code, EXIT_EQUIVALENT)
        row = next(r for r in result["results"] if r["metric"] == CV)
        self.assertEqual((row["n_reference"], row["n_candidate"]), (RUNS - 1, RUNS - 2))
        self.assertIn("undefined in 1 reference and 2 candidate runs", row["note"])

    def test_a_metric_without_values_is_skipped_and_fails_the_gate(self) -> None:
        java, cpp = self.sample(RUNS), self.sample(RUNS)
        for row in cpp:
            row[CV] = None
        code, result = self.run_tool({"java": java, "cpp": cpp})
        self.assertEqual(code, EXIT_INCONCLUSIVE)
        self.assertEqual(result["skipped"], [CV])

    def test_extra_directories_are_pooled(self) -> None:
        tables = {"java": self.sample(50), "cpp": self.sample(50),
                  "java-extra": self.sample(150), "cpp-extra": self.sample(150)}
        code, result = self.run_tool(tables, "--add-reference", str(self.dirs["java-extra"]),
                                     "--add-candidate", str(self.dirs["cpp-extra"]))
        self.assertEqual(code, EXIT_EQUIVALENT)
        self.assertEqual((result["n_reference"], result["n_candidate"]), (200, 200))
        self.assertEqual(len(result["reference"]), 2)


if __name__ == "__main__":
    unittest.main()
