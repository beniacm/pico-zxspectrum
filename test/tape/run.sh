#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
# tapeheap.cpp (see there) with arm-none-eabi-g++ and qemu-arm (user mode). PICO: the folder of pico-emu-utils and pimoroni-pico (default: beside pico-zxspectrum). CORE: another tree
# (one before PulseProcRoom.h stops at the first long tape). J: how many processes at once
H=$(cd "$(dirname "$0")" && pwd); C=${CORE:-$H/../..}; P=${PICO:-$H/../../..}; O=${OUT:-$(mktemp -d)}; J=${J:-4}
[ -n "$OUT" ] || trap 'rm -rf "$O"' EXIT
rm -rf "${O:?}"; mkdir -p $O/hardware $O/guard/pico || exit 1
echo 'void watchdog_update(void);' > $O/hardware/watchdog.h
echo '#include <stdint.h>
uint32_t time_us_32(void);' > $O/guard/pico/time.h
F="-mcpu=cortex-m33 -mthumb -mfloat-abi=softfp -mfpu=fpv5-sp-d16 -O2 -ffunction-sections -fdata-sections -DZX_SPECTRUM_NEXT=1"
I="-I$O -I$H/../host/stub -I$C/src -I$P/pico-emu-utils/src -I$P/pimoroni-pico/drivers/fatfs"
export F I C P O H
arm-none-eabi-gcc $F -I$O/guard $I -c $C/src/fruitjam/FruitJamFsGuard.c -o $O/guard.o || exit 1
{ ls $C/src/PulseProc*.cpp; echo $P/pico-emu-utils/src/InputStream.cpp; echo $H/tapeheap.cpp; } |
  xargs -P $J -I{} sh -c 'arm-none-eabi-g++ -std=c++17 $F -fno-exceptions -fno-rtti $I -c {} -o $O/$(basename {} .cpp).o' || exit 1
arm-none-eabi-g++ -mcpu=cortex-m33 -mthumb -mfloat-abi=softfp -mfpu=fpv5-sp-d16 -nostartfiles -static -Wl,--gc-sections -Wl,--wrap=malloc -Wl,--wrap=free \
  -Wl,--no-warn-rwx-segments $O/*.o -specs=nosys.specs -o $O/tapeheap 2> $O/link.log || { cat $O/link.log; exit 1; }   # (the log: notes on _read and so on, not used)
[ -n "$1" ] && { qemu-arm -cpu cortex-m33 $O/tapeheap "$@"; exit; }
bad=0
t() {   # free, kind, n, what must come
  r=$(qemu-arm -cpu cortex-m33 $O/tapeheap $1 $2 $3); e=$?
  case "$e ${r#*: }" in "0 $4"*) echo "ok   $1 free, $3 $2: $r";; *) echo "FAIL $1 free, $3 $2: $r (end $e)"; bad=1;; esac
}
t 200000 blocks 5000 refused
t 200000 blocks 4096 played
for f in 11000 9000 5000 2200; do t $f blocks 5000 refused; done
t 12000 blocks 1024 played
t 12000 blocks 1900 played
t 12000 blocks 2000 refused
t 12000 symbols 240 played
t 5000 symbols 240 refused
t 12000 choices 40 "choices shown"
t 12000 choices 255 refused
t 60000 choices 255 "choices shown"
t 12000 files 2000 sorted
t 200000 files 2001 "not sorted"
t 7000 files 2000 "not sorted"
# At each size of the heap: never a stop
k=0
for f in $(seq 1300 173 26000); do for a in "blocks 17" "blocks 600" "blocks 5000" "symbols 100" "symbols 240" "choices 9" "choices 90" "files 1000" "files 2000"; do
  k=$((k+1)); r=$(qemu-arm -cpu cortex-m33 $O/tapeheap $f $a) || { echo "FAIL $f free, $a: $r"; bad=1; }
done; done
echo "$k more, each size of the heap: $([ $bad = 0 ] && echo no stop || echo see above)"
exit $bad
