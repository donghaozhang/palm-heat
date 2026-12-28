#!/bin/zsh
# run.sh [-v scene]   builds boomtest with the game's own headers and runs it
# Keep no copy of those headers beside the source: an include in quotes would take the copy.
set -e
here=${0:A:h}; src=${PALM_SOURCE:-$here/../../Source/GulfPrototype}; out=$(mktemp -d)
clang++ -std=c++20 -O1 -Wall -Wno-misleading-indentation -I $here/shim -I $src $here/boomtest.cpp -o $out/boomtest
$out/boomtest $@
