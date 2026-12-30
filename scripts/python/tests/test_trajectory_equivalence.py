from __future__ import annotations

import io
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

import numpy as np

from scripts.python.cpp_port.stat_equivalence import (
    EXIT_BAD_INPUT,
    EXIT_DIFFERENT,
    EXIT_EQUIVALENT,
)
from scripts.python.cpp_port.trajectory_equivalence import (
    autocorrelation,
    detrend,
    dynamics_features,
    main,
    run_metrics,
    spectral_shares,
)

SEED = 2026
MONTHS = 2001          # months 0-2000, as the model writes them
RUNS_PER_SIDE = 60
WINDOW = 1800          # months 200-1999


def ar1(rng: np.random.Generator, n: int, phi: float) -> np.ndarray:
    x = np.zeros(n)
    noise = rng.normal(size=n)
    for t in range(1, n):
        x[t] = phi * x[t - 1] + noise[t]
    return x


def write_run(path: Path, columns: dict[str, np.ndarray]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    names = list(columns)
    lines = ["Model time; " + "; ".join(names)]
    for t in range(MONTHS):
        lines.append("; ".join([str(t), *(f"{columns[n][t]:.6f}" for n in names)]))
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def make_side(root: Path, rng: np.random.Generator, phi: float, start_level: float) -> None:
    """Runs whose 'price' relaxes from start_level to 0 over ~20 months, then follows an AR(1)."""
    t = np.arange(MONTHS)
    for seed in range(RUNS_PER_SIDE):
        stationary = ar1(rng, MONTHS, phi) * np.sqrt(1 - phi * phi)  # unit variance whatever phi
        price = start_level * np.exp(-t / 20.0) + stationary
        write_run(root / f"seed-{seed}" / "Output-run1.csv",
                  {"price": price, "stock": np.full(MONTHS, 100.0)})


class FeatureTest(unittest.TestCase):
    def setUp(self) -> None:
        self.rng = np.random.default_rng(SEED)

    def test_detrend_removes_a_line(self) -> None:
        x = 3.0 + 0.5 * np.arange(100.0)
        self.assertLess(float(np.max(np.abs(detrend(x)))), 1e-9)

    def test_autocorrelation_of_ar1_is_phi_to_the_lag(self) -> None:
        x = detrend(ar1(self.rng, 200_000, 0.8))
        self.assertAlmostEqual(autocorrelation(x, 1), 0.8, delta=0.01)
        self.assertAlmostEqual(autocorrelation(x, 12), 0.8 ** 12, delta=0.02)

    def test_spectral_shares_locate_a_sine(self) -> None:
        t = np.arange(WINDOW)
        long_share, short_share = spectral_shares(np.sin(2 * np.pi * t / 300))
        self.assertGreater(long_share, 0.99)
        self.assertLess(short_share, 0.01)
        long_share, short_share = spectral_shares(np.sin(2 * np.pi * t / 6))
        self.assertLess(long_share, 0.01)
        self.assertGreater(short_share, 0.99)

    def test_white_noise_shares_follow_the_frequency_bands(self) -> None:
        # White noise spreads its variance evenly over the 900 frequencies: 14 have periods over
        # 120 months and 749 have periods under 12.
        shares = np.mean([spectral_shares(self.rng.normal(size=WINDOW)) for _ in range(200)], axis=0)
        self.assertAlmostEqual(shares[0], 14 / 900, delta=0.003)
        self.assertAlmostEqual(shares[1], 749 / 900, delta=0.01)

    def test_constant_or_linear_series_has_no_dynamics(self) -> None:
        self.assertIsNone(dynamics_features(np.full(WINDOW, 7.0)))
        self.assertIsNone(dynamics_features(1.0 + 2.0 * np.arange(WINDOW, dtype=float)))


class RunMetricsTest(unittest.TestCase):
    def test_names_and_block_means(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "Output-run1.csv"
            write_run(path, {"a": np.arange(MONTHS, dtype=float), "b": np.full(MONTHS, 2.0)})
            metrics, constant = run_metrics(path, ("transient", "dynamics"))
        self.assertEqual(metrics["a [T 0-1]"], 0.0)
        self.assertEqual(metrics["a [T 10-20]"], 14.5)
        self.assertEqual(metrics["b [T 150-200]"], 2.0)
        self.assertEqual(constant, {"a", "b"})  # a line and a constant: nothing left after detrending
        self.assertNotIn("a [acf1]", metrics)

    def test_missing_month_is_bad_input(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "Output-run1.csv"
            write_run(path, {"a": np.zeros(MONTHS)})
            lines = path.read_text().splitlines()
            path.write_text("\n".join(lines[:51] + lines[52:]) + "\n")  # drop month 50
            with self.assertRaises(ValueError):
                run_metrics(path, ("transient",))


class EndToEndTest(unittest.TestCase):
    """The same model passes; a changed transient or changed persistence is caught."""

    def compare(self, phi: float, start_level: float) -> tuple[int, str]:
        rng = np.random.default_rng(SEED)
        with tempfile.TemporaryDirectory() as tmp:
            make_side(Path(tmp) / "ref", rng, 0.9, 10.0)
            make_side(Path(tmp) / "cand", rng, phi, start_level)
            out, err = io.StringIO(), io.StringIO()
            with redirect_stdout(out), redirect_stderr(err):
                code = main([str(Path(tmp) / "ref"), str(Path(tmp) / "cand"), "--margin-sd", "1.0"])
        return code, out.getvalue()

    def test_same_model_is_equivalent(self) -> None:
        code, out = self.compare(0.9, 10.0)
        self.assertEqual(code, EXIT_EQUIVALENT, out)
        self.assertIn("dynamics skipped", out)  # 'stock' is constant

    def test_changed_start_is_different(self) -> None:
        code, out = self.compare(0.9, 13.0)
        self.assertEqual(code, EXIT_DIFFERENT)
        self.assertRegex(out, r"price \[T 0-1\]\s+DIFFERENT")

    def test_changed_persistence_is_different(self) -> None:
        # Same mean, same variance; only the autocorrelation differs. Level 3 cannot see this.
        code, out = self.compare(0.5, 10.0)
        self.assertEqual(code, EXIT_DIFFERENT)
        self.assertRegex(out, r"price \[acf1\]\s+DIFFERENT")

    def test_pooled_directories_count_every_run(self) -> None:
        rng = np.random.default_rng(SEED)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name in ("ref", "ref2", "cand", "cand2"):
                make_side(root / name, rng, 0.9, 10.0)
            out = io.StringIO()
            with redirect_stdout(out), redirect_stderr(io.StringIO()):
                code = main([str(root / "ref"), str(root / "cand"), "--margin-sd", "1.0",
                             "--also-reference", str(root / "ref2"),
                             "--also-candidate", str(root / "cand2"),
                             "--per-run-csv", str(root / "per-run.csv")])
            rows = (root / "per-run.csv").read_text().splitlines()
        self.assertEqual(code, EXIT_EQUIVALENT, out.getvalue())
        self.assertIn(f"reference: {2 * RUNS_PER_SIDE} runs", out.getvalue())
        self.assertEqual(len(rows), 1 + 4 * RUNS_PER_SIDE)
        self.assertTrue(rows[1].startswith("reference,ref/seed-0,"))

    def test_empty_directory_is_bad_input(self) -> None:
        with tempfile.TemporaryDirectory() as tmp, redirect_stdout(io.StringIO()), \
                redirect_stderr(io.StringIO()):
            self.assertEqual(main([tmp, tmp]), EXIT_BAD_INPUT)


if __name__ == "__main__":
    unittest.main()
