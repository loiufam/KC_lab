#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
case ${1:-} in A|B|C) ;; *) echo 'Usage: bash rome3_3hosts/run.sh A|B|C [--dry-run]' >&2; exit 2;; esac
out="results/rome3_20261204_$1"
args=()
slots=${CPU_SLOTS:-$(nproc)}
export OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1 MKL_NUM_THREADS=1 OMPI_MCA_hwloc_base_binding_policy=none
command -v prlimit >/dev/null || { echo "Install util-linux" >&2; exit 1; }
if compgen -G "$out/runs_*.csv" >/dev/null; then
    args+=(--resume)
elif [[ $1 == A ]]; then
    echo 'Missing A checkpoint' >&2; exit 1
fi
if [[ $# == 2 && $2 == --dry-run ]]; then
    args+=(--dry-run)
elif [[ $# != 1 ]]; then
    exit 2
fi
exec python3 -B run_counters.py --case-file "rome3_3hosts/$1.txt" \
    --timeout 1500 --memory-gb 32 --cpu-slots "$slots" --mpi-procs 8 --output-dir "$out" "${args[@]}"
