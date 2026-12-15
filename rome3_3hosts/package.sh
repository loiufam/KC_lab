#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
tar -czf MC_BINS/rome3_workers.tar.gz \
  MC_BINS/{run_counters.py,d4,sharpSAT,flow_cutter_pace17,ganak,countAntom,DeMoniaC,discount/build/discount,exactMC} \
  MC_BINS/rome3_3hosts/{A.txt,B.txt,C.txt,check.py,diagnose_dmc.py,run.sh,merge.py,README.md,package.sh} \
  Algorithm_DXD/data/ToCnf/matrix_to_cnf.py \
  Algorithm_DXD/data/benchmarks/{benchmark_manifest.csv,manifests/new_rome3.txt,rome3/grafo*.txt}
cd MC_BINS
tar -czf rome3_3hosts.tar.gz run_counters.py rome3_3hosts/{A.txt,B.txt,C.txt,check.py,diagnose_dmc.py,run.sh,merge.py,README.md,package.sh}
