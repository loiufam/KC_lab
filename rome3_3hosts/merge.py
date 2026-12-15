"""Validate and merge three completed shards without changing their files."""
import csv
import sys
from pathlib import Path

here = Path(__file__).resolve().parent
sys.path.insert(0, str(here.parent))
import run_counters as r

base = here.parent / 'results'
manifest = r.ALGORITHM_ROOT / 'data/benchmarks/manifests/new_rome3.txt'
expected = {(i, s, e) for i in r.read_case_names(manifest)
            for s in r.SOLVER_ORDER for e in r.ENCODINGS}
rows = {}
for label in 'ABC':
    part = r.read_case_names(here / f'{label}.txt')
    for solver in r.SOLVER_ORDER:
        path = base / f'rome3_20261204_{label}' / f'runs_{solver}.csv'
        with path.open(newline='', encoding='utf8') as stream:
            for row in csv.DictReader(stream, strict=True):
                key = r._row_key(row)
                if (key in rows or key not in expected or key[0] not in part
                        or key[1] != solver or None in row or None in row.values()
                        or not row['status'] or not row['finished_at']):
                    sys.exit(f'Invalid or duplicate record in {path}: {key}')
                rows[key] = row
if len(rows) != 9800 or set(rows) != expected:
    sys.exit(f'Incomplete: {len(rows)}/9800')
raw = list(rows.values())
best, summary = r.aggregate(raw, list(r.SOLVER_ORDER), list(r.ENCODINGS))
out = base / 'rome3_20261204_merged'
out.mkdir()
for filename, fields, data in [('runs.csv', r.RAW_FIELDS, raw),
                               ('mc_best.csv', r.BEST_FIELDS, best),
                               ('mc_summary.csv', r.SUMMARY_FIELDS, summary)]:
    r._write_rows_atomic(out / filename, fields, data)
print(out)
