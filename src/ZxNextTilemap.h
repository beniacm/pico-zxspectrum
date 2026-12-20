// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

#include <stdint.h>

// The tilemap of the ZX Spectrum Next (Jam tier only), as the core 3.02 has it.
//
// Registers:
//   0x6B  bit 7 on, bit 6 80x32 (otherwise 40x32), bit 5 no attribute bytes (0x6C for all),
//         bit 4 the second tilemap palette, bit 3 text mode, bit 1 512 tiles, bit 0 tiles over the ULA
//   0x6C  the attribute when bit 5 of 0x6B is set
//   0x6E  bit 7 bank 7 (otherwise 5), bits 0-5 the high byte of the offset of the map in it
//   0x6F  the same for the tile definitions
//   0x2F, 0x30  X scroll, 10 bits; 0x31  Y scroll
//   0x4C  the transparent index (4 bits)
//   0x1B  clip window X1, X2 (in units of 2 pixels of 320), Y1, Y2
// A map entry is a tile number and (without 0x6B bit 5) an attribute: bits 4-7 palette offset,
// bit 3 X mirror, bit 2 Y mirror, bit 1 rotate, bit 0 ULA over this tile (with 512 tiles: bit 8
// of the tile number). A tile is 8x8 nibbles (32 bytes), in text mode 8x8 bits (8 bytes) with
// bits 1-7 of the attribute as the palette offset.
// The tilemap covers the whole 320x256 picture: 40 columns of 8 pixels, or 80 of 4 (in 640).

class ZxNextTilemap {
  uint8_t _control;   // 0x6B
  uint8_t _attr;      // 0x6C
  uint8_t _mapBase;   // 0x6E
  uint8_t _tileBase;  // 0x6F
  uint16_t _scrollX;  // 0x2F and 0x30
  uint8_t _scrollY;   // 0x31
  uint8_t _transparent; // 0x4C
  uint8_t _clip[4];   // 0x1B
  uint8_t _clipIndex;

public:
  ZxNextTilemap() { reset(); }

  void reset() {
    _control = 0;
    _attr = 0;
    _mapBase = 0x6C;
    _tileBase = 0x4C;
    _scrollX = 0;
    _scrollY = 0;
    _transparent = 0x0F;
    _clip[0] = 0; _clip[1] = 159; _clip[2] = 0; _clip[3] = 255;
    _clipIndex = 0;
  }

  void writeReg(uint32_t reg, uint8_t v) {
    switch (reg) {
      case 0x6B: _control = v; break;
      case 0x6C: _attr = v; break;
      case 0x6E: _mapBase = v & 0xBF; break;
      case 0x6F: _tileBase = v & 0xBF; break;
      case 0x2F: _scrollX = (_scrollX & 0xff) | ((v & 3) << 8); break;
      case 0x30: _scrollX = (_scrollX & 0x300) | v; break;
      case 0x31: _scrollY = v; break;
      case 0x4C: _transparent = v & 0x0F; break;
      default: break;
    }
  }
  int32_t readReg(uint32_t reg) {
    switch (reg) {
      case 0x6B: return _control;
      case 0x6C: return _attr;
      case 0x6E: return _mapBase;
      case 0x6F: return _tileBase;
      case 0x2F: return _scrollX >> 8;
      case 0x30: return _scrollX & 0xff;
      case 0x31: return _scrollY;
      case 0x4C: return _transparent;
      default: return -1;
    }
  }
  void writeClip(uint8_t v) { _clip[_clipIndex] = v; _clipIndex = (_clipIndex + 1) & 3; }
  uint8_t readClip() { return _clip[_clipIndex]; }
  void resetClipIndex() { _clipIndex = 0; }
  uint8_t clipIndex() { return _clipIndex; }

  bool on() const { return _control & 0x80; }
  bool wide() const { return (_control & 0xC0) == 0xC0; }
  bool overUla() const { return _control & 0x01; }
  uint8_t transparent() const { return _transparent; }

  // Draws line y (0-255) of the tilemap: buf[x] is the colour RRRGGGBBB from pal (the tilemap
  // palette shown), with TRANSPARENT (0x200) for a transparent pixel and BELOW (0x1000) for one
  // under the ULA. In text mode a pixel is also transparent when its colour is the global
  // transparent colour tr (register 0x14). tab is pal made ready for the other modes: tab[i] the
  // pixel of index i (TRANSPARENT when i & 15 is the transparent index), tab[256 + i] the same
  // with BELOW (see ZxNext::tileTable). bank5 and bank5hi are the two 8K pages of RAM bank 5
  // (pages 10 and 11, which need not be next to each other), bank7 the 8K of bank 7 that the
  // tilemap can use (page 14). width is 320 or 640. Gives false when no pixel in the window has a colour
  // that is not the transparent index (register 0x4C; in text mode: when the window is empty).
  // Then the layer is not there on this line, as for the mixing before.
  static const uint32_t TRANSPARENT = 0x200, BELOW = 0x1000;
  bool line(uint32_t y, uint16_t* buf, uint32_t width, const uint8_t* bank5, const uint8_t* bank5hi, const uint8_t* bank7,
    const uint16_t* pal, uint32_t tr, const uint16_t* tab) const;
  // The same over a line of 320 pixels that has the ULA in it (ZxNext::ULA_MARK, TRANSPARENT alone
  // where it is transparent): a pixel with a colour goes over it, or for a tile under the ULA where
  // the ULA is TRANSPARENT; belowToo false: the ULA has no transparent pixel. For a line that is
  // not 640 wide. out is in the out form (ZX_NEXT_OUT, ZX_NEXT_OUT_NONE where the ULA is
  // transparent); tabOut is tab in the out form (ZX_NEXT_OUT_NONE for a transparent pixel), or
  // tab itself without ZX_NEXT_OUT_RGB565.
  void over(uint32_t y, uint16_t* out, bool belowToo, const uint8_t* bank5, const uint8_t* bank5hi, const uint8_t* bank7,
    const uint16_t* pal, uint32_t gtr, const uint16_t* tab, const uint16_t* tabOut) const;
private:
  template<bool OVER> bool lineT(uint32_t y, uint16_t* buf, uint32_t width, const uint8_t* bank5, const uint8_t* bank5hi, const uint8_t* bank7,
    const uint16_t* pal, uint32_t gtr, const uint16_t* tab, const uint16_t* tabOut, bool belowToo) const;
public:
  bool secondPalette() const { return _control & 0x10; }
  bool textMode() const { return _control & 0x08; }
};
