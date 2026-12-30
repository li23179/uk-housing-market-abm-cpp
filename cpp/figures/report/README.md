# Report figures

Vector PDFs for the MSc report, 15.5 cm wide (A4, 2.5 cm margins), in Computer Modern at 9 pt. Rebuild
them all (about a minute; needs the raw runs in `cpp/figures/runs`):

```sh
.venv/bin/python -m scripts.python.cpp_port.report_figures          # or --only level3,level5
```

```latex
\begin{figure}[t]
  \centering
  \includegraphics[width=\linewidth]{figures/level3.pdf}
  \caption{...}
  \label{fig:level3}
\end{figure}
```

## Which figure goes where

Ordered as a verification chapter would read. Each caption is a draft that states what the reader
should take away.

| # | File | Section | Draft caption |
|---|---|---|---|
| 1 | `trajectories.pdf` | Method: why compare distributions | Four outputs of v4.26 over 2,000 months. Lines: median of 200 seeds per model; bands: 5th to 95th percentile; thin lines: one seed of each. A single seed of Java and of C++ follows a different path, because the two models draw different random numbers, but the spread over seeds is the same. The port is therefore tested on distributions, not on paths. |
| 2 | `distributions.pdf` | Method: the equivalence test | Per-run values of four of the 122 Level 3 metrics, 200 Java runs against 200 C++ runs (v4.26). $\Delta$ is the difference in means in Java's seed-to-seed SD, with its 90% confidence interval; a metric is equivalent when that interval lies inside $\pm 0.5$ SD (TOST, $\alpha = 0.05$). |
| 3 | `level3.pdf` | Results: Level 3 | Level 3 for three parameter versions: every metric's difference (dot) and 90% CI (bar), sorted, against the equivalence margin (dashed). All 122 metrics are equivalent in each version; the largest interval bound is 0.48 SD. |
| 4 | `calibration.pdf` | Results: how small is "equivalent"? | The Java–C++ differences (orange) next to the differences between two independent sets of Java seeds (blue), v0. For trajectory features (right) the two are alike. For Level 3 (left) the Java–C++ differences are somewhat wider (SD 0.125 against 0.066 and 0.10 expected from sampling noise alone): small real differences exist, all within the margin. |
| 5 | `knife_edge.pdf` | Results: the discrepancy found | The one failure Level 3 found. Before the fix, buy-to-let owner-occupiers differ by 0.57 SD: the investor decision compared a bank balance with a target the balance converges onto, so rounding decided it. With a tolerance added to both models, the difference is $-0.02$ SD. |
| 6 | `level3b.pdf` | Results: Level 3b (trajectories) | Largest absolute 90% CI bound over all output columns, per trajectory feature and version, 400 runs per side. Left: means over blocks of the burn-in; right: autocorrelation and spectral shares (periods over 120 and under 12 months) of the settled series. Every one of the 789 metrics per version is equivalent; no bound exceeds 0.39 SD. |
| 7 | `consumption.pdf` | Results / limitations | The one systematic difference: C++ non-housing consumption is above Java's in every block of the burn-in in all three versions (400 runs per side; +0.01 to +0.21 SD, about 0.1–0.2% of its level), well inside the margin, with no consistent sign after month 200. |
| 8 | `level5.pdf` | Results: Level 5 (policy) | Effect of four policy changes on 15 core indicators, C++ against Java, in Java baseline SDs (symmetric log scale). Every effect has the same sign in both models and all 60 are equivalent. |
| 9 | `performance.pdf` | Results: performance | Left, centre: time and peak memory of one 2,000-month run against population (phase 7 build). Right: 8 runs of 10,000 households on 1 thread, 8 threads and 8 processes, before and after the phase 10 optimisations (Apple M4). |

Figures 6 and 7 use the 400-run comparisons, the ones that passed. At 200 runs each version had one
INCONCLUSIVE metric (VERIFICATION.md, Level 3b); `--level3b` selects other result folders.

## Better as tables than figures

- Verification levels: standard, what is checked, tool, pass rule, result (VERIFICATION.md section 1).
- Level 1: per component, the number of values compared with Java and the tolerance (VERIFICATION.md,
  Level 1).
- Planted bugs: per level, how many were planted and caught (for example 16/16 markets, 20/20
  collectors, 6/6 phase 9). This is strong evidence that the tests have power; a figure adds nothing.
- Speed numbers you quote in the text (phase 9 vs 10, threads vs processes).

## Notes

- Java is always blue and C++ always orange; the pair is checked for colour-vision deficiency, and
  every figure also names the series in text, so it survives greyscale printing.
- The benchmark in figure 9 (left, centre) predates the phase 10 optimisations: rerun
  `benchmark_population.py` on an idle machine to update it.
- `data/level3-v0-java-vs-java.json` caches the Java-against-Java Level 3 comparison used by
  figure 4; delete it to recompute.
