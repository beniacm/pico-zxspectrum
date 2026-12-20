// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

#include <stdint.h>
#include <string.h>

// The 128 hardware sprites of the ZX Spectrum Next (Jam tier only), as the core 3.02 has them.
//
// Memory: 16K of patterns, 64 patterns of 16x16 bytes (8-bit) or 128 of 16x16 nibbles (4-bit),
// and 5 bytes of attributes for each sprite.
//
// Ports:
//   0x303B (W)  Bits 0-6: the sprite whose attributes port 0x57 writes next, from its first byte.
//               Bits 0-5: the pattern that port 0x5B writes next, bit 7 adds 128 bytes (the second
//               half of an 8-bit pattern, where a 4-bit pattern with N6 = 1 is).
//   0x303B (R)  Bit 1: a line had more sprites than the time of a line allows (some were not drawn).
//               Bit 0: two sprites had a pixel at the same place. Reading clears both.
//   0x57   (W)  The next attribute byte of the sprite. After byte 3 with bit 6 clear (no fifth byte)
//               and after byte 4 it goes on to byte 0 of the next sprite.
//   0x5B   (W)  The next byte of pattern memory, then the next address (it wraps at 16K).
// Next registers:
//   0x09 bit 4  0x34 and port 0x303B in lockstep (written through ZxNext)
//   0x15        bit 6: sprite 0 on top (otherwise 127 on top), bit 5: clip in over-border mode,
//               bit 1: sprites over the border, bit 0: sprites on (the other bits are not here)
//   0x19        clip window X1, X2, Y1, Y2 (with 0x1C bit 1 resetting the index)
//   0x34        the sprite for 0x35 to 0x39 (bit 7: with lockstep, the pattern offset of 0x303B)
//   0x35-0x39   attribute byte 0 to 4 of that sprite
//   0x75-0x79   the same, then the sprite number + 1
//   0x4B        the transparent index (for 4-bit patterns its low nibble)
//
// Attributes:
//   0  X bits 0-7
//   1  Y bits 0-7
//   2  bits 4-7 palette offset, bit 3 X mirror, bit 2 Y mirror, bit 1 rotate, bit 0 X bit 8
//      (relative sprite: bit 0 = the palette offset is added to the one of its anchor)
//   3  bit 7 visible, bit 6 byte 4 is used, bits 0-5 the pattern (N0-N5)
//   4  anchor: bit 7 4-bit pattern, bit 6 N6 (the 128-byte half of a 4-bit pattern),
//              bit 5 relatives are "unified" (they turn and scale with the anchor) or "composite",
//              bits 3-4 X scale, bits 1-2 Y scale (x1, x2, x4, x8), bit 0 Y bit 8
//      relative (bits 7-6 = 01): bit 5 N6, bits 3-4 X scale, bits 1-2 Y scale,
//              bit 0 the pattern is added to the one of the anchor
//   A relative sprite takes its place as a signed offset (bytes 0 and 1) from its anchor, the last
//   sprite before it that is not relative. It is visible only when its anchor is. With a unified
//   anchor the offsets are turned, mirrored and scaled as the anchor is, and so is the sprite.
//
// Place: X 0-511 and Y 0-511 in the 320x256 picture of the Next, X 32 and Y 32 is the top left of
// the 256x192 paper. A sprite that starts at X from 512 - its width on comes in at the left.
// Each line is drawn into a line buffer in sprite order: a later sprite covers an earlier one,
// or with bit 6 of 0x15 an earlier one stays. A pixel that is the transparent index is not drawn.
//
// The time of a line: the Next draws the sprites of a line in the time of the line before, one
// clock of 28 MHz for each of the 128 sprites and one for each pixel of a sprite on that line
// (16 << X scale, less where it ends at the right of the picture). When the time of a line is
// used up (lineClocks), the sprites after are not drawn on that line and status bit 1 is set.

#define ZX_NEXT_SPRITE_BANDS 32   // Bands of 8 lines in the 256 lines of the picture
// The sprite lists (2 KB each): lines captured but not yet drawn keep theirs, and capture waits
// when the next list is still kept (see ZxNext::capture). 3 is enough when the lines are drawn as
// they are captured or a few lines later; more lists let a deeper queue of captured lines take
// more sprite changes without waiting.
#ifndef ZX_NEXT_SPRITE_LISTS
#define ZX_NEXT_SPRITE_LISTS 3
#endif

class ZxNextSprites {
public:
  uint8_t pattern[0x4000];
  uint8_t attr[128][5];

private:
  uint16_t _attrIndex;     // Port 0x57: sprite * 8 + byte
  uint16_t _patternIndex;  // Port 0x5B: 14 bits
  uint8_t _mirror;         // Register 0x34, bit 7 kept for the lockstep
  mutable uint8_t _status; // Port 0x303B read (set by line, which may run on another core)
  uint8_t _transparent;    // Register 0x4B
  uint8_t _control;        // Register 0x15 bits 0, 1, 5 and 6
  bool _tie;               // Register 0x09 bit 4
  uint8_t _clip[4];        // Register 0x19
  uint8_t _clipIndex;
  uint32_t _visibleCount;  // Sprites with the visible bit, when 0 nothing is drawn
  bool _dirty;             // An attribute changed since the last list was made

public:
  // A sprite as it is drawn, made from the attributes when they change
  struct Drawn {
    uint16_t x, y;         // 9 bits each
    uint16_t patternAddr;  // The first byte of the pattern (8-bit) or the byte with its first nibble
    uint8_t index;         // The number of the sprite
    uint8_t xs, ys;        // The scales as shifts, 0 to 3
    uint8_t flags;         // See D_ below
    uint8_t paloff;        // The palette offset, in the high nibble of the index
  };
  // D_FAST: not turned, not scaled in X and all 16 pixels on the line (x up to 304)
  static const uint8_t D_4BIT = 1, D_XMIRROR = 2, D_YMIRROR = 4, D_ROTATE = 8, D_FAST = 16;
  // The visible sprites in their order, made from the attributes when they change (by prepare,
  // on the core that runs the Z80), and which of them are on each band of 8 lines, so that a line
  // without sprites costs one test. There are LISTS of them, so that lines captured before a
  // change can still be drawn with the list they had; users counts those lines.
  static const uint32_t LISTS = ZX_NEXT_SPRITE_LISTS;
  static_assert(LISTS >= 2, "two sprite lists at least");
  struct List {
    Drawn drawn[128];
    uint32_t count;
    uint32_t bands[ZX_NEXT_SPRITE_BANDS][4];   // Bit k: drawn[k] has a line in the band
  };
private:
  List _lists[LISTS];
  uint32_t _list;                      // The last list made
  mutable volatile uint32_t _users[LISTS];

  void attrWritten(uint32_t sprite, uint32_t byte, uint8_t v) {
    if (byte == 3) {
      const bool was = attr[sprite][3] & 0x80, now = v & 0x80;
      if (was != now) _visibleCount += now ? 1 : -1;
    }
    attr[sprite][byte] = v;
    _dirty = true;
  }

  void resolve(List& l);

public:
  ZxNextSprites() {
    for (uint32_t i = 0; i < LISTS; ++i) { _users[i] = 0; _lists[i].count = 0; }
    _list = 0;
    reset();
  }

  void reset() {
    memset(attr, 0, sizeof(attr));
    _attrIndex = 0;
    _patternIndex = 0;
    _mirror = 0;
    _status = 0;
    _transparent = 0xE3;
    _control = 0;
    _tie = false;
    _clip[0] = 0; _clip[1] = 255; _clip[2] = 0; _clip[3] = 191;
    _clipIndex = 0;
    _visibleCount = 0;
    // The lists are left as they are: lines captured before the reset (in a queue, or on the other
    // core) may still be drawn with them and released. The next capture makes a new list.
    _dirty = true;
  }

  // ---- ports
  void writePort303b(uint8_t v) {
    _attrIndex = (v & 0x7f) << 3;
    _patternIndex = ((v & 0x3f) << 8) | (v & 0x80);
    if (_tie) _mirror = v;
  }
  uint8_t readPort303b() {
    // The lines may be drawn on another core, which sets the bits with an atomic OR
    return __atomic_exchange_n(&_status, (uint8_t)0, __ATOMIC_RELAXED);
  }
  void writePort57(uint8_t v) {
    const uint32_t sprite = _attrIndex >> 3, byte = _attrIndex & 7;
    attrWritten(sprite, byte, v);
    if (byte >= 4 || (byte == 3 && !(v & 0x40))) {
      _attrIndex = ((sprite + 1) & 0x7f) << 3;
      if (_tie) _mirror = (_mirror & 0x80) | ((sprite + 1) & 0x7f);
    }
    else {
      ++_attrIndex;
    }
  }
  void writePort5b(uint8_t v) {
    pattern[_patternIndex] = v;
    _patternIndex = (_patternIndex + 1) & 0x3fff;
  }

  // ---- registers
  void writeTie(bool tie) { _tie = tie; }
  void writeControl(uint8_t nr15) { _control = nr15 & 0x63; }
  uint8_t control() { return _control; }
  void writeTransparent(uint8_t v) { _transparent = v; _dirty = true; }
  uint8_t transparent() { return _transparent; }
  void writeClip(uint8_t v) { _clip[_clipIndex] = v; _clipIndex = (_clipIndex + 1) & 3; }
  uint8_t readClip() { return _clip[_clipIndex]; }
  void resetClipIndex() { _clipIndex = 0; }
  uint8_t clipIndex() { return _clipIndex; }
  const uint8_t* clip() { return _clip; }

  void writeNumber(uint8_t v) {
    _mirror = v;
    if (_tie) {
      _attrIndex = (v & 0x7f) << 3;
      _patternIndex = ((v & 0x3f) << 8) | (v & 0x80);
    }
  }
  uint8_t readNumber() { return _mirror & 0x7f; }

  // Registers 0x35 to 0x39 (byte 0 to 4) and 0x75 to 0x79 (inc)
  void writeAttr(uint32_t byte, uint8_t v, bool inc) {
    attrWritten(_mirror & 0x7f, byte, v);
    if (inc) {
      _mirror = (_mirror & 0x80) | ((_mirror + 1) & 0x7f);
      if (_tie) {
        _attrIndex = (_mirror & 0x7f) << 3;
        _patternIndex = ((_mirror & 0x3f) << 8) | (_mirror & 0x80);
      }
    }
  }
  uint8_t readAttr(uint32_t byte) { return attr[_mirror & 0x7f][byte]; }

  bool on() { return (_control & 1) && _visibleCount; }
  uint8_t status() { return _status; }

  // How long prepare waits for a list that lines not drawn yet still use: rounds of its loop
  // (about 20 ms at 270 MHz). Then it takes the list anyway, so that the Z80 never waits for ever
  // (a platform that loses lines without done): those lines may then be drawn with the new list.
  static const uint32_t WAIT_ROUNDS = 1u << 20;

  // For a line captured now (core of the Z80): makes the list if an attribute changed, counts
  // one more user of it and gives its number. release() when the line is drawn.
  uint32_t prepare() {
    if (_dirty) {
      uint32_t n = _list + 1;
      if (n == LISTS) n = 0;
      // A list still used by a line not drawn yet is not made again: wait for the other core,
      // but not without end
      for (uint32_t r = 0; __atomic_load_n(&_users[n], __ATOMIC_ACQUIRE); ++r) {
        if (r >= WAIT_ROUNDS) {
          __atomic_store_n(&_users[n], 0, __ATOMIC_RELEASE);
          break;
        }
      }
      resolve(_lists[n]);
      _list = n;
      _dirty = false;
    }
    __atomic_fetch_add(&_users[_list], 1, __ATOMIC_ACQ_REL);
    return _list;
  }
  // One user less; never below 0 (a release after prepare took the list by force, see WAIT_ROUNDS)
  void release(uint32_t list) const {
    uint32_t v = __atomic_load_n(&_users[list], __ATOMIC_ACQUIRE);
    while (v && !__atomic_compare_exchange_n(&_users[list], &v, v - 1, true, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {}
  }
  const List& list(uint32_t n) const { return _lists[n]; }

  // Draws the sprites of line y (0 to 255 of the 320x256 picture) of list n into buf: buf[x] is
  // 0x100 + the colour index for a sprite pixel, and stays as it was (0) for none. control and
  // transparent are registers 0x15 and 0x4B, lineClocks the time of a line in clocks of 28 MHz.
  // Gives false when no pixel is in buf, otherwise x1 and x2, the first and last x written.
  // Sets the status bits as the Next does. The clip window is not applied (see window).
  bool line(uint32_t y, uint16_t* buf, uint32_t n, uint8_t control, uint8_t transparent, uint32_t lineClocks,
    uint32_t& x1, uint32_t& x2) const;
  // The same straight into a line of the picture, out (320 pixels, or 640 with wide: each sprite
  // pixel is two), the colours from pal (the sprite palette). mark (320) is 0 where nothing stops a
  // sprite pixel, 0x200 where it is not shown (for wide 0x200 the left and 0x400 the right half):
  // a pixel of a layer above or out of the clip window. paint adds 0x100 where a sprite pixel is
  // (for the collisions and bit 6 of register 0x15). x1 and x2: as line, the marks to clear.
  // Call only when band(y, n) is not empty.
  bool paint(uint32_t y, uint16_t* mark, uint16_t* out, bool wide, const uint16_t* pal, uint32_t n, uint8_t control,
    uint8_t transparent, uint32_t lineClocks, uint32_t& x1, uint32_t& x2) const;
  // Some sprite may be on line y of list n (its band of 8 lines is not empty)
  bool band(uint32_t y, uint32_t n) const {
    const uint32_t* b = _lists[n].bands[(y >> 3) & (ZX_NEXT_SPRITE_BANDS - 1)];
    return b[0] | b[1] | b[2] | b[3];
  }
  // As the Next was before: with the registers and list of now (for the tests)
  bool line(uint32_t y, uint16_t* buf, uint32_t lineClocks) {
    const uint32_t n = prepare();
    uint32_t x1, x2;
    const bool any = line(y, buf, n, _control, _transparent, lineClocks, x1, x2);
    release(n);
    return any;
  }

  // The part of the picture where sprite pixels are shown on line y, as the clip window and
  // register 0x15 say: x from x1 to x2 inclusive. Gives false when no x is.
  static bool window(uint32_t y, uint8_t control, const uint8_t* clip, uint32_t& x1, uint32_t& x2);
  bool window(uint32_t y, uint32_t& x1, uint32_t& x2) { return window(y, _control, _clip, x1, x2); }
};
