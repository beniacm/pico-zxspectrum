// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

#include "ZxSpectrumUlaPlus.h"

// The register ports of the ZX Spectrum Next, for a small part of its video:
// the two ULA palettes of 256 colours of 9 bits, LoRes with its Radastan mode, ULANext attributes,
// the scroll and clip window of the ULA and Layer 2 of 256x192 pixels with its two palettes.
// What is here is as the core 3.02.03 of the Next has it, everything else of the Next is not here.
//
// 0x243B selects a register (read/write), 0x253B is its data (read/write). The registers:
//   0x00 (R)   8, the machine id of an emulator
//   0x01 (R)   0x32 and
//   0x0E (R)   0x03, the version of the core this follows
//   0x12 (R/W) The first 16K bank of Layer 2, bits 0 to 6. After a reset 8.
//   0x13 (R/W) The first 16K bank of the shadow Layer 2, which port 0x123B can map in. It is never
//              shown. After a reset 11.
//   0x14 (R/W) The transparent colour as RRRGGGBB. A colour of a ULA or Layer 2 palette that has
//              this as its upper 8 bits is transparent: what is behind it is shown, see below.
//   0x15 (R/W) Bit 7:    LoRes on.
//              Bits 2-4: the order of the layers, see below.
//              The other bits are for sprites and read as 0.
//   0x16 (R/W) Layer 2 scroll X, the low 8 bits, and
//   0x17 (R/W) Layer 2 scroll Y, 0 to 191, in pixels. The picture moves left and up, what goes out
//              on one side comes in on the other.
//   0x18 (R/W) The clip window of Layer 2, in four writes as with 0x1A. After a reset 0, 255, 0, 191.
//   0x1A (R/W) The clip window of the ULA and LoRes, in four writes: X1, X2, Y1 and Y2, in pixels
//              of 256x192. Only the pixels from X1 to X2 and from Y1 to Y2 (both inclusive) are
//              shown, the fallback colour is shown in place of the others. The border is not
//              clipped. A read gives the coordinate that the next write is for, and does not
//              go on to the next one. After a reset: 0, 255, 0, 191.
//   0x1C (R/W) Write: bit 2 makes the next write to 0x1A one for X1, bit 0 the next write to 0x18.
//              Bits 1 and 3 are for the clip windows of the sprites and the tilemap and do nothing.
//              Read: bits 5-4 the coordinate of 0x1A that the next write is for, 0 for X1, and
//              bits 1-0 the one of 0x18. The other bits read as 0.
//   0x26 (R/W) ULA scroll X and
//   0x27 (R/W) ULA scroll Y, in pixels of 256x192: the pixels and the attributes move left and
//              up, what goes out on one side comes in on the other. The border does not move.
//              Hi-res and hi-colour of the Timex modes move too, LoRes has its own scroll.
//   0x32 (R/W) LoRes scroll X and
//   0x33 (R/W) LoRes scroll Y, in halves of its pixels
//   0x40 (R/W) The palette index for 0x41 and 0x44
//   0x41 (R/W) A colour as RRRGGGBB, the lowest blue bit is the OR of the other two.
//              Writing it increments the palette index.
//   0x42 (R/W) The ULANext format, a mask for the ink bits of an attribute: 1, 3, 7, 15, 31, 63 or 127.
//              The ink colour is the palette entry of the ink bits, the paper colour the one of
//              128 + the other bits, the border colour the one of 128 + the border colour.
//              With 255 and anything else the paper is the fallback colour, with 255 the border too.
//   0x43 (R/W) Bit 7:    writing a colour does not increment the palette index
//              Bits 4-6: the palette for 0x41 and 0x44, 000 and 100 the first and the second ULA
//                        palette, 001 and 101 the first and the second Layer 2 palette. The
//                        palettes of the sprites and the tilemap are not here: they read as 0 and
//                        writes to them are lost.
//              Bit 2:    the second Layer 2 palette is shown
//              Bit 1:    the second ULA palette is shown
//              Bit 0:    ULANext on
//              Bit 3 is for the sprites and reads as 0.
//   0x44 (R/W) A colour in two writes, RRRGGGBB and then the lowest blue bit in bit 0, which
//              increments the palette index. Bit 7 of the second write is the priority of a
//              colour of Layer 2: it is in front of the ULA with every order of the layers. Bit 6
//              is kept too and does nothing. A write to 0x41 clears both. A read gives bits 7 and 6
//              and the lowest blue bit.
//   0x4A (R/W) The fallback colour as RRRGGGBB, which is shown where all the layers are transparent
//   0x50 to 0x57 (R/W) MMU0 to MMU7, the memory. They are in ZxSpectrumMmu.h and ZxSpectrum
//              handles them before the registers here, so writing them does not switch the
//              picture to the colours of the Next.
//   0x82 (R/W) The enables of the ports, bits 0 to 7 of the Internal Port Decoding Enables.
//              ZxSpectrum handles it, see ZX_SPECTRUM_PORT_ENABLE_RESET. Only bit 3, port 0x1FFD,
//              does something here. The other bits read back as written, and the ports stay on.
//   0x68 (R/W) Bit 3: the ULAplus palette is on, the same as the mode group of ULAplus.
//              Bit 2: the ULA moves half a pixel more to the left (one pixel of hi-res), after
//                     the scroll of 0x26.
//              The other bits read as 0: disabling the ULA, blending, stencil mode and the
//              extended keys are not here.
//   0x69 (R/W) Bit 7:    Layer 2 on, the same as bit 1 of port 0x123B
//              Bit 6:    bit 3 of port 0x7FFD, the screen of the 128K, also when the port is locked
//              Bits 0-5: bits 0 to 5 of port 0xFF of the Timex modes
//              ZxSpectrum handles it.
//   0x6A (R/W) Bit 5:    LoRes is Radastan mode
//              Bit 4:    Radastan mode is in the other one of the two screens
//              Bits 0-3: The LoRes palette offset
//   0x70 (R/W) Bits 4-5: the size of Layer 2, only 00 for 256x192 is here. With another size
//                        Layer 2 is not shown.
//              Bits 0-3: the palette offset of Layer 2, added to the high nibble of a pixel
//   0x71 (R/W) Bit 0: bit 8 of Layer 2 scroll X. It does nothing at 256 pixels, as on the Next.
//   All other registers read as 0 and writes to them do nothing.
//
// After a reset the transparent colour and the fallback colour are 0xE3, the ULANext format is 7,
// the selected register is 0x24, the banks of Layer 2 are 8 and 11, the clip windows are the
// whole picture and everything else is 0. Both ULA palettes have the 16 colours that the firmware
// of the Next sets, 16 times each. Both Layer 2 palettes have colour n as RRRGGGBB n, with no
// priority. The Next itself keeps its palettes over a reset.
//
// Without ULANext and ULAplus the inks are the palette entries 0 to 7, the bright inks 8 to 15,
// the papers and the border 16 to 23 and the bright papers 24 to 31.
// The ULAplus palette is the entries 192 to 255 of the ULA palette that is selected for writing.
//
// LoRes is 128x96 pixels in place of the pixels and attributes, in RAM page 5:
//   256 colours: a byte for a pixel, the upper 48 lines from 0x4000 and the lower ones from 0x6000.
//                The palette offset is added to the high nibble of the byte.
//   Radastan:    a nibble for a pixel, the left one of two in the high nibble, from 0x4000, or from
//                0x6000 with either bit 0 of port 0xFF or bit 4 of register 0x6A.
//                The palette offset is the high nibble of the palette index,
//                with ULAplus and no ULANext the index is 192 + 16 * (offset & 3) + nibble.
//
// Layer 2 is 256x192 pixels of a byte each, over the 256x192 pixels of the ULA (not over the
// border). It is in three 16K banks from the bank of register 0x12 on: the pixel at x, y is
// byte (y & 63) * 256 + x of bank 0x12 + y / 64. With the scroll x is (x + scroll X) & 255, and
// y is y + scroll Y, less 192 when it is 192 or more. A scroll Y from 129 on can show the lines 192
// to 255, from a fourth bank, as on the Next. The colour is the entry (byte + 16 * offset) & 255
// of the Layer 2 palette that is shown.
//
// The RAM here is the 128K, the banks 0 to 7. A bank from 8 on has no RAM: Layer 2 is
// transparent there. The bank after a reset is 8, so a program must set register 0x12 to a
// bank from 0 to 5 first, for example 0 under CLEAR 32767 in BASIC. Bank 5 has the screen of the
// ULA and bank 2 the BASIC program, as on the Next with these banks.
//
// Port 0x123B (see ZxSpectrumMmu.h) maps Layer 2 into the bottom 16K or 48K for the Z80. Its
// bit 1, or bit 7 of register 0x69, shows Layer 2.
//
// The order of the layers, bits 2-4 of register 0x15, as the Next has it without sprites and the
// tilemap (the sprites are the S of SLU):
//   000, 001, 011  Layer 2 in front of the ULA
//   010, 100, 101  the ULA in front of Layer 2, but for the colours of Layer 2 with priority
//   110            the two added up: red, green and blue on their own, at most 7
//   111            the same, 5 less: a sum of 4 or less is 0, 12 or more is 7
// Where a layer is transparent, or out of its clip window, the one behind it is shown, and where
// all are the fallback colour. With 110 and 111 Layer 2 is added to the ULA where it is not
// transparent, a transparent ULA adds 0. Where Layer 2 is transparent the fallback colour is
// shown, the ULA is not shown on its own then and the border is the fallback colour too. This is
// what the Next does with blending of register 0x68 at 00. The other blend modes of 0x68 bits 5-6
// are not here.
//
// A .z80 snapshot does not keep Layer 2, its registers or port 0x123B. After loading one, Layer 2
// is off and not mapped in, and the other registers here are as they were before. Its banks are
// RAM, so a 128K snapshot has what is in them.
//
// The picture is standard, with the ULAplus palette as it was, until a register that is here is
// written. From then until the next reset the colours are the ones of the Next palette.
//
// With ZX_SPECTRUM_NEXT (the Jam tier, see ZxNextConfig.h) more is here:
//   - the palettes of the sprites (0x43 bits 6-4 010 and 110) and of the tilemap (011 and 111),
//     and bit 3 of 0x43, the sprite palette that is shown. After a reset colour n of them is
//     RRRGGGBB n, as for Layer 2.
//   - writeNextRegAt and readNextRegAt for a register given by its number (for the NEXTREG
//     instruction, which does not change port 0x243B).
//   - no colour handlers are called: the line function of ZxNext.h reads the palettes itself.

#include "ZxNextConfig.h"

#define ZX_SPECTRUM_NEXT_REG_SELECT_PORT 0x243B
#define ZX_SPECTRUM_NEXT_REG_DATA_PORT 0x253B
#define ZX_SPECTRUM_NEXT_REG_MMU0 0x50 // The first of the eight registers of the memory
#define ZX_SPECTRUM_NEXT_REG_PORT_ENABLE 0x82 // The enables of the ports, which ZxSpectrum has
#define ZX_SPECTRUM_NEXT_REG_SPEED 0x07 // The CPU speed, which ZxSpectrum has
#define ZX_SPECTRUM_NEXT_REG_PERIPHERAL3 0x08 // The lock of port 0x7FFD, which ZxSpectrum has
#define ZX_SPECTRUM_NEXT_REG_L2_BANK 0x12 // and 0x13, the banks of Layer 2, which port 0x123B of ZxSpectrum maps in
#define ZX_SPECTRUM_NEXT_REG_DISPLAY1 0x69 // Layer 2 on, port 0x7FFD bit 3 and port 0xFF, which ZxSpectrum has

// More that the renderer needs to know, after the flags of ZxSpectrumUlaPlus.h
#define ZX_SPECTRUM_VIDEO_NEXT         0x0200 // Colours from the ULA palette of the Next
#define ZX_SPECTRUM_VIDEO_ULANEXT      0x0400 // ULANext attributes
#define ZX_SPECTRUM_VIDEO_LORES        0x0800 // LoRes
#define ZX_SPECTRUM_VIDEO_RADASTAN     0x1000 // LoRes is Radastan mode
#define ZX_SPECTRUM_VIDEO_RADASTAN_XOR 0x2000 // Radastan mode is in the other screen
#define ZX_SPECTRUM_VIDEO_LAYERS       0x4000 // The ULA is scrolled or clipped, or there is Layer 2, see layers()

// and what is not a flag
#define ZX_SPECTRUM_NEXT_VIDEO_FORMAT(nextVideo)   ((nextVideo) & 0xff)         // The ULANext format
#define ZX_SPECTRUM_NEXT_VIDEO_SCROLL_X(nextVideo) (((nextVideo) >> 8) & 0xff)  // LoRes scroll
#define ZX_SPECTRUM_NEXT_VIDEO_SCROLL_Y(nextVideo) (((nextVideo) >> 16) & 0xff)
#define ZX_SPECTRUM_NEXT_VIDEO_OFFSET(nextVideo)   (((nextVideo) >> 24) & 0x0f) // LoRes palette offset

// The ULA scroll for the renderer
#define ZX_SPECTRUM_NEXT_ULA_SCROLL_X(ulaScroll) ((ulaScroll) & 0xff)        // Register 0x26
#define ZX_SPECTRUM_NEXT_ULA_SCROLL_Y(ulaScroll) (((ulaScroll) >> 8) & 0xff) // Register 0x27
#define ZX_SPECTRUM_NEXT_ULA_FINE(ulaScroll)     (((ulaScroll) >> 16) & 1)   // Register 0x68 bit 2
// and the ULA clip window, the four coordinates of register 0x1A
#define ZX_SPECTRUM_NEXT_CLIP_X1(clip) ((clip) & 0xff)
#define ZX_SPECTRUM_NEXT_CLIP_X2(clip) (((clip) >> 8) & 0xff)
#define ZX_SPECTRUM_NEXT_CLIP_Y1(clip) (((clip) >> 16) & 0xff)
#define ZX_SPECTRUM_NEXT_CLIP_Y2(clip) ((clip) >> 24)
#define ZX_SPECTRUM_NEXT_CLIP_RESET 0xBF00FF00 // X1 0, X2 255, Y1 0, Y2 191

// The index of the fallback colour for the colour handler, after the 256 colours of the palette
#define ZX_SPECTRUM_NEXT_FALLBACK 256
// and the index of the first of the 256 colours of Layer 2 after it
#define ZX_SPECTRUM_NEXT_LAYER2_COLOURS 257

// Port 0x123B, Layer 2
#define ZX_SPECTRUM_LAYER2_PORT 0x123B

// What the renderer needs of the layers in one word, see layerControl
#define ZX_SPECTRUM_NEXT_L2_BANK(c)       ((c) & 0x7f)         // Register 0x12, the first 16K bank of Layer 2
#define ZX_SPECTRUM_NEXT_ULA_PALETTE(c)   (((c) >> 7) & 1)     // The ULA palette that is shown
#define ZX_SPECTRUM_NEXT_L2_OFFSET(c)     (((c) >> 8) & 0x0f)  // Register 0x70 bits 0-3, the palette offset
#define ZX_SPECTRUM_NEXT_PRIORITIES(c)    (((c) >> 12) & 7)    // Register 0x15 bits 2-4, the order of the layers
#define ZX_SPECTRUM_NEXT_L2_ON            0x8000               // Layer 2 is shown
#define ZX_SPECTRUM_NEXT_TRANSPARENT(c)   (((c) >> 16) & 0xff) // Register 0x14
#define ZX_SPECTRUM_NEXT_FALLBACK_RGB(c)  ((c) >> 24)          // Register 0x4A
// The orders of the layers of register 0x15 that are not just one layer in front of the other
#define ZX_SPECTRUM_NEXT_BLEND 6       // Layer 2 and the ULA added up, see ZxSpectrumPrepareScanvideoScanline.cpp
#define ZX_SPECTRUM_NEXT_BLEND_5 7     // and the same minus 5
// The scroll of Layer 2, see l2Scroll
#define ZX_SPECTRUM_NEXT_L2_SCROLL_X(s)   ((s) & 0x1ff)        // Registers 0x16 and 0x71 bit 0
#define ZX_SPECTRUM_NEXT_L2_SCROLL_Y(s)   (((s) >> 16) & 0xff) // Register 0x17
// A colour of a palette: RRRGGGBBB in bits 0-8, and bits 14 and 15 as they were written with
// register 0x44. Bit 15 of a colour of Layer 2 puts it in front of the ULA.
#define ZX_SPECTRUM_NEXT_RGB(c)           ((c) & 0x1ff)
#define ZX_SPECTRUM_NEXT_PRIORITY         0x8000
// What the colour handler gets with a colour of Layer 2 and with one of the ULA, after the RRRGGGBBB
#define ZX_SPECTRUM_NEXT_COLOUR_TRANSPARENT 0x200 // It is the transparent colour
#define ZX_SPECTRUM_NEXT_COLOUR_PRIORITY    0x400 // It is in front of the ULA (only Layer 2)

// Called to convert a colour that is shown to the pixel format of the renderer, rgb is RRRGGGBBB
typedef void (*zx_spectrum_next_colour_t)(uint32_t index, uint32_t rgb);

class ZxSpectrumNextReg : public ZxSpectrumUlaPlus {

  uint8_t _select;         // Port 0x243B
  uint8_t _transparent;    // Register 0x14
  uint8_t _fallback;       // Register 0x4A
  uint8_t _paletteIndex;   // Register 0x40
  uint8_t _paletteControl; // Register 0x43 without ULANext on, which is in _video
  uint8_t _paletteFirst;   // The first write of the two to register 0x44
  bool _paletteSecond;     // The next write to register 0x44 is the second one
  volatile uint32_t _nextVideo; // Read by the renderer on the other core
  volatile uint32_t _ulaScroll; // Read by the renderer too
  volatile uint32_t _ulaClip;   // and this
  uint8_t _ulaClipIndex;        // The coordinate of register 0x1A that the next write is for
  uint8_t _l2ClipIndex;         // and of register 0x18
  uint8_t _priorities;          // Register 0x15 bits 2-4
  uint8_t _l2Bank;              // Register 0x12
  uint8_t _l2Shadow;            // Register 0x13
  uint8_t _l2Control;           // Register 0x70
  bool _l2On;                   // Port 0x123B bit 1, register 0x69 bit 7
  volatile uint32_t _layerControl; // For the renderer too, see ZX_SPECTRUM_NEXT_L2_BANK
  volatile uint32_t _l2Scroll;  // and this
  volatile uint32_t _l2Clip;    // and this
  uint16_t _ula[2][256];        // The first and the second ULA palette
  uint16_t _layer2[2][256];     // The first and the second Layer 2 palette
#if ZX_SPECTRUM_NEXT
  uint16_t _sprite[2][256];     // The first and the second sprite palette
  uint16_t _tile[2][256];       // The first and the second tilemap palette
#if ZX_NEXT_OUT_RGB565
  uint16_t _sprite565[2][256];  // The sprite palettes as RGB565 (see ZX_NEXT_OUT_RGB565)
#endif
  volatile uint32_t _l2Version; // One more after each change of a Layer 2 palette (for a renderer's table)
  volatile uint32_t _ulaVersion; // and of a ULA palette
  volatile uint32_t _otherVersion; // and of a sprite or tilemap palette
#endif
  zx_spectrum_next_colour_t _nextColourHandler;

  // The lowest blue bit of a colour of 8 bits is the OR of the other two
  static inline uint32_t rgb9(uint32_t rgb) {
    return (rgb << 1) | ((rgb | (rgb >> 1)) & 1);
  }

  inline uint32_t shownPalette() { return (_paletteControl >> 1) & 1; }
  inline uint32_t shownL2Palette() { return (_paletteControl >> 2) & 1; }
  inline uint32_t writePalette() { return (_paletteControl >> 6) & 1; }
  // The palettes of the sprites and the tilemap, which are not here, can be selected too
  inline bool ulaPaletteSelected() { return (_paletteControl & 0x30) == 0; }
  inline bool l2PaletteSelected() { return (_paletteControl & 0x30) == 0x10; }
#if ZX_SPECTRUM_NEXT
  // The sprite or tilemap palette that is selected for writing
  inline uint16_t* otherPalette() { return (_paletteControl & 0x10) ? _tile[writePalette()] : _sprite[writePalette()]; }
#endif

  // The transparent colour of the ULA is given as the fallback colour, which is what is behind the
  // ULA when there is no Layer 2. The renderer sees from the flag that it is transparent.
  // What the ports use is always inlined, so that it is in RAM with the function that handles the ports
  inline __attribute__((always_inline)) void show(uint32_t i) {
#if ZX_SPECTRUM_NEXT
    return;
#endif
    const uint32_t rgb = ZX_SPECTRUM_NEXT_RGB(_ula[shownPalette()][i]);
    _nextColourHandler(i, (rgb >> 1) == _transparent ? rgb9(_fallback) | ZX_SPECTRUM_NEXT_COLOUR_TRANSPARENT : rgb);
  }

  // A colour of Layer 2 with its flags. A transparent colour has no priority.
  inline __attribute__((always_inline)) void showL2(uint32_t i) {
#if ZX_SPECTRUM_NEXT
    return;
#endif
    const uint32_t c = _layer2[shownL2Palette()][i];
    const uint32_t rgb = ZX_SPECTRUM_NEXT_RGB(c);
    _nextColourHandler(ZX_SPECTRUM_NEXT_LAYER2_COLOURS + i, rgb |
      ((rgb >> 1) == _transparent ? ZX_SPECTRUM_NEXT_COLOUR_TRANSPARENT : c & ZX_SPECTRUM_NEXT_PRIORITY ? ZX_SPECTRUM_NEXT_COLOUR_PRIORITY : 0));
  }

  // All colours, not inlined as it is long: in RAM with the function that handles the ports
  void __attribute__((noinline)) __not_in_flash_func(showAll)() {
#if ZX_SPECTRUM_NEXT
    return;
#endif
    for (uint32_t i = 0; i < 256; ++i) show(i);
    _nextColourHandler(ZX_SPECTRUM_NEXT_FALLBACK, rgb9(_fallback) | (_fallback == _transparent ? ZX_SPECTRUM_NEXT_COLOUR_TRANSPARENT : 0));
    for (uint32_t i = 0; i < 256; ++i) showL2(i);
  }

  inline __attribute__((always_inline)) void setColour(uint32_t palette, uint32_t i, uint32_t rgb) {
#if ZX_SPECTRUM_NEXT
    // Only a new colour makes the tables of the line function old
    if (_ula[palette][i] != rgb) _ulaVersion = _ulaVersion + 1;
#endif
    _ula[palette][i] = rgb;
    if ((_video & ZX_SPECTRUM_VIDEO_NEXT) && palette == shownPalette()) show(i);
  }

  // A write to register 0x41 or 0x44: rgb is RRRGGGBBB, and bits 14 and 15 for 0x44
  void __attribute__((noinline)) __not_in_flash_func(writeColour)(uint32_t rgb) {
    if (ulaPaletteSelected()) setColour(writePalette(), _paletteIndex, rgb);
    else if (l2PaletteSelected()) {
#if ZX_SPECTRUM_NEXT
      if (_layer2[writePalette()][_paletteIndex] != rgb) _l2Version = _l2Version + 1;
#endif
      _layer2[writePalette()][_paletteIndex] = rgb;
      if ((_video & ZX_SPECTRUM_VIDEO_NEXT) && writePalette() == shownL2Palette()) showL2(_paletteIndex);
    }
#if ZX_SPECTRUM_NEXT
    else {
      if (otherPalette()[_paletteIndex] != rgb) _otherVersion = _otherVersion + 1;
      otherPalette()[_paletteIndex] = rgb;
#if ZX_NEXT_OUT_RGB565
      if (!(_paletteControl & 0x10)) _sprite565[writePalette()][_paletteIndex] = zxNextRgb565(rgb);
#endif
    }
#endif
    if (!(_paletteControl & 0x80)) ++_paletteIndex;
  }

  // and a read of them
  inline uint32_t readColour() {
    if (ulaPaletteSelected()) return _ula[writePalette()][_paletteIndex];
    if (l2PaletteSelected()) return _layer2[writePalette()][_paletteIndex];
#if ZX_SPECTRUM_NEXT
    return otherPalette()[_paletteIndex];
#else
    return 0;
#endif
  }

  // Layer 2 is shown when it is on and is 256x192, the other sizes of register 0x70 are not here
  inline bool l2Shown() { return _l2On && !(_l2Control & 0x30); }

  // The word that the renderer reads for the layers
  inline __attribute__((always_inline)) void updateLayers() {
    _layerControl = _l2Bank | (shownPalette() << 7) | ((_l2Control & 0x0f) << 8) | (_priorities << 12) |
      (l2Shown() ? ZX_SPECTRUM_NEXT_L2_ON : 0) | (_transparent << 16) | ((uint32_t)_fallback << 24);
    layers();
  }

  inline void videoFlag(uint32_t flag, bool on) {
    _video = on ? _video | flag : _video & ~flag;
  }

  inline void setNextVideo(uint32_t shift, uint32_t mask, uint32_t v) {
    _nextVideo = (_nextVideo & ~(mask << shift)) | ((v & mask) << shift);
  }

  // The renderer only does the work for scroll and clip when they move or clip something.
  // Y2 of 191 and more clips nothing, as there are only 192 lines. When Layer 2 is shown, or with
  // the orders of the layers that add them up, it does the work for every line.
  inline void setUlaScroll(uint32_t shift, uint32_t mask, uint32_t v) {
    _ulaScroll = (_ulaScroll & ~(mask << shift)) | ((v & mask) << shift);
    layers();
  }

  inline void layers() {
    const uint32_t clip = _ulaClip;
    videoFlag(ZX_SPECTRUM_VIDEO_LAYERS, _ulaScroll || (clip & 0xffffff) != (ZX_SPECTRUM_NEXT_CLIP_RESET & 0xffffff) ||
      ZX_SPECTRUM_NEXT_CLIP_Y2(clip) < 191 || l2Shown() || _priorities >= ZX_SPECTRUM_NEXT_BLEND);
  }

  // A write to register 0x1A or 0x18
  static inline uint32_t writeClip(uint32_t clip, uint8_t& index, uint32_t v) {
    const uint32_t shift = index << 3;
    index = (index + 1) & 3;
    return (clip & ~(0xff << shift)) | (v << shift);
  }

  inline void writeUlaClip(uint32_t v) {
    _ulaClip = writeClip(_ulaClip, _ulaClipIndex, v);
    layers();
  }

  inline void resetNext() {
    static const uint8_t colours[16] = {
      0x00, 0x02, 0xA0, 0xA2, 0x14, 0x16, 0xB4, 0xB6,
      0x00, 0x03, 0xE0, 0xE7, 0x1C, 0x1F, 0xFC, 0xFF
    };
    _select = 0x24;
    _transparent = 0xE3;
    _fallback = 0xE3;
    _paletteIndex = 0;
    _paletteControl = 0;
    _paletteFirst = 0;
    _paletteSecond = false;
    _nextVideo = 0x07;
    _ulaScroll = 0;
    _ulaClip = ZX_SPECTRUM_NEXT_CLIP_RESET;
    _ulaClipIndex = 0;
    _l2ClipIndex = 0;
    _priorities = 0;
    _l2Bank = 8;
    _l2Shadow = 11;
    _l2Control = 0;
    _l2On = false;
    _l2Scroll = 0;
    _l2Clip = ZX_SPECTRUM_NEXT_CLIP_RESET;
    for (uint32_t i = 0; i < 256; ++i) {
      _ula[0][i] = _ula[1][i] = rgb9(colours[i & 15]);
      _layer2[0][i] = _layer2[1][i] = rgb9(i);
#if ZX_SPECTRUM_NEXT
      _sprite[0][i] = _sprite[1][i] = _tile[0][i] = _tile[1][i] = rgb9(i);
#if ZX_NEXT_OUT_RGB565
      _sprite565[0][i] = _sprite565[1][i] = zxNextRgb565(rgb9(i));
#endif
#endif
    }
#if ZX_SPECTRUM_NEXT
    _l2Version = _l2Version + 1;
    _ulaVersion = _ulaVersion + 1;
    _otherVersion = _otherVersion + 1;
#endif
    updateLayers();
  }

public:
  ZxSpectrumNextReg() :
    _nextColourHandler(0)
  {
#if ZX_SPECTRUM_NEXT
    _l2Version = 0;
    _ulaVersion = 0;
    _otherVersion = 0;
#endif
    resetNext();
  }

  // The register ports are only there if a renderer that can show all this has set this handler
  // and the one of ULAplus. It is not called before a register is written.
  inline void nextColourHandler(zx_spectrum_next_colour_t nextColourHandler) { _nextColourHandler = nextColourHandler; }
  inline bool nextPresent() { return present() && _nextColourHandler != 0; }

  inline void reset() {
    ZxSpectrumUlaPlus::reset();
    resetNext();
  }

  // Something that ZxSpectrum does to the registers here: the first one switches the picture
  // to the colours of the Next
  inline __attribute__((always_inline)) void nextWritten() {
    if (!(_video & ZX_SPECTRUM_VIDEO_NEXT)) {
      showAll();
      _video = _video | ZX_SPECTRUM_VIDEO_NEXT;
    }
  }

  inline void writeSelect(uint8_t v) {
    if (nextPresent()) _select = v;
  }

  inline uint8_t readSelect() {
    return nextPresent() ? _select : 0xFF;
  }

  inline __attribute__((always_inline)) void writeNextReg(uint8_t v) { writeNextRegAt(_select, v); }

  inline __attribute__((always_inline)) void writeNextRegAt(uint32_t reg, uint8_t v) {
    if (!nextPresent()) return;
    // No colour was shown yet if this is the first write
    bool all = !(_video & ZX_SPECTRUM_VIDEO_NEXT);
    switch (reg) {
      case 0x12: _l2Bank = v & 0x7f; break;
      case 0x13: _l2Shadow = v & 0x7f; break;
      case 0x14: _transparent = v; all = true; break;
      case 0x15:
        videoFlag(ZX_SPECTRUM_VIDEO_LORES, v & 0x80);
        _priorities = (v >> 2) & 7;
        break;
      case 0x16: _l2Scroll = (_l2Scroll & ~0xff) | v; break;
      case 0x17: _l2Scroll = (_l2Scroll & ~0xff0000) | (v << 16); break;
      case 0x18: _l2Clip = writeClip(_l2Clip, _l2ClipIndex, v); break;
      case 0x1A: writeUlaClip(v); break;
      case 0x1C:
        if (v & 0x01) _l2ClipIndex = 0;
        if (v & 0x04) _ulaClipIndex = 0;
        break;
      case 0x26: setUlaScroll(0, 0xff, v); break;
      case 0x27: setUlaScroll(8, 0xff, v); break;
      case 0x32: setNextVideo(8, 0xff, v); break;
      case 0x33: setNextVideo(16, 0xff, v); break;
      case 0x40: _paletteIndex = v; _paletteSecond = false; break;
      case 0x41: writeColour(rgb9(v)); _paletteSecond = false; break;
      case 0x42: setNextVideo(0, 0xff, v); break;
      case 0x43:
        if ((v ^ _paletteControl) & 0x06) all = true;
#if ZX_SPECTRUM_NEXT
        _paletteControl = v & 0xFE;
#else
        _paletteControl = v & 0xF6;
#endif
        videoFlag(ZX_SPECTRUM_VIDEO_ULANEXT, v & 0x01);
        _paletteSecond = false;
        break;
      case 0x44:
        if (_paletteSecond) writeColour((_paletteFirst << 1) | (v & 1) | ((v & 0xC0) << 8)); else _paletteFirst = v;
        _paletteSecond = !_paletteSecond;
        break;
      case 0x4A: _fallback = v; all = true; break;
      case 0x68:
        videoFlag(ZX_SPECTRUM_VIDEO_ULAPLUS, v & 0x08);
        setUlaScroll(16, 1, v >> 2);
        break;
      case 0x6A:
        videoFlag(ZX_SPECTRUM_VIDEO_RADASTAN, v & 0x20);
        videoFlag(ZX_SPECTRUM_VIDEO_RADASTAN_XOR, v & 0x10);
        setNextVideo(24, 0x0f, v);
        break;
      case 0x70: _l2Control = v & 0x3f; break;
      case 0x71: _l2Scroll = (_l2Scroll & ~0x100) | ((v & 1) << 8); break;
      default: return;
    }
    if (all) showAll();
    _video = _video | ZX_SPECTRUM_VIDEO_NEXT;
    updateLayers();
  }

  inline __attribute__((always_inline)) uint8_t readNextReg() { return readNextRegAt(_select); }

  inline __attribute__((always_inline)) uint8_t readNextRegAt(uint32_t reg) {
    if (!nextPresent()) return 0xFF;
    const uint32_t video = _video;
    switch (reg) {
      case 0x00: return 0x08;
      case 0x01: return 0x32;
      case 0x0E: return 0x03;
      case 0x12: return _l2Bank;
      case 0x13: return _l2Shadow;
      case 0x14: return _transparent;
      case 0x15: return (video & ZX_SPECTRUM_VIDEO_LORES ? 0x80 : 0) | (_priorities << 2);
      case 0x16: return _l2Scroll;
      case 0x17: return _l2Scroll >> 16;
      case 0x18: return _l2Clip >> (_l2ClipIndex << 3);
      case 0x1A: return _ulaClip >> (_ulaClipIndex << 3);
      case 0x1C: return (_ulaClipIndex << 4) | _l2ClipIndex;
      case 0x26: return ZX_SPECTRUM_NEXT_ULA_SCROLL_X(_ulaScroll);
      case 0x27: return ZX_SPECTRUM_NEXT_ULA_SCROLL_Y(_ulaScroll);
      case 0x32: return ZX_SPECTRUM_NEXT_VIDEO_SCROLL_X(_nextVideo);
      case 0x33: return ZX_SPECTRUM_NEXT_VIDEO_SCROLL_Y(_nextVideo);
      case 0x40: return _paletteIndex;
      case 0x41: return readColour() >> 1;
      case 0x42: return ZX_SPECTRUM_NEXT_VIDEO_FORMAT(_nextVideo);
      case 0x43: return _paletteControl | (video & ZX_SPECTRUM_VIDEO_ULANEXT ? 0x01 : 0);
      case 0x44: { const uint32_t c = readColour(); return ((c >> 8) & 0xC0) | (c & 1); }
      case 0x4A: return _fallback;
      case 0x68: return (video & ZX_SPECTRUM_VIDEO_ULAPLUS ? 0x08 : 0) | (ZX_SPECTRUM_NEXT_ULA_FINE(_ulaScroll) << 2);
      case 0x6A: return
        (video & ZX_SPECTRUM_VIDEO_RADASTAN ? 0x20 : 0) |
        (video & ZX_SPECTRUM_VIDEO_RADASTAN_XOR ? 0x10 : 0) |
        ZX_SPECTRUM_NEXT_VIDEO_OFFSET(_nextVideo);
      case 0x70: return _l2Control;
      case 0x71: return (_l2Scroll >> 8) & 1;
      default: return 0;
    }
  }

  // The ULAplus data port, with its palette in the ULA palette that is selected for writing
  inline __attribute__((always_inline)) void writeData(uint8_t v) {
    ZxSpectrumUlaPlus::writeData(v);
    if (nextPresent() && (_reg >> 6) == 0) {
      // GGGRRRBB to RRRGGGBB
      setColour(writePalette(), 192 + (_reg & 63), rgb9(((v & 0x1C) << 3) | ((v & 0xE0) >> 3) | (v & 0x03)));
    }
  }

  // Once a register was written the palette may have been written through it,
  // and the Next has ULAplus on for all groups but the palette group
  inline __attribute__((always_inline)) uint8_t readData() {
    if (_video & ZX_SPECTRUM_VIDEO_NEXT) {
      if ((_reg >> 6) != 0) return on();
      const uint32_t rgb = _ula[writePalette()][192 + (_reg & 63)];
      return ((rgb << 2) & 0xE0) | ((rgb >> 4) & 0x1C) | ((rgb >> 1) & 0x03);
    }
    return ZxSpectrumUlaPlus::readData();
  }

  // Layer 2 on or off: port 0x123B bit 1 and register 0x69 bit 7, which ZxSpectrum has
  inline void layer2On(bool on) {
    _l2On = on;
    updateLayers();
  }
  inline bool layer2On() { return _l2On; }

  // The 16K bank of Layer 2 that port 0x123B maps in, register 0x12 or with shadow register 0x13
  inline uint32_t layer2Bank(bool shadow) { return shadow ? _l2Shadow : _l2Bank; }

  inline uint32_t nextVideo() { return _nextVideo; }
  inline uint32_t ulaScroll() { return _ulaScroll; }
  inline uint32_t ulaClip() { return _ulaClip; }
  inline uint32_t layerControl() { return _layerControl; }
  inline uint32_t l2Scroll() { return _l2Scroll; }
  inline uint32_t l2Clip() { return _l2Clip; }
  // The two ULA palettes, which the renderer reads for the colours that it adds up
  inline const uint16_t* ulaPalettes() { return _ula[0]; }
  // A colour of one of the two ULA palettes as RRRGGGBBB, with bits 14 and 15 of register 0x44
  inline uint32_t nextColour(uint32_t palette, uint32_t i) { return _ula[palette & 1][i & 255]; }
  // and of one of the two Layer 2 palettes
  inline uint32_t layer2Colour(uint32_t palette, uint32_t i) { return _layer2[palette & 1][i & 255]; }
#if ZX_SPECTRUM_NEXT
  // The palettes that are shown, for the line function
  inline const uint16_t* ulaShown() { return _ula[shownPalette()]; }
  inline const uint16_t* layer2Shown() { return _layer2[shownL2Palette()]; }
#if ZX_SPECTRUM_NEXT
  inline uint32_t l2Version() { return _l2Version; }
  inline uint32_t ulaVersion() { return _ulaVersion; }
  inline uint32_t otherVersion() { return _otherVersion; }
#endif
  inline const uint16_t* spriteShown() { return _sprite[(_paletteControl >> 3) & 1]; }
#if ZX_NEXT_OUT_RGB565
  inline const uint16_t* sprite565Shown() { return _sprite565[(_paletteControl >> 3) & 1]; }
#endif
  inline const uint16_t* tileShown(bool second) { return _tile[second ? 1 : 0]; }
  inline uint8_t transparentColour() { return _transparent; }
  inline uint8_t fallbackColour() { return _fallback; }
  inline uint8_t priorities() { return _priorities; }
  inline uint8_t l2Control() { return _l2Control; }
  inline bool l2On() { return _l2On; }
  inline uint8_t l2Bank() { return _l2Bank; }
  inline uint8_t paletteIndex() { return _paletteIndex; }
  // The colour RRRGGGBB of 8 bits as RRRGGGBBB
  static inline uint32_t rgb9of(uint32_t rgb) { return rgb9(rgb); }
#endif
};
