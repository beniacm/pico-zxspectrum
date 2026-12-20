// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// The tilemap of the ZX Spectrum Next (Jam tier only), see ZxNextTilemap.h
#include "ZxNextConfig.h"
#include <pico/stdlib.h>   // __not_in_flash_func: the line function runs from RAM
#if ZX_SPECTRUM_NEXT
#include "ZxNextTilemap.h"
#include <string.h>
ZX_NEXT_LINE_OPTIONS   // see ZxNextConfig.h

// A run of whole tiles that are not text and not turned, the common case, in a function of its
// own so that the compiler has all registers for it. m: the map entries of the run (one byte, or
// tile and attribute), pg5: the two pages that the tile data is in. Stops at the first turned
// tile and gives the number of tiles done. all loses TRANSPARENT when a pixel has a colour: a
// row of 8 pixels is all transparent when its 4 bytes are 8 times the transparent index (trw).
struct ZxNextTileRun {
  const uint8_t* m;
  uint32_t step, attr, t512, onTop, ty, toff, tmask, trw;
  bool belowToo;
  const uint8_t* const* tp;
  const uint16_t* tab;
  const uint16_t* tabOut;     // for OVER: tab in the out form (see ZxNextTilemap::over)
};
// The 8 pixels of a tile row: wd is its 4 bytes (the first in the low bits, its high nibble the
// first pixel), pg the 16 colours. Two pixels a word store.
static inline void zxNextTileRow(uint16_t* o, uint32_t wd, const uint16_t* pg, bool mirror) {
  const uint32_t c0 = pg[(wd >> 4) & 15], c1 = pg[wd & 15], c2 = pg[(wd >> 12) & 15], c3 = pg[(wd >> 8) & 15];
  const uint32_t c4 = pg[(wd >> 20) & 15], c5 = pg[(wd >> 16) & 15], c6 = pg[wd >> 28], c7 = pg[(wd >> 24) & 15];
  uint32_t q[4];
  if (mirror) { q[0] = c7 | (c6 << 16); q[1] = c5 | (c4 << 16); q[2] = c3 | (c2 << 16); q[3] = c1 | (c0 << 16); }
  else { q[0] = c0 | (c1 << 16); q[1] = c2 | (c3 << 16); q[2] = c4 | (c5 << 16); q[3] = c6 | (c7 << 16); }
  memcpy(o, q, 16);
}

// The same over a line that has the ULA in it (ZxNext::ULA_MARK): a pixel with a colour goes over
// it, or for a tile under the ULA (below), where the ULA has no colour; belowToo false: the ULA
// has no transparent pixel, a tile under it is not seen. pg in the out form (see over).
static inline void zxNextTileRowOver(uint16_t* o, uint32_t wd, const uint16_t* pg, bool mirror, bool below, bool belowToo) {
  const uint32_t T = ZX_NEXT_OUT_NONE;
  // The first pixel of a byte is its high nibble: made the low one, then pixel j is nibble j
  wd = ((wd >> 4) & 0x0F0F0F0Fu) | ((wd & 0x0F0F0F0Fu) << 4);
  const int32_t step = mirror ? -1 : 1;
  uint16_t* d = mirror ? o + 7 : o;
#pragma GCC unroll 1
  for (uint32_t j = 0; j < 8; ++j, d += step, wd >>= 4) {
    const uint32_t c = pg[wd & 15];
    if (c == T) continue;   // (without RGB565: a transparent entry is TRANSPARENT alone)
    if (below && (!belowToo || *d != T)) continue;
#if ZX_NEXT_OUT_RGB565
    *d = c;
#else
    *d = c & 0x1ff;   // without BELOW
#endif
  }
}

template<bool OVER>
static uint32_t __attribute__((noinline)) ZX_NEXT_RAM_B(zxNextTileRun)(const ZxNextTileRun& r, uint16_t* o, uint32_t count, uint32_t& all) {
  const uint8_t* m = r.m;
  const uint32_t ty = r.ty, toff = r.toff, tmask = r.tmask, trw = r.trw;
  const uint8_t* const* tp = r.tp;
  bool any = false;
  uint32_t k = 0;
  if (r.step == 1 && !r.t512) {
    // No attributes in the map (register 0x6B bit 5): one attribute for all tiles of the line
    const uint32_t attr = r.attr;
    if (attr & 2) return 0;
    const bool below = (attr & 1) && !r.onTop;
    const uint16_t* pg = (OVER ? r.tabOut : r.tab) + (below ? 256 : 0) + (attr & 0xF0);
    const uint32_t rowOff = ((attr & 4) ? 7 - ty : ty) << 2;
    const bool mirror = ((attr >> 3) ^ (attr >> 1)) & 1;
    if (OVER) {
      if (below && !r.belowToo) return count;   // all under the ULA, which has no transparent pixel
      for (; k < count; ++k, o += 8) {
        const uint32_t a = ((((uint32_t)m[k] << 5) | rowOff) + toff) & tmask;
        uint32_t wd;
        memcpy(&wd, tp[a >> 13] + (a & 0x1fff), 4);
        if (wd == trw) continue;
        // No nibble is the transparent index (none of wd ^ trw is 0) and over the ULA: all 8 go
        const uint32_t x = wd ^ trw;
        if (!below && !((x - 0x11111111u) & ~x & 0x88888888u)) zxNextTileRow(o, wd, pg, mirror);
        else zxNextTileRowOver(o, wd, pg, mirror, below, r.belowToo);
      }
      return k;
    }
    for (; k < count; ++k, o += 8) {
      const uint32_t a = ((((uint32_t)m[k] << 5) | rowOff) + toff) & tmask;
      uint32_t wd;
      memcpy(&wd, tp[a >> 13] + (a & 0x1fff), 4);   // a is a multiple of 4
      any |= wd != trw;
      zxNextTileRow(o, wd, pg, mirror);
    }
  }
  else {
    for (; k < count; ++k, m += r.step, o += 8) {
      uint32_t tile = m[0];
      const uint32_t attr = r.step == 2 ? m[1] : r.attr;
      if (attr & 2) break;
      if (r.t512) tile |= (attr & 1) << 8;
      const bool below = ((attr & 1) || r.t512) && !r.onTop;
      if (OVER && below && !r.belowToo) continue;
      const uint16_t* pg = (OVER ? r.tabOut : r.tab) + (below ? 256 : 0) + (attr & 0xF0);
      const uint32_t ey = (attr & 4) ? 7 - ty : ty;
      const uint32_t a = (((tile << 5) | (ey << 2)) + toff) & tmask;
      uint32_t wd;
      memcpy(&wd, tp[a >> 13] + (a & 0x1fff), 4);
      if (OVER) {
        if (wd == trw) continue;
        const uint32_t x = wd ^ trw;
        if (!below && !((x - 0x11111111u) & ~x & 0x88888888u)) zxNextTileRow(o, wd, pg, ((attr >> 3) ^ (attr >> 1)) & 1);
        else zxNextTileRowOver(o, wd, pg, ((attr >> 3) ^ (attr >> 1)) & 1, below, r.belowToo);
        continue;
      }
      any |= wd != trw;
      zxNextTileRow(o, wd, pg, ((attr >> 3) ^ (attr >> 1)) & 1);
    }
  }
  if (any) all = 0;
  return k;
}

// The line into buf, or with OVER over the line in buf (see over). Always inlined: a template is
// not put in RAM by __not_in_flash_func.
template<bool OVER>
inline __attribute__((always_inline)) bool ZxNextTilemap::lineT(uint32_t y, uint16_t* buf, uint32_t width, const uint8_t* bank5, const uint8_t* bank5hi, const uint8_t* bank7,
    const uint16_t* pal, uint32_t gtr, const uint16_t* tab, const uint16_t* tabOut, bool belowToo) const {
  const bool wide = width > 320;
  const uint32_t cols = wide ? 80 : 40;
  const uint32_t limit = wide ? 640 : 320;
  const uint32_t sh = wide ? 1 : 0;
  if (y < _clip[2] || y > _clip[3] || !bank5 || !bank5hi || !bank7) {
    if (!OVER) for (uint32_t i = 0; i < width; ++i) buf[i] = TRANSPARENT;
    return false;
  }
  const bool noAttr = _control & 0x20;
  const bool text = _control & 0x08;
  const bool t512 = _control & 0x02;
  const bool onTop = _control & 0x01;
  const uint32_t ay = (y + _scrollY) & 255;
  const uint32_t row = ay >> 3;
  const uint32_t ty = ay & 7;
  uint32_t x1 = (uint32_t)_clip[0] << (1 + sh);
  uint32_t x2 = (((uint32_t)_clip[1] << 1) | 1) << sh;
  if (wide) x2 |= 1;
  if (x2 >= width) x2 = width - 1;
  if (!OVER) {
    for (uint32_t i = 0; i < x1 && i < width; ++i) buf[i] = TRANSPARENT;
    for (uint32_t i = x2 + 1; i < width; ++i) buf[i] = TRANSPARENT;
  }
  if (x1 > x2) return false;
  // The map and the tiles: in bank 5 (16K, two pages) or bank 7 (8K, the address wraps in it).
  // A byte at address a is in the page a >> 13 of the two.
  const uint8_t* const b5[2] = { bank5, bank5hi };
  const uint8_t* const b7[2] = { bank7, bank7 };
  const uint8_t* const* mp = (_mapBase & 0x80) ? b7 : b5;
  const uint32_t mmask = (_mapBase & 0x80) ? 0x1fff : 0x3fff;
  const uint32_t moff = (_mapBase & 0x3f) << 8;
  const uint8_t* const* tp = (_tileBase & 0x80) ? b7 : b5;
  auto at = [](const uint8_t* const* pg, uint32_t a) -> uint32_t { return pg[a >> 13][a & 0x1fff]; };
  const uint32_t tmask = (_tileBase & 0x80) ? 0x1fff : 0x3fff;
  const uint32_t toff = (_tileBase & 0x3f) << 8;
  uint32_t ax = (_scrollX + x1) % limit;
  uint16_t v[8];
  const uint32_t rowE = row * cols;
  // The map row of this line as one pointer, when it does not wrap and is in one page
  ZxNextTileRun run;
  run.step = noAttr ? 1 : 2;
  const uint32_t r0 = (rowE * run.step + moff) & mmask;
  const uint32_t rlen = cols * run.step;
  const uint8_t* mrow = !text && r0 + rlen <= mmask + 1 && (r0 & 0x1fff) + rlen <= 0x2000 ? mp[r0 >> 13] + (r0 & 0x1fff) : 0;
  run.attr = _attr;
  run.t512 = t512;
  run.onTop = onTop;
  run.ty = ty;
  run.toff = toff;
  run.tmask = tmask;
  run.tp = tp;
  run.tab = tab;
  run.tabOut = tabOut;
  run.trw = _transparent * 0x11111111u;
  run.belowToo = belowToo;
  // The AND of the pixels in the window: without TRANSPARENT when one of them has a colour
  uint32_t all = TRANSPARENT;
  // One tile after the other: its 8 pixels of this row, straight into buf when all 8 are in
  // the window, otherwise through v
  for (uint32_t x = x1; x <= x2;) {
    const uint32_t col = ax >> 3;
    const uint32_t tx0 = ax & 7;
    if (mrow && !tx0 && x + 8 <= x2 + 1) {
      // Whole tiles up to the end of the window or of the map row
      uint32_t count = (x2 + 1 - x) >> 3;
      if (count > cols - col) count = cols - col;
      run.m = mrow + col * run.step;
      const uint32_t d = zxNextTileRun<OVER>(run, buf + x, count, all);
      if (d) {
        x += d << 3;
        ax += d << 3;
        if (ax >= limit) ax -= limit;
        continue;
      }
    }
    uint32_t n = 8 - tx0;
    if (n > x2 - x + 1) n = x2 - x + 1;
    uint16_t* o = n == 8 && !OVER ? buf + x : v;
    uint32_t tileAll = TRANSPARENT;
    const uint32_t e = rowE + col;
    uint32_t tile, attr;
    if (noAttr) {
      tile = at(mp, (e + moff) & mmask);
      attr = _attr;
    }
    else {
      // A tile and its attribute: an even address, so the two are in the same page
      const uint32_t a = ((e << 1) + moff) & mmask;
      const uint8_t* q = mp[a >> 13] + (a & 0x1fff);
      tile = q[0];
      attr = q[1];
    }
    if (t512) tile |= (attr & 1) << 8;
    const uint32_t below = ((attr & 1) || t512) && !onTop ? BELOW : 0;
    if (text) {
      const uint32_t b = at(tp, (((tile << 3) | ty) + toff) & tmask);
      const uint32_t i0 = attr & 0xFE;
      uint32_t c0 = pal[i0] & 0x1ff, c1 = pal[i0 | 1] & 0x1ff;
      c0 = (c0 >> 1) == gtr ? TRANSPARENT : c0 | below;
      c1 = (c1 >> 1) == gtr ? TRANSPARENT : c1 | below;
      for (uint32_t k = 0; k < 8; ++k) o[k] = ((b >> (7 - k)) & 1) ? c1 : c0;
    }
    else {
      const bool xm = ((attr >> 3) ^ (attr >> 1)) & 1;
      const uint32_t ey = (attr & 4) ? 7 - ty : ty;
      const uint16_t* pg = tab + (below ? 256 : 0) + (attr & 0xF0);
      const uint32_t tb = tile << 5;
      if (!(attr & 2)) {
        // A row of the tile: 4 bytes, 2 pixels each, the left one in the high nibble. The 4
        // bytes do not wrap (the row starts at a multiple of 4).
        const uint32_t a = ((tb | (ey << 2)) + toff) & tmask;
        const uint8_t* p = tp[a >> 13] + (a & 0x1fff);
        if (xm) {
          for (uint32_t j = 0; j < 4; ++j) {
            const uint32_t b = p[j];
            const uint32_t c0 = pg[b >> 4], c1 = pg[b & 15];
            tileAll &= c0 & c1;
            o[7 - (j << 1)] = c0;
            o[6 - (j << 1)] = c1;
          }
        }
        else {
          for (uint32_t j = 0; j < 4; ++j) {
            const uint32_t b = p[j];
            const uint32_t c0 = pg[b >> 4], c1 = pg[b & 15];
            tileAll &= c0 & c1;
            o[j << 1] = c0;
            o[(j << 1) + 1] = c1;
          }
        }
      }
      else {
        // Turned: a column of the tile
        const uint32_t cb = ey >> 1;
        const bool low = ey & 1;
        for (uint32_t py = 0; py < 8; ++py) {
          const uint32_t b = at(tp, ((tb | (py << 2) | cb) + toff) & tmask);
          const uint32_t nn = low ? b & 15 : b >> 4;
          const uint32_t c = pg[nn];
          tileAll &= c;
          o[xm ? 7 - py : py] = c;
        }
      }
    }
    if (OVER) {
      // The pixels of the tile over the line: as zxNextTileRowOver
      for (uint32_t k = 0; k < n; ++k) {
        const uint32_t c = v[tx0 + k];
        if (c & TRANSPARENT) continue;
        if ((c & BELOW) && (!belowToo || buf[x + k] != ZX_NEXT_OUT_NONE)) continue;
        buf[x + k] = ZX_NEXT_OUT(c & 0x1ff);
      }
    }
    else if (n < 8) for (uint32_t k = 0; k < n; ++k) { buf[x + k] = v[tx0 + k]; all &= v[tx0 + k]; }
    else all &= tileAll;
    x += n;
    ax += n;
    if (ax >= limit) ax -= limit;
  }
  // A text tile has no transparent index: every pixel counts
  return text || !(all & TRANSPARENT);
}

bool ZX_NEXT_RAM_C(ZxNextTilemap::line)(uint32_t y, uint16_t* buf, uint32_t width, const uint8_t* bank5, const uint8_t* bank5hi, const uint8_t* bank7,
    const uint16_t* pal, uint32_t gtr, const uint16_t* tab) const {
  return lineT<false>(y, buf, width, bank5, bank5hi, bank7, pal, gtr, tab, tab, false);
}

void ZX_NEXT_RAM_C(ZxNextTilemap::over)(uint32_t y, uint16_t* out, bool belowToo, const uint8_t* bank5, const uint8_t* bank5hi, const uint8_t* bank7,
    const uint16_t* pal, uint32_t gtr, const uint16_t* tab, const uint16_t* tabOut) const {
  lineT<true>(y, out, 320, bank5, bank5hi, bank7, pal, gtr, tab, tabOut, belowToo);
}

#endif
