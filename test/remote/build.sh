#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
# build.sh <folder>: the test board (board.cpp) in that folder
H=$(cd "$(dirname "$0")" && pwd); SRC=$H/../../src/fruitjam; T=$1
I="-I$H/shim -I$H/../net/shim -I$SRC -DFJ_WIFI=1"
python3 "$H/mkboard.py" "$SRC/FruitJamControl.cpp" "$T/control.inc" || exit 1
# The guard of the card, without its second half (the lists of the menu)
sed '/^\/\* The lists of the menu make/,$d' "$SRC/FruitJamFsGuard.c" > "$T/guard.c"
for f in FruitJamRemote FruitJamWeb FruitJamNet FruitJamWifi FruitJamHttp; do
  gcc -g -O2 -Wall -Wextra $SAN $I -c -o "$T/$f.o" "$SRC/$f.c" || exit 1
done
gcc -g -O2 -Wall $SAN $I -c -o "$T/guard.o" "$T/guard.c" || exit 1
g++ -g -O2 -Wall -Wno-unused-variable $SAN $I -I"$T" -o "$T/board" "$H/board.cpp" "$T"/*.o \
  -Wl,--wrap=f_open -Wl,--wrap=f_unlink -Wl,--wrap=f_rename -Wl,--wrap=f_mkdir || exit 1
