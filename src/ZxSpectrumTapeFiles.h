// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

#include "InputStream.h"
#include "ZxSpectrumBuiltinTapes.h"

// The files on the SD card for SAVE and LOAD without the sound of the tape (see ZxSpectrumTape.h).
// ZxSpectrum calls these on the core that runs the Z80, between two instructions.
class ZxSpectrumTapeFiles {
public:
  virtual ~ZxSpectrumTapeFiles() {}
  // Start to write a block: for a header a new file of that name, which replaces a file of the
  // same name, and for a name of 0 the end of the file of the last header (or of unnamed.tap
  // when there was none). False when it cannot be written.
  virtual bool saveOpen(const char* name) = 0;
  // Write bytes of the block, false when they cannot be written
  virtual bool saveWrite(uint8_t* buffer, uint32_t length) = 0;
  // The block is written
  virtual void saveClose() = 0;
  // A stream to read the .tap file of that name, 0 when there is none
  virtual InputStream* openTape(const char* name) = 0;
  // The stream of openTape is read
  virtual void closeTape(InputStream* is) = 0;
  // Put the .tap file of that name into the tape deck (with ZxSpectrum::loadTap) and say if it is in
  virtual bool insertTape(const char* name) = 0;
  // Put a tape that is built into the firmware into the tape deck (with ZxSpectrum::loadTap), when
  // the SD card has no file for LOAD "name" (see ZxSpectrumBuiltinTapes.h)
  virtual bool insertBuiltinTape(const ZxSpectrumBuiltinTape* tape) = 0;
};
