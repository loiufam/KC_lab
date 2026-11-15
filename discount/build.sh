SCRIPT_DIR=$( cd -- "$( dirname -- "${BASH_SOURCE[0]}" )" &> /dev/null && pwd )

set -e
set -u
set -o pipefail

opt=0

while getopts 'dsl' OPTION
do
    case "$OPTION" in
        d)
            opt=1
            ;;
        s)
            opt=2
            ;;
        p)
            opt=3
            ;;
    esac
done

echo $@

cd $SCRIPT_DIR
cd 3rdParty/cadical/
if [ ! -f makefile ]; then ./configure; fi
make -j

cd $SCRIPT_DIR/3rdParty/d4
./build.sh $@

cd $SCRIPT_DIR/3rdParty/sharpsat-td
./build.sh lib

cd $SCRIPT_DIR
mkdir -p build
cd build
cmake .. -DBUILD_MODE=$opt 
make -j