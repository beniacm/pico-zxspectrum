// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// The zxnDMA of the ZX Spectrum Next (Jam tier only), from the Next documentation (nextreg.txt
// and the zxnDMA notes) and the behaviour of core 3.x.
//
// The registers are written one byte after the other to the port. The first byte says which
// register it is (bits as on the Z80 DMA) and which bytes follow:
//   R0  0xxxxxAA (AA not 00): bit 2 direction (1: A to B), bits 3-6: port A low, high,
//       length low, high follow
//   R1  0xxxx100: bit 3 port A is I/O, bits 5-4 address mode (00 down, 01 up, 1x fixed),
//       bit 6: a timing byte follows (bits 1-0: 00 4 cycles, 01 3, 10 2, 11 4); a byte after it
//       if its bit 5 is set (ignored)
//   R2  0xxxx000: as R1 for port B; after the timing byte, if its bit 5 is set: the prescaler
//   R3  1xxxxx00: bit 6 starts the DMA; bits 3, 4: mask and match bytes follow (ignored)
//   R4  1xxxxx01: bits 6-5 mode (00 byte, 01 continuous, 10 burst), bits 2, 3: port B low,
//       high follow
//   R5  10xxx010: bit 5 restart at the end of the block (bit 4 CE/WAIT, ignored)
//   R6  1xxxxx11: commands, see command()
//
// How it differs from a real Next (README-core.txt):
// - A transfer is done at once, when the DMA is started. The Z80 is stopped for the time that
//   the bytes take (the cycles of the timing bytes, at the speed of the CPU), and longer when
//   there is a prescaler in continuous mode. In burst mode with a prescaler the bytes go at once
//   but the Z80 is not stopped (on a real Next it runs between the bytes).
// - With restart at the end of the block, the block is reloaded but not started again (the
//   DMA is then off). Sound by DMA is not done.
// - The DMA does not wait for the interrupt (register 0xCC to 0xCE) and gives no interrupt.
#include "ZxNextConfig.h"
#if ZX_SPECTRUM_NEXT
#include "ZxSpectrum.h"
#include "ZxNextDma.h"

// _seq: what the next byte written is
enum {
  SEQ_IDLE = 0,
  SEQ_R0_A_LO, SEQ_R0_A_HI, SEQ_R0_LEN_LO, SEQ_R0_LEN_HI,
  SEQ_R1_TIMING, SEQ_R1_SKIP,
  SEQ_R2_TIMING, SEQ_R2_PRESCALER,
  SEQ_R3_MASK, SEQ_R3_MATCH,
  SEQ_R4_B_LO, SEQ_R4_B_HI, SEQ_R4_SKIP,
  SEQ_R6_MASK
};

void ZxNextDma::reset() {
  _portA = _portB = 0;
  _length = 0;
  _aToB = true;
  _aIo = _bIo = false;
  _aMode = _bMode = 1;
  _aTiming = _bTiming = 1;
  _prescaler = 0;
  _mode = 1;
  _autoRestart = false;
  _readMask = 0x7f;
  _src = _dst = 0;
  _counter = 0;
  _z80Mode = false;
  _endOfBlock = false;
  _atLeastOne = false;
  _first = 0;
  _seq = SEQ_IDLE;
  _readSeq = 0;
}

// The cycles of a read or a write for a timing byte
static inline uint32_t zxNextDmaCycles(uint8_t timing) {
  return timing == 2 ? 2 : timing == 1 ? 3 : 4;
}

// The source and the destination from the start addresses, and the counter
void ZxNextDma::load() {
  _src = _aToB ? _portA : _portB;
  _dst = _aToB ? _portB : _portA;
  _counter = _z80Mode ? 0xffff : 0;
  _endOfBlock = false;
}

#ifdef ZX_NEXT_DMA_HOOK
// For measurements of the board: called before a block (cycles 0) and after it (the cycles of the
// CPU the Z80 is stopped for)
void ZX_NEXT_DMA_HOOK(ZxSpectrum* zx, bool end, uint16_t src, uint16_t dst, uint32_t n, bool srcIo, bool dstIo,
  uint8_t srcMode, uint8_t dstMode, uint32_t cycles);
#endif

// The whole block, see above (in RAM on the board: the Chase H.Q. road runs about 28 blocks a frame)
void ZX_NEXT_RUN_B(ZxNextDma::run)() {
  if (!_zx) return;
  const bool srcIo = _aToB ? _aIo : _bIo;
  const bool dstIo = _aToB ? _bIo : _aIo;
  const uint8_t srcMode = _aToB ? _aMode : _bMode;
  const uint8_t dstMode = _aToB ? _bMode : _aMode;
  const uint32_t cost = zxNextDmaCycles(_aToB ? _aTiming : _bTiming) + zxNextDmaCycles(_aToB ? _bTiming : _aTiming);
  // The time between two bytes in cycles of the CPU: a step of the prescaler is 4 T-states at 3.5 MHz
  const uint32_t step = _prescaler ? ((uint32_t)_prescaler * 4) << _zx->speed() : 0;
  const bool stall = !(_prescaler && _mode == 2);
  uint32_t cycles = 0;
#ifdef ZX_NEXT_DMA_HOOK
  const uint16_t hSrc = _src, hDst = _dst;
  const uint32_t hN = (uint16_t)(_length - _counter) ? (uint16_t)(_length - _counter) : 1;
  ZX_NEXT_DMA_HOOK(_zx, false, hSrc, hDst, hN, srcIo, dstIo, srcMode, dstMode, 0);
#endif
  if (!srcIo && !dstIo) {
    // Memory to memory: the bytes the loop below would take, in one call (see dmaCopy). n: the
    // bytes the loop makes; it goes at least once, and a counter of 0xFFFF goes round to 0
    const uint32_t c = _counter;
    const uint32_t n = c < _length ? _length - c : c == 0xFFFF ? 1u + _length : 1u;
    const int32_t dSrc = srcMode == 1 ? 1 : srcMode == 0 ? -1 : 0;
    const int32_t dDst = dstMode == 1 ? 1 : dstMode == 0 ? -1 : 0;
    _zx->dmaCopy(_src, _dst, n, dSrc, dDst);
    _src = (uint16_t)(_src + dSrc * (int32_t)n);
    _dst = (uint16_t)(_dst + dDst * (int32_t)n);
    _counter = (uint16_t)(c + n);
    _atLeastOne = true;
    cycles = (step > cost ? step : cost) * n;
  }
  else do {
    const uint8_t v = _zx->dmaRead(_src, srcIo);
    _zx->dmaWrite(_dst, v, dstIo);
    _counter++;
    _atLeastOne = true;
    if (srcMode == 1) _src++; else if (srcMode == 0) _src--;
    if (dstMode == 1) _dst++; else if (dstMode == 0) _dst--;
    cycles += step > cost ? step : cost;
  } while (_counter < _length);
  _endOfBlock = true;
  if (stall) _zx->dmaStall(cycles);
#ifdef ZX_NEXT_DMA_HOOK
  ZX_NEXT_DMA_HOOK(_zx, true, hSrc, hDst, hN, srcIo, dstIo, srcMode, dstMode, stall ? cycles : 0);
#endif
  if (_autoRestart) {
    load();
    _endOfBlock = true;
  }
}

// The next value to read after the one at bit from of the read mask (7: from the start)
uint8_t ZxNextDma::nextRead(uint8_t from) {
  for (uint32_t i = 1; i <= 7; ++i) {
    const uint32_t b = (from + i) % 7;
    if (_readMask & (1 << b)) return b;
  }
  return 0;
}

// R6
void ZxNextDma::command(uint8_t v) {
  switch (v) {
    case 0xC3: // reset
      _endOfBlock = false;
      _atLeastOne = false;
      _aTiming = _bTiming = 1;
      _prescaler = 0;
      _autoRestart = false;
      break;
    case 0xC7: _aTiming = 1; break;
    case 0xCB: _bTiming = 1; break;
    case 0xCF: load(); break; // load
    case 0xD3: // continue: the counter again, the addresses as they are
      _endOfBlock = false;
      _counter = _z80Mode ? 0xffff : 0;
      break;
    case 0x8B: // reinitialise the status
      _endOfBlock = false;
      _atLeastOne = false;
      break;
    case 0xBF: _readSeq = 0; break; // read the status
    case 0xA7: _readSeq = nextRead(6); break; // start the read sequence
    case 0xBB: _seq = SEQ_R6_MASK; break;
    case 0x87: run(); break; // enable
    case 0x83: break; // disable: nothing runs
    default: break; // the interrupt commands, force ready
  }
}

void ZxNextDma::write(uint8_t v, bool z80Mode) {
  switch (_seq) {
    case SEQ_IDLE:
      _first = v;
      _z80Mode = z80Mode;
      if (!(v & 0x80)) {
        if (v & 3) {
          _aToB = v & 4;
          _seq = (v & 0x08) ? SEQ_R0_A_LO : (v & 0x10) ? SEQ_R0_A_HI : (v & 0x20) ? SEQ_R0_LEN_LO : (v & 0x40) ? SEQ_R0_LEN_HI : SEQ_IDLE;
        }
        else if (v & 4) {
          _aIo = v & 8;
          _aMode = (v >> 4) & 3;
          _seq = (v & 0x40) ? SEQ_R1_TIMING : SEQ_IDLE;
        }
        else {
          _bIo = v & 8;
          _bMode = (v >> 4) & 3;
          _seq = (v & 0x40) ? SEQ_R2_TIMING : SEQ_IDLE;
        }
      }
      else if ((v & 3) == 0) {
        _seq = (v & 0x08) ? SEQ_R3_MASK : (v & 0x10) ? SEQ_R3_MATCH : SEQ_IDLE;
        if (v & 0x40) run();
      }
      else if ((v & 3) == 1) {
        _mode = (v >> 5) & 3;
        _seq = (v & 0x04) ? SEQ_R4_B_LO : (v & 0x08) ? SEQ_R4_B_HI : (v & 0x10) ? SEQ_R4_SKIP : SEQ_IDLE;
      }
      else if ((v & 0xC7) == 0x82) {
        _autoRestart = v & 0x20;
      }
      else if ((v & 3) == 3) {
        command(v);
      }
      break;
    case SEQ_R0_A_LO:
      _portA = (_portA & 0xff00) | v;
      _seq = (_first & 0x10) ? SEQ_R0_A_HI : (_first & 0x20) ? SEQ_R0_LEN_LO : (_first & 0x40) ? SEQ_R0_LEN_HI : SEQ_IDLE;
      break;
    case SEQ_R0_A_HI:
      _portA = (_portA & 0xff) | (v << 8);
      _seq = (_first & 0x20) ? SEQ_R0_LEN_LO : (_first & 0x40) ? SEQ_R0_LEN_HI : SEQ_IDLE;
      break;
    case SEQ_R0_LEN_LO:
      _length = (_length & 0xff00) | v;
      _seq = (_first & 0x40) ? SEQ_R0_LEN_HI : SEQ_IDLE;
      break;
    case SEQ_R0_LEN_HI:
      _length = (_length & 0xff) | (v << 8);
      _seq = SEQ_IDLE;
      break;
    case SEQ_R1_TIMING:
      _aTiming = v & 3;
      _seq = (v & 0x20) ? SEQ_R1_SKIP : SEQ_IDLE;
      break;
    case SEQ_R2_TIMING:
      _bTiming = v & 3;
      _seq = (v & 0x20) ? SEQ_R2_PRESCALER : SEQ_IDLE;
      break;
    case SEQ_R2_PRESCALER:
      _prescaler = v;
      _seq = SEQ_IDLE;
      break;
    case SEQ_R3_MASK:
      _seq = (_first & 0x10) ? SEQ_R3_MATCH : SEQ_IDLE;
      break;
    case SEQ_R4_B_LO:
      _portB = (_portB & 0xff00) | v;
      _seq = (_first & 0x08) ? SEQ_R4_B_HI : SEQ_IDLE;
      break;
    case SEQ_R4_B_HI:
      _portB = (_portB & 0xff) | (v << 8);
      _seq = SEQ_IDLE;
      break;
    case SEQ_R6_MASK:
      _readMask = v;
      _readSeq = nextRead(6);
      _seq = SEQ_IDLE;
      break;
    default:
      _seq = SEQ_IDLE;
      break;
  }
}

uint8_t ZxNextDma::read() {
  uint8_t r;
  const uint16_t a = _aToB ? _src : _dst;
  const uint16_t b = _aToB ? _dst : _src;
  switch (_readSeq) {
    case 0: r = 0x1A | (_endOfBlock ? 0 : 0x20) | (_atLeastOne ? 1 : 0); break;
    case 1: r = _counter; break;
    case 2: r = _counter >> 8; break;
    case 3: r = a; break;
    case 4: r = a >> 8; break;
    case 5: r = b; break;
    default: r = b >> 8; break;
  }
  _readSeq = nextRead(_readSeq);
  return r;
}

#endif
