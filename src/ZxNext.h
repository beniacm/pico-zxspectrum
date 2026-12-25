// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

#include "ZxNextConfig.h"
#if ZX_SPECTRUM_NEXT

#include <stdint.h>
#include "ZxSpectrumNextReg.h"
#include "ZxSpectrumMmu.h"
#include "ZxNextSprites.h"
#include "ZxNextTilemap.h"

// The video of the ZX Spectrum Next that the Jam tier has more than ZxSpectrumNextReg.h, and the
// line function that mixes all layers (see line below). The registers here:
//   0x15        the sprite bits (the rest is in ZxSpectrumNextReg)
//   0x19        the sprite clip window, 0x1B the tilemap clip window, 0x1C bits 1 and 3
//   0x34-0x39, 0x75-0x79, 0x4B: sprites (ZxNextSprites.h)
//   0x4C, 0x6B, 0x6C, 0x6E, 0x6F, 0x2F, 0x30, 0x31: the tilemap (ZxNextTilemap.h)
//   0x68        bit 7 (ULA off), bits 5-6 (blend), bit 0 (stencil); bits 2-3 are in ZxSpectrumNextReg
//   0x70        the Layer 2 sizes 320x256 and 640x256 (the register itself is in ZxSpectrumNextReg)
// The ULA palette, Layer 2, the ULA modes, scroll and clip are read from ZxSpectrumNextReg and
// ZxSpectrumUlaPlus, the memory from ZxSpectrumMmu.

// The picture of the Next is 320x256: the 256x192 paper from (32, 32), the border around it.
#define ZX_NEXT_LINE_WIDTH 320
#define ZX_NEXT_LINE_WIDTH_HIRES 640
#define ZX_NEXT_LINES 256

// What the picture of one line needs of the registers, taken when the raster reaches the line
// (ZxNext::capture, on the core that runs the Z80), so that the line can be drawn later and on
// another core (ZxNext::render). The memory, the palettes, the sprite patterns and attributes are
// read when the line is drawn; the bytes of the ULA too, unless captureUla copied them. See
// README-core.txt, "Two cores".
struct ZxNextLineState {
  uint32_t y;
  uint32_t video, nextVideo, ulaScroll, ulaClip, l2Scroll, l2Clip;
  const uint16_t* ulaPal;     // The palettes as register 0x43 shows them
  const uint16_t* l2Pal;
  const uint16_t* sprPal;     // (RGB565 with ZX_NEXT_OUT_RGB565)
  const uint16_t* tilePal;
  uint32_t l2Version;         // Changes with the Layer 2 palettes (ZxSpectrumNextReg::l2Version)
  uint32_t ulaVersion;        // and with the ULA palettes
  uint32_t otherVersion;      // and with the sprite and tilemap palettes
  uint16_t lineClocks;        // For the time of the sprites
  uint8_t l2Control, l2Bank, transparent, fallback, priorities, nr68, portMem, border;
  bool l2On, flash;
  bool sprOn;                 // Sprites on (register 0x15 bit 0); then sprList is held until done
  uint8_t sprControl, sprTransparent, sprList;
  uint8_t sprClip[4];
  const uint8_t* ulaCopy;     // The bytes of the ULA screen on the line (captureUla), 0: from the memory
  ZxNextTilemap tilemap;      // The registers of the tilemap
};

// The buffers of one line, for one core that draws lines (ZxNext::render), about 13.5K: one for
// each core, in RAM. The sprite buffer must be all 0 when it is first used (render leaves it so).
struct ZxNextScratch {
  uint16_t ula[ZX_NEXT_LINE_WIDTH_HIRES];
  uint16_t l2[ZX_NEXT_LINE_WIDTH_HIRES];
  uint16_t spr[ZX_NEXT_LINE_WIDTH];       // The marks of the sprites (ZxNextSprites::paint), 0 between lines
  uint16_t tm[ZX_NEXT_LINE_WIDTH_HIRES];
  alignas(4) uint16_t um[ZX_NEXT_LINE_WIDTH_HIRES];  // The ULA and the tilemap together (mixer), or
                                         // the pairs of ZxNext::layer2Pairs
  alignas(4) uint16_t tmp[512];          // One line of the ULA screen, before the scroll; then for the
                                         // mixer the colours of the sprites
  uint32_t prio[ZX_NEXT_LINE_WIDTH_HIRES / 32]; // Pixels of Layer 2 with priority (painted lines)
  // The Layer 2 palette as the line buffer has it (TRANSPARENT, or the colour with PRIORITY),
  // made again when the palette, its version or the transparent colour is not the one of the line
  ZxNextL2Tab l2tab[256];
  const uint16_t* l2tabPal;
  uint32_t l2tabVersion;
  uint32_t l2tabTr;           // 0x10000 + the palette offset << 8 + the transparent colour; 0: no table
  bool l2tabPrio;             // A colour has priority
  uint32_t l2trWord;          // 4 bytes of a transparent index (see layer2Table)
  bool l2trOk;
  uint32_t l2tabGen;          // One more each time the table is made
  uint32_t l2pairGen;         // The l2tabGen of the pairs in um, 0 for none
  // The ink (low half) and paper (high half) of each attribute, as the line has them. An entry
  // is good when its ulaGen is ulatabGen; another key makes a new generation.
  uint32_t ulatab[256];
  uint16_t ulaGen[256];
  uint16_t ulatabGen;
  const uint16_t* ulatabPal;
  uint32_t ulatabVersion;
  uint32_t ulatabKey;
  bool ulaOpaque;             // Set by ulaLine: its line has no transparent pixel (see there)
  uint16_t l2lo, l2hi;        // Set by layer2PaintUnder (fill): the pixels it went over
  // The tilemap palette made ready (see ZxNextTilemap::line), with its key
  uint16_t tmtab[512];
#if ZX_NEXT_OUT_RGB565
  uint16_t tmtabOut[512];     // The same in the out form: the colours, ZX_NEXT_OUT_NONE where transparent
#endif
  const uint16_t* tmtabPal;
  uint32_t tmtabVersion;
  uint32_t tmtabTr;           // 0x100 + the transparent index; 0 for no table
  ZxNextScratch() : l2tabPal(0), l2tabVersion(0), l2tabTr(0), l2tabPrio(false), l2trWord(0), l2trOk(false), l2tabGen(1), l2pairGen(0),
    ulatabGen(1), ulatabPal(0), ulatabVersion(0), ulatabKey(0), tmtabPal(0), tmtabVersion(0), tmtabTr(0) {
    for (uint32_t i = 0; i < ZX_NEXT_LINE_WIDTH; ++i) spr[i] = 0;
    for (uint32_t i = 0; i < 256; ++i) ulaGen[i] = 0;
  }
};

class ZxNext {
public:
  ZxNextSprites sprites;
  ZxNextTilemap tilemap;

private:
  ZxSpectrumNextReg* _nr;
  ZxSpectrumMmu* _mmu;
  const uint8_t* _portMem;   // Port 0x7FFD of ZxSpectrum, bit 3 the screen of bank 7
  uint8_t _nr68;             // Register 0x68 bits 7, 6, 5 and 0
  uint32_t _frame;           // Frames since reset, for FLASH
  // The Layer 2 banks shown (register 0x12 at the frames): the one now and the one before it, for
  // a game that flips two buffers (see pagesShownAll). 0xFF: none.
  uint8_t _l2Now, _l2Before;
  uint32_t _l2Flip;          // The frame of the last change between them
  uint32_t _lineClocks;      // Clocks of 28 MHz in a line, for the time of the sprites
  uint8_t _border[ZX_NEXT_LINES]; // The border colour of each line of the picture

  // For line(): one line drawn at once, on this core
  ZxNextLineState _state;
  ZxNextScratch _scratch;

  // Each layer makes its line in a buffer: bits 0-8 the colour RRRGGGBBB and the flags below.
  // Each gives the pixels it has made: 320 or 640, 0 for none.
  // form ULA_FINAL: buf gets the colours of the picture (the fallback colour where the ULA is
  // transparent) and no flags, for a line where the ULA is at the bottom. ULA_MARK: the colours
  // without flags, and TRANSPARENT alone where the ULA is transparent. w.ulaOpaque: true when
  // the line is known to have no transparent pixel (not for ULA_FINAL).
  // ULA_DOUBLE (with one of them): a line of 320 pixels is given as 640, each pixel twice.
public:
  static const uint32_t ULA_FLAGS = 0, ULA_FINAL = 1, ULA_MARK = 2, ULA_DOUBLE = 4;
private:
  uint32_t ulaLine(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* buf, uint32_t form = ULA_FLAGS) const;
  uint32_t layer2Line(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* buf) const;
  uint32_t tilemapLine(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* buf) const;
  static const uint16_t* tileTable(const ZxNextLineState& s, ZxNextScratch& w);
  static const uint32_t* layer2Pairs(ZxNextScratch& w, const ZxNextL2Tab* tab);
  void mix(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out, uint32_t width, uint32_t uw, uint32_t lw, bool spr, uint32_t tw) const;
  // Painted lines: each layer straight into the line, from the bottom one up
  bool layer2Paint(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out, uint32_t* prio) const;
  bool ulaTilesMark(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out) const;
  // Parts of render for the rare cases (in flash, see ZX_NEXT_RAM_LEVEL)
  void renderUlaTiles(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out, uint32_t width, uint32_t tw) const;
  void renderUpper(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out) const;
  uint32_t renderMixed(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out) const;
  void tilemapOver(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out, bool belowToo) const;
  bool layer2PaintUnder(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out, uint32_t* prio, bool fill) const;
  template<uint32_t UNDER> bool layer2PaintT(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out, uint32_t* prio) const;
  bool layer2Paint640(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out, uint32_t* prio) const;
  static const ZxNextL2Tab* layer2Table(const ZxNextLineState& s, ZxNextScratch& w);
  void spritesPaint(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out, const uint32_t* prio, bool wide, bool keep = false) const;
  // The sprites of the line in w.spr, inside their clip window; x1 to x2 the part to look at

public:
  // Flags of the colours in the buffers of the layers
  static const uint16_t TRANSPARENT = 0x200;
  static const uint16_t BORDER = 0x400;   // A pixel of the border (ULA)
  static const uint16_t PRIORITY = 0x800; // A colour of Layer 2 with priority
  static const uint16_t BELOW = 0x1000;   // A tile under the ULA

  ZxNext() : _nr(0), _mmu(0), _portMem(0), _nr68(0), _frame(0), _l2Now(0xFF), _l2Before(0xFF), _l2Flip(0), _lineClocks(1792) {
    for (uint32_t i = 0; i < ZX_NEXT_LINES; ++i) _border[i] = 7;
  }

  void init(ZxSpectrumNextReg* nr, ZxSpectrumMmu* mmu, const uint8_t* portMem) {
    _nr = nr;
    _mmu = mmu;
    _portMem = portMem;
  }

  void reset() {
    sprites.reset();
    tilemap.reset();
    _nr68 = 0;
    _frame = 0;
    _l2Now = _l2Before = 0xFF;
    _l2Flip = 0;
  }

  // A write to a register that is here: gives true when the register is only here, false when
  // ZxSpectrumNextReg has it (too).
  bool writeReg(uint32_t reg, uint8_t v) {
    switch (reg) {
      case 0x15: sprites.writeControl(v); return false;
      case 0x19: sprites.writeClip(v); return true;
      case 0x1B: tilemap.writeClip(v); return true;
      case 0x1C:
        if (v & 0x02) sprites.resetClipIndex();
        if (v & 0x08) tilemap.resetClipIndex();
        return false;
      case 0x34: sprites.writeNumber(v); return true;
      case 0x35: case 0x36: case 0x37: case 0x38: case 0x39:
        sprites.writeAttr(reg - 0x35, v, false); return true;
      case 0x75: case 0x76: case 0x77: case 0x78: case 0x79:
        sprites.writeAttr(reg - 0x75, v, true); return true;
      case 0x4B: sprites.writeTransparent(v); return true;
      case 0x68: _nr68 = v & 0xE1; return false;
      case 0x2F: case 0x30: case 0x31: case 0x4C: case 0x6B: case 0x6C: case 0x6E: case 0x6F:
        tilemap.writeReg(reg, v); return true;
      default: return false;
    }
  }

  // A read of a register that is here, -1 when it is not here
  int32_t readReg(uint32_t reg) {
    switch (reg) {
      case 0x15: return -1; // ZxSpectrumNextReg adds the sprite bits, see sprites.control()
      case 0x19: return sprites.readClip();
      case 0x1B: return tilemap.readClip();
      case 0x34: return sprites.readNumber();
      case 0x35: case 0x36: case 0x37: case 0x38: case 0x39: return sprites.readAttr(reg - 0x35);
      case 0x4B: return sprites.transparent();
      case 0x2F: case 0x30: case 0x31: case 0x4C: case 0x6B: case 0x6C: case 0x6E: case 0x6F:
        return tilemap.readReg(reg);
      default: return -1;
    }
  }
  uint8_t nr68() { return _nr68; }
  uint8_t clipIndexBits() { return (tilemap.clipIndex() << 6) | (sprites.clipIndex() << 2); }

  // The machine calls these as the raster goes
  void lineClocks(uint32_t clocks) { _lineClocks = clocks; }
  uint8_t border(uint32_t y) { return _border[y < ZX_NEXT_LINES ? y : ZX_NEXT_LINES - 1]; }
  void border(uint32_t y, uint8_t colour) { if (y < ZX_NEXT_LINES) _border[y] = colour; }
  void frame() {
    ++_frame;
    if (_nr && _nr->l2On()) {
      const uint8_t b = _nr->l2Bank();
      if (b != _l2Now) {
        _l2Before = _l2Now;
        _l2Now = b;
        _l2Flip = _frame;
      }
    }
  }
  uint32_t frameCount() { return _frame; }

  // The line function: fills out with line y (0 to 255) of the 320x256 picture of the Next, each
  // pixel a colour RRRGGGBBB (bits 8-6 red, 5-3 green, 2-0 blue), or RGB565 with
  // ZX_NEXT_OUT_RGB565. out must have room for ZX_NEXT_OUT_MAX (640 without ZX_NEXT_OUT_PAD).
  // Gives the number of pixels: 320, or 640 when a layer is in a mode with 640 pixels a line
  // (Timex hi-res, Layer 2 at 640x256, the tilemap with 80 columns): then every pixel of the
  // other layers is there twice. With ZX_NEXT_OUT_PAD n: 320 + 2n or 640 + 4n. The picture is as
  // the registers and the memory are when it is called; to have the raster effects of a game call
  // it for each line as the raster reaches it (see ZxSpectrum::lineHandler).
  uint32_t line(uint32_t y, uint16_t* out) {
    capture(y, _state);
    const uint32_t w = render(_state, _scratch, out);
    done(_state);
    return w;
  }

  // The same in two parts (see README-core.txt, "Two cores"):
  // capture: on the core that runs the Z80, when the raster reaches line y (in the line handler):
  //   the registers of the line into s. Cheap (about 100 instructions); when the sprite attributes
  //   changed it also makes the list of the sprites (once for each change).
  // render: on any core, later: the line from s, the memory and the palettes as they are then.
  //   Two cores can draw two lines at once, each with its own scratch. It changes nothing but w,
  //   out and the collision and time bits of the sprites (port 0x303B).
  // done: after the last render of s, on any core: frees the sprite list of s. Every captured
  //   state needs one call, or capture waits for ever when the sprites change three times.
  void capture(uint32_t y, ZxNextLineState& s);
  // captureUla: after capture, on the same core: the 64 bytes that the ULA shows on the line (32 of
  //   pixels, 32 of attributes, or the two halves of a hi-res line) into copy, which must stay until
  //   the last render of s. A program that changes the screen in step with the raster then gets the
  //   same picture when the line is drawn later. Not for LoRes and lines without paper.
  void captureUla(ZxNextLineState& s, uint32_t* copy) const;
  uint32_t render(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out) const;
#if ZX_NEXT_OUT_RGB565 || ZX_NEXT_OUT_PAD
  // render in RGB333 with no pad (render changes its form, see ZX_NEXT_OUT_RGB565)
  uint32_t renderLine(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out) const;
#endif
  void done(const ZxNextLineState& s) const { if (s.sprOn) sprites.release(s.sprList); }
  // The scratch of line(), for one core that draws with render when line() is not used then
  ZxNextScratch& scratch() { return _scratch; }

  // For the board to time the line function: lines y0 to y0 + n - 1 of the machine as it is now,
  // each captured and drawn with the scratch w into out, timed by clock (a counter that goes up,
  // such as the cycle counter). Gives the totals and the longest line in t. It changes only w,
  // out and the collision bits of the sprites, so it can run between two frames.
  struct Timing {
    uint32_t lines;
    uint32_t captureTotal, captureMax;   // capture (on the board: the core of the Z80)
    uint32_t renderTotal, renderMax;     // render (the core of the picture)
    uint32_t renderMaxY;                 // the line of renderMax
  };
  void timeLines(uint32_t y0, uint32_t n, ZxNextScratch& w, uint16_t* out, uint32_t (*clock)(), Timing& t) {
    t.lines = t.captureTotal = t.captureMax = t.renderTotal = t.renderMax = t.renderMaxY = 0;
    ZxNextLineState s;
    for (uint32_t y = y0; y < y0 + n; ++y) {
      const uint32_t c0 = clock();
      capture(y, s);
      const uint32_t c1 = clock();
      render(s, w, out);
      const uint32_t c2 = clock();
      done(s);
      const uint32_t cc = c1 - c0, rc = c2 - c1;
      t.captureTotal += cc;
      if (cc > t.captureMax) t.captureMax = cc;
      t.renderTotal += rc;
      if (rc > t.renderMax) { t.renderMax = rc; t.renderMaxY = y; }
      ++t.lines;
    }
  }

  // Gives true when a line would be 640 pixels wide now
  bool hires();

  // The pages (8K, see ZxSpectrumMmu) that the line function reads now, for a platform that keeps
  // pages in fast memory: these should be there while they are shown, as every line reads them.
  // Writes up to 16 page numbers to out and gives how many: the ULA screen of bank 5 or 7, Layer 2
  // when it is on (6 pages for 256x192, 10 for 320x256 and 640x256), the tilemap's bank 5 and 7.
  // Ask again when the registers change (once a frame is enough for most games).
  uint32_t pagesShown(uint8_t* out);
  // As pagesShown, and after those the pages of the Layer 2 buffer shown before, when the game
  // has changed the shown bank (register 0x12) in the last 256 frames: a game that flips two
  // buffers (R-Type) shows that one again soon. out needs room for PAGES_SHOWN_ALL; shown gets
  // the number of pages shown now (the first ones), the result all of them.
  static const uint32_t PAGES_SHOWN_ALL = 32;
  uint32_t pagesShownAll(uint8_t* out, uint32_t& shown);
};

#endif
