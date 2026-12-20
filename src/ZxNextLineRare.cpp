// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// The rare parts of the line code of the ZX Spectrum Next (Jam tier only), out of ZxNextLine.cpp
// so that they can stay in flash when the board puts the line files in RAM: the pages that the
// picture reads (once a frame), and the rare paths of the line function: the mixer of each layer
// in its own buffer (blending, 640 pixels in the orders 2 to 5; renderMixed, which calls it, stays
// in ZxNextLine.cpp so that the compiler sees the widths it gives), Layer 2 into a buffer, and
// the ULA with a tilemap of 640. In 255 games those paths did not run (README-speed.txt 8g). The
// same code as before, moved.
#include "ZxNext.h"
#include <string.h>
ZX_NEXT_LINE_OPTIONS   // see ZxNextConfig.h
#if ZX_SPECTRUM_NEXT

uint32_t ZxNext::pagesShown(uint8_t* out) {
  uint32_t n = 0;
  auto add = [&](uint32_t page) {
    for (uint32_t i = 0; i < n; ++i) if (out[i] == page) return;
    if (n < 16 && page < ZX_SPECTRUM_MMU_PAGES) out[n++] = page;
  };
  const uint32_t video = _nr->video();
  if (!(_nr68 & 0x80)) {
    // The ULA: bank 7 with bit 3 of port 0x7FFD, or the bank of the ULAplus mode group
    uint32_t bank = 5;
    if (video & ZX_SPECTRUM_VIDEO_PAGE) bank = (video & ZX_SPECTRUM_VIDEO_PAGE7) ? 7 : 5;
    else if (*_portMem & 8) bank = 7;
    add(bank << 1);
    add((bank << 1) + 1);
  }
  if (_nr->l2On()) {
    const uint32_t first = (uint32_t)_nr->l2Bank() << 1;
    const uint32_t count = ((_nr->l2Control() >> 4) & 3) ? 10 : 6;
    for (uint32_t i = 0; i < count; ++i) add(first + i);
  }
  if (tilemap.on()) {
    add(10);
    add(11);
    add(14);
  }
  return n;
}

uint32_t ZxNext::pagesShownAll(uint8_t* out, uint32_t& shown) {
  uint32_t n = pagesShown(out);
  shown = n;
  if (_l2Before != 0xFF && _frame - _l2Flip < 256 && _nr->l2On()) {
    const uint32_t first = (uint32_t)_l2Before << 1;
    const uint32_t count = ((_nr->l2Control() >> 4) & 3) ? 10 : 6;
    for (uint32_t i = 0; i < count; ++i) {
      const uint32_t page = first + i;
      bool have = false;
      for (uint32_t k = 0; k < n; ++k) if (out[k] == page) have = true;
      if (!have && page < ZX_SPECTRUM_MMU_PAGES && n < PAGES_SHOWN_ALL) out[n++] = page;
    }
  }
  return n;
}

bool ZxNext::hires() {
  const uint32_t video = _nr->video();
  const bool shadow = (*_portMem & 8) && !(video & ZX_SPECTRUM_VIDEO_PAGE);
  if (!(_nr68 & 0x80) && !shadow && (video & ZX_SPECTRUM_VIDEO_HIRES) && !(video & ZX_SPECTRUM_VIDEO_LORES)) return true;
  if (_nr->l2On() && ((_nr->l2Control() >> 4) & 3) == 2) return true;
  if (tilemap.on() && tilemap.wide()) return true;
  return false;
}

uint32_t ZxNext::layer2Line(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* buf) const {
  const uint32_t y = s.y;
  const uint32_t control = s.l2Control;
  const uint32_t size = (control >> 4) & 3;
  const ZxNextL2Tab* tab = layer2Table(s, w);
  const uint32_t firstPage = (uint32_t)s.l2Bank << 1;
  const uint32_t clip = s.l2Clip;
  const uint32_t cx1 = ZX_SPECTRUM_NEXT_CLIP_X1(clip), cx2 = ZX_SPECTRUM_NEXT_CLIP_X2(clip);
  const uint32_t cy1 = ZX_SPECTRUM_NEXT_CLIP_Y1(clip), cy2 = ZX_SPECTRUM_NEXT_CLIP_Y2(clip);
  const uint32_t scroll = s.l2Scroll;
  const uint32_t scrollX = ZX_SPECTRUM_NEXT_L2_SCROLL_X(scroll);
  const uint32_t scrollY = ZX_SPECTRUM_NEXT_L2_SCROLL_Y(scroll);
  // The priority bit of a colour (bit 15) moved to the place of PRIORITY (bit 11)
  static_assert((ZX_SPECTRUM_NEXT_PRIORITY >> 4) == PRIORITY, "PRIORITY");

  if (size == 0) {
    const uint32_t ly = y - 32;
    const uint32_t x2 = cx2 > 255 ? 255 : cx2;
    uint32_t sy = ly + scrollY;
    if (sy >= 192) sy -= 192;
    const uint32_t a = sy << 8; // in the 48K or more from the first bank
    const uint8_t* m = y >= 32 && y < 224 && ly >= cy1 && ly <= cy2 && cx1 <= x2 ? _mmu->page(firstPage + (a >> 13)) : 0;
    if (!m) {
      for (uint32_t i = 0; i < 320; ++i) buf[i] = TRANSPARENT;
      return 320;
    }
    // Transparent outside the 256 pixels and outside the clip window
    for (uint32_t i = 0; i < 32 + cx1; ++i) buf[i] = TRANSPARENT;
    for (uint32_t i = 33 + x2; i < 320; ++i) buf[i] = TRANSPARENT;
    m += a & 0x1fff;
    uint16_t* o = buf + 32;
    for (uint32_t lx = cx1; lx <= x2; ++lx) o[lx] = tab[m[(lx + scrollX) & 255]];
    return 320;
  }

  // 320x256 and 640x256: a column of 256 bytes after the other, the clip X in pixels of 160.
  // The 8K page changes every 32 columns.
  const bool four = size >= 2;
  const uint32_t w2 = four ? 640 : 320;
  for (uint32_t i = 0; i < w2; ++i) buf[i] = TRANSPARENT;
  if (y < cy1 || y > cy2) return w2;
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
      if (four) {
        for (uint32_t k = 0; k < run; ++k) {
          const uint32_t b = p[k << 8];
          buf[(x + k) << 1] = tab[b >> 4];
          buf[((x + k) << 1) | 1] = tab[b & 15];
        }
      }
      else for (uint32_t k = 0; k < run; ++k) buf[x + k] = tab[p[k << 8]];
    }
    x += run;
    sx += run;
    if (sx >= 320) sx -= 320;
  }
  return w2;
}
// The colours of blend modes 6 and 7: Layer 2 and the blend colour added up
static inline uint32_t zxNextAdd(uint32_t l, uint32_t u, bool minus5) {
  uint32_t r = ((l >> 6) & 7) + ((u >> 6) & 7);
  uint32_t g = ((l >> 3) & 7) + ((u >> 3) & 7);
  uint32_t b = (l & 7) + (u & 7);
  if (minus5) {
    r = r <= 4 ? 0 : r >= 12 ? 7 : r - 5;
    g = g <= 4 ? 0 : g >= 12 ? 7 : g - 5;
    b = b <= 4 ? 0 : b >= 12 ? 7 : b - 5;
  }
  else {
    if (r > 7) r = 7;
    if (g > 7) g = 7;
    if (b > 7) b = 7;
  }
  return (r << 6) | (g << 3) | b;
}

// Mixing, as the Next does it. uw, lw, tw: the widths of the lines of the ULA, Layer 2 and the
// tilemap (0 for none), the sprites are 320. width is the width of out.
void ZxNext::mix(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out, uint32_t width, uint32_t uw, uint32_t lw, bool spr, uint32_t tw) const {
  const uint32_t fb = ZxSpectrumNextReg::rgb9of(s.fallback);
  const uint32_t ush = uw < width ? 1 : 0;
  const uint32_t lsh = lw < width ? 1 : 0;
  const uint32_t tsh = tw < width ? 1 : 0;
  const uint32_t ssh = width > 320 ? 1 : 0;
  const uint32_t mode = s.priorities;
  const bool stencil = (s.nr68 & 0x01) && tw;

  // The ULA alone
  if (!lw && !spr && !tw && mode < 6) {
    for (uint32_t i = 0; i < width; ++i) {
      const uint32_t u = w.ula[i >> ush];
      out[i] = ZX_NEXT_OUT((u & TRANSPARENT) ? fb : u & 0x1ff);
    }
    return;
  }
  // The colours of the sprites (w.tmp) are in the out form already: with RGB565 they are marked
  // with SPR, the others are made RGB565 at the end
#if ZX_NEXT_OUT_RGB565
  const uint32_t SPR = 0x10000;
  auto outc = [](uint32_t o) -> uint32_t { return (o & 0x10000) ? (o & 0xffff) : zxNextOut565[o]; };
#else
  const uint32_t SPR = 0;
  auto outc = [](uint32_t o) -> uint32_t { return o; };
#endif

  // The ULA and the tilemap together (ula_final), the border flag only where the tilemap is
  // transparent
  const uint16_t* um = w.ula;
  uint32_t umsh = ush;
  if (tw && mode < 6) {
    w.l2pairGen = 0;   // w.um is not the pairs of layer2Pairs any more
    for (uint32_t i = 0; i < width; ++i) {
      const uint32_t u = w.ula[i >> ush];
      const uint32_t t = w.tm[i >> tsh];
      const bool ut = u & TRANSPARENT, tt = t & TRANSPARENT;
      if (stencil) w.um[i] = (ut || tt) ? TRANSPARENT : (u & t & 0x1ff);
      else if (ut && tt) w.um[i] = TRANSPARENT;
      else if (!tt && (!(t & BELOW) || ut)) w.um[i] = t & 0x1ff;
      else w.um[i] = u & (tt ? 0x1ff | BORDER : 0x1ff);
    }
    um = w.um;
    umsh = 0;
  }

// The loop of a mode. The first form is the common case: all lines 320 pixels and Layer 2 and the
// sprites both there, so the compiler can make a tight loop of it.
#define ZX_NEXT_MIX_PIXEL(U, L, SP, SC, BODY) { \
    const uint32_t u = U; \
    const uint32_t l = L; \
    const uint32_t sp = SP; \
    const bool st = (sp & 0x300) != 0x100; \
    const uint32_t sc = st ? 0 : (SC) | SPR; \
    const bool ut = u & TRANSPARENT, lt = l & TRANSPARENT; \
    const bool lp = !lt && (l & PRIORITY); \
    const bool ub = (u & BORDER) && !st; (void)ub; \
    uint32_t o = fb; \
    BODY \
    out[i] = outc(o); \
  }
#define ZX_NEXT_MIX_LOOP(BODY) \
  if (fast) { \
    for (uint32_t i = 0; i < 320; ++i) ZX_NEXT_MIX_PIXEL(um[i], w.l2[i], w.spr[i], w.tmp[i], BODY) \
  } \
  else { \
    for (uint32_t i = 0; i < width; ++i) \
      ZX_NEXT_MIX_PIXEL(um[i >> umsh], lw ? w.l2[i >> lsh] : TRANSPARENT, spr ? w.spr[i >> ssh] : 0, w.tmp[i >> ssh], BODY) \
  }
  const bool fast = width == 320 && umsh == 0 && lw == 320 && spr;

  switch (mode) {
    case 0: // SLU
      ZX_NEXT_MIX_LOOP(
        if (lp) o = l & 0x1ff;
        else if (!st) o = sc;
        else if (!lt) o = l & 0x1ff;
        else if (!ut) o = u & 0x1ff;
      )
      break;
    case 1: // LSU
      ZX_NEXT_MIX_LOOP(
        (void)lp; (void)ub;
        if (!lt) o = l & 0x1ff;
        else if (!st) o = sc;
        else if (!ut) o = u & 0x1ff;
      )
      break;
    case 2: // SUL
      ZX_NEXT_MIX_LOOP(
        (void)ub;
        if (lp) o = l & 0x1ff;
        else if (!st) o = sc;
        else if (!ut) o = u & 0x1ff;
        else if (!lt) o = l & 0x1ff;
      )
      break;
    case 3: // LUS
      ZX_NEXT_MIX_LOOP(
        (void)lp;
        if (!lt) o = l & 0x1ff;
        else if (!ut && !ub) o = u & 0x1ff;
        else if (!st) o = sc;
      )
      break;
    case 4: // USL
      ZX_NEXT_MIX_LOOP(
        if (lp) o = l & 0x1ff;
        else if (!ut && !ub) o = u & 0x1ff;
        else if (!st) o = sc;
        else if (!lt) o = l & 0x1ff;
      )
      break;
    case 5: // ULS
      ZX_NEXT_MIX_LOOP(
        if (lp) o = l & 0x1ff;
        else if (!ut && !ub) o = u & 0x1ff;
        else if (!lt) o = l & 0x1ff;
        else if (!st) o = sc;
      )
      break;
    default: { // 6 and 7: blending, see register 0x68 bits 6-5
      const bool minus5 = mode == 7;
      const uint32_t blend = (s.nr68 >> 5) & 3;
      for (uint32_t i = 0; i < width; ++i) {
        const uint32_t u = w.ula[i >> ush];
        const uint32_t t = tw ? w.tm[i >> tsh] : TRANSPARENT;
        const uint32_t l = lw ? w.l2[i >> lsh] : TRANSPARENT;
        const uint32_t sp = spr ? w.spr[i >> ssh] : 0;
        const bool st = (sp & 0x300) != 0x100;
        const bool ut = u & TRANSPARENT, tt = t & TRANSPARENT, lt = l & TRANSPARENT;
        const bool below = t & BELOW;
        // ula_final
        bool ft; uint32_t f;
        if (stencil) { ft = ut || tt; f = ft ? 0 : u & t & 0x1ff; }
        else { ft = ut && tt; f = (!tt && (!below || ut)) ? t & 0x1ff : ut ? 0 : u & 0x1ff; }
        // The blend colour and the layers above and below the sprites
        uint32_t mrgb; bool mt;
        bool topT, botT; uint32_t top, bot;
        switch (blend) {
          case 0:
            mrgb = ut ? 0 : u & 0x1ff; mt = ut;
            topT = tt || below; top = t & 0x1ff;
            botT = tt || !below; bot = t & 0x1ff;
            break;
          case 2:
            mrgb = ft ? 0 : f; mt = ft;
            topT = true; top = 0; botT = true; bot = 0;
            break;
          case 3:
            mrgb = tt ? 0 : t & 0x1ff; mt = tt;
            topT = ut || !below; top = u & 0x1ff;
            botT = ut || below; bot = u & 0x1ff;
            break;
          default:
            mrgb = 0; mt = true;
            if (below) { topT = ut; top = u & 0x1ff; botT = tt; bot = t & 0x1ff; }
            else { topT = tt; top = t & 0x1ff; botT = ut; bot = u & 0x1ff; }
            break;
        }
        const uint32_t lr = lt ? 0 : l & 0x1ff;
        const uint32_t sum = zxNextAdd(lr, mrgb, minus5 && !mt);
        uint32_t o = fb;
        if (!lt && (l & PRIORITY)) o = sum;
        else if (!topT) o = top;
        else if (!st) o = w.tmp[i >> ssh] | SPR;
        else if (!botT) o = bot;
        else if (!lt) o = sum;
        out[i] = outc(o);
      }
      break;
    }
  }
#undef ZX_NEXT_MIX_LOOP
#undef ZX_NEXT_MIX_PIXEL
}

// The ULA and the tilemap together for the orders SLU and LSU (ula_final), one of them 640 wide
// (rare)
void ZxNext::renderUlaTiles(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out, uint32_t width, uint32_t tw) const {
  const uint32_t fbo = ZX_NEXT_OUT(ZxSpectrumNextReg::rgb9of(s.fallback));
  uint32_t uw = 320;
  if (s.nr68 & 0x80) for (uint32_t i = 0; i < 320; ++i) w.ula[i] = TRANSPARENT;
  else uw = ulaLine(s, w, w.ula);
  const uint32_t ush = uw < width ? 1 : 0;
  const uint32_t tsh = tw < width ? 1 : 0;
  if (s.nr68 & 0x01) {
    for (uint32_t i = 0; i < width; ++i) {
      const uint32_t u = w.ula[i >> ush], t = w.tm[i >> tsh];
      out[i] = ((u | t) & TRANSPARENT) ? fbo : ZX_NEXT_OUT(u & t & 0x1ff);
    }
  }
  else {
    for (uint32_t i = 0; i < width; ++i) {
      const uint32_t u = w.ula[i >> ush], t = w.tm[i >> tsh];
      const bool ut = u & TRANSPARENT, tt = t & TRANSPARENT;
      out[i] = !tt && (!(t & BELOW) || ut) ? ZX_NEXT_OUT(t & 0x1ff) : ut ? fbo : ZX_NEXT_OUT(u & 0x1ff);
    }
  }
}

#endif
