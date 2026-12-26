#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
# The host test of the downloader, on the PC (gcc and Python 3; no board, no network):
# 1. test_jobs.c: the GET job of FruitJamNet.c and the SPI steps of FruitJamWifi.c (as in the
#    image) with a fake ESP (shim/: ff.h, pico/time.h, hardware/spi.h and gpio.h for the PC);
# 2. test_net.c: FruitJamHttp.c (as in the image) with canned replies, then through a socket
#    against server.py (with the test files of maketaps.py).
# Everything is made in a temporary folder.
H=$(cd "$(dirname "$0")" && pwd); SRC=$H/../../src/fruitjam
T=$(mktemp -d)
cd "$T" || exit 1
gcc -O2 -Wall -Wextra -I$SRC -o test_net $H/test_net.c $SRC/FruitJamHttp.c || exit 1
gcc -O2 -Wall -Wextra -I$H/shim -I$SRC -o test_jobs $H/test_jobs.c $SRC/FruitJamNet.c $SRC/FruitJamRemote.c $SRC/FruitJamWifi.c $SRC/FruitJamHttp.c || exit 1
./test_jobs || { cd / && rm -rf "$T"; exit 1; }
python3 $H/maketaps.py lib > /dev/null
PORT=${PORT:-8791}
python3 $H/server.py $PORT lib > server_test.log 2>&1 &
PID=$!
sleep 1
./test_net $PORT
R=$?
kill $PID
cd / && rm -rf "$T"
exit $R
