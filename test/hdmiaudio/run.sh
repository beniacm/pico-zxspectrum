#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
# run.sh [REF_DIR]: the host tests of FruitJamHdmiAudio.c: the blocks of 8 frames from a ring,
# then 3 frames each with null islands, the AVI InfoFrame alone, silence and the 1 kHz tone, decoded by check.py (with the
# decoder ref.py of the author's Neo6502 HDMI audio as a second one when REF_DIR is given); then bits turned over
# one at a time, which check.py must find.
H=$(cd "$(dirname "$0")" && pwd); C=$H/../../src/fruitjam
S=$(mktemp -d)
R=${1:+--ref $1}
gcc -O2 -Wall -Wextra -Werror -I$C $H/hdmitest.c $C/FruitJamHdmiAudio.c -o $S/t || exit 1
ok=0
for m in ring:8 null:3 avi:3 mute:3 tone:3; do
  mode=${m%:*}; n=${m#*:}
  $S/t $S/b $n $mode > /dev/null || { echo "$mode: the reader was set again"; ok=1; }
  extra=""; [ $mode = mute ] && extra=--mute; [ $mode = tone ] && extra=--tone
  python3 $H/check.py $S/b $R $extra > $S/o.txt || ok=1
  echo "== $mode"; cat $S/o.txt
done
# One bit turned over must be found: in the packet header (lane 0), in a sample (lanes 1, 2), in
# a guard band, in the sync of a blank line, in a command (a pixel too many)
$S/t $S/b 2 > /dev/null
for f in 300,9,2 300,20,13 300,30,25 300,7,21 10,1,0 400,43,0; do
  if python3 $H/check.py $S/b --flip $f > $S/o.txt; then echo "flip $f: not found"; ok=1; else echo "flip $f: $(cat $S/o.txt)"; fi
done
rm -rf $S
exit $ok
