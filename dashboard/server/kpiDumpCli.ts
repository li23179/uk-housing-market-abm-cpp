// Writes the dashboard's KPIs of every run in a folder to one CSV, for the C++ port's phase 8 gate
// (cpp/VERIFICATION.md): scripts/python/cpp_port/dashboard_kpi_equivalence.py compares the KPIs of
// Java runs with those of C++ runs.
//
//   npx tsx server/kpiDumpCli.ts --runs <folder of run folders> --out <file.csv>
//
// Every subfolder of --runs is one run. The KPIs are those the Model Results page shows, computed by
// its own code (getResultsCompare): mean, CV, P95-P5 range and annualised trend of every indicator,
// in each of the page's windows. Columns are named <window>/<indicator>/<statistic>; an empty cell
// is a KPI the dashboard leaves undefined for that run (e.g. a CV with a mean near 0).
import fs from 'node:fs';
import path from 'node:path';
import { getResultsCompare } from './lib/results';
import { createDevelopmentRuntimePaths } from './lib/runtimePaths';
import type { ResultsCompareWindow } from '../shared/types';

const WINDOWS: ResultsCompareWindow[] = ['full', 'post200', 'post500', 'tail120'];
const STATISTICS = ['mean', 'cv', 'range', 'annualisedTrend'] as const;

function usage(): string {
  return 'usage: npx tsx server/kpiDumpCli.ts --runs <folder of run folders> --out <file.csv>';
}

function parseArgs(argv: string[]): { runsRoot: string; out: string } {
  const values = new Map<string, string>();
  for (let index = 0; index < argv.length; index += 2) {
    const key = argv[index];
    const value = argv[index + 1];
    if ((key !== '--runs' && key !== '--out') || value === undefined) {
      throw new Error(usage());
    }
    values.set(key, value);
  }
  const runsRoot = values.get('--runs');
  const out = values.get('--out');
  if (!runsRoot || !out) {
    throw new Error(usage());
  }
  return { runsRoot: path.resolve(runsRoot), out: path.resolve(out) };
}

function formatCell(value: number | null): string {
  // Shortest round-trip form, so Python reads back the dashboard's exact double.
  return value === null || !Number.isFinite(value) ? '' : String(value);
}

function main(): void {
  const { runsRoot, out } = parseArgs(process.argv.slice(2));
  // Only resultsRoot is read: the other roots are irrelevant to parsing finished runs.
  const paths = { ...createDevelopmentRuntimePaths(process.cwd()), resultsRoot: runsRoot };
  const runIds = fs
    .readdirSync(runsRoot, { withFileTypes: true })
    .filter((entry) => entry.isDirectory() && fs.existsSync(path.join(runsRoot, entry.name, 'Output-run1.csv')))
    .map((entry) => entry.name)
    .sort((left, right) => left.localeCompare(right, 'en', { numeric: true }));
  if (runIds.length === 0) {
    throw new Error(`No runs (folders with Output-run1.csv) in ${runsRoot}`);
  }

  let header: string[] | null = null;
  const rows: string[] = [];
  for (const runId of runIds) {
    const cells = new Map<string, string>();
    for (const window of WINDOWS) {
      const payload = getResultsCompare(paths, [runId], [], window, undefined);
      for (const kpi of payload.kpiSummaryByRun[0].kpiSummary) {
        for (const statistic of STATISTICS) {
          cells.set(`${window}/${kpi.indicatorId}/${statistic}`, formatCell(kpi[statistic]));
        }
      }
    }
    if (header === null) {
      header = [...cells.keys()];
    }
    rows.push([runId, ...header.map((column) => cells.get(column) ?? '')].join(','));
  }

  fs.mkdirSync(path.dirname(out), { recursive: true });
  fs.writeFileSync(out, `${['run', ...(header ?? [])].join(',')}\n${rows.join('\n')}\n`, 'utf-8');
  console.log(`wrote ${runIds.length} runs x ${(header ?? []).length} KPIs to ${out}`);
}

main();
