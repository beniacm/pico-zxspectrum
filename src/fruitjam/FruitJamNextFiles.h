// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

// The files of the esxDOS calls of the Next tier (ZxNextFiles, see ZxSpectrumNex.cpp) on the SD
// card of the Fruit Jam, with FatFs:
//   - A name without a leading "/" is in the folder of the .nex that was loaded last (for the games
//     of /zxspectrum/nex: /zxspectrum/nex). A name with a leading "/" is under /zxspectrum (so
//     "/nex/x.dat" is /zxspectrum/nex/x.dat). A drive ("C:") is left out, "\" is taken as "/".
//     So a program can read and write only under /zxspectrum. The absolute path that the nxc loader
//     writes into a game for its .nxb picture pack, such as "C:/nxc/Game/Game.nxb" for a patch in
//     C:/nxc/Game on a Next, is /zxspectrum/nxc/Game/Game.nxb here: the card's folder /zxspectrum
//     stands for the root of the Next's card.
//   - Up to FJ_NEXT_FILES files open at once (handles 0 to FJ_NEXT_FILES - 1). They are all closed
//     before the next .nex is loaded.
//   - The .nex itself, for a .nex that asks for its file handle (header byte 140): opened again
//     from its path, at the position after the parts that were loaded.

#include "ZxNextFiles.h"

#ifndef FJ_NEXT_FILES
#define FJ_NEXT_FILES 4
#endif

// The menu tells the path of a .nex before it loads it
void fj_next_files_nex(const char* path);

// The one object, for ZxSpectrum::nextFiles
ZxNextFiles* fj_next_files();

// The figures of the esxDOS calls since the last reset, for the control port ("esx"): the calls of
// each kind, the time they took (the longest single call: the Z80 waits that long, inside one
// instruction), the files open now, and the last FJ_ESX_LOG calls
#define FJ_ESX_LOG 32
struct FjEsxStats {
  uint32_t opens, reads, seeks, closes, others, errors;
  uint32_t bytes, totalUs, maxUs, maxCode, maxBytes, maxFrame;
  uint32_t openNow;
  uint32_t calls;    // since the reset: the log below is a ring, call i at log[i % FJ_ESX_LOG]
  struct { uint32_t frame, us; uint16_t bytes; int8_t result; uint8_t code; } log[FJ_ESX_LOG];
};
// The figures as they are now (not a copy); fj_esx_reset sets them to 0
const FjEsxStats* fj_esx_stats();
void fj_esx_reset();
