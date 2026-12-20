// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

// The tiers of the emulator. "The Pico 2 is a superset of the Pico 1 and both are subsets of the
// ZX Spectrum Next": one source, and what a tier does not have is compiled out.
//
//   ZX_SPECTRUM_NEXT 0 (the default): the Pico 1 tier (RP2040). As before: 128K of RAM, the
//                     Next registers of ZxSpectrumNextReg.h for the ULA, MMU of 16 pages, no
//                     sprites, no Z80N instructions. The hot paths are as they were.
//   ZX_SPECTRUM_NEXT 1: the Jam tier (RP2350 with PSRAM, and the host harness). Everything of
//                     the Next that is in the files ZxNext*.h: Z80N instructions, 2 MB of memory,
//                     the alternate ROM, sprites, Layer 2 from any bank, the line function that
//                     mixes all layers, the timing of register 0x03, the raster registers.
//
// What the Pico 1 tier does where it lacks a part of the Next is written in README-core.txt:
// in short, a register or port that is not there reads as 0 (or 0xFF for a port) and a write to it
// does nothing, and an instruction of the Z80N runs as on a Z80 (two NOPs).

#ifndef ZX_SPECTRUM_NEXT
#define ZX_SPECTRUM_NEXT 0
#endif

// Jam tier only: ZX_NEXT_RAM_PAGES 1 leaves the 128K of RAM out of ZxSpectrum; its 16 pages of 8K
// then come from the platform's page table as all other pages do (ZxSpectrum::nextPages must give
// pages 0 to 15, each anywhere). 0 (the default): the 128K is in ZxSpectrum as before.
#if ZX_SPECTRUM_NEXT && !defined(ZX_NEXT_RAM_PAGES)
#define ZX_NEXT_RAM_PAGES 0
#endif
// Jam tier: which functions of the core are put in RAM (__not_in_flash_func) on the board, by
// how much they are used for their bytes (see README-speed.txt, "RAM levels"):
//   ZX_NEXT_RAM_LEVEL 2 (the default): all that run often (the picture of every order of
//     layers that is common, the Z80 run loop and the Next registers, the Z80N instructions)
//   1: those with the most use per byte (most of the picture code, the run loop)
//   0: only the smallest set that runs for every line or every few instructions
// The rare paths (the blending mixer, the orders 3 to 5, the ULA and tilemap made 640 wide, the
// loader, esxDOS) are in flash at every level; the rare paths of the line function are in their
// own file, ZxNextLineRare.cpp, so that a board that puts the whole line files in RAM can leave
// that one in flash. ZX_NEXT_RUN_IN_RAM 0 leaves the run loop of the Z80 and the registers in
// flash at any level.
#if ZX_SPECTRUM_NEXT && !defined(ZX_NEXT_RAM_LEVEL)
#define ZX_NEXT_RAM_LEVEL 2
#endif
#if ZX_SPECTRUM_NEXT && !defined(ZX_NEXT_RUN_IN_RAM)
#define ZX_NEXT_RUN_IN_RAM 1
#endif
#if ZX_SPECTRUM_NEXT
#define ZX_NEXT_RAM_A(f) __not_in_flash_func(f)
#if ZX_NEXT_RAM_LEVEL >= 1
#define ZX_NEXT_RAM_B(f) __not_in_flash_func(f)
#else
#define ZX_NEXT_RAM_B(f) f
#endif
#if ZX_NEXT_RAM_LEVEL >= 2
#define ZX_NEXT_RAM_C(f) __not_in_flash_func(f)
#else
#define ZX_NEXT_RAM_C(f) f
#endif
#if ZX_NEXT_RUN_IN_RAM
#define ZX_NEXT_RUN_A(f) ZX_NEXT_RAM_A(f)
#define ZX_NEXT_RUN_B(f) ZX_NEXT_RAM_B(f)
#define ZX_NEXT_RUN_C(f) ZX_NEXT_RAM_C(f)
#else
#define ZX_NEXT_RUN_A(f) f
#define ZX_NEXT_RUN_B(f) f
#define ZX_NEXT_RUN_C(f) f
#endif
#endif

// Jam tier: the line function (ZxNextLine, ZxNextSprites, ZxNextTilemap) runs from RAM. 1 (the
// default) builds it without loop unswitching (GCC makes a copy of a loop for each value of a test
// that does not change in it): at -O3 that is about a quarter of its code for a few per cent of
// its time. 0: as the build options say.
#if ZX_SPECTRUM_NEXT && !defined(ZX_NEXT_LINE_SMALL)
#define ZX_NEXT_LINE_SMALL 1
#endif
// Jam tier: the form of the line the line function gives (ZxNext::render, nextLine):
//   ZX_NEXT_OUT_RGB565 0 (the default): each pixel RGB333 in bits 0-8. 1: each pixel RGB565 (bits
//     15-11 red, 10-5 green, 4-0 blue), each part made longer by repeating its top bits (RGB333 7 is
//     all ones). The layers are mixed in RGB333 as before; only the finished line is changed.
//   ZX_NEXT_OUT_PAD n (0 by default): n more pixels at each side of a line of 320, 2n at each side
//     of a line of 640, copies of the pixel at that edge (20 gives lines of 360 and 720).
// The buffer for a line must have room for ZX_NEXT_OUT_MAX pixels.
#if ZX_SPECTRUM_NEXT && !defined(ZX_NEXT_OUT_RGB565)
#define ZX_NEXT_OUT_RGB565 0
#endif
#if ZX_SPECTRUM_NEXT && !defined(ZX_NEXT_OUT_PAD)
#define ZX_NEXT_OUT_PAD 0
#endif
#if ZX_SPECTRUM_NEXT
#define ZX_NEXT_OUT_MAX (640 + 4 * ZX_NEXT_OUT_PAD)
#include <stdint.h>
// RGB333 (RRRGGGBBB) as RGB565
constexpr uint16_t zxNextRgb565(uint32_t c) {
  return (uint16_t)(((((c >> 6) & 7) << 2 | ((c >> 6) & 7) >> 1) << 11) | ((((c >> 3) & 7) << 3 | ((c >> 3) & 7)) << 5) | ((c & 7) << 2 | (c & 7) >> 1));
}
// The colours in the line as the line function makes it (the "out form"), for the files of the
// line function:
//   ZX_NEXT_OUT(c)     the colour c (RGB333) in the out form (a table in RAM for RGB565)
//   ZX_NEXT_OUT_NONE   a pixel of the line that has no colour yet (ZxNext::ULA_MARK); RGB565 of an
//                      RGB333 colour is never 1
//   ZX_NEXT_SPR_MASK   the colour of an entry of the sprite palette that the sprites are given
//   ZxNextL2Tab        an entry of the Layer 2 table (ZxNext::layer2Table): the colour and the flags
//                      as the layers have them, and for RGB565 the colour in the out form in bits 16-31
#if ZX_NEXT_OUT_RGB565
extern uint16_t zxNextOut565[512];
#define ZX_NEXT_OUT(c) zxNextOut565[c]
#define ZX_NEXT_OUT_NONE 1u
#define ZX_NEXT_SPR_MASK 0xffffu
typedef uint32_t ZxNextL2Tab;
#else
#define ZX_NEXT_OUT(c) (c)
#define ZX_NEXT_OUT_NONE 0x200u   // ZxNext::TRANSPARENT
#define ZX_NEXT_SPR_MASK 0x1ffu
typedef uint16_t ZxNextL2Tab;
#endif
#endif

// Jam tier: ZX_NEXT_LINE_ASM 1 draws the busiest loops of the line function with the code of
// ZxNextLineAsm.S (Thumb-2 with the DSP instructions of the Cortex-M33: the board and the M33
// harness), which must then be built too. 0 (the default): the same in C. Both give the same
// pictures.
#if ZX_SPECTRUM_NEXT && !defined(ZX_NEXT_LINE_ASM)
#define ZX_NEXT_LINE_ASM 0
#endif
#if ZX_SPECTRUM_NEXT && ZX_NEXT_LINE_ASM && !(defined(__ARM_FEATURE_DSP) && defined(__thumb2__))
#error "ZX_NEXT_LINE_ASM needs a Cortex-M33 (Thumb-2 with the DSP instructions)"
#endif
// Jam tier with ZX_NEXT_Z80_ASM: ZX_NEXT_Z80_ASM_RAM 17 (the default), 13, 15, 19 or 21 is the
// size in KB of the run loop of ZxNextZ80Asm.S in RAM (the loop, its tables and the handlers that
// run most); the other handlers run from flash. The same code at each size (README-speed.txt 8g
// and 8h).

#if ZX_SPECTRUM_NEXT && ZX_NEXT_LINE_SMALL && defined(__GNUC__) && !defined(__clang__)
#define ZX_NEXT_LINE_OPTIONS _Pragma("GCC optimize (\"no-unswitch-loops\")")
#else
#define ZX_NEXT_LINE_OPTIONS
#endif

#if !ZX_SPECTRUM_NEXT
#undef ZX_NEXT_RAM_PAGES
#define ZX_NEXT_RAM_PAGES 0
#endif
