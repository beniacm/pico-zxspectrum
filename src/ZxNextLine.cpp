// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// The line function of the ZX Spectrum Next (Jam tier only): one line of the 320x256 picture
// from the ULA (with LoRes and the Timex modes), Layer 2, the sprites and the tilemap, mixed as
// register 0x15 says. Written from the documentation of the registers (nextreg.txt) and the
// rules of the Next hardware; see README-core.txt for what differs from a real Next.
//
// Each layer first makes its line in a buffer: bits 0-8 the colour RRRGGGBBB, and the flags
// TRANSPARENT, BORDER, PRIORITY and BELOW of ZxNext. Then mix() puts them together. The rare
// paths (mix and the buffers of the layers) are in ZxNextLineRare.cpp.
#include "ZxNext.h"
#include <string.h>
ZX_NEXT_LINE_OPTIONS   // see ZxNextConfig.h
#if ZX_SPECTRUM_NEXT

// A colour index of the ULA palette for the fallback colour (ULANext without paper)
#define ZX_NEXT_ULA_FALLBACK 256

// The pixels of a byte of the screen, from the left
#define ZX_NEXT_BITS(b, ink, paper, o) \
  o[0] = (b & 0x80) ? ink : paper; o[1] = (b & 0x40) ? ink : paper; \
  o[2] = (b & 0x20) ? ink : paper; o[3] = (b & 0x10) ? ink : paper; \
  o[4] = (b & 0x08) ? ink : paper; o[5] = (b & 0x04) ? ink : paper; \
  o[6] = (b & 0x02) ? ink : paper; o[7] = (b & 0x01) ? ink : paper;

// The offset of a pixel row of the screen of the ULA
static inline uint32_t zxNextRow(uint32_t y) {
  return ((y & 0xC0) << 5) | ((y & 0x07) << 8) | ((y & 0x38) << 2);
}

// The screen of the ULA on a line of the paper (not for LoRes): the Timex mode bits, and the bank.
// Bank 7 with bit 3 of port 0x7FFD (then only the standard screen), or the bank of the ULAplus
// mode group, otherwise bank 5
static inline uint32_t zxNextUlaMode(const ZxNextLineState& s, uint32_t& bank) {
  bank = 5;
  if (s.video & ZX_SPECTRUM_VIDEO_PAGE) bank = (s.video & ZX_SPECTRUM_VIDEO_PAGE7) ? 7 : 5;
  else if (s.portMem & 8) { bank = 7; return 0; }
  return s.video & (ZX_SPECTRUM_VIDEO_SCREEN1 | ZX_SPECTRUM_VIDEO_EXT | ZX_SPECTRUM_VIDEO_HIRES);
}

// The two rows of 32 bytes of a line (m and m2 the two pages of the bank, sy the row of the screen):
// the pixels and the attributes, or for hi-res the pixels of the even and the odd characters
static inline void zxNextUlaRows(uint32_t mode, const uint8_t* m, const uint8_t* m2, uint32_t sy, const uint8_t*& pix, const uint8_t*& att) {
  const uint32_t ro = zxNextRow(sy);
  const uint8_t* scr = (mode & ZX_SPECTRUM_VIDEO_SCREEN1) && !(mode & ZX_SPECTRUM_VIDEO_HIRES) ? m2 : m;
  pix = scr + ro;
  att = (mode & (ZX_SPECTRUM_VIDEO_EXT | ZX_SPECTRUM_VIDEO_HIRES)) ? m2 + ro : scr + 0x1800 + ((sy >> 3) << 5);
}

// ULANext: the number of ink bits of a format, 0 when the paper is the fallback colour
static inline uint32_t zxNextInkBits(uint32_t format) {
  switch (format) {
    case 0x01: return 1;
    case 0x03: return 2;
    case 0x07: return 3;
    case 0x0f: return 4;
    case 0x1f: return 5;
    case 0x3f: return 6;
    case 0x7f: return 7;
    default: return 0;
  }
}

// The colour of an entry t of the Layer 2 table in the out form: ZX_NEXT_L2C for any entry with a
// colour, ZX_NEXT_L2CC for one without flags (and for RGB565 ZX_NEXT_OUT_NONE for a transparent one)
#if ZX_NEXT_OUT_RGB565
#define ZX_NEXT_L2C(t) ((t) >> 16)
#define ZX_NEXT_L2CC(t) ((t) >> 16)
#define ZX_NEXT_L2T (TRANSPARENT | (ZX_NEXT_OUT_NONE << 16))   // a transparent entry
uint16_t zxNextOut565[512];   // RGB333 to RGB565, in RAM (see zxNextOutInit)
static bool zxNextOutInit() { for (uint32_t c = 0; c < 512; ++c) zxNextOut565[c] = zxNextRgb565(c); return true; }
static bool zxNextOutReady = zxNextOutInit();
#else
#define ZX_NEXT_L2C(t) ((t) & 0x1ff)
#define ZX_NEXT_L2CC(t) (t)
#define ZX_NEXT_L2T TRANSPARENT
#endif

// The ULA: the border, the paper of the standard screen, the Timex modes, ULANext, ULAplus and
// LoRes, with scroll and clip. Gives 640 pixels for Timex hi-res, otherwise 320.
// A line of 320 pixels made 640, each pixel twice (in RAM as a function of its own: the compiler
// would otherwise put a part of ulaLine with it in flash)
static uint32_t __attribute__((noinline)) ZX_NEXT_RAM_A(zxNextDouble)(uint16_t* buf) {
  for (uint32_t i = 320; i-- > 0;) buf[(i << 1) | 1] = buf[i << 1] = buf[i];
  return 640;
}

// 8 bytes at an address of 4 bytes (ldrd and strd on the M33), little-endian as the hosts
typedef uint64_t zxNextU64 __attribute__((aligned(4), may_alias));

// What the colours of an attribute of the ULA depend on (see ulaLine)
struct ZxNextUlaKey {
  const uint16_t* pal;
  uint32_t format, inkBits, fb, tr, form, gen;
  bool ulaNext, ulaPlus, flash;
};

// The two colours of attribute a (ink in the low half, paper in the high half) in the form of the
// line, put into the table of the scratch (when the table did not have them for gen)
static uint32_t __attribute__((noinline)) ZX_NEXT_RAM_A(zxNextUlaAttr)(const ZxNextUlaKey& k, ZxNextScratch& ws, uint32_t a) {
  uint32_t ink, paper;
  if (k.ulaNext) {
    ink = a & k.format;
    paper = k.inkBits ? 128 + (a >> k.inkBits) : ZX_NEXT_ULA_FALLBACK;
  }
  else if (k.ulaPlus) {
    const uint32_t clut = 192 + ((a >> 6) << 4);
    ink = clut + (a & 7);
    paper = clut + 8 + ((a >> 3) & 7);
  }
  else {
    const uint32_t bright = (a >> 3) & 8;
    ink = bright | (a & 7);
    paper = 16 + bright + ((a >> 3) & 7);
    if ((a & 0x80) && k.flash) { const uint32_t t = ink; ink = paper; paper = t; }
  }
  const uint32_t fbo = ZX_NEXT_OUT(k.fb);
  auto fin = [&k, fbo](uint32_t c) -> uint32_t {
    return k.form == ZxNext::ULA_FINAL ? ((c & ZxNext::TRANSPARENT) ? fbo : ZX_NEXT_OUT(c & 0x1ff)) :
      k.form == ZxNext::ULA_MARK ? ((c & ZxNext::TRANSPARENT) ? ZX_NEXT_OUT_NONE : ZX_NEXT_OUT(c & 0x1ff)) : c;
  };
  uint32_t ic = ink < 256 ? k.pal[ink] & 0x1ff : k.fb;
  uint32_t pc = paper < 256 ? k.pal[paper] & 0x1ff : k.fb;
  ic = fin((ic >> 1) == k.tr ? ic | ZxNext::TRANSPARENT : ic);
  pc = fin((pc >> 1) == k.tr ? pc | ZxNext::TRANSPARENT : pc);
  const uint32_t v = ic | (pc << 16);
  ws.ulatab[a] = v;
  ws.ulaGen[a] = k.gen;
  return v;
}

// The 32 characters of a line of the standard screen (pix, att), 2 pixels to a word of o (DD: each
// pixel twice, 8 words a character), the colours from the table of the scratch. Gives
// the OR of the colour pairs (TRANSPARENT in it when a colour is transparent; for RGB565 and
// ULA_MARK, TRANSPARENT when one is ZX_NEXT_OUT_NONE). (A template is not put in RAM by
// __not_in_flash_func: zxNextUlaChars1 and zxNextUlaChars2 below are its two kinds.)
template<bool DD>
static inline __attribute__((always_inline)) uint32_t zxNextUlaChars(const uint8_t* pix, const uint8_t* att, uint32_t* o, ZxNextScratch& ws,
    const ZxNextUlaKey& k) {
  // The pairs of the last attribute (next characters mostly have the same one): q[i] the two
  // pixels of the bits i (bit 1 the left pixel, the lower half of a word); DD: qd[i] the 4
  // pixels of the bits i
  uint32_t q[4];
  zxNextU64 qd[DD ? 4 : 1];
  uint32_t lastA = 0x100;
  uint32_t vAll = 0;
  const uint32_t gen = k.gen;
#if ZX_NEXT_OUT_RGB565
  const bool mark = k.form == ZxNext::ULA_MARK;
#endif
  const uint8_t* const end = att + 32;
#pragma GCC unroll 1
  for (; att != end; ++att, ++pix, o += DD ? 8 : 4) {
    const uint32_t a = *att;
    if (a != lastA) {
      lastA = a;
      uint32_t v = ws.ulatab[a];
      if (ws.ulaGen[a] != gen) v = zxNextUlaAttr(k, ws, a);
#if ZX_NEXT_OUT_RGB565
      // ULA_MARK: TRANSPARENT is ZX_NEXT_OUT_NONE there
      vAll |= mark ? (((v & 0xffff) == ZX_NEXT_OUT_NONE || (v >> 16) == ZX_NEXT_OUT_NONE) ? ZxNext::TRANSPARENT : 0) : v;
#else
      vAll |= v;
#endif
      const uint32_t ic = v & 0xffff, pc = v >> 16;
      const uint32_t p2 = pc | (pc << 16), i2 = ic | (ic << 16);
      if (DD) {
        // (the left word in the low half: the first in memory)
        qd[0] = p2 | ((uint64_t)p2 << 32); qd[1] = p2 | ((uint64_t)i2 << 32);
        qd[2] = i2 | ((uint64_t)p2 << 32); qd[3] = i2 | ((uint64_t)i2 << 32);
      }
      else {
        q[0] = p2; q[1] = pc | (ic << 16); q[2] = ic | (pc << 16); q[3] = i2;
      }
    }
    const uint32_t x = *pix;
    if (DD) {
      zxNextU64* od = (zxNextU64*)o;
      od[0] = qd[x >> 6];
      od[1] = qd[(x >> 4) & 3];
      od[2] = qd[(x >> 2) & 3];
      od[3] = qd[x & 3];
    }
    else {
      o[0] = q[x >> 6];
      o[1] = q[(x >> 4) & 3];
      o[2] = q[(x >> 2) & 3];
      o[3] = q[x & 3];
    }
  }
  return vAll;
}
static uint32_t __attribute__((noinline)) ZX_NEXT_RAM_A(zxNextUlaChars1)(const uint8_t* pix, const uint8_t* att, uint32_t* o, ZxNextScratch& ws,
    const ZxNextUlaKey& k) {
  return zxNextUlaChars<false>(pix, att, o, ws, k);
}
static uint32_t __attribute__((noinline)) ZX_NEXT_RAM_A(zxNextUlaChars2)(const uint8_t* pix, const uint8_t* att, uint32_t* o, ZxNextScratch& ws,
    const ZxNextUlaKey& k) {
  return zxNextUlaChars<true>(pix, att, o, ws, k);
}

// n pixels of colour v from p (p 4-aligned, n a multiple of 8)
static inline void zxNextFill8(uint16_t* p, uint32_t v, uint32_t n) {
  const uint32_t w = v | (v << 16);
  uint32_t* q = (uint32_t*)p;
  uint32_t* const e = q + (n >> 1);
#pragma GCC unroll 1
  for (; q != e; q += 4) { q[0] = w; q[1] = w; q[2] = w; q[3] = w; }
}

uint32_t ZX_NEXT_RAM_A(ZxNext::ulaLine)(const ZxNextLineState& s, ZxNextScratch& ws, uint16_t* buf, uint32_t form) const {
  // ULA_DOUBLE: a line of 320 pixels is made 640 (each pixel twice)
  const bool dbl = form & ULA_DOUBLE;
  form &= 3;
  const bool final = form == ULA_FINAL;
  ws.ulaOpaque = false;
  auto done = [dbl, buf](uint32_t n) -> uint32_t { return dbl && n == 320 ? zxNextDouble(buf) : n; };
  const uint32_t y = s.y;
  const uint32_t video = s.video;
  const uint16_t* pal = s.ulaPal;
  const uint32_t tr = s.transparent;
  const uint32_t fb = ZxSpectrumNextReg::rgb9of(s.fallback);
  const bool ulaPlus = video & ZX_SPECTRUM_VIDEO_ULAPLUS;
  const bool ulaNext = video & ZX_SPECTRUM_VIDEO_ULANEXT;
  const uint32_t format = ZX_SPECTRUM_NEXT_VIDEO_FORMAT(s.nextVideo);
  uint32_t bank;
  const uint32_t mode = zxNextUlaMode(s, bank);
  const bool lores = video & ZX_SPECTRUM_VIDEO_LORES;
  const bool hires = !lores && (mode & ZX_SPECTRUM_VIDEO_HIRES);
  const uint32_t hiresInk = ZX_SPECTRUM_VIDEO_HIRES_INK(video);
  const uint32_t w = hires ? 640 : 320;
  const uint32_t sh = hires ? 1 : 0;   // pixels of 320 to pixels of this line

  // The border colour index
  uint32_t borderIndex;
  if (hires) borderIndex = (ulaPlus ? 192 + 24 : 24) + (7 - hiresInk);
  else if (ulaNext) borderIndex = format == 0xff ? ZX_NEXT_ULA_FALLBACK : 128 + s.border;
  else if (ulaPlus) borderIndex = 192 + 8 + s.border;
  else borderIndex = 16 + s.border;
  uint32_t bc = borderIndex < 256 ? pal[borderIndex] & 0x1ff : fb;
  bc |= BORDER | ((bc >> 1) == tr ? TRANSPARENT : 0);
  const uint32_t bcFlags = bc;
  // A colour with its flags, or the colour of the picture when the ULA is the only layer, or
  // (ULA_MARK) the colour without flags and TRANSPARENT alone for a transparent pixel
  // (in the out form for ULA_FINAL and ULA_MARK)
  const uint32_t fbo = ZX_NEXT_OUT(fb);
  auto fin = [form, fbo](uint32_t c) -> uint32_t {
    return form == ULA_FINAL ? ((c & TRANSPARENT) ? fbo : ZX_NEXT_OUT(c & 0x1ff)) :
      form == ULA_MARK ? ((c & TRANSPARENT) ? ZX_NEXT_OUT_NONE : ZX_NEXT_OUT(c & 0x1ff)) : c;
  };
  bc = fin(bc);

  if (y < 32 || y >= 224) {
    for (uint32_t i = 0; i < w; ++i) buf[i] = bc;
    ws.ulaOpaque = !(bcFlags & TRANSPARENT);
    return done(w);
  }
  const uint32_t b0 = 32 << sh, b1 = 288 << sh;
  for (uint32_t i = 0; i < b0; ++i) buf[i] = bc;
  for (uint32_t i = b1; i < w; ++i) buf[i] = bc;

  const uint32_t py = y - 32;
  const uint32_t clip = s.ulaClip;
  const uint32_t cx1 = ZX_SPECTRUM_NEXT_CLIP_X1(clip), cx2 = ZX_SPECTRUM_NEXT_CLIP_X2(clip);
  const uint32_t cy1 = ZX_SPECTRUM_NEXT_CLIP_Y1(clip), cy2 = ZX_SPECTRUM_NEXT_CLIP_Y2(clip);
  uint16_t* p = buf + b0;
  if (py < cy1 || py > cy2 || cx1 > cx2) {
    const uint32_t t = fin(TRANSPARENT);
    for (uint32_t i = 0; i < (256u << sh); ++i) p[i] = t;
    return done(w);
  }

  if (lores) {
    // 128x96 in bank 5, its own scroll in pixels of 256
    // The pages are taken one by one: they need not be next to each other. A Y scroll of more
    // than 191 reads on past bank 5 (row up to 127), as version 1 did; a row is in one page.
    auto at = [this](uint32_t o) -> const uint8_t* { const uint8_t* q = _mmu->page(10 + (o >> 13)); return q ? q + (o & 0x1fff) : zx_spectrum_no_ram.b; };
    const uint32_t nv = s.nextVideo;
    const uint32_t offset = ZX_SPECTRUM_NEXT_VIDEO_OFFSET(nv);
    uint32_t sy = py + ZX_SPECTRUM_NEXT_VIDEO_SCROLL_Y(nv);
    if (sy >= 192) sy -= 192;
    const uint32_t row = sy >> 1;
    const uint32_t scrollX = ZX_SPECTRUM_NEXT_VIDEO_SCROLL_X(nv);
    if (video & ZX_SPECTRUM_VIDEO_RADASTAN) {
      const uint32_t dfile = ((video & ZX_SPECTRUM_VIDEO_SCREEN1) ? 1 : 0) ^ ((video & ZX_SPECTRUM_VIDEO_RADASTAN_XOR) ? 1 : 0);
      const uint8_t* r = at((dfile << 13) + (row << 6));
      const uint32_t hi = (ulaPlus && !ulaNext) ? 0xC0 | ((offset & 3) << 4) : offset << 4;
      for (uint32_t px = 0; px < 256; ++px) {
        const uint32_t sx = (px + scrollX) & 255;
        const uint32_t d = r[sx >> 2];
        ws.tmp[px] = hi | ((sx & 2) ? d & 15 : d >> 4);
      }
    }
    else {
      const uint8_t* r = at(row < 48 ? row << 7 : 0x2000 + ((row - 48) << 7));
      for (uint32_t px = 0; px < 256; ++px) {
        const uint32_t d = r[((px + scrollX) & 255) >> 1];
        ws.tmp[px] = ((((d >> 4) + offset) & 15) << 4) | (d & 15);
      }
    }
    for (uint32_t px = 0; px < 256; ++px) {
      if (px < cx1 || px > cx2) { p[px] = fin(TRANSPARENT); continue; }
      const uint32_t c = pal[ws.tmp[px]] & 0x1ff;
      p[px] = fin((c >> 1) == tr ? c | TRANSPARENT : c);
    }
    return done(w);
  }

  // The screen line before the horizontal scroll: the copy that was made of it, or the memory
  const uint32_t scroll = s.ulaScroll;
  const uint8_t* pix;
  const uint8_t* att;
  if (s.ulaCopy) {
    pix = s.ulaCopy;
    att = pix + 32;
  }
  else {
    uint32_t sy = py + ZX_SPECTRUM_NEXT_ULA_SCROLL_Y(scroll);
    if (sy >= 192) sy -= 192;
    zxNextUlaRows(mode, _mmu->page(bank << 1), _mmu->page((bank << 1) + 1), sy, pix, att);
  }
  const bool flash = s.flash;
  if (hires) {
    const uint8_t* a = pix;
    const uint8_t* b = att;
    const uint16_t ink = (ulaPlus ? 192 + 24 : 8) + hiresInk;
    const uint16_t paper = (ulaPlus ? 192 + 24 : 24) + (7 - hiresInk);
    // No scroll and no clip in X: the two colours are found once and the pixels go straight
    // to the line
    if (ZX_SPECTRUM_NEXT_ULA_SCROLL_X(scroll) == 0 && ZX_SPECTRUM_NEXT_ULA_FINE(scroll) == 0 && cx1 == 0 && cx2 >= 255) {
      uint32_t ic = pal[ink] & 0x1ff, pc = pal[paper] & 0x1ff;
      ic = (ic >> 1) == tr ? ic | TRANSPARENT : ic;
      pc = (pc >> 1) == tr ? pc | TRANSPARENT : pc;
      ws.ulaOpaque = !((ic | pc | bcFlags) & TRANSPARENT);
      ic = fin(ic);
      pc = fin(pc);
      for (uint32_t c = 0; c < 32; ++c) {
        uint16_t* o = p + (c << 4);
        const uint32_t x = a[c];
        ZX_NEXT_BITS(x, ic, pc, o);
        const uint32_t z = b[c];
        ZX_NEXT_BITS(z, ic, pc, (o + 8));
      }
      return done(w);
    }
    for (uint32_t c = 0; c < 32; ++c) {
      uint16_t* o = ws.tmp + (c << 4);
      const uint32_t x = a[c];
      ZX_NEXT_BITS(x, ink, paper, o);
      const uint32_t z = b[c];
      ZX_NEXT_BITS(z, ink, paper, (o + 8));
    }
  }
  else {
    const uint32_t inkBits = zxNextInkBits(format);
    // The common case, no horizontal scroll and no clip in X: the colours of each character are
    // found once and its 8 pixels go straight to the line
    const bool direct = ZX_SPECTRUM_NEXT_ULA_SCROLL_X(scroll) == 0 && cx1 == 0 && cx2 >= 255;
    // The pixels of each attribute from the table of the scratch, 2 pixels to a store: straight
    // into the line, or with scroll or clip into ws.tmp and then moved
    // Doubled: the 256 pixels of the paper as 512 from pixel 64 on, the border after
    const bool dd = direct && dbl;
    uint16_t* dst = direct ? (dd ? buf + 64 : p) : ws.tmp;
    if (!((uintptr_t)dst & 3)) {
      const uint32_t key = 0x80000000 | (ulaNext ? 0x40000000 : 0) | (ulaPlus ? 0x20000000 : 0) | (flash ? 0x10000000 : 0) |
        (form << 26) | (format << 16) | (s.fallback << 8) | tr;
      if (ws.ulatabPal != pal || ws.ulatabVersion != s.ulaVersion || ws.ulatabKey != key) {
        ws.ulatabPal = pal;
        ws.ulatabVersion = s.ulaVersion;
        ws.ulatabKey = key;
        if (++ws.ulatabGen == 0) {   // 16 bits: once in 65536 new keys
          for (uint32_t i = 0; i < 256; ++i) ws.ulaGen[i] = 0;
          ws.ulatabGen = 1;
        }
      }
      const ZxNextUlaKey k = { pal, format, inkBits, fb, tr, form, ws.ulatabGen, ulaNext, ulaPlus, flash };
      const uint32_t vAll = dd ? zxNextUlaChars2(pix, att, (uint32_t*)dst, ws, k) : zxNextUlaChars1(pix, att, (uint32_t*)dst, ws, k);
      // In the final form TRANSPARENT is gone: then nothing is known
      ws.ulaOpaque = !final && !((vAll | (vAll >> 16) | bcFlags) & TRANSPARENT) && cx1 == 0 && cx2 >= 255;
      if (dd) {
        zxNextFill8(buf, bc, 64);
        zxNextFill8(buf + 576, bc, 64);
        return 640;
      }
      if (direct) return done(w);
      const uint32_t sx = ZX_SPECTRUM_NEXT_ULA_SCROLL_X(scroll);
      const uint32_t outside = fin(TRANSPARENT);
      if (cx1 == 0 && cx2 >= 255) {
        // Only the scroll: the line in two parts
        memcpy(p, ws.tmp + sx, (256 - sx) * sizeof(uint16_t));
        memcpy(p + 256 - sx, ws.tmp, sx * sizeof(uint16_t));
      }
      else for (uint32_t px = 0; px < 256; ++px) p[px] = (px < cx1 || px > cx2) ? outside : ws.tmp[(px + sx) & 255];
      return done(w);
    }
    for (uint32_t c = 0; c < 32; ++c) {
      const uint32_t a = att[c];
      uint32_t ink, paper;
      if (ulaNext) {
        ink = a & format;
        paper = inkBits ? 128 + (a >> inkBits) : ZX_NEXT_ULA_FALLBACK;
      }
      else if (ulaPlus) {
        const uint32_t clut = 192 + ((a >> 6) << 4);
        ink = clut + (a & 7);
        paper = clut + 8 + ((a >> 3) & 7);
      }
      else {
        const uint32_t bright = (a >> 3) & 8;
        ink = bright | (a & 7);
        paper = 16 + bright + ((a >> 3) & 7);
        if ((a & 0x80) && flash) { const uint32_t t = ink; ink = paper; paper = t; }
      }
      const uint32_t x = pix[c];
      if (direct) {
        uint32_t ic = ink < 256 ? pal[ink] & 0x1ff : fb;
        uint32_t pc = paper < 256 ? pal[paper] & 0x1ff : fb;
        ic = fin((ic >> 1) == tr ? ic | TRANSPARENT : ic);
        pc = fin((pc >> 1) == tr ? pc | TRANSPARENT : pc);
        uint16_t* o = p + (c << 3);
        ZX_NEXT_BITS(x, ic, pc, o);
      }
      else {
        uint16_t* o = ws.tmp + (c << 3);
        ZX_NEXT_BITS(x, ink, paper, o);
      }
    }
    if (direct) return done(w);
  }

  // Scroll, clip and colours
  const uint32_t sx = ZX_SPECTRUM_NEXT_ULA_SCROLL_X(scroll);
  if (hires) {
    const uint32_t s2 = (sx << 1) + ZX_SPECTRUM_NEXT_ULA_FINE(scroll);
    for (uint32_t px = 0; px < 512; ++px) {
      const uint32_t q = px >> 1;
      if (q < cx1 || q > cx2) { p[px] = fin(TRANSPARENT); continue; }
      const uint32_t i = ws.tmp[(px + s2) & 511];
      const uint32_t c = pal[i] & 0x1ff;
      p[px] = fin((c >> 1) == tr ? c | TRANSPARENT : c);
    }
  }
  else {
    for (uint32_t px = 0; px < 256; ++px) {
      if (px < cx1 || px > cx2) { p[px] = fin(TRANSPARENT); continue; }
      const uint32_t i = ws.tmp[(px + sx) & 255];
      const uint32_t c = i < 256 ? pal[i] & 0x1ff : fb;
      p[px] = fin((c >> 1) == tr ? c | TRANSPARENT : c);
    }
  }
  return done(w);
}

// Layer 2: 256x192 over the paper, or 320x256 or 640x256 over the whole picture
// The Layer 2 palette of the line as the line buffer has it, with the palette offset of register
// 0x70 in: tab[b] is the pixel of byte b (for 640x256: tab[n] of nibble n). Kept in the scratch
// of the core and made again only when the palette, the offset or the transparent colour change.
const ZxNextL2Tab* ZX_NEXT_RAM_A(ZxNext::layer2Table)(const ZxNextLineState& s, ZxNextScratch& w) {
  // 640x256 (4 bits a pixel) uses only the first 16 entries: only those are made then
  const bool four = ((s.l2Control >> 4) & 3) >= 2;
  const uint32_t key = 0x10000 | (four ? 0x20000 : 0) | ((s.l2Control & 15) << 8) | s.transparent;
  if (w.l2tabPal != s.l2Pal || w.l2tabVersion != s.l2Version || w.l2tabTr != key) {
    const uint16_t* pal = s.l2Pal;
    const uint32_t tr = s.transparent;
    const uint32_t offset = (s.l2Control & 15) << 4;
    const uint32_t n = four ? 16 : 256;
    uint32_t prio = 0;
    for (uint32_t i = 0; i < n; ++i) {
      const uint32_t c = pal[(i + offset) & 255];
      if (((c >> 1) & 0xff) == tr) w.l2tab[i] = ZX_NEXT_L2T;
      else {
#if ZX_NEXT_OUT_RGB565
        w.l2tab[i] = (c & 0x1ff) | ((c >> 4) & PRIORITY) | ((uint32_t)zxNextOut565[c & 0x1ff] << 16);
#else
        w.l2tab[i] = (c & 0x1ff) | ((c >> 4) & PRIORITY);
#endif
        prio |= c;
      }
    }
    w.l2tabPal = pal;
    w.l2tabVersion = s.l2Version;
    w.l2tabTr = key;
    if (++w.l2tabGen == 0) w.l2tabGen = 1;   // the pairs of layer2Pairs are made again
    // A transparent index, 4 times (for passing over 4 bytes at once): 0xE3 when it is one,
    // otherwise the first (l2trOk false: none is)
    // (none for 640x256: it reads a byte as two pixels, not 4 bytes at once)
    uint32_t tri = four ? 256 : 0xE3;
    if (!four && w.l2tab[tri] != ZX_NEXT_L2T) for (tri = 0; tri < 256 && w.l2tab[tri] != ZX_NEXT_L2T; ++tri) {}
    w.l2trOk = tri < 256;
    w.l2trWord = tri < 256 ? tri * 0x01010101u : 0;
    w.l2tabPrio = prio & ZX_SPECTRUM_NEXT_PRIORITY;
  }
  return w.l2tab;
}

// The tilemap palette of the line made ready for ZxNextTilemap::line, kept in the scratch
const uint16_t* ZX_NEXT_RAM_A(ZxNext::tileTable)(const ZxNextLineState& s, ZxNextScratch& w) {
  const uint32_t key = 0x100 | s.tilemap.transparent();
  if (w.tmtabPal != s.tilePal || w.tmtabVersion != s.otherVersion || w.tmtabTr != key) {
    const uint16_t* pal = s.tilePal;
    const uint32_t tr = s.tilemap.transparent();
    for (uint32_t i = 0; i < 256; ++i) {
      const uint32_t c = pal[i] & 0x1ff;
      const bool t = (i & 15) == tr;
      w.tmtab[i] = t ? TRANSPARENT : c;
      w.tmtab[256 + i] = t ? TRANSPARENT : c | BELOW;
#if ZX_NEXT_OUT_RGB565
      w.tmtabOut[i] = w.tmtabOut[256 + i] = t ? ZX_NEXT_OUT_NONE : zxNextOut565[c];
#endif
    }
    w.tmtabPal = pal;
    w.tmtabVersion = s.otherVersion;
    w.tmtabTr = key;
  }
  return w.tmtab;
}

uint32_t ZX_NEXT_RAM_C(ZxNext::tilemapLine)(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* buf) const {
  static_assert(ZxNextTilemap::TRANSPARENT == TRANSPARENT && ZxNextTilemap::BELOW == BELOW, "tilemap flags");
  const uint32_t width = s.tilemap.wide() ? 640 : 320;
  const uint16_t* tab = s.tilemap.textMode() ? 0 : tileTable(s, w);
  return s.tilemap.line(s.y, buf, width, _mmu->page(10), _mmu->page(11), _mmu->page(14), s.tilePal, s.transparent, tab) ? width : 0;
}

// The ULA would make 640 pixels (Timex hi-res) on this line
static inline bool zxNextUlaHires(const ZxNextLineState& s) {
  uint32_t mode = s.video & (ZX_SPECTRUM_VIDEO_SCREEN1 | ZX_SPECTRUM_VIDEO_EXT | ZX_SPECTRUM_VIDEO_HIRES);
  if (!(s.video & ZX_SPECTRUM_VIDEO_PAGE) && (s.portMem & 8)) mode = 0;
  return !(s.video & ZX_SPECTRUM_VIDEO_LORES) && (mode & ZX_SPECTRUM_VIDEO_HIRES);
}

void ZX_NEXT_RAM_A(ZxNext::capture)(uint32_t y, ZxNextLineState& s) {
  if (y >= ZX_NEXT_LINES) y = ZX_NEXT_LINES - 1;
  s.y = y;
  s.video = _nr->video();
  s.nextVideo = _nr->nextVideo();
  s.ulaScroll = _nr->ulaScroll();
  s.ulaClip = _nr->ulaClip();
  s.l2Scroll = _nr->l2Scroll();
  s.l2Clip = _nr->l2Clip();
  s.ulaPal = _nr->ulaShown();
  s.l2Pal = _nr->layer2Shown();
  s.l2Version = _nr->l2Version();
  s.ulaVersion = _nr->ulaVersion();
  s.otherVersion = _nr->otherVersion();
#if ZX_NEXT_OUT_RGB565
  s.sprPal = _nr->sprite565Shown();
#else
  s.sprPal = _nr->spriteShown();
#endif
  s.tilemap = tilemap;
  s.tilePal = _nr->tileShown(tilemap.secondPalette());
  s.lineClocks = _lineClocks;
  s.l2Control = _nr->l2Control();
  s.l2Bank = _nr->l2Bank();
  s.transparent = _nr->transparentColour();
  s.fallback = _nr->fallbackColour();
  s.priorities = _nr->priorities();
  s.nr68 = _nr68;
  s.portMem = *_portMem;
  s.border = _border[y];
  s.l2On = _nr->l2On();
  s.flash = (_frame >> 4) & 1;
  s.sprOn = sprites.on();
  s.sprControl = sprites.control();
  s.sprTransparent = sprites.transparent();
  const uint8_t* clip = sprites.clip();
  for (uint32_t i = 0; i < 4; ++i) s.sprClip[i] = clip[i];
  s.sprList = s.sprOn ? sprites.prepare() : 0;
  s.ulaCopy = 0;
}

void ZX_NEXT_RAM_A(ZxNext::captureUla)(ZxNextLineState& s, uint32_t* copy) const {
  const uint32_t py = s.y - 32;
  if (py >= 192 || (s.nr68 & 0x80) || (s.video & ZX_SPECTRUM_VIDEO_LORES)) return;
  uint32_t bank;
  const uint32_t mode = zxNextUlaMode(s, bank);
  uint32_t sy = py + ZX_SPECTRUM_NEXT_ULA_SCROLL_Y(s.ulaScroll);
  if (sy >= 192) sy -= 192;
  const uint8_t* pix;
  const uint8_t* att;
  zxNextUlaRows(mode, _mmu->page(bank << 1), _mmu->page((bank << 1) + 1), sy, pix, att);
  memcpy(copy, pix, 32);
  memcpy(copy + 8, att, 32);
  s.ulaCopy = (const uint8_t*)copy;
}

// The pixels of Layer 2 with priority of a run of n bytes (256x192, a byte a pixel) into d, the
// others not: 4 bytes to a read where they are aligned, 4 without priority passed over at once
static void __attribute__((noinline)) ZX_NEXT_RAM_B(zxNextL2PrioRun)(const uint8_t* src, uint32_t n, uint16_t* d, const ZxNextL2Tab* tab) {
  constexpr uint32_t P = ZxNext::PRIORITY;
  for (; n && ((uintptr_t)src & 3); --n, ++d) {
    const uint32_t t = tab[*src++];
    if (t & P) *d = ZX_NEXT_L2C(t);
  }
#pragma GCC unroll 1
  for (; n >= 4; n -= 4, src += 4, d += 4) {
    const uint32_t v = *(const uint32_t*)src;
    const uint32_t t0 = tab[v & 255], t1 = tab[(v >> 8) & 255], t2 = tab[(v >> 16) & 255], t3 = tab[v >> 24];
    if (!((t0 | t1 | t2 | t3) & P)) continue;
    if (t0 & P) d[0] = ZX_NEXT_L2C(t0);
    if (t1 & P) d[1] = ZX_NEXT_L2C(t1);
    if (t2 & P) d[2] = ZX_NEXT_L2C(t2);
    if (t3 & P) d[3] = ZX_NEXT_L2C(t3);
  }
  for (; n; --n, ++d) {
    const uint32_t t = tab[*src++];
    if (t & P) *d = ZX_NEXT_L2C(t);
  }
}

// Layer 2 (320 pixels) straight into out where it is not transparent. With prio: the bits of the
// pixels with priority (register 0x44 bit 7); gives true when there is one. UNDER 1: under what
// is in out (see layer2PaintUnder); UNDER 2: the same when out has no pixel without a colour, so
// only the pixels with priority go in (groups without one are passed over).
// The body of the three: a template is not put in RAM by __not_in_flash_func, so it is always
// inlined into them
template<uint32_t UNDER>
inline __attribute__((always_inline)) bool ZxNext::layer2PaintT(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out, uint32_t* prio) const {
  const uint32_t y = s.y;
  const uint32_t control = s.l2Control;
  const uint32_t size = (control >> 4) & 3;
  const ZxNextL2Tab* tab = layer2Table(s, w);
  const bool tabPrio = w.l2tabPrio;
  const uint32_t firstPage = (uint32_t)s.l2Bank << 1;
  const uint32_t clip = s.l2Clip;
  const uint32_t cx1 = ZX_SPECTRUM_NEXT_CLIP_X1(clip), cx2 = ZX_SPECTRUM_NEXT_CLIP_X2(clip);
  const uint32_t cy1 = ZX_SPECTRUM_NEXT_CLIP_Y1(clip), cy2 = ZX_SPECTRUM_NEXT_CLIP_Y2(clip);
  const uint32_t scroll = s.l2Scroll;
  const uint32_t scrollX = ZX_SPECTRUM_NEXT_L2_SCROLL_X(scroll);
  const uint32_t scrollY = ZX_SPECTRUM_NEXT_L2_SCROLL_Y(scroll);
  uint32_t any = 0;
  if (prio && tabPrio) for (uint32_t i = 0; i < ZX_NEXT_LINE_WIDTH / 32; ++i) prio[i] = 0;
  if (UNDER == 1) { w.l2lo = 320; w.l2hi = 0; }
  // The fallback colour and a pixel of out with no colour yet (ULA_MARK), in the out form
  const uint32_t fb = ZX_NEXT_OUT(ZxSpectrumNextReg::rgb9of(s.fallback));
  const uint32_t NONE = ZX_NEXT_OUT_NONE;
  // A pixel t (not transparent) over the pixel now o: not for a pixel under it
  auto under = [NONE](uint32_t t, uint32_t o) -> bool { return UNDER && !(t & PRIORITY) && o != NONE; };
  if (size == 0) {
    const uint32_t ly = y - 32;
    const uint32_t x2 = cx2 > 255 ? 255 : cx2;
    if (y < 32 || y >= 224 || ly < cy1 || ly > cy2 || cx1 > x2) return false;
    uint32_t sy = ly + scrollY;
    if (sy >= 192) sy -= 192;
    const uint32_t a = sy << 8; // in the 48K or more from the first bank
    const uint8_t* m = _mmu->page(firstPage + (a >> 13));
    if (!m) return false;
    m += a & 0x1fff;
    uint16_t* o = out + 32;
    if (UNDER == 1) { w.l2lo = cx1 + 32; w.l2hi = x2 + 32; }
    // A pixel without priority (t has no PRIORITY): over out, or for UNDER 1 where out is
    // TRANSPARENT (and there the fallback colour for a transparent one)
    auto put = [fb, NONE](uint16_t* d, uint32_t t) {
      if (!UNDER) { if (!(t & TRANSPARENT)) *d = ZX_NEXT_L2CC(t); }
      else if (*d == NONE) *d = (t & TRANSPARENT) ? fb : ZX_NEXT_L2CC(t);
    };
    // Any pixel, x its place in out (for the bits of prio)
    auto putP = [&](uint16_t* d, uint32_t t, uint32_t x) {
      if (t & TRANSPARENT) {
        if (UNDER == 1 && *d == NONE) *d = fb;
        return;
      }
      if (under(t, *d)) return;
      *d = ZX_NEXT_L2C(t);
      if (t & PRIORITY) {
        any = 1;
        if (prio) prio[x >> 5] |= 1u << (x & 31);
      }
    };
    // In up to two runs (the scroll wraps at 256), 4 bytes to a read where they are aligned. 4
    // bytes of the transparent index that the table found (trw) are passed over.
    const uint32_t trw = w.l2trWord;
    const bool trOk = w.l2trOk;
    // quad: 4 pixels at once when it can (gives true), d[0..3] and x as for pix
    auto runs = [&](auto pix, auto quad) {
      uint32_t lx = cx1;
      while (lx <= x2) {
        const uint32_t j = (lx + scrollX) & 255;
        uint32_t n = 256 - j;
        if (n > x2 - lx + 1) n = x2 - lx + 1;
        const uint8_t* src = m + j;
        uint16_t* d = o + lx;
        uint32_t x = lx + 32;
        lx += n;
        while (n && ((uintptr_t)src & 3)) {
          pix(d, tab[*src++], x);
          ++d; ++x; --n;
        }
        for (; n >= 4; n -= 4, src += 4, d += 4, x += 4) {
          const uint32_t v = *(const uint32_t*)src;
          if (v == trw && trOk) {
            if (UNDER == 1) for (uint32_t k = 0; k < 4; ++k) if (d[k] == NONE) d[k] = fb;
            continue;
          }
          const uint32_t t0 = tab[v & 255], t1 = tab[(v >> 8) & 255], t2 = tab[(v >> 16) & 255], t3 = tab[v >> 24];
          if (UNDER == 2 && !((t0 | t1 | t2 | t3) & PRIORITY)) continue;
          if (quad(d, t0, t1, t2, t3, x)) continue;
          pix(d, t0, x);
          pix(d + 1, t1, x + 1);
          pix(d + 2, t2, x + 2);
          pix(d + 3, t3, x + 3);
        }
        while (n--) {
          pix(d, tab[*src++], x);
          ++d; ++x;
        }
      }
    };
    if (UNDER == 2 && !prio) {
      // Only the pixels with priority, no bits (see render, SUL)
      for (uint32_t lx = cx1; lx <= x2;) {
        const uint32_t j = (lx + scrollX) & 255;
        uint32_t n = 256 - j;
        if (n > x2 - lx + 1) n = x2 - lx + 1;
        zxNextL2PrioRun(m + j, n, o + lx, tab);
        lx += n;
      }
      return false;
    }
    if (!tabPrio) {
      runs([&](uint16_t* d, uint32_t t, uint32_t) { put(d, t); }, [&](uint16_t* d, uint32_t t0, uint32_t t1, uint32_t t2, uint32_t t3, uint32_t) {
        // Over out: 4 with a colour go as they are
        if (UNDER || ((t0 | t1 | t2 | t3) & TRANSPARENT)) return false;
        d[0] = ZX_NEXT_L2CC(t0); d[1] = ZX_NEXT_L2CC(t1); d[2] = ZX_NEXT_L2CC(t2); d[3] = ZX_NEXT_L2CC(t3);
        return true;
      });
      return false;
    }
    runs(putP, [&](uint16_t* d, uint32_t t0, uint32_t t1, uint32_t t2, uint32_t t3, uint32_t x) {
      // 4 with a colour, all with priority (or for UNDER 0 none with it): all go in
      if ((t0 | t1 | t2 | t3) & TRANSPARENT) return false;
      const uint32_t pa = t0 & t1 & t2 & t3 & PRIORITY;
      if (!pa && (UNDER || ((t0 | t1 | t2 | t3) & PRIORITY))) return false;
      d[0] = ZX_NEXT_L2C(t0); d[1] = ZX_NEXT_L2C(t1); d[2] = ZX_NEXT_L2C(t2); d[3] = ZX_NEXT_L2C(t3);
      if (pa) {
        any = 1;
        if (prio) {
          const uint32_t sh = x & 31;
          prio[x >> 5] |= 15u << sh;
          if (sh > 28) prio[(x >> 5) + 1] |= 15u >> (32 - sh);
        }
      }
      return true;
    });
    return any;
  }
  // 320x256: a column of 256 bytes after the other, the clip X in pixels of 160
  if (y < cy1 || y > cy2) return false;
  const uint32_t sy = (y + scrollY) & 255;
  const uint32_t x1 = cx1 << 1;
  uint32_t x2 = (cx2 << 1) | 1;
  if (x2 > 319) x2 = 319;
  uint32_t sx = scrollX + x1;
  while (sx >= 320) sx -= 320;
  if (UNDER == 1 && x1 <= x2) { w.l2lo = x1; w.l2hi = x2; }
  for (uint32_t x = x1; x <= x2;) {
    uint32_t run = 32 - (sx & 31);
    if (run > x2 - x + 1) run = x2 - x + 1;
    if (run > 320 - sx) run = 320 - sx;
    const uint8_t* m = _mmu->page(firstPage + (sx >> 5));
    if (m && UNDER == 2) {
      // Only the pixels with priority: 8 at a time passed over when none has it
      const uint8_t* p = m + ((sx & 31) << 8) + sy;
      for (uint32_t k = 0; k < run;) {
        if (k + 8 <= run) {
          const uint8_t* q = p + (k << 8);
          const uint32_t o = tab[q[0]] | tab[q[256]] | tab[q[512]] | tab[q[768]] | tab[q[1024]] | tab[q[1280]] | tab[q[1536]] | tab[q[1792]];
          if (!(o & PRIORITY)) { k += 8; continue; }
        }
        const uint32_t e = k + 8 < run ? k + 8 : run;
        for (; k < e; ++k) {
          const uint32_t t = tab[p[k << 8]];
          if (!(t & PRIORITY)) continue;
          out[x + k] = ZX_NEXT_L2C(t);
          any = 1;
          if (prio) prio[(x + k) >> 5] |= 1u << ((x + k) & 31);
        }
      }
    }
    else if (m) {
      const uint8_t* p = m + ((sx & 31) << 8) + sy;
      for (uint32_t k = 0; k < run; ++k) {
        const uint32_t t = tab[p[k << 8]];
        if (t & TRANSPARENT) {
          if (UNDER == 1 && out[x + k] == NONE) out[x + k] = fb;
          continue;
        }
        if (under(t, out[x + k])) continue;
        out[x + k] = ZX_NEXT_L2C(t);
        if (t & PRIORITY) {
          any = 1;
          if (prio) prio[(x + k) >> 5] |= 1u << ((x + k) & 31);
        }
      }
    }
    else if (UNDER == 1) {
      // No memory there: transparent
      for (uint32_t k = 0; k < run; ++k) if (out[x + k] == NONE) out[x + k] = fb;
    }
    x += run;
    sx += run;
    if (sx >= 320) sx -= 320;
  }
  return any;
}

bool ZX_NEXT_RAM_B(ZxNext::layer2Paint)(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out, uint32_t* prio) const {
  return layer2PaintT<0>(s, w, out, prio);
}

// Layer 2 under a layer that is in out already (the order SUL): a pixel goes where out is
// TRANSPARENT (see ULA_MARK) or it has priority (fill false: out has no TRANSPARENT, so only those
// with priority). The bits of those in prio.
bool ZX_NEXT_RAM_B(ZxNext::layer2PaintUnder)(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out, uint32_t* prio, bool fill) const {
  // Without TRANSPARENT in out only the pixels with priority go over it
  if (!fill) {
    layer2Table(s, w);
    if (!w.l2tabPrio) return false;
    return layer2PaintT<2>(s, w, out, prio);
  }
  return layer2PaintT<1>(s, w, out, prio);
}

// n bytes of Layer 2 640x256 without priority, 256 apart from p (a column each), each the two
// pixels of o from its entry of pairs (see layer2Pairs): both, the one with a colour, or none.
// A byte of two transparent pixels is passed over first (in some games most are).
static inline void zxNextL2PairsC(const uint8_t* p, uint32_t n, uint16_t* o, const uint32_t* pairs) {
  const uint8_t* const qe = p + (n << 8);
#if ZX_NEXT_OUT_RGB565
  const uint32_t none2 = ZX_NEXT_OUT_NONE * 0x10001u;
  for (; p != qe; p += 256, o += 2) {
    const uint32_t v = pairs[*p];
    if (v == none2) continue;
    const bool t0 = (v & 0xffff) == ZX_NEXT_OUT_NONE, t1 = (v >> 16) == ZX_NEXT_OUT_NONE;
    if (!t0 && !t1) memcpy(o, &v, 4);
    else if (!t0) o[0] = v;
    else o[1] = v >> 16;
  }
#else
  const uint32_t tt = ZxNext::TRANSPARENT | (ZxNext::TRANSPARENT << 16);
  for (; p != qe; p += 256, o += 2) {
    const uint32_t v = pairs[*p];
    if (v == tt) continue;
    const uint32_t t = v & tt;
    if (!t) memcpy(o, &v, 4);
    else if (!(v & ZxNext::TRANSPARENT)) o[0] = v;
    else o[1] = v >> 16;
  }
#endif
}
#if ZX_NEXT_LINE_ASM
extern "C" void zxn_l2_pairs(const uint8_t* p, uint32_t n, uint16_t* o, const uint32_t* pairs);   // ZxNextLineAsm.S
#define zxNextL2Pairs zxn_l2_pairs
#else
#define zxNextL2Pairs zxNextL2PairsC
#endif

// The Layer 2 table (layer2Table, no colour with priority) as pairs for the 640 wide one: entry b
// is the two pixels of byte b, the left one in the low half. In w.um, which only the mixer and the
// orders 3 to 5 use otherwise (they set l2pairGen to 0); made again when the table is.
const uint32_t* ZX_NEXT_RAM_B(ZxNext::layer2Pairs)(ZxNextScratch& w, const ZxNextL2Tab* tab) {
  uint32_t* pairs = (uint32_t*)w.um;
  if (w.l2pairGen != w.l2tabGen) {
    // (RGB565: the colours, ZX_NEXT_OUT_NONE for a transparent one)
    uint32_t right[16];
    for (uint32_t i = 0; i < 16; ++i) right[i] = (uint32_t)ZX_NEXT_L2CC(tab[i]) << 16;
    for (uint32_t h = 0; h < 16; ++h) {
      const uint32_t left = ZX_NEXT_L2CC(tab[h]);
      for (uint32_t i = 0; i < 16; ++i) pairs[(h << 4) | i] = left | right[i];
    }
    w.l2pairGen = w.l2tabGen;
  }
  return pairs;
}

// Layer 2 into a line of 640 pixels (any size of it, the 320 wide ones twice), as layer2Paint
bool ZX_NEXT_RAM_B(ZxNext::layer2Paint640)(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out, uint32_t* prio) const {
  const uint32_t y = s.y;
  const uint32_t size = (s.l2Control >> 4) & 3;
  const ZxNextL2Tab* tab = layer2Table(s, w);
  const bool tabPrio = w.l2tabPrio;
  const uint32_t firstPage = (uint32_t)s.l2Bank << 1;
  const uint32_t clip = s.l2Clip;
  const uint32_t cx1 = ZX_SPECTRUM_NEXT_CLIP_X1(clip), cx2 = ZX_SPECTRUM_NEXT_CLIP_X2(clip);
  const uint32_t cy1 = ZX_SPECTRUM_NEXT_CLIP_Y1(clip), cy2 = ZX_SPECTRUM_NEXT_CLIP_Y2(clip);
  const uint32_t scrollX = ZX_SPECTRUM_NEXT_L2_SCROLL_X(s.l2Scroll);
  const uint32_t scrollY = ZX_SPECTRUM_NEXT_L2_SCROLL_Y(s.l2Scroll);
  uint32_t any = 0;
  if (prio && tabPrio) for (uint32_t i = 0; i < ZX_NEXT_LINE_WIDTH_HIRES / 32; ++i) prio[i] = 0;
  auto put = [&](uint32_t x, uint32_t t) {
    if (t & TRANSPARENT) return;
    out[x] = ZX_NEXT_L2C(t);
    if (t & PRIORITY) {
      any = 1;
      if (prio) prio[x >> 5] |= 1u << (x & 31);
    }
  };
  if (size == 0) {
    const uint32_t ly = y - 32;
    const uint32_t x2 = cx2 > 255 ? 255 : cx2;
    if (y < 32 || y >= 224 || ly < cy1 || ly > cy2 || cx1 > x2) return false;
    uint32_t sy = ly + scrollY;
    if (sy >= 192) sy -= 192;
    const uint32_t a = sy << 8;
    const uint8_t* m = _mmu->page(firstPage + (a >> 13));
    if (!m) return false;
    m += a & 0x1fff;
    for (uint32_t lx = cx1; lx <= x2; ++lx) {
      const uint32_t t = tab[m[(lx + scrollX) & 255]];
      const uint32_t x = (lx + 32) << 1;
      put(x, t);
      put(x + 1, t);
    }
    return any;
  }
  if (y < cy1 || y > cy2) return false;
  const bool four = size >= 2;
  const uint32_t sy = (y + scrollY) & 255;
  const uint32_t x1 = cx1 << 1;
  uint32_t x2 = (cx2 << 1) | 1;
  if (x2 > 319) x2 = 319;
  uint32_t sx = scrollX + x1;
  while (sx >= 320) sx -= 320;
  for (uint32_t x = x1; x <= x2;) {
    uint32_t run = 32 - (sx & 31);
    if (run > x2 - x + 1) run = x2 - x + 1;
    if (run > 320 - sx) run = 320 - sx;
    const uint8_t* m = _mmu->page(firstPage + (sx >> 5));
    if (m) {
      const uint8_t* p = m + ((sx & 31) << 8) + sy;
      if (!tabPrio) {
        // No pixel with priority: an entry of the table without TRANSPARENT is the colour
        uint16_t* o = out + (x << 1);
        if (four) {
          // The two pixels of a byte from one entry of the pairs: both there, one, or none
          const uint32_t* pairs = layer2Pairs(w, tab);
          zxNextL2Pairs(p, run, o, pairs);
        }
        else {
          for (uint32_t k = 0; k < run; ++k, o += 2) {
            const uint32_t t = tab[p[k << 8]];
            if (!(t & TRANSPARENT)) { o[0] = ZX_NEXT_L2CC(t); o[1] = ZX_NEXT_L2CC(t); }
          }
        }
      }
      else if (four) {
        for (uint32_t k = 0; k < run; ++k) {
          const uint32_t b = p[k << 8];
          put((x + k) << 1, tab[b >> 4]);
          put(((x + k) << 1) | 1, tab[b & 15]);
        }
      }
      else {
        for (uint32_t k = 0; k < run; ++k) {
          const uint32_t t = tab[p[k << 8]];
          put((x + k) << 1, t);
          put(((x + k) << 1) | 1, t);
        }
      }
    }
    x += run;
    sx += run;
    if (sx >= 320) sx -= 320;
  }
  return any;
}

// The sprites straight into out, but not over a pixel of prio (bits of the pixels of out) and not
// out of the clip window of the sprites. The marks of ZxNextSprites::paint are w.spr, all 0
// before and after; keep leaves them (0x100 and not 0x200: a sprite pixel is shown) and the
// caller clears all 320.
void ZX_NEXT_RAM_A(ZxNext::spritesPaint)(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out, const uint32_t* prio, bool wide, bool keep) const {
  if (!s.sprOn || !sprites.band(s.y, s.sprList)) return;
  uint16_t* mk = w.spr;
  // The clip window (register 0x19 and "over the border" of register 0x15). The sprites are
  // still drawn outside it, as the Next does, so the collision bit is the same.
  uint32_t x1, x2;
  if (!ZxNextSprites::window(s.y, s.sprControl, s.sprClip, x1, x2) || x1 > 319) x1 = 320, x2 = 0;
  bool marked = false;
  if (x1 > 0 || x2 < 319) {
    marked = true;
    for (uint32_t i = 0; i < x1 && i < 320; ++i) mk[i] = 0x600;
    for (uint32_t i = x2 + 1; i < 320; ++i) mk[i] = 0x600;
  }
  if (prio) {
    const uint32_t words = (wide ? ZX_NEXT_LINE_WIDTH_HIRES : ZX_NEXT_LINE_WIDTH) / 32;
    for (uint32_t k = 0; k < words; ++k) {
      uint32_t bits = prio[k];
      if (!bits) continue;
      marked = true;
      // A run of bits at a time (Layer 2 with priority is mostly in long runs)
      do {
        const uint32_t a = __builtin_ctz(bits);
        const uint32_t rest = ~(bits >> a);
        const uint32_t n = rest ? __builtin_ctz(rest) : 32;
        bits = a + n >= 32 ? 0 : bits & (~0u << (a + n));
        uint32_t x = (k << 5) | a;
        const uint32_t e = x + n;
        if (wide) {
          for (; x < e; ++x) mk[x >> 1] |= 0x200 << (x & 1);
          continue;
        }
        if (x & 1) mk[x++] |= 0x200;
        for (; x + 2 <= e; x += 2) {
          uint32_t v;
          memcpy(&v, mk + x, 4);
          v |= 0x02000200u;
          memcpy(mk + x, &v, 4);
        }
        if (x < e) mk[x] |= 0x200;
      } while (bits);
    }
  }
  uint32_t lo, hi;
  sprites.paint(s.y, mk, out, wide, s.sprPal, s.sprList, s.sprControl, s.sprTransparent, s.lineClocks, lo, hi);
  if (keep) return;   // the caller clears all 320
  if (marked) memset(mk, 0, ZX_NEXT_LINE_WIDTH * sizeof(uint16_t));
  else if (lo <= hi) memset(mk + lo, 0, (hi - lo + 1) * sizeof(uint16_t));
}

// The tilemap over the ULA in out (ULA_MARK, 320 pixels), see ZxNextTilemap::over
void ZX_NEXT_RAM_B(ZxNext::tilemapOver)(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out, bool belowToo) const {
  const uint16_t* tab = s.tilemap.textMode() ? 0 : tileTable(s, w);
#if ZX_NEXT_OUT_RGB565
  const uint16_t* tabOut = tab ? w.tmtabOut : 0;
#else
  const uint16_t* tabOut = tab;
#endif
  s.tilemap.over(s.y, out, belowToo, _mmu->page(10), _mmu->page(11), _mmu->page(14), s.tilePal, s.transparent, tab, tabOut);
}

// The ULA and the tilemap (ula_final, the tilemap not 640 wide) into out, 320 pixels: the
// colours, TRANSPARENT alone where both are transparent (or for the stencil mode, where one is).
// Gives true when no pixel is transparent.
bool ZX_NEXT_RAM_A(ZxNext::ulaTilesMark)(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out) const {
  const bool ulaOff = s.nr68 & 0x80;
  const bool tmOn = s.tilemap.on();
  const bool stencil = s.nr68 & 0x01;
  if (tmOn && stencil && tilemapLine(s, w, w.tm)) {
    // The stencil mode: both must have a colour
    if (ulaOff) for (uint32_t i = 0; i < 320; ++i) out[i] = ZX_NEXT_OUT_NONE;
    else {
      ulaLine(s, w, w.ula);
      for (uint32_t i = 0; i < 320; ++i) {
        const uint32_t u = w.ula[i], t = w.tm[i];
        out[i] = ((u | t) & TRANSPARENT) ? ZX_NEXT_OUT_NONE : ZX_NEXT_OUT(u & t & 0x1ff);
      }
    }
    return false;
  }
  bool opaque = false;
  if (ulaOff) for (uint32_t i = 0; i < 320; ++i) out[i] = ZX_NEXT_OUT_NONE;
  else {
    ulaLine(s, w, out, ULA_MARK);
    opaque = w.ulaOpaque;
  }
  if (tmOn && !stencil) tilemapOver(s, w, out, !opaque);
  return opaque;
}

// LUS, USL and ULS, all 320 pixels: the ULA over the sprites, but a pixel of the border under
// them (as the mixer has it). Painted from the bottom up, the ULA last over what is under it.
// (few games)
void ZxNext::renderUpper(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out) const {
  const bool ulaOff = s.nr68 & 0x80;
  const bool tmOn = s.tilemap.on();
  const uint32_t mode = s.priorities;
  const uint32_t fb = ZxSpectrumNextReg::rgb9of(s.fallback);
  const uint32_t tw = tmOn ? tilemapLine(s, w, w.tm) : 0;
  // The ULA with its flags, with the tilemap as the mixer has them together
  const uint16_t* um = w.ula;
  if (ulaOff) for (uint32_t i = 0; i < 320; ++i) w.ula[i] = TRANSPARENT;
  else ulaLine(s, w, w.ula);
  if (tw) {
    w.l2pairGen = 0;   // w.um is not the pairs of layer2Pairs any more
    const bool stencil = s.nr68 & 0x01;
    for (uint32_t i = 0; i < 320; ++i) {
      const uint32_t u = w.ula[i], t = w.tm[i];
      const bool ut = u & TRANSPARENT, tt = t & TRANSPARENT;
      if (stencil) w.um[i] = (ut || tt) ? TRANSPARENT : (u & t & 0x1ff);
      else if (ut && tt) w.um[i] = TRANSPARENT;
      else if (!tt && (!(t & BELOW) || ut)) w.um[i] = t & 0x1ff;
      else w.um[i] = u & (tt ? 0x1ff | BORDER : 0x1ff);
    }
    um = w.um;
  }
  const uint32_t fbo = ZX_NEXT_OUT(fb);
  // The ULA without a transparent pixel: it covers all but its border pixels under a sprite, so
  // nothing needs the fallback colour, and in USL Layer 2 shows only where it has priority
  const bool uOpaque = !ulaOff && !tw && w.ulaOpaque;
  if (!uOpaque) for (uint32_t i = 0; i < 320; ++i) out[i] = fbo;
  bool prio = false;
  const bool spr = s.sprOn && sprites.band(s.y, s.sprList);
  if (mode == 4) {
    // USL: Layer 2 at the bottom (its pixels with priority over all), then the sprites
    const bool l2Hidden = uOpaque && s.l2On && (layer2Table(s, w), !w.l2tabPrio);
    prio = s.l2On && !l2Hidden && layer2Paint(s, w, out, w.prio);
    spritesPaint(s, w, out, prio ? w.prio : 0, false, true);
  }
  else {
    // LUS and ULS: the sprites at the bottom; for ULS Layer 2 over them
    spritesPaint(s, w, out, 0, false, true);
    if (mode == 5) prio = s.l2On && layer2Paint(s, w, out, w.prio);
  }
  // The ULA: over all but a pixel of Layer 2 with priority, and a border pixel under a sprite
  const uint32_t* pb = prio ? w.prio : 0;
  const uint16_t* mk = w.spr;
  if (pb) {
    for (uint32_t i = 0; i < 320; ++i) {
      const uint32_t u = um[i];
      if (u & TRANSPARENT) continue;
      if ((u & BORDER) && spr && (mk[i] & 0x300) == 0x100) continue;
      if ((pb[i >> 5] >> (i & 31)) & 1) continue;
      out[i] = ZX_NEXT_OUT(u & 0x1ff);
    }
  }
  else {
    // Two pixels at a time: both with a colour and not of the border, they go as they are
    const uint32_t fl = (TRANSPARENT | BORDER) * 0x10001u;
    for (uint32_t i = 0; i < 320; i += 2) {
      uint32_t v;
      memcpy(&v, um + i, 4);
      if (!(v & fl)) {
#if ZX_NEXT_OUT_RGB565
        v = zxNextOut565[v & 0x1ff] | ((uint32_t)zxNextOut565[(v >> 16) & 0x1ff] << 16);
#else
        v &= 0x01ff01ffu;
#endif
        memcpy(out + i, &v, 4);
        continue;
      }
      for (uint32_t k = i; k < i + 2; ++k) {
        const uint32_t u = um[k];
        if (u & TRANSPARENT) continue;
        if ((u & BORDER) && spr && (mk[k] & 0x300) == 0x100) continue;
        out[k] = ZX_NEXT_OUT(u & 0x1ff);
      }
    }
  }
  if (spr) memset(w.spr, 0, ZX_NEXT_LINE_WIDTH * sizeof(uint16_t));
  // LUS: Layer 2 over all
  if (mode == 3 && s.l2On) layer2Paint(s, w, out, 0);
  }

// Each layer into its buffer, then mixed: the other cases (blending, 640 pixels in the orders
// 2 to 5). Gives the width. (rare)
uint32_t ZxNext::renderMixed(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out) const {
  const bool ulaOff = s.nr68 & 0x80;
  const bool tmOn = s.tilemap.on();
  uint32_t width;
  // Each layer into its buffer, then mixed
  uint32_t uw;
  if (ulaOff) {
  for (uint32_t i = 0; i < 320; ++i) w.ula[i] = TRANSPARENT;
  uw = 320;
  }
  else uw = ulaLine(s, w, w.ula);
  const uint32_t lw = s.l2On ? layer2Line(s, w, w.l2) : 0;
  // The sprites: their marks in w.spr (0x100 and not 0x200 where a sprite pixel is shown) and
  // their colours in w.tmp, which the ULA does not need any more
  const bool spr = s.sprOn && sprites.band(s.y, s.sprList);
  if (spr) spritesPaint(s, w, w.tmp, 0, false, true);
  const uint32_t tw = tmOn ? tilemapLine(s, w, w.tm) : 0;
  width = (uw > 320 || lw > 320 || tw > 320) ? 640 : 320;
  mix(s, w, out, width, uw, lw, spr, tw);
  if (spr) memset(w.spr, 0, ZX_NEXT_LINE_WIDTH * sizeof(uint16_t));
  return width;
}

#if ZX_NEXT_OUT_RGB565 || ZX_NEXT_OUT_PAD
#define ZX_NEXT_RENDER renderLine
#else
#define ZX_NEXT_RENDER render
#endif
uint32_t ZX_NEXT_RAM_A(ZxNext::ZX_NEXT_RENDER)(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out) const {
  const bool ulaOff = s.nr68 & 0x80;
  const bool tmOn = s.tilemap.on();
  const uint32_t mode = s.priorities;
  const bool l2wide = s.l2On && ((s.l2Control >> 4) & 3) >= 2;
  uint32_t width = 320;
  // The ULA alone: its line is the picture
  if (!ulaOff && !s.l2On && !s.sprOn && !tmOn && mode < 6) width = ulaLine(s, w, out, ULA_FINAL);
  // Painted, from the bottom layer up: the orders SLU and LSU. First the ULA (with the tilemap)
  // or the fallback colour, then Layer 2 and the sprites over it in the order of the mode.
  else if (mode <= 1) {
    const uint32_t fb = ZxSpectrumNextReg::rgb9of(s.fallback), fbo = ZX_NEXT_OUT(fb);
    const bool uHires = !ulaOff && zxNextUlaHires(s);
    // The tilemap over the ULA in out, or for a line of 640 (hi-res or the tilemap of 80 columns)
    // both into their buffers and then together
    const bool tmOver = tmOn && !uHires && !s.tilemap.wide();
    const uint32_t tw = tmOn && !tmOver ? tilemapLine(s, w, w.tm) : 0;
    width = (uHires || l2wide || tw > 320) ? 640 : 320;
    if (!tmOver && !tw) {
      if (ulaOff) for (uint32_t i = 0; i < width; ++i) out[i] = fbo;
      else ulaLine(s, w, out, width > 320 ? ULA_FINAL | ULA_DOUBLE : ULA_FINAL);
    }
    else if (tmOver) {
      // The ULA, the tilemap over it, the fallback colour where both are transparent
      if (!ulaTilesMark(s, w, out)) for (uint32_t i = 0; i < 320; ++i) if (out[i] == ZX_NEXT_OUT_NONE) out[i] = fbo;
      if (width > 320) zxNextDouble(out);
    }
    else renderUlaTiles(s, w, out, width, tw);
    const bool wide = width > 320;
    if (mode == 0) {
      const bool prio = s.l2On && (wide ? layer2Paint640(s, w, out, w.prio) : layer2Paint(s, w, out, w.prio));
      spritesPaint(s, w, out, prio ? w.prio : 0, wide);
    }
    else {
      spritesPaint(s, w, out, 0, wide);
      if (s.l2On) {
        if (wide) layer2Paint640(s, w, out, 0);
        else layer2Paint(s, w, out, 0);
      }
    }
  }
  // SUL, all 320 pixels: the ULA (with the tilemap), Layer 2 under it but over it where it has
  // priority, then the sprites over them but under the Layer 2 pixels with priority
  else if (mode == 2 && !l2wide && (ulaOff || !zxNextUlaHires(s)) && !(tmOn && s.tilemap.wide())) {
    const uint32_t fbo = ZX_NEXT_OUT(ZxSpectrumNextReg::rgb9of(s.fallback));
    const bool opaque = ulaTilesMark(s, w, out);
    if (opaque) {
      // Layer 2 shows only where it has priority, and there it is over the sprites too: so the
      // sprites first, then those pixels of Layer 2 over all (the same picture, without the
      // bits of prio and the marks the sprites would make of them)
      spritesPaint(s, w, out, 0, false);
      if (s.l2On) layer2PaintUnder(s, w, out, 0, false);
    }
    else {
      w.l2lo = 320; w.l2hi = 0;
      const bool prio = s.l2On && layer2PaintUnder(s, w, out, w.prio, true);
      // The fallback colour where both are transparent: Layer 2 put it on the pixels it went over
      const uint32_t lo = w.l2lo, hi = w.l2hi;
      for (uint32_t i = 0; i < 320; ++i) {
        if (i == lo && lo <= hi) { i = hi; continue; }
        if (out[i] == ZX_NEXT_OUT_NONE) out[i] = fbo;
      }
      spritesPaint(s, w, out, prio ? w.prio : 0, false);
    }
  }
  // LUS, USL and ULS, all 320 pixels (renderUpper)
  else if (mode >= 3 && mode <= 5 && !l2wide && (ulaOff || !zxNextUlaHires(s)) && !(tmOn && s.tilemap.wide())) {
    renderUpper(s, w, out);
  }
  else width = renderMixed(s, w, out);
  return width;
}

#endif

#if ZX_NEXT_OUT_RGB565 || ZX_NEXT_OUT_PAD
// render with the pad (ZX_NEXT_OUT_PAD): the line is made at its place in out, for the width it
// will most likely have (640 when a layer is in a mode of 640); when it has the other width it is
// moved. Then the pixels at the edges are copied into the pad.
uint32_t ZX_NEXT_RAM_A(ZxNext::render)(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out) const {
  constexpr uint32_t P = ZX_NEXT_OUT_PAD;
  if (!P) return renderLine(s, w, out);
  const bool wide = (!(s.nr68 & 0x80) && zxNextUlaHires(s)) || (s.l2On && ((s.l2Control >> 4) & 3) >= 2) || (s.tilemap.on() && s.tilemap.wide());
  const uint32_t p0 = wide ? 2 * P : P;
  const uint32_t n = renderLine(s, w, out + p0);
  const uint32_t p = n > 320 ? 2 * P : P;
  uint16_t* o = out + p;
  if (p != p0) memmove(o, out + p0, n * sizeof(uint16_t));
  const uint16_t a = o[0], b = o[n - 1];
  for (uint32_t i = 0; i < p; ++i) { out[i] = a; o[n + i] = b; }
  return n + 2 * p;
}
#endif
