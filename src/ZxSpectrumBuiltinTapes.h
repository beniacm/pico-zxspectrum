// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

#include <stdint.h>
#include "InputStream.h"

// Tapes in the flash of the firmware: .tap files that the build makes (see builtin_tapes.cmake),
// for example the machine code library nextlib and its demo nextdemo. They are read from the
// flash where they are, they are not copied to RAM.
//
// LOAD "name" with no tape in the tape player finds them with the tape traps (see ZxSpectrumTape.h)
// when the SD card has no file name.tap in tapes/saved with the header that LOAD looks for: the
// file on the SD card comes first, so that it can take the place of a built in tape. There need be
// no SD card for them. The menu of the tape player puts one into the tape player too.
//
// The name of a built in tape is its file name, for example "nextlib.tap": what
// zx_spectrum_tape_file_name makes of the name in LOAD "nextlib".
struct ZxSpectrumBuiltinTape {
  const char* name;     // The file name, small letters, digits and _, and .tap
  const uint8_t* data;  // The bytes of the .tap file
  uint32_t length;
};

// The number of built in tapes and each one of them
uint32_t zx_spectrum_builtin_tapes();
const ZxSpectrumBuiltinTape* zx_spectrum_builtin_tape(uint32_t i);
// The built in tape with that file name, 0 when there is none. Capitals and small letters are
// the same, as they are on the SD card.
const ZxSpectrumBuiltinTape* zx_spectrum_builtin_tape(const char* name);

// A stream of bytes in memory that can seek, for the tape player
class ZxSpectrumMemInputStream : public InputStream {
  const uint8_t* _buf;
  uint32_t _length;
  uint32_t _i;
public:
  ZxSpectrumMemInputStream(const uint8_t* buf, uint32_t length) : _buf(buf), _length(length), _i(0) {}
  virtual int32_t readByte() { return _i >= _length ? -1 : _buf[_i++]; }
  virtual int32_t read(uint8_t* buffer, const uint32_t length) {
    if (_i >= _length) return -1;
    const uint32_t n = length < _length - _i ? length : _length - _i;
    for (uint32_t k = 0; k < n; ++k) buffer[k] = _buf[_i + k];
    _i += n;
    return n;
  }
  virtual void close() {}
  virtual bool closed() { return false; }
  virtual bool end() { return _i >= _length; }
  virtual int32_t seek(const uint32_t pos) {
    if (pos > _length) return -1;
    _i = pos;
    return 0;
  }
  virtual int32_t rseek(const int32_t rpos) {
    const int64_t p = (int64_t)_i + rpos;
    if (p < 0 || p > _length) return -1;
    _i = (uint32_t)p;
    return 0;
  }
  virtual uint32_t pos() { return _i; }
};
