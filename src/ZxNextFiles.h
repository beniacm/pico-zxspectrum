// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once
// The files of the esxDOS calls (RST 8) of the Jam tier, see ZxSpectrumNex.cpp. The platform gives
// them: the host harness maps them to a folder, the board to the SD card. A handle is a number
// from 0 to 254 of the platform's choice. An error is an esxDOS error number (1-255) given as a
// negative number; the Z80 then gets the carry flag and the number in A.
#include <stdint.h>

#define ZX_NEXT_FILE_EIO 5        // Error numbers of the esxDOS list (from memory, not checked)
#define ZX_NEXT_FILE_ENOENT 4
#define ZX_NEXT_FILE_EBADF 12

class ZxNextFiles {
public:
  virtual ~ZxNextFiles() {}
  // The .nex file that was just loaded, open for reading at byte position: for a .nex whose header
  // asks for its file handle (byte 140). Gives the handle, or a negative number for none.
  virtual int32_t nexHandle(uint32_t position) = 0;
  // F_OPEN: name as the program gave it (no drive letter handling), mode the esxDOS bits
  // (0x01 read, 0x02 write, 0x04 create new, 0x08 open always, 0x0C create always)
  virtual int32_t open(const char* name, uint8_t mode) = 0;
  // F_READ, F_WRITE: the bytes done (0 at the end of the file), or an error
  virtual int32_t read(uint8_t handle, uint8_t* buf, uint32_t n) = 0;
  virtual int32_t write(uint8_t handle, const uint8_t* buf, uint32_t n) = 0;
  // F_SEEK: whence 0 from the start, 1 forward from here, 2 back from here. Gives the new position.
  virtual int32_t seek(uint8_t handle, uint32_t offset, uint8_t whence) = 0;
  // F_FGETPOS
  virtual int32_t position(uint8_t handle) = 0;
  // F_CLOSE: 0 or an error
  virtual int32_t close(uint8_t handle) = 0;
};
