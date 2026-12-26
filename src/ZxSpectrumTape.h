// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

#include <stdint.h>
#include "InputStream.h"

// SAVE and LOAD without the sound of the tape: the tape routines of the ROM are caught at their
// start and done here at once, with the blocks in .tap files on the SD card.
//
// The routines of the 48K ROM, which are at the same addresses in the 48 BASIC ROM of the 128K
// and in the ROMs that are built in with ZX_EXTRA_ROMS (their bytes from 0x04C2 to 0x09FF are the
// same as those of the 48K ROM):
//   0x04C2 SA-BYTES  saves a block: A is the flag byte, IX the address and DE the length
//   0x0556 LD-BYTES  loads a block: A is the flag byte, IX the address, DE the length,
//                    the carry is set for LOAD and reset for VERIFY. It returns with the carry
//                    set when the block was loaded or verified without an error.
//   0x053F SA/LD-RET where both of them return through: it sets the border again, looks at the
//                    SPACE key (BREAK) and enables the interrupts. Its RET is at 0x0555.
// When a routine is done here, what SA/LD-RET does is done too, but for the SPACE key: the
// routine takes no time here, so a SPACE pressed to start SAVE would still be down and stop it.
//   0x0771           where LD-BYTES returns to when LOAD, VERIFY or MERGE look for a header.
//                    The header that they look for is then 17 bytes below IX.
// 128 BASIC uses the same routines: it switches to the 48 BASIC ROM to save and load from tape.
//
// What is done here is what the routines of the ROM do with the bytes, except for the time:
// a block is saved or loaded at once. The registers are left as the ROM leaves them, with two
// exceptions: B and C. In the ROM B counts the time of a pulse and C has the level of the ear
// input; after a load from a tape they depend on where the tape was when the load started.
// Here B and C are left as the routine of the ROM leaves them when it loads the pulses of the
// first block of a tape that the tape player of this emulator plays from its start (C has
// bit 7 cleared after the flag byte: 0x7E after a load, 0xFE without the flag byte, B is 0xB0
// or 0 when the time was up). A save leaves B = 0 and C = 0x0E, as the ROM does.
//
// A .tap file is a list of blocks. A block is its length in 2 bytes (low byte first) and then
// its bytes: the flag byte, the data and the parity byte (the XOR of the flag and the data).
// A header is a block with the flag 0 and 17 bytes of data: the type, the name in 10 characters,
// the length and two more numbers. The other blocks have the flag 255.

#define ZX_SPECTRUM_TAPE_SA_BYTES 0x04C2
#define ZX_SPECTRUM_TAPE_LD_BYTES 0x0556
// Where many loaders of games enter LD-BYTES: they have done INC D, EX AF,AF', DEC D, DI, the border
// and PUSH of the address to go to at its end (SA/LD-RET, or one of their own)
#define ZX_SPECTRUM_TAPE_LD_BYTES_LATE 0x0562
#define ZX_SPECTRUM_TAPE_SA_LD_RET 0x053F
#define ZX_SPECTRUM_TAPE_SA_LD_RET_RET 0x0555
#define ZX_SPECTRUM_TAPE_LD_LOOK_H 0x0771

// The registers that the tape routines use and change
struct ZxSpectrumTapeRegs {
  uint8_t a, f, b, c, d, e, h, l;
  uint8_t a_, f_; // A' and F'
  uint16_t ix;
};

// The flags of the Z80
#define ZX_SPECTRUM_TAPE_FC  0x01
#define ZX_SPECTRUM_TAPE_FN  0x02
#define ZX_SPECTRUM_TAPE_FPV 0x04
#define ZX_SPECTRUM_TAPE_FX  0x08
#define ZX_SPECTRUM_TAPE_FH  0x10
#define ZX_SPECTRUM_TAPE_FY  0x20
#define ZX_SPECTRUM_TAPE_FZ  0x40
#define ZX_SPECTRUM_TAPE_FS  0x80

// The flags after XOR or OR with the result r
static inline uint8_t zx_spectrum_tape_flags_logic(uint8_t r) {
  uint8_t p = r ^ (r >> 4);
  p ^= p >> 2;
  p ^= p >> 1;
  return (r & (ZX_SPECTRUM_TAPE_FS | ZX_SPECTRUM_TAPE_FY | ZX_SPECTRUM_TAPE_FX)) |
    (r ? 0 : ZX_SPECTRUM_TAPE_FZ) |
    (p & 1 ? 0 : ZX_SPECTRUM_TAPE_FPV);
}

// The flags after CP n with A = a. The bits 3 and 5 are from n
static inline uint8_t zx_spectrum_tape_flags_cp(uint8_t a, uint8_t n) {
  const uint8_t r = a - n;
  return (r & ZX_SPECTRUM_TAPE_FS) |
    (r ? 0 : ZX_SPECTRUM_TAPE_FZ) |
    (n & (ZX_SPECTRUM_TAPE_FY | ZX_SPECTRUM_TAPE_FX)) |
    ((a ^ n ^ r) & ZX_SPECTRUM_TAPE_FH) |
    (((a ^ n) & (a ^ r) & 0x80) ? ZX_SPECTRUM_TAPE_FPV : 0) |
    ZX_SPECTRUM_TAPE_FN |
    (a < n ? ZX_SPECTRUM_TAPE_FC : 0);
}

// The flags after INC of the value v, with the carry from f
static inline uint8_t zx_spectrum_tape_flags_inc(uint8_t v, uint8_t f) {
  const uint8_t r = v + 1;
  return (r & (ZX_SPECTRUM_TAPE_FS | ZX_SPECTRUM_TAPE_FY | ZX_SPECTRUM_TAPE_FX)) |
    (r ? 0 : ZX_SPECTRUM_TAPE_FZ) |
    ((v & 0xf) == 0xf ? ZX_SPECTRUM_TAPE_FH : 0) |
    (v == 0x7f ? ZX_SPECTRUM_TAPE_FPV : 0) |
    (f & ZX_SPECTRUM_TAPE_FC);
}

// LD-BYTES, with the bytes of a block given to it one by one.
//   begin(registers at 0x0556)
//   or beginLate(registers at 0x0562, or later as long as A' and F' are as they were there)
//   byte(b) for each byte of the block, as long as it returns true
//   end() when the block has no more bytes and byte() still returned true:
//         the ROM then waits for the next byte until its time is up
// and then registers() are the registers when LD-BYTES returns. read(address) and
// write(address, value) are the memory as the Z80 sees it.
class ZxSpectrumTapeLoad {
  ZxSpectrumTapeRegs _r;
  bool _done;

  inline void swapAf() {
    const uint8_t a = _r.a, f = _r.f;
    _r.a = _r.a_;
    _r.f = _r.f_;
    _r.a_ = a;
    _r.f_ = f;
  }

  inline uint16_t de() { return (_r.d << 8) | _r.e; }
  inline void de(uint16_t v) { _r.d = v >> 8; _r.e = v & 0xff; }

public:
  ZxSpectrumTapeLoad() : _r(), _done(true) {}

  void begin(const ZxSpectrumTapeRegs& r) {
    _r = r;
    _done = false;
    // INC D, EX AF,AF', DEC D: A' has the flag byte, F' the carry and the zero flag of INC D,
    // which is set only when D is 0xFF (then the first byte is data, not the flag)
    const uint8_t f = zx_spectrum_tape_flags_inc(_r.d, _r.f);
    _r.f = f;
    swapAf();
    // C as after the pilot tone and the sync pulses, when the tape played from its start here
    _r.b = 0xB0;
    _r.c = 0xFE;
    _r.h = 0;
  }

  // A' has the flag byte already, F' the carry and the zero flag (as the loader wants it)
  void beginLate(const ZxSpectrumTapeRegs& r) {
    _r = r;
    _done = false;
    _r.b = 0xB0;
    _r.c = 0xFE;
    _r.h = 0;
  }

  template<typename Read, typename Write> bool byte(uint8_t v, Read read, Write write) {
    if (_done) return false;
    // The 8 bits are in L, H has the XOR of all bytes
    _r.l = v;
    _r.h ^= v;
    _r.b = 0xB0;
    // LD A,D; OR E
    _r.a = _r.d | _r.e;
    _r.f = zx_spectrum_tape_flags_logic(_r.a);
    if (!_r.a) {
      // The last byte was the parity byte: LD A,H; CP 1 sets the carry when H is 0
      _r.a = _r.h;
      _r.f = zx_spectrum_tape_flags_cp(_r.h, 1);
      _done = true;
      return false;
    }
    swapAf();
    if (!(_r.f & ZX_SPECTRUM_TAPE_FZ)) {
      // The flag byte: RL C keeps the carry in C, XOR L compares the flag
      const uint8_t c = (_r.c << 1) | (_r.f & ZX_SPECTRUM_TAPE_FC);
      _r.a ^= _r.l;
      _r.f = zx_spectrum_tape_flags_logic(_r.a);
      _r.c = c;
      if (_r.a) {
        _done = true;
        return false;
      }
      // LD A,C; RRA; LD C,A gets the carry back
      _r.a = c >> 1;
      _r.f = (_r.f & (ZX_SPECTRUM_TAPE_FS | ZX_SPECTRUM_TAPE_FZ | ZX_SPECTRUM_TAPE_FPV)) |
        (_r.a & (ZX_SPECTRUM_TAPE_FY | ZX_SPECTRUM_TAPE_FX)) | (c & 1);
      _r.c = _r.a;
    }
    else if (!(_r.f & ZX_SPECTRUM_TAPE_FC)) {
      // VERIFY
      _r.a = read(_r.ix) ^ _r.l;
      _r.f = zx_spectrum_tape_flags_logic(_r.a);
      if (_r.a) {
        _done = true;
        return false;
      }
      ++_r.ix;
      de(de() - 1);
    }
    else {
      write(_r.ix, _r.l);
      ++_r.ix;
      de(de() - 1);
    }
    swapAf();
    return true;
  }

  // The time is up while it waits for the first pulse of the next byte
  void end() {
    if (_done) return;
    _r.a = 0;
    _r.f = ZX_SPECTRUM_TAPE_FZ | ZX_SPECTRUM_TAPE_FH;
    _r.b = 0;
    _r.l = 1;
    _done = true;
  }

  bool done() { return _done; }
  const ZxSpectrumTapeRegs& registers() { return _r; }
};

// SA-BYTES: the number of bytes of the block it saves, with the flag and the parity byte.
// DE is the number of data bytes. For DE = 0xFFFF the ROM saves the flag byte only (DE + 1 is 0).
static inline uint32_t zx_spectrum_tape_save_length(uint16_t de) {
  const uint16_t n = de + 1;
  return n ? (uint32_t)n + 1 : 1;
}

// The registers after SA-BYTES, which saved the block from the registers r
static inline ZxSpectrumTapeRegs zx_spectrum_tape_save_registers(const ZxSpectrumTapeRegs& r) {
  ZxSpectrumTapeRegs o = r;
  const uint32_t n = zx_spectrum_tape_save_length((r.d << 8) | r.e);
  o.a = 0;
  o.f = ZX_SPECTRUM_TAPE_FZ | ZX_SPECTRUM_TAPE_FH | ZX_SPECTRUM_TAPE_FC;
  o.b = 0;
  o.c = 0x0E;
  o.d = 0xFF;
  o.e = 0xFF;
  // H has the XOR of all bytes, which is 0 after the parity byte
  o.h = n == 1 ? r.a : 0;
  o.l = 0;
  o.ix = r.ix + n - 1;
  // From the pilot tone
  o.a_ = 0x0D;
  o.f_ = ZX_SPECTRUM_TAPE_FS | ZX_SPECTRUM_TAPE_FY | ZX_SPECTRUM_TAPE_FH | ZX_SPECTRUM_TAPE_FX | ZX_SPECTRUM_TAPE_FN;
  return o;
}

// The name of the file for a tape name of 10 characters as it is in a header, in at least
// ZX_SPECTRUM_TAPE_FILE_NAME bytes:
//   Letters, digits, spaces and ! # $ % & ' ( ) + , - ; = @ [ ] ^ _ { } ~ stay as they are,
//   all other characters (the ones a file name cannot have, the dot, the pound sign, the
//   copyright sign, codes and keywords) become _. Spaces at the start and at the end are left
//   out, and .tap is added. A name that is empty then is unnamed.tap.
// The SD card does not tell upper case and lower case apart in names, so "prog" and "PROG"
// are the same file.
#define ZX_SPECTRUM_TAPE_FILE_NAME 16
static inline void zx_spectrum_tape_file_name(const uint8_t* name, char* file) {
  static const char keep[] = "!#$%&'()+,-;=@[]^_{}~ ";
  uint32_t first = 0, last = 10;
  while (first < last && name[first] == ' ') ++first;
  while (last > first && name[last - 1] == ' ') --last;
  uint32_t n = 0;
  if (first == last) {
    const char* u = "unnamed";
    while (*u) file[n++] = *u++;
  }
  for (uint32_t i = first; i < last; ++i) {
    const char c = name[i];
    bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
    for (const char* k = keep; !ok && *k; ++k) ok = c == *k;
    file[n++] = ok ? c : '_';
  }
  const char* t = ".tap";
  while (*t) file[n++] = *t++;
  file[n] = 0;
}

// Is the .tap block of len bytes the header that LOAD, VERIFY or MERGE look for? want is the
// type and the name as they are in the header that they look for. As in the ROM the type and
// all 10 characters of the name have to be the same (0xFF as the first character of the name,
// for LOAD "", is not looked at here). The block has to load without an error: 19 bytes with
// the flag 0 and the right parity.
static inline bool zx_spectrum_tape_header_wanted(const uint8_t* want, const uint8_t* block, uint32_t len) {
  if (len != 19 || block[0] != 0 || block[1] != want[0] || block[1] > 3) return false;
  uint8_t parity = 0;
  for (uint32_t i = 0; i < 19; ++i) parity ^= block[i];
  if (parity) return false;
  for (uint32_t i = 1; i <= 10; ++i) if (block[1 + i] != want[i]) return false;
  return true;
}

// Has the .tap file of the stream the header that LOAD, VERIFY or MERGE look for (see above)?
static inline bool zx_spectrum_tape_has_header(InputStream* is, const uint8_t* want) {
  uint32_t pos = 0;
  while (true) {
    uint32_t len = 0;
    if (is->seek(pos) < 0 || is->decodeLsbf(&len, 2) < 0) return false;
    uint8_t block[19];
    if (len == 19 && is->read(block, 19) == 19 && zx_spectrum_tape_header_wanted(want, block, 19)) return true;
    pos += 2 + len;
  }
}
