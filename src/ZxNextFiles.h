// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once
// The files of the esxDOS calls (RST 8) of the Jam tier, see ZxSpectrumNex.cpp. The platform gives
// them: the host harness maps them to a folder, the board to the SD card. A handle is a number
// from 0 to 254 of the platform's choice. An error is an esxDOS error number (1-255) given as a
// negative number; the Z80 then gets the carry flag and the number in A.
#include <stdint.h>

// Error numbers of the esxDOS list (NextZXOS and esxDOS APIs, "esxDOS-compatible error codes")
#define ZX_NEXT_FILE_ENOENT 5         // No such file or dir
#define ZX_NEXT_FILE_EIO 6            // I/O error
#define ZX_NEXT_FILE_EINVAL 7         // Invalid filename
#define ZX_NEXT_FILE_ENFILE 12        // Too many files open
#define ZX_NEXT_FILE_EBADF 13         // Bad file number
#define ZX_NEXT_FILE_ENAMETOOLONG 21  // Path too long

class ZxNextFiles {
public:
  virtual ~ZxNextFiles() {}
  // The .nex file that was just loaded, open for reading at byte position: for a .nex whose header
  // asks for its file handle (byte 140). Gives the handle, or a negative number for none.
  virtual int32_t nexHandle(uint32_t position) = 0;
  // F_OPEN: name as the program gave it (a drive such as "C:" still in it), mode the esxDOS bits
  // (0x01 read, 0x02 write, 0x04 create new, 0x08 open always, 0x0C create always)
  virtual int32_t open(const char* name, uint8_t mode) = 0;
  // F_READ, F_WRITE: the bytes done (0 at the end of the file), or an error
  virtual int32_t read(uint8_t handle, uint8_t* buf, uint32_t n) = 0;
  virtual int32_t write(uint8_t handle, const uint8_t* buf, uint32_t n) = 0;
  // F_SEEK: whence 0 from the start, 1 forward from here, 2 back from here. Gives the new position;
  // a seek past the start or the end stops there, without an error (as esxDOS does).
  virtual int32_t seek(uint8_t handle, uint32_t offset, uint8_t whence) = 0;
  // F_FGETPOS
  virtual int32_t position(uint8_t handle) = 0;
  // F_CLOSE: 0 or an error
  virtual int32_t close(uint8_t handle) = 0;
  // Around each call (for the platform's figures, such as the time a call takes): the code of the
  // call, the bytes read or written, the result (an error below 0) and the frame of the Z80
  virtual void callBegin() {}
  virtual void callEnd(uint8_t code, uint32_t bytes, int32_t result, uint32_t frame) {}
};
