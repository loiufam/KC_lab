"""Repeat only tiny DeMoniaC cases. Keep raw output outside experiment results."""
import argparse
import hashlib
import os
import re
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import run_counters as r


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--repeat', type=int, default=5)
    parser.add_argument('--ranks', type=int, nargs='+', default=[8, 3])
    parser.add_argument('--untagged', action='store_true', help='reproduce original merged MPI output')
    args = parser.parse_args()
    if args.repeat < 1 or min(args.ranks) < 2:
        parser.error('need repeat >= 1 and ranks >= 2')
    out = Path(tempfile.mkdtemp(prefix='dmc_probe_', dir=Path.cwd()))
    print('Logs:', out, flush=True)
    binary = r.MC_ROOT / 'DeMoniaC'
    info = [f'DeMoniaC sha256 {hashlib.sha256(binary.read_bytes()).hexdigest()}']
    for cmd in (['mpirun', '--version'], ['ldd', str(binary)]):
        info.append(subprocess.check_output(cmd, text=True, stderr=subprocess.STDOUT))
    (out / 'environment.txt').write_text('\n'.join(info))
    os.environ.update(OMP_NUM_THREADS='1', OPENBLAS_NUM_THREADS='1', MKL_NUM_THREADS='1',
                      OMPI_MCA_hwloc_base_binding_policy='none')
    module = r.load_matrix_module()
    failed = 0
    for ranks in args.ranks:
        errors = 0
        for enc in r.ENCODINGS:
            fd, _, _ = module.encode_exact_cover_to_memfd([{1, 2}, {1, 2}, {3}], 3, enc)
            try:
                cnf = f'/proc/{os.getpid()}/fd/{fd}'
                (out / f'{enc}.cnf').write_bytes(Path(cnf).read_bytes())
                for i in range(1, args.repeat + 1):
                    name = f'np{ranks}_{enc}_{i}'
                    with tempfile.TemporaryDirectory(prefix='probe_', dir='/tmp') as tmp:
                        cmd = r._solver_command('dmc', cnf, tmp, 32, ranks)
                        if args.untagged and '--tag-output' in cmd:
                            cmd.remove('--tag-output')
                        with (out / (name + '.log')).open('wb') as log:
                            proc = subprocess.Popen(cmd, cwd=tmp, start_new_session=True,
                                stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT,
                                env=dict(os.environ, OMPI_MCA_orte_tmpdir_base=tmp))
                            try:
                                proc.wait(timeout=30)
                            except subprocess.TimeoutExpired:
                                r.terminate_process_tree(proc, 2)
                            finally:
                                if proc.poll() is None:
                                    r.terminate_process_tree(proc, 2)
                    raw = (out / (name + '.log')).read_text(errors='replace')
                    clean = r.strip_ansi(raw)
                    s = re.findall(r'^s[ \t]+(-?\d+)[ \t\r]*$', clean, re.MULTILINE)
                    master = re.findall(r'\[MASTER\]\s*Expression evaluation:\s*(-?\d+)', clean)
                    count = r.parse_output('dmc', raw)[1]
                    ok = proc.returncode == 0 and count == '2'
                    legacy = (s or master or ['missing'])[-1] if args.untagged else 'n/a'
                    errors += not ok
                    print('OK' if ok else 'CHECK', name, 'exit=', proc.returncode,
                          'parsed=', count, 'legacy=', legacy, 'expression=', master, flush=True)
            finally:
                os.close(fd)
        print(f'np={ranks} flagged={errors}/{len(r.ENCODINGS)*args.repeat}', flush=True)
        failed += errors
    return int(bool(failed))


if __name__ == '__main__':
    sys.exit(main())
