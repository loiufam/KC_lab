#!/bin/bash

# $1, the bench we want to check


COUNTER="./d4_static -m counting -i"
TESTED_COUNTER="mpirun -np 4 ../build/discount -m counter -cube-generator-partial-order-heuristic tree-decomposition -cube-generator-branching-heuristic vsads -counter-partial-order-heuristic share -i"
# COUNTER="mpirun -np 4 ../build/discount -m counter -cube-generator-partial-order-heuristic tree-decomposition -cube-generator-branching-heuristic vsads -counter-partial-order-heuristic share -counter-name d4 -i"
# TESTED_COUNTER="mpirun -np 4 ../build/discount -m counter -cube-generator-partial-order-heuristic tree-decomposition -cube-generator-branching-heuristic vsads -counter-name sstd -i"


$COUNTER $1 | grep "^s " > /tmp/sol1.txt
$TESTED_COUNTER $1 | grep "^s " > /tmp/sol2.txt

diff /tmp/sol2.txt /tmp/sol1.txt > /dev/null
exit $?


