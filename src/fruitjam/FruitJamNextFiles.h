// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

// The files of the esxDOS calls of the Next tier (ZxNextFiles, see ZxSpectrumNex.cpp) on the SD
// card of the Fruit Jam, with FatFs:
//   - A name without a leading "/" is in the folder of the .nex that was loaded last (for the games
//     of /zxspectrum/nex: /zxspectrum/nex). A name with a leading "/" is under /zxspectrum (so
//     "/nex/x.dat" is /zxspectrum/nex/x.dat). A drive ("C:") is left out, "\" is taken as "/".
//     So a program can read and write only under /zxspectrum.
//   - Up to FJ_NEXT_FILES files open at once (handles 0 to FJ_NEXT_FILES - 1).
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
