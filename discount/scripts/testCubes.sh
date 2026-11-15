#!/bin/bash

# $1 is the path to the instance we want to test.

COMMAND="mpirun -np 5 ../build/discount -m cube-generator -cube-byWorker 30 -i"
SAT_SOLVER="./minisat"

$COMMAND $1 | grep "cube:" | cut -d ':' -f2 > /tmp/cubeList.txt

negCl=""
while read term
do
    unitClauses=""
    for l in $term
    do
        negCl="$negCl $((-$l))"
        unitClauses="$unitClauses $l 0
        "
    done

    negCl="$negCl 0
    "    

    rm /tmp/tempCnf.cnf
    cp $1 /tmp/tempCnf.cnf
    echo $unitClauses >> /tmp/tempCnf.cnf
    $SAT_SOLVER /tmp/tempCnf.cnf > /dev/null 2>/dev/null
    if [ $? -ne 10 ]; then echo "Problem with the cubes"; echo $unitClauses; echo "PB" > /dev/stderr; cp /tmp/cubeList.txt $1.cubeList.txt; exit 1; fi
done < /tmp/cubeList.txt


rm /tmp/tempCnf.cnf
cp $1 /tmp/tempCnf.cnf
echo $negCl >> /tmp/tempCnf.cnf

$SAT_SOLVER /tmp/tempCnf.cnf > /dev/null 2>/dev/null
if [ $? -ne 20 ]; then echo "Problem with the cubes, we do not cover the search space"; cp /tmp/cubeList.txt $1.cubeList.txt; exit 1; fi

exit 0