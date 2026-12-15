"""Exercise the actual parallel runner on a tiny matrix, never on ROME cases."""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

here = Path(__file__).resolve().parent
sys.path.insert(0, str(here.parent))
import run_counters as r


def main():
    for tool in ('prlimit', 'mpirun', 'nproc'):
        if not shutil.which(tool):
            sys.exit(f'Missing {tool}')
    slots = int(os.environ.get('CPU_SLOTS') or subprocess.check_output(['nproc']))
    if not 8 <= slots <= len(os.sched_getaffinity(0)):
        sys.exit('Need at least 8 CPU slots within CPU affinity')
    if r.effective_memory_bytes(32) != 32 * r.GIB:
        sys.exit('Address space hard limit below 32 GiB')
    for name in ['DeMoniaC', 'discount/build/discount', 'countAntom', 'sharpSAT',
                 'd4', 'ganak', 'exactMC', 'flow_cutter_pace17']:
        path = r.MC_ROOT / name
        if not os.access(path, os.X_OK):
            sys.exit(f'Cannot execute {path}')
        libs = subprocess.run(['ldd', path], capture_output=True, text=True)
        if 'not found' in libs.stdout:
            sys.exit(f'{name}: {libs.stdout}')
    names = []
    for label in 'ABC':
        for case in r.select_cases(here / f'{label}.txt', 0):
            names.append(case['instance'])
            path = r.ALGORITHM_ROOT / case['path']
            if not path.is_file() or not path.stat().st_size:
                sys.exit(f'Missing or empty: {path}')
    manifest = r.MANIFEST_PATH.parent / 'manifests/new_rome3.txt'
    if len(names) != 350 or set(names) != r.read_case_names(manifest) or len(set(names)) != 350:
        sys.exit('Invalid shard coverage')
    print(f'[ok] 350 inputs, cpu_slots={slots}, 32 GiB/process, MPI -np 8')
    os.environ.update(OMP_NUM_THREADS='1', OPENBLAS_NUM_THREADS='1', MKL_NUM_THREADS='1',
                      OMPI_MCA_hwloc_base_binding_policy='none')
    r.apply_parent_memory_limit(32)
    with tempfile.TemporaryDirectory() as tmp:
        fixture = Path(tmp) / 'tiny.txt'
        fixture.write_text('3 3\n2 1 2\n2 1 2\n1 3\n')
        case = dict(instance='tiny', category='test', dataset='test', path=str(fixture))
        store = r.RunStore(Path(tmp), 'test', False)
        args = ([case], list(r.SOLVER_ORDER), list(r.ENCODINGS))
        r.run_experiment(*args, store, 30, 32, 8, 2, slots)
        saved = r.RunStore(Path(tmp), 'resume', True)
        if len(saved.rows) != 28:
            sys.exit('Missing results')
        failed = [row for row in saved.rows.values()
                  if row['status'] != 'success' or int(row['solutions']) != 2]
        if failed:
            for row in failed:
                print(row['solver'], row['encoding'], row['status'],
                      f"exit={row['exit_code']} expected=2 actual={row['solutions']!r}",
                      row['error'])
            sys.exit('Counter preflight failed')
        r.run_experiment(*args, saved, 30, 32, 8, 2, slots)
        print('[ok] 7 counters x 4 encodings, 2 models each, resume passed')


if __name__ == '__main__':
    main()
