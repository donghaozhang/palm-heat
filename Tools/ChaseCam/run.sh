#!/bin/zsh
# run.sh [cases.txt] [-v name]   builds boomtest, turntest and gatetest with the game's own headers and runs them
# Keep no copy of those headers beside the sources: an include in quotes would take the copy.
set -e
here=${0:A:h}; src=${PALM_SOURCE:-$here/../../Source/GulfPrototype}; out=$(mktemp -d)
for one in boomtest turntest gatetest; do clang++ -std=c++20 -O2 -Wall -Wno-misleading-indentation -I $here/shim -I $src $here/$one.cpp -o $out/$one; done
$out/boomtest ${1:-$here/cases.txt} ${@:2}
$out/turntest
$out/gatetest
