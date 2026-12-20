// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

#include <stdint.h>

class ZxSpectrum;

// The zxnDMA of the ZX Spectrum Next (Jam tier only): port 0x6B (zxn mode, a block of length
// bytes) and port 0x0B (Z80 DMA mode, length + 1 bytes). See ZxNextDma.cpp for what it does and
// how it differs from a real Next.
class ZxNextDma {
  ZxSpectrum* _zx;
  // The registers as written
  uint16_t _portA, _portB;  // R0 and R4: start addresses
  uint16_t _length;         // R0: block length
  bool _aToB;               // R0 bit 2
  bool _aIo, _bIo;          // R1 and R2 bit 3
  uint8_t _aMode, _bMode;   // R1 and R2 bits 5-4: 00 down, 01 up, 1x fixed
  uint8_t _aTiming, _bTiming; // R1 and R2 timing byte bits 1-0: cycles 4, 3, 2, 4
  uint8_t _prescaler;       // R2: 0, or the time between two bytes in steps of 1/875 kHz
  uint8_t _mode;            // R4 bits 6-5: 00 byte, 01 continuous, 10 burst
  bool _autoRestart;        // R5 bit 5
  uint8_t _readMask;        // R6 0xBB: which values a read gives
  // The transfer
  uint16_t _src, _dst;
  uint16_t _counter;
  bool _z80Mode;            // The block was loaded by port 0x0B
  bool _endOfBlock;         // Status: the block is done
  bool _atLeastOne;         // Status: a byte has gone
  // Writing the registers
  uint8_t _first;           // The first byte of the register being written
  uint8_t _seq;             // What the next byte is, see ZxNextDma.cpp
  uint8_t _readSeq;         // What the next read gives: 0 to 6 by bit of the read mask

  void command(uint8_t v);
  void load();
  void run();
  uint8_t nextRead(uint8_t from);

public:
  ZxNextDma() : _zx(0) { reset(); }
  void init(ZxSpectrum* zx) { _zx = zx; }
  void reset();
  // z80Mode: the write is to port 0x0B
  void write(uint8_t v, bool z80Mode = false);
  uint8_t read();
};
