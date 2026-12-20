// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

#include <stdint.h>
#include <string.h>

// The copper of the ZX Spectrum Next (Jam tier only), as the core 3.02 has it.
//
// 1024 instructions of 16 bits, in 2K: the byte at an even address is the high byte.
//   WAIT  1 hhhhhh vvvvvvvvv   wait until the active line (as registers 0x1E/0x1F read it) is v
//                              and the horizontal counter of the ULA is at least h * 8 + 12
//   MOVE  0 rrrrrrr dddddddd   write d to Next register r (0 to 127); MOVE 0,0 does nothing
// Registers:
//   0x60  write a byte at the address, then the address + 1
//   0x61  the low 8 bits of the address
//   0x62  bits 7-6: 00 stop, 01 start from 0, 10 go on from where it was, 11 start from 0 and
//         again from 0 at the start of each frame; bits 2-0 the high bits of the address.
//         A write of the same start bits does not change anything.
//   0x63  two writes: the high byte to the even address, then the low byte, the instruction is
//         written with the second, then the address + 1 after each
// The copper is so fast (2 clocks of 28 MHz for a MOVE) that here all MOVEs until the next WAIT
// that is not yet reached are done at once.
// The horizontal counter starts a line (as the active line counts it) at hc0: 116 for the 48K
// timing, 124 for the 128K timing, and counts 2 for each T-state, to the end of the line of the
// ULA (maxHc) and then from 0.

typedef void (*zx_next_copper_write_t)(void* context, uint32_t reg, uint8_t value);

class ZxNextCopper {
  uint8_t _mem[2048];
  uint16_t _addr;   // Registers 0x61 and 0x62 bits 2-0, 11 bits
  uint8_t _mode;    // Register 0x62 bits 7-6
  uint16_t _pc;     // The instruction, 10 bits
  uint8_t _msb;     // The first byte of a write to 0x63

public:
  ZxNextCopper() { memset(_mem, 0, sizeof(_mem)); reset(); }

  void reset() {
    _addr = 0;
    _mode = 0;
    _pc = 0;
    _msb = 0;
  }

  void writeReg(uint32_t reg, uint8_t v) {
    switch (reg) {
      case 0x60:
        _mem[_addr] = v;
        _addr = (_addr + 1) & 0x7ff;
        break;
      case 0x61:
        _addr = (_addr & 0x700) | v;
        break;
      case 0x62: {
        _addr = (_addr & 0xff) | ((v & 7) << 8);
        const uint8_t mode = v >> 6;
        if (mode != _mode) {
          _mode = mode;
          if (mode == 1 || mode == 3) _pc = 0;
        }
        break;
      }
      case 0x63:
        if (!(_addr & 1)) _msb = v;
        else {
          _mem[_addr & 0x7fe] = _msb;
          _mem[_addr] = v;
        }
        _addr = (_addr + 1) & 0x7ff;
        break;
      default: break;
    }
  }
  int32_t readReg(uint32_t reg) {
    switch (reg) {
      case 0x61: return _addr & 0xff;
      case 0x62: return (_mode << 6) | (_addr >> 8);
      default: return 0;
    }
  }

  bool on() { return _mode != 0; }

  // At the start of a frame (the active line 0)
  void frameStart() { if (_mode == 3) _pc = 0; }

  // The copper for line line up to T-state to of it. hc0 and maxHc: see above.
  void run(uint32_t line, uint32_t to, uint32_t hc0, uint32_t maxHc, zx_next_copper_write_t write, void* context) {
    if (!_mode) return;
    for (uint32_t n = 0; n < 2048; ++n) {
      const uint32_t i = _mem[_pc << 1] << 8 | _mem[(_pc << 1) | 1];
      if (i & 0x8000) {
        if ((i & 0x1ff) != line) return;
        const uint32_t x = ((i >> 9) & 0x3f) * 8 + 12;
        if (x > maxHc) return;
        const uint32_t t = x <= hc0 ? 0 : (x - hc0 + 1) >> 1;
        if (t >= to) return;
      }
      else if (i & 0x7f00) {
        write(context, (i >> 8) & 0x7f, i & 0xff);
      }
      _pc = (_pc + 1) & 0x3ff;
    }
  }
};
