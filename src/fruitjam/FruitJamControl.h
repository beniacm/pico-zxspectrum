// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

// The control port of the Fruit Jam: commands, one to a line, on the serial port of the USB-C
// port. See README-fruitjam.txt for the commands, and tools/jamctl.py for the PC side.

#include <stdint.h>

#if ZX_SPECTRUM_NEXT
// Bytes free: the heap that is left and the free blocks in it
uint32_t fj_free_ram();
#endif
#include <stdbool.h>

class ZxSpectrum;
class ZxSpectrumMenu;
class QuickSave;
class FruitJamJoystick;

struct FruitJamControlContext {
  ZxSpectrum* zx;
  ZxSpectrumMenu* menu;
  QuickSave* quickSave;
  FruitJamJoystick* joystick;
  volatile bool* toggleMenu;
  bool* showMenu;
  bool sdMounted;
  // Measured by the main loop every second
  uint32_t tstatesPerSecond;
  uint32_t framesPerSecond;
  uint32_t loopsPerSecond;
  uint64_t tstates;
  uint32_t tstatesMs;       // When tstates was taken, in ms since the start
  // Next tier: -1 the Z80 runs, 0 it is stopped at the end of a frame, n > 0 it runs n more frames
  volatile int32_t runFrames;
};

void fj_control_init(FruitJamControlContext* ctx);

// From the main loop, often. True while the emulator has to wait (a transfer or a screen dump runs).
bool fj_control_poll();

// The video mode chosen at the start (0 576p, 1 480p), from /zxspectrum/fruitjam.cfg
uint32_t fj_control_saved_video_mode();

// The sound outputs: 0 off, 1 speaker, 2 headphones, 3 both; save: kept in /zxspectrum/fruitjam.cfg
void fj_control_sound_out(uint32_t m, bool save);
uint32_t fj_control_sound_out_get();
// After the SD card is mounted: the choice in /zxspectrum/fruitjam.cfg (headphones if none)
void fj_control_sound_load();

// The line clock= of /zxspectrum/fruitjam.cfg (0: none); the card must be mounted
