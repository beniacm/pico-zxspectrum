// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once
#include <stdint.h>
// The tables that a TZX file asks for (its blocks, the symbols of a generalized data block, the choices of a select block) can be larger than the
// heap, and a request that fails there stops the firmware. So each is asked for here first: without room the tape ends with an error, and the
// menu says so. PULSE_PROC_ROOM=0 or 1 in the build says it for other images and for the tests
#ifndef PULSE_PROC_ROOM
#define PULSE_PROC_ROOM ZX_SPECTRUM_NEXT
#endif
#if PULSE_PROC_ROOM
extern "C" bool pulse_proc_room(uint32_t bytes);   // is there room for a table of so many bytes, and some to spare (the board: FruitJamFsGuard.c)
extern "C" void pulse_proc_busy(void);             // one more block of a tape was read: the board does not hang (its watchdog)
extern bool pulseProcFull;                         // a tape ended because there was not
inline bool pulseProcRoom(uint32_t bytes) {
  if (pulse_proc_room(bytes)) return true;
  pulseProcFull = true;
  return false;
}
#endif
