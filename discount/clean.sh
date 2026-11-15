#!/bin/bash

rm -rf build

if [ $1 -eq 1 ]
then
    SCRIPT_DIR=$( cd -- "$( dirname -- "${BASH_SOURCE[0]}" )" &> /dev/null && pwd )
    cd $SCRIPT_DIR
    cd 3rdParty/cadical/
    make clean

    cd $SCRIPT_DIR/3rdParty/d4
    ./clean.sh 1

    cd $SCRIPT_DIR/3rdParty/sharpsat-td
    ./clean.sh
fi