#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
# The host test of the control port over WiFi (remote_test.py, board.cpp): the code of the image
# with a fake ESP, on 127.0.0.1, driven by tools/jamctl.py. No board, no network. Needs gcc,
# Python 3 and pyserial (PYTHON=... for another Python); with node the script of the page is run too.
# "hosttests.sh web": only the browser part. Everything is made in a temporary folder.
H=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
SAN="-fsanitize=address,undefined" sh "$H/build.sh" "$T" && ${PYTHON:-python3} "$H/remote_test.py" "$T" $1
R=$?
rm -rf "$T"
exit $R
