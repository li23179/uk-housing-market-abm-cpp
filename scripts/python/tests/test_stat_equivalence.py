from __future__ import annotations

import random
import tempfile
import unittest
from pathlib import Path

from scripts.python.cpp_port.stat_equivalence import (
    DIFFERENT,
    EQUIVALENT,
    EXIT_BAD_INPUT,
    EXIT_DIFFERENT,
    EXIT_EQUIVALENT,
    INCONCLUSIVE,
    compare_metric,
    compare_sets,
    holm_adjust,
    main,
    read_run,
    t_cdf,
    t_quantile,
)

# Two-sided 95% critical values of Student's t from standard tables.
T_TABLE_975 = {1: 12.706, 2: 4.303, 5: 2.571, 10: 2.228, 30: 2.042, 100: 1.984}
TABLE_TOLERANCE = 5e-4
SEED = 12345


def gaussian_sample(rng: random.Random, n: int, mean: float, sd: float) -> list[float]:
    return [rng.gauss(mean, sd) for _ in range(n)]


class StudentTTest(unittest.TestCase):
    def test_cdf_is_symmetric_and_centred(self) -> None:
        for df in (1, 3.5, 30):
            self.assertAlmostEqual(t_cdf(0.0, df), 0.5, places=12)
            self.assertAlmostEqual(t_cdf(1.3, df) + t_cdf(-1.3, df), 1.0, places=12)

    def test_cauchy_case_has_closed_form(self) -> None:
        # df = 1 is the Cauchy distribution: P(T <= 1) = 3/4.
        self.assertAlmostEqual(t_cdf(1.0, 1), 0.75, places=12)

    def test_quantiles_match_tables(self) -> None:
        for df, expected in T_TABLE_975.items():
            self.assertAlmostEqual(t_quantile(0.975, df), expected, delta=TABLE_TOLERANCE)


class HolmTest(unittest.TestCase):
    def test_known_adjustment(self) -> None:
        # Sorted p: 0.01, 0.02, 0.04 -> 3*0.01, max(.., 2*0.02), max(.., 1*0.04).
        self.assertEqual(holm_adjust([0.04, 0.01, 0.02]), [0.04, 0.03, 0.04])

    def test_capped_at_one(self) -> None:
        self.assertEqual(holm_adjust([0.6, 0.7]), [1.0, 1.0])


class CompareMetricTest(unittest.TestCase):
    def setUp(self) -> None:
        self.rng = random.Random(SEED)

    def test_same_distribution_with_many_runs_is_equivalent(self) -> None:
        a = gaussian_sample(self.rng, 400, 100.0, 5.0)
        b = gaussian_sample(self.rng, 400, 100.0, 5.0)
        self.assertEqual(compare_metric("x", a, b, 0.05, 0.5).status, EQUIVALENT)

    def test_shift_of_two_sd_is_different(self) -> None:
        a = gaussian_sample(self.rng, 50, 100.0, 5.0)
        b = gaussian_sample(self.rng, 50, 110.0, 5.0)
        results = compare_sets({"x": a}, {"x": b}, 0.05, 0.5)
        self.assertEqual(results[0].status, DIFFERENT)

    def test_too_few_runs_is_inconclusive(self) -> None:
        a = gaussian_sample(self.rng, 4, 100.0, 5.0)
        b = gaussian_sample(self.rng, 4, 100.0, 5.0)
        self.assertEqual(compare_metric("x", a, b, 0.05, 0.5).status, INCONCLUSIVE)

    def test_constants(self) -> None:
        self.assertEqual(compare_metric("x", [3.0] * 5, [3.0] * 5, 0.05, 0.5).status, EQUIVALENT)
        self.assertEqual(compare_metric("x", [3.0] * 5, [4.0] * 5, 0.05, 0.5).status, DIFFERENT)

    def test_ci_is_reported_in_reference_sd_units(self) -> None:
        a = gaussian_sample(self.rng, 200, 0.0, 2.0)
        b = [x + 1.0 for x in gaussian_sample(self.rng, 200, 0.0, 2.0)]
        result = compare_metric("x", a, b, 0.05, 0.5)
        self.assertLess(result.ci_low_in_sd, result.diff_in_sd)
        self.assertLess(result.diff_in_sd, result.ci_high_in_sd)
        self.assertAlmostEqual(result.diff_in_sd, 0.5, delta=0.2)


class EndToEndTest(unittest.TestCase):
    """Writes small Output-run1.csv files in the model's format and runs the CLI."""

    def write_runs(self, root: Path, n: int, shift: float, rng: random.Random) -> None:
        for seed in range(n):
            run = root / f"seed-{seed}"
            run.mkdir(parents=True)
            level = rng.gauss(100.0, 5.0) + shift
            rows = ["Model time; Price; Flag"]
            rows += [f"{t}; {level + rng.gauss(0.0, 1.0):.4f}; true" for t in range(30)]
            (run / "Output-run1.csv").write_text("\n".join(rows) + "\n", encoding="utf-8")

    def run_cli(self, shift: float, n: int = 120) -> int:
        rng = random.Random(SEED)
        with tempfile.TemporaryDirectory() as tmp:
            reference, candidate = Path(tmp) / "ref", Path(tmp) / "cand"
            self.write_runs(reference, n, 0.0, rng)
            self.write_runs(candidate, n, shift, rng)
            return main([str(reference), str(candidate), "--window-start", "10",
                         "--window-end", "30", "--stats", "mean"])

    def test_window_and_non_numeric_columns(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "Output-run1.csv"
            path.write_text("Model time; Price; Flag\n0; 1.0; true\n1; 2.0; false\n2; NaN; true\n",
                            encoding="utf-8")
            self.assertEqual(read_run(path, 1, 3), {"Price": [2.0]})

    def test_identical_distributions_pass(self) -> None:
        self.assertEqual(self.run_cli(shift=0.0), EXIT_EQUIVALENT)

    def test_shifted_candidate_fails(self) -> None:
        self.assertEqual(self.run_cli(shift=10.0), EXIT_DIFFERENT)

    def test_missing_runs_is_bad_input(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(main([tmp, tmp]), EXIT_BAD_INPUT)


if __name__ == "__main__":
    unittest.main()
