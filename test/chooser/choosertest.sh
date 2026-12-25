#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
# The boot chooser on the PC (choosertest.c) and its saved choice (cfgtest.c). Needs gcc
set -e
H=$(cd "$(dirname "$0")" && pwd); C=$H/../../src/fruitjam/chooser; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
for h in pico/stdlib pico/bootrom boot/picobin hardware/flash hardware/powman hardware/sync hardware/structs/psm hardware/structs/watchdog hardware/structs/powman; do
  mkdir -p "$T/stub/$(dirname $h)"; echo '#include "sdk.h"' > "$T/stub/$h.h"; done
F="-std=gnu11 -O1 -g -Wall -Wno-int-to-pointer-cast -fsanitize=undefined -I$H -I$T/stub"
gcc $F -I$C -Dmain=chooser_main -c $C/FruitJamChooser.c -o $T/new.o
gcc $F $H/choosertest.c $T/new.o -o $T/test
$T/test
gcc -O2 -Wall -I$C $H/cfgtest.c -o $T/cfg
$T/cfg
