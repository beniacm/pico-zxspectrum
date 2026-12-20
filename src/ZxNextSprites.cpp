// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#include "ZxNextConfig.h"
#include "ZxNextSprites.h"
#include <string.h>
#include <stddef.h>
ZX_NEXT_LINE_OPTIONS   // see ZxNextConfig.h
#include <pico/stdlib.h>   // __not_in_flash_func: the line function runs from RAM

// The list of the sprites that are visible, with what the relative ones take from their anchor
void ZX_NEXT_RAM_C(ZxNextSprites::resolve)(List& l) {
  // The anchor: the last sprite that is not relative
  bool aVis = false, aUnified = false, aH = false, aRot = false, aXm = false, aYm = false;
  uint32_t aX = 0, aY = 0, aPat = 0, aPal = 0, aXs = 0, aYs = 0;
  uint32_t n = 0;
  for (uint32_t i = 0; i < 128; ++i) {
    const uint8_t* a = attr[i];
    const bool has4 = a[3] & 0x40;
    const bool rel = has4 && (a[4] & 0xC0) == 0x40;
    // A hidden sprite costs little: a hidden anchor only hides its relative sprites (nothing
    // else of it is used then), a hidden relative sprite changes nothing
    if (!(a[3] & 0x80)) {
      if (!rel) aVis = false;
      continue;
    }
    if (rel && !aVis) continue;
    uint32_t x, y, pat, pal, xs, ys;
    bool vis, h, rot, xm, ym;
    if (!rel) {
      x = ((a[2] & 1) << 8) | a[0];
      y = ((has4 ? (a[4] & 1) : 0) << 8) | a[1];
      h = has4 && (a[4] & 0x80);
      pat = ((a[3] & 0x3f) << 1) | (h && (a[4] & 0x40) ? 1 : 0);
      vis = a[3] & 0x80;
      xs = has4 ? (a[4] >> 3) & 3 : 0;
      ys = has4 ? (a[4] >> 1) & 3 : 0;
      xm = a[2] & 8;
      ym = a[2] & 4;
      rot = a[2] & 2;
      pal = a[2] >> 4;
      aVis = vis; aX = x; aY = y; aPat = pat; aPal = pal; aH = h;
      aUnified = has4 && (a[4] & 0x20);
      if (aUnified) { aRot = rot; aXm = xm; aYm = ym; aXs = xs; aYs = ys; }
      else { aRot = aXm = aYm = false; aXs = aYs = 0; }
    }
    else {
      // The offset from the anchor, turned, mirrored and scaled as a unified anchor is
      uint32_t x0 = aRot ? a[1] : a[0];
      uint32_t y0 = aRot ? a[0] : a[1];
      if (aRot != aXm) x0 = (0x100 - x0) & 0xff;
      if (aYm) y0 = (0x100 - y0) & 0xff;
      const int32_t x2 = (int32_t)(int8_t)x0 * (1 << aXs);
      const int32_t y2 = (int32_t)(int8_t)y0 * (1 << aYs);
      x = (aX + x2) & 0x1ff;
      y = (aY + y2) & 0x1ff;
      pal = (a[2] & 1) ? (aPal + (a[2] >> 4)) & 15 : a[2] >> 4;
      const bool ownXm = a[2] & 8, ownYm = a[2] & 4, ownRot = a[2] & 2;
      const bool relXm = aRot ? (ownYm != ownRot) : ownXm;
      const bool relYm = aRot ? (ownXm != ownRot) : ownYm;
      if (aUnified) {
        xm = aXm != relXm;
        ym = aYm != relYm;
        rot = aRot != ownRot;
        xs = aXs;
        ys = aYs;
      }
      else {
        xm = ownXm;
        ym = ownYm;
        rot = ownRot;
        xs = (a[4] >> 3) & 3;
        ys = (a[4] >> 1) & 3;
      }
      vis = aVis && (a[3] & 0x80);
      h = aH;
      pat = ((a[3] & 0x3f) << 1) | (h && (a[4] & 0x20) ? 1 : 0);
      if (a[4] & 1) pat = (pat + aPat) & 0x7f;
    }
    if (!vis) continue;
    Drawn& d = l.drawn[n++];
    d.x = x;
    d.y = y;
    d.index = i;
    d.xs = xs;
    d.ys = ys;
    d.paloff = pal << 4;
    // The rotation swaps the mirror of X
    d.flags = (h ? D_4BIT : 0) | ((xm != rot) ? D_XMIRROR : 0) | (ym ? D_YMIRROR : 0) | (rot ? D_ROTATE : 0) |
      (!rot && !xs && x <= 304 ? D_FAST : 0);
    d.patternAddr = h ? pat << 7 : (pat & 0x7e) << 7;
  }
  l.count = n;
  // The bands of each sprite: lines y to y + height - 1, the 9 bits wrapping at 512
  memset(l.bands, 0, sizeof(l.bands));
  for (uint32_t k = 0; k < n; ++k) {
    const Drawn& d = l.drawn[k];
    const uint32_t y0 = d.y, y1 = d.y + (16u << d.ys) - 1;
    const uint32_t bit = 1u << (k & 31), word = k >> 5;
    if (y0 < 256) for (uint32_t b = y0 >> 3; b <= ((y1 < 256 ? y1 : 255) >> 3); ++b) l.bands[b][word] |= bit;
    if (y1 >= 512) for (uint32_t b = 0; b <= ((y1 - 512) >> 3); ++b) l.bands[b][word] |= bit;
  }
}

bool ZX_NEXT_RAM_A(ZxNextSprites::window)(uint32_t y, uint8_t control, const uint8_t* clip, uint32_t& x1, uint32_t& x2) {
  uint32_t y1, y2;
  if (control & 0x02) {
    // Over the border
    if (control & 0x20) {
      x1 = clip[0] << 1;
      x2 = (clip[1] << 1) | 1;
      y1 = clip[2];
      y2 = clip[3];
    }
    else {
      x1 = 0; x2 = 319; y1 = 0; y2 = 255;
    }
  }
  else {
    x1 = clip[0] + 32;
    x2 = clip[1] + 32;
    y1 = clip[2] + 32;
    y2 = clip[3] + 32;
    if (y >= 224) return false;
  }
  if (x2 > 319) x2 = 319;
  return y >= y1 && y <= y2 && y < 256 && x1 <= x2;
}

// The pixels i0 to count - 1 of a row of 16 that is not rotated and not scaled, the most common
// sprite: row is the pattern row (16 bytes, or 8 for 4 bits a pixel), o the line at pixel 0 of
// the sprite. As the loop of ZxNextSprites::line, made for each kind so that it is short.
template<bool FOUR, bool XM, bool ZOT>
static inline void zxNextSpriteRow(const uint8_t* row, uint32_t i0, uint32_t count, uint16_t* o, uint32_t paloff,
    uint32_t transparent, bool& collision, bool& any) {
  const uint32_t tr4 = transparent & 15u;
  bool col = false, drawn = false;
  for (uint32_t i = i0; i < count; ++i) {
    const uint32_t src = XM ? 15 - i : i;
    uint32_t c;
    if (FOUR) {
      const uint32_t b = row[src >> 1];
      const uint32_t nib = (src & 1) ? b & 15 : b >> 4;
      if (nib == tr4) continue;
      c = paloff | nib;
    }
    else {
      const uint32_t b = row[src];
      if (b == transparent) continue;
      c = (b + paloff) & 0xff;
    }
    uint16_t& q = o[i];
    if (q & 0x100) {
      col = true;
      if (ZOT) continue;
    }
    q = 0x100 | c;
    drawn = true;
  }
  collision |= col;
  any |= drawn;
}

// The pixels of a whole row of 16 (not rotated, not scaled) straight into the picture line, a
// word of the pattern at a time (a word that is all transparent is passed over): mk is the mark of
// each pixel (see ZxNextSprites::paint), out the line (640 pixels with WIDE, then o[i] is pixels
// 2i and 2i + 1), pal the sprite palette, xm the X mirror. zot: the sprite drawn first stays
// (register 0x15 bit 6). Loops not unrolled: the code runs from RAM and is kept small.
template<bool FOUR, bool WIDE>
static void __attribute__((noinline)) ZX_NEXT_RAM_B(zxNextSpritePaintRow)(const uint8_t* row, bool xm, uint16_t* mk, uint16_t* out,
    const uint16_t* pal, uint32_t paloff, uint32_t transparent, bool zot, bool& collision) {
  const uint32_t* wr = (const uint32_t*)row;
  const uint32_t per = FOUR ? 8 : 4;          // pixels in a word
  const uint32_t tr = FOUR ? transparent & 15u : transparent & 255u;
  const uint32_t trWord = FOUR ? tr * 0x11111111u : tr * 0x01010101u;
  // The pixel of the line of source pixel src is xm ? 15 - src : src
  const int32_t step = xm ? -1 : 1;
  int32_t first = xm ? 15 : 0;
  bool col = false;
  uint32_t qAll = 0;
#pragma GCC unroll 1
  for (uint32_t g = 0; g < 16 / per; ++g, first += step * (int32_t)per) {
    uint32_t wd = wr[g];
    if (wd == trWord) continue;
    // 4-bit: the first pixel of a byte is its high nibble, made the low one
    if (FOUR) wd = ((wd >> 4) & 0x0F0F0F0Fu) | ((wd & 0x0F0F0F0Fu) << 4);
    int32_t i = first;
    // No mark on the pixels of the word (no sprite there yet, nothing above): the short loop.
    // The palette index is (c + paloff) & 255 for both kinds (paloff is a multiple of 16).
    const uint16_t* m0 = mk + (xm ? first + 1 - (int32_t)per : first);
    uint32_t mor = 0;
    for (uint32_t k = 0; k < per / 2; ++k) { uint32_t t; memcpy(&t, m0 + 2 * k, 4); mor |= t; }
    if (!mor) {
#pragma GCC unroll 1
      for (uint32_t j = 0; j < per; ++j, i += step, wd >>= FOUR ? 4 : 8) {
        const uint32_t c = wd & (FOUR ? 15u : 255u);
        if (c == tr) continue;
        const uint32_t v = pal[(c + paloff) & 255] & ZX_NEXT_SPR_MASK;
        mk[i] = 0x100;
        if (WIDE) { out[i << 1] = v; out[(i << 1) | 1] = v; }
        else out[i] = v;
      }
      continue;
    }
    if (!zot && !WIDE) {
      // The common case: the marks only hide (0x200) or tell of a sprite there (0x100, the
      // collision, seen at the end)
#pragma GCC unroll 1
      for (uint32_t j = 0; j < per; ++j, i += step, wd >>= FOUR ? 4 : 8) {
        const uint32_t c = wd & (FOUR ? 15u : 255u);
        if (c == tr) continue;
        const uint32_t q = mk[i];
        qAll |= q;
        mk[i] = q | 0x100;
        if (!(q & 0x200)) out[i] = pal[(c + paloff) & 255] & ZX_NEXT_SPR_MASK;
      }
      continue;
    }
#pragma GCC unroll 1
    for (uint32_t j = 0; j < per; ++j, i += step, wd >>= FOUR ? 4 : 8) {
      const uint32_t c = wd & (FOUR ? 15u : 255u);
      if (c == tr) continue;
      const uint32_t q = mk[i];
      const uint32_t v = pal[(c + paloff) & 255] & ZX_NEXT_SPR_MASK;
      if (q & 0x100) {
        col = true;
        if (zot) continue;
      }
      mk[i] = q | 0x100;
      if (WIDE) {
        if (!(q & 0x200)) out[i << 1] = v;
        if (!(q & 0x400)) out[(i << 1) | 1] = v;
      }
      else if (!(q & 0x200)) out[i] = v;
    }
  }
  if (qAll & 0x100) col = true;
  collision |= col;
}

// What the rows of the sprites of a line have in common, for zxn_spr_row8 (ZxNextLineAsm.S; the
// offsets are there too)
struct ZxNextSprRowCtx {
  const uint16_t* pal;   // The sprite palette
  uint16_t* mk;          // The marks of the line (see ZxNextSprites::paint)
  uint16_t* out;         // The line (320 pixels)
  uint32_t tr;           // The transparent index
};
#if ZX_NEXT_LINE_ASM
static_assert(offsetof(ZxNextSprRowCtx, mk) == 4 && offsetof(ZxNextSprRowCtx, out) == 8 && offsetof(ZxNextSprRowCtx, tr) == 12, "ZxNextLineAsm.S");
// zxNextSpritePaintRow<false, false> at pixel px0 of the line: pm is the palette offset in bits
// 0-7, the X mirror in bit 8 and zot in bit 9. Gives 1 for a collision.
extern "C" uint32_t zxn_spr_row8(const uint8_t* row, uint32_t px0, uint32_t pm, const ZxNextSprRowCtx* k);
// The same for zxNextSpritePaintRow<true, true> (4 bits a pixel, a line of 640)
extern "C" uint32_t zxn_spr_row4w(const uint8_t* row, uint32_t px0, uint32_t pm, const ZxNextSprRowCtx* k);
#endif

// The state of the sprites of a line for zxn_spr_fast (ZxNextLineAsm.S; the offsets are there too)
struct ZxNextSprLine {
  ZxNextSprRowCtx rk;
  const ZxNextSprites::Drawn* drawn;   // The sprites of the word of the band (bit k: drawn[k])
  const uint8_t* pattern;
  uint32_t y;
  uint32_t used;         // As zxNextSpritesLine: the clocks used, the number + 1 of the last
  uint32_t lineClocks;   // sprite on the line, the first and last x of the sprites drawn
  uint32_t qualified;
  uint32_t lo, hi;
  uint32_t col;          // 1: a collision
  uint32_t any;          // 1: a sprite drawn
  uint32_t pmZot;        // 0x200 for zot (see zxn_spr_row8)
  uint32_t four;         // 1: the rows are 4 bits a pixel and the line 640 (else 8 and 320)
};
#if ZX_NEXT_LINE_ASM
static_assert(sizeof(ZxNextSprites::Drawn) == 12 && offsetof(ZxNextSprites::Drawn, y) == 2 && offsetof(ZxNextSprites::Drawn, patternAddr) == 4 &&
  offsetof(ZxNextSprites::Drawn, index) == 6 && offsetof(ZxNextSprites::Drawn, ys) == 8 && offsetof(ZxNextSprites::Drawn, flags) == 9 &&
  offsetof(ZxNextSprites::Drawn, paloff) == 10, "ZxNextLineAsm.S");
static_assert(offsetof(ZxNextSprLine, drawn) == 16 && offsetof(ZxNextSprLine, pattern) == 20 && offsetof(ZxNextSprLine, y) == 24 &&
  offsetof(ZxNextSprLine, used) == 28 && offsetof(ZxNextSprLine, lineClocks) == 32 && offsetof(ZxNextSprLine, qualified) == 36 &&
  offsetof(ZxNextSprLine, lo) == 40 && offsetof(ZxNextSprLine, hi) == 44 && offsetof(ZxNextSprLine, col) == 48 &&
  offsetof(ZxNextSprLine, any) == 52 && offsetof(ZxNextSprLine, pmZot) == 56 && offsetof(ZxNextSprLine, four) == 60, "ZxNextLineAsm.S");
static_assert(ZxNextSprites::D_4BIT == 1 && ZxNextSprites::D_XMIRROR == 2 && ZxNextSprites::D_YMIRROR == 4 && ZxNextSprites::D_FAST == 16, "ZxNextLineAsm.S");
// The sprites of bits (of st.drawn) in their order while each is not on the line or is of the
// common kind (D_FAST, the time of the line enough for 16 pixels, 4 bits a pixel when st.four):
// those are drawn as the fast way of zxNextSpritesLine does. Gives the bits left, the first of
// them a sprite on the line for the C (0 when all are done).
extern "C" uint32_t zxn_spr_fast(ZxNextSprLine* st, uint32_t bits);
#endif

// The four kinds of zxNextSpritePaintRow
static inline void zxNextSpritePaintRowAny(const uint8_t* row, bool four, bool xm, bool wide, uint16_t* mk, uint16_t* out,
    const uint16_t* pal, uint32_t paloff, uint32_t transparent, bool zot, bool& collision) {
  if (four) {
    if (wide) zxNextSpritePaintRow<true, true>(row, xm, mk, out, pal, paloff, transparent, zot, collision);
    else zxNextSpritePaintRow<true, false>(row, xm, mk, out, pal, paloff, transparent, zot, collision);
  }
  else {
    if (wide) zxNextSpritePaintRow<false, true>(row, xm, mk, out, pal, paloff, transparent, zot, collision);
    else zxNextSpritePaintRow<false, false>(row, xm, mk, out, pal, paloff, transparent, zot, collision);
  }
}

// The sprites of a line: PAINT false into buf (ZxNextSprites::line), true straight into the
// picture line out of 320 or 640 (wide) pixels with the marks in buf (ZxNextSprites::paint)
template<bool PAINT>
static inline bool zxNextSpritesLine(const ZxNextSprites& sp, const ZxNextSprites::List& l, uint32_t y, uint16_t* buf, uint16_t* out, bool wide,
    const uint16_t* pal, uint8_t control, uint8_t transparent, uint32_t lineClocks, uint32_t& x1, uint32_t& x2, uint8_t& statusOut) {
  typedef ZxNextSprites S;
  bool collision = false;
  const bool zeroOnTop = control & 0x40;
  uint8_t status = 0;
  const uint32_t* band = l.bands[(y >> 3) & (ZX_NEXT_SPRITE_BANDS - 1)];
#if ZX_NEXT_LINE_ASM
  // The common sprites go through zxn_spr_fast, which keeps the state in st
  ZxNextSprLine st;
  st.rk = { pal, buf, out, transparent };
  st.pattern = sp.pattern;
  st.y = y;
  st.used = 1;
  st.lineClocks = lineClocks;
  st.qualified = 0;
  st.lo = 320;
  st.hi = 0;
  st.col = 0;
  st.any = 0;
  // pm bit 9 is zot; the rows of the line are 4 bits a pixel (640) or 8 (320)
  const uint32_t pmZot = zeroOnTop ? 0x200 : 0;
  st.pmZot = pmZot;
  st.four = wide;
  uint32_t& used = st.used;
  uint32_t& qualified = st.qualified;
  uint32_t& lo = st.lo;
  uint32_t& hi = st.hi;
  const ZxNextSprRowCtx& rk = st.rk;
  bool any = false;
#else
  bool any = false;
  uint32_t lo = 320, hi = 0;
  // One clock to start, one for each sprite before this one, one for each pixel drawn
  uint32_t used = 1;
  uint32_t qualified = 0;
#endif
  // The sprites of the band in their order
  for (uint32_t word = 0; word < 4; ++word) {
    uint32_t bits = band[word];
#if ZX_NEXT_LINE_ASM
    if (PAINT) st.drawn = l.drawn + (word << 5);
#endif
    while (bits) {
#if ZX_NEXT_LINE_ASM
      // Up to the first sprite that is not of the common kind (on to the C below)
      if (PAINT && !(bits = zxn_spr_fast(&st, bits))) break;
#endif
      const uint32_t k = (word << 5) | __builtin_ctz(bits);
      bits &= bits - 1;
      const S::Drawn& d = l.drawn[k];
      const uint32_t raw = (y - d.y) & 0x1ff;
      if (raw >= (16u << d.ys)) continue;
      qualified = d.index + 1;
      // The common sprite: not turned, not scaled in X, all 16 pixels on the line and in the time
      // of the line. As the general way below, in fewer steps.
      if (PAINT && (d.flags & S::D_FAST) && used + qualified + 16 <= lineClocks) {
        used += 16;
        const uint32_t row = raw >> d.ys;
        const uint32_t yy = (d.flags & S::D_YMIRROR) ? 15 - row : row;
        const bool four = d.flags & S::D_4BIT;
        const uint8_t* rowp = sp.pattern + d.patternAddr + (four ? yy << 3 : yy << 4);
        const uint32_t px0 = d.x;
        if (px0 < lo) lo = px0;
        if (px0 + 15 > hi) hi = px0 + 15;
        any = true;
#if ZX_NEXT_LINE_ASM
        if (four == wide) {
          const uint32_t pm = d.paloff | ((d.flags & S::D_XMIRROR) ? 0x100 : 0) | pmZot;
          if (four ? zxn_spr_row4w(rowp, px0, pm, &rk) : zxn_spr_row8(rowp, px0, pm, &rk)) collision = true;
          continue;
        }
#endif
        zxNextSpritePaintRowAny(rowp, four, d.flags & S::D_XMIRROR, wide, buf + px0, out + (wide ? px0 << 1 : px0), pal, d.paloff, transparent,
          zeroOnTop, collision);
        continue;
      }
      const uint32_t row = raw >> d.ys;
      const uint32_t yy = (d.flags & S::D_YMIRROR) ? 15 - row : row;
      const uint32_t width = 16u << d.xs;
      // The pixels that the Next draws: to the right edge, or all of them for a sprite that comes
      // in at the left
      uint32_t count;
      if (d.x < 320) count = 320u - d.x < width ? 320u - d.x : width;
      else {
        const uint32_t wrap = (0x1f << d.xs) & 0x1f;
        count = ((d.x >> 4) & wrap) == wrap ? width : 1;
      }
      const uint32_t start = used + qualified;
      if (start >= lineClocks) { status |= 0x02; goto done; }
      {
        const uint32_t left = lineClocks - start;
        bool overtime = false;
        if (count > left) { count = left; overtime = true; }
        used += count;
        const uint8_t* p = sp.pattern + d.patternAddr;
        const bool rot = d.flags & S::D_ROTATE, xm = d.flags & S::D_XMIRROR, four = d.flags & S::D_4BIT;
        // The pixels on the line: i from i0 (a sprite that comes in at the left starts at 512)
        // to count, at px = d.x + i (less 512). The pattern pixel of source pixel src is
        // off0 + src * step (in nibbles for 4-bit patterns).
        const uint32_t i0 = d.x < 320 ? 0 : 512 - d.x;
        if (i0 < count) {
          const uint32_t px0 = d.x < 320 ? d.x : 0;   // the px of i0
          const uint32_t end = 15;
          const int32_t off0 = rot ? (int32_t)(((xm ? end : 0) << 4) | yy) : (int32_t)((yy << 4) | (xm ? end : 0));
          const int32_t step = rot ? (xm ? -16 : 16) : (xm ? -1 : 1);
          const uint32_t xs = d.xs;
          const uint32_t paloff = d.paloff;
          const uint32_t tr4 = transparent & 15u;
          uint32_t px = px0;
          if (px < lo) lo = px;
          if (px0 + (count - i0) - 1 > hi) hi = px0 + (count - i0) - 1;
          if (!rot && !xs) {
            const uint8_t* rowp = four ? p + (yy << 3) : p + (yy << 4);
            uint16_t* o = buf + px0 - i0;
            if (!PAINT) {
              switch ((four ? 4 : 0) | (xm ? 2 : 0) | (zeroOnTop ? 1 : 0)) {
                case 0: zxNextSpriteRow<false, false, false>(rowp, i0, count, o, paloff, transparent, collision, any); break;
                case 1: zxNextSpriteRow<false, false, true>(rowp, i0, count, o, paloff, transparent, collision, any); break;
                case 2: zxNextSpriteRow<false, true, false>(rowp, i0, count, o, paloff, transparent, collision, any); break;
                case 3: zxNextSpriteRow<false, true, true>(rowp, i0, count, o, paloff, transparent, collision, any); break;
                case 4: zxNextSpriteRow<true, false, false>(rowp, i0, count, o, paloff, transparent, collision, any); break;
                case 5: zxNextSpriteRow<true, false, true>(rowp, i0, count, o, paloff, transparent, collision, any); break;
                case 6: zxNextSpriteRow<true, true, false>(rowp, i0, count, o, paloff, transparent, collision, any); break;
                default: zxNextSpriteRow<true, true, true>(rowp, i0, count, o, paloff, transparent, collision, any); break;
              }
            }
            else if (i0 == 0 && count == 16) {
              any = true;
              uint16_t* ou = out + (wide ? px0 << 1 : px0);
              zxNextSpritePaintRowAny(rowp, four, xm, wide, o, ou, pal, paloff, transparent, zeroOnTop, collision);
            }
            else goto general;
          }
          else {
          general:
            for (uint32_t i = i0; i < count; ++i, ++px) {
              const int32_t off = off0 + (int32_t)(i >> xs) * step;
              uint32_t c;
              if (four) {
                const uint32_t b = p[off >> 1];
                const uint32_t nib = (off & 1) ? b & 15 : b >> 4;
                if (nib == tr4) continue;
                c = paloff | nib;
              }
              else {
                const uint32_t b = p[off];
                if (b == transparent) continue;
                c = (b + paloff) & 0xff;
              }
              uint16_t& o = buf[px];
              const uint32_t q = o;
              if (q & 0x100) {
                collision = true;
                if (zeroOnTop) continue;
              }
              any = true;
              if (!PAINT) { o = 0x100 | c; continue; }
              o = q | 0x100;
              const uint32_t v = pal[c] & ZX_NEXT_SPR_MASK;
              if (wide) {
                if (!(q & 0x200)) out[px << 1] = v;
                if (!(q & 0x400)) out[(px << 1) | 1] = v;
              }
              else if (!(q & 0x200)) out[px] = v;
            }
          }
        }
        if (overtime) { status |= 0x02; goto done; }
      }
    }
  }
done:
#if ZX_NEXT_LINE_ASM
  if (st.col) collision = true;
  if (st.any) any = true;
#endif
  if (collision) status |= 0x01;
  statusOut = status;
  x1 = lo;
  x2 = hi;
  return any;
}

// Not in RAM: the picture uses paint, this is for the tests
bool ZxNextSprites::line(uint32_t y, uint16_t* buf, uint32_t n, uint8_t control, uint8_t transparent, uint32_t lineClocks,
    uint32_t& x1, uint32_t& x2) const {
  const List& l = _lists[n];
  const uint32_t* band = l.bands[(y >> 3) & (ZX_NEXT_SPRITE_BANDS - 1)];
  if (!(band[0] | band[1] | band[2] | band[3])) return false;
  uint8_t status;
  const bool any = zxNextSpritesLine<false>(*this, l, y, buf, 0, false, 0, control, transparent, lineClocks, x1, x2, status);
  if (status) __atomic_fetch_or(&_status, status, __ATOMIC_RELAXED);
  return any;
}

bool ZX_NEXT_RAM_B(ZxNextSprites::paint)(uint32_t y, uint16_t* mark, uint16_t* out, bool wide, const uint16_t* pal, uint32_t n,
    uint8_t control, uint8_t transparent, uint32_t lineClocks, uint32_t& x1, uint32_t& x2) const {
  const List& l = _lists[n];
  uint8_t status;
  const bool any = zxNextSpritesLine<true>(*this, l, y, mark, out, wide, pal, control, transparent, lineClocks, x1, x2, status);
  if (status) __atomic_fetch_or(&_status, status, __ATOMIC_RELAXED);
  return any;
}
