// SPDX-License-Identifier: MIT
// Copyright (c) 2026 fruit-bat
#pragma once

#include <pico/stdlib.h>

// ULAplus 64 colour palette, with the screen modes of the Timex SCLD
// See https://sinclair.wiki.zxnet.co.uk/wiki/ULAplus
//
// 0xBF3B is the register port (write only)
//   Bits 6-7: 00 palette group, bits 0-5 select one of the 64 palette entries
//             01 mode group, bits 0-5 select the screen mode as long as port 0xFF was not written
//                Bits 0-2: 000 standard, 001 second screen, 010 hi-colour, 110 hi-res (RAM page 5)
//                          100 standard, 101 second screen, 011 hi-colour, 111 hi-res (RAM page 7)
//                Bits 3-5: the ink colour of hi-res
// 0xFF3B is the data port (read/write)
//   Palette group: the colour of the selected entry as GGGRRRBB
//   Mode group:    bit 0 is ULAplus palette on (1) / off (0)
// 0xFF is the Timex screen mode port (only the low 8 bits of the address are decoded)
//   Bit 0:    the pixels are from the second screen
//   Bit 1:    the second byte of a character is from the pixels of the second screen,
//             not from the attributes of the screen the pixels are from
//   Bit 2:    hi-res, the second byte is 8 more pixels and not an attribute
//   Bits 3-5: the ink colour of hi-res, the paper and the border are 7 - ink, all bright
//   So 000 is the standard screen, 001 the second screen, 010 hi-colour and 110 hi-res.
//   Reads as 0xFF until it is written, as a Spectrum without it does here
//
// The palette is 4 CLUTs of 8 ink colours followed by 8 paper colours.
// An attribute selects its CLUT with FLASH * 2 + BRIGHT, so nothing flashes.
// The border is the paper colour of the first CLUT.
// Hi-res has both its colours from the paper colours of the second CLUT (BRIGHT 1), as the
// ZX Spectrum Next has it: ink i is entry 24 + i, the paper and the border are entry 31 - i.
//
// The second screen is 0x2000 above the first one, in the same RAM page.
// The modes of port 0xFF are for RAM page 5. When bit 3 of port 0x7FFD selects the screen of
// RAM page 7 the picture is the standard screen of RAM page 7, as the Next has it. The modes
// of the mode group of ULAplus have their own RAM page and are not changed by port 0x7FFD.
// Hi-colour takes the pixels from the first screen and has an attribute for every 8x1 pixels,
// which are in the second screen and laid out like the pixels.
// Hi-res is 512 pixels wide, a byte of the first screen is followed by the one of the second screen.
//
// The grayscale bit of the mode group is not implemented.

#define ZX_SPECTRUM_ULAPLUS_REG_PORT 0xBF3B
#define ZX_SPECTRUM_ULAPLUS_DATA_PORT 0xFF3B

// What the renderer needs to know, all 0 for the standard screen
#define ZX_SPECTRUM_VIDEO_SCREEN1  0x001 // Pixels from the second screen
#define ZX_SPECTRUM_VIDEO_EXT      0x002 // Second byte from the pixels of the second screen
#define ZX_SPECTRUM_VIDEO_HIRES    0x004 // The second byte is pixels
#define ZX_SPECTRUM_VIDEO_INK      0x038 // The ink colour of hi-res, 0 without hi-res
#define ZX_SPECTRUM_VIDEO_PAGE     0x040 // The screen is in the RAM page below, not the one of port 0x7FFD
#define ZX_SPECTRUM_VIDEO_PAGE7    0x080 // RAM page 7, otherwise 5
#define ZX_SPECTRUM_VIDEO_ULAPLUS  0x100 // Colours from the ULAplus palette
#define ZX_SPECTRUM_VIDEO_MODE     0x0ff // All of the screen mode

#define ZX_SPECTRUM_VIDEO_HICOLOUR ZX_SPECTRUM_VIDEO_EXT
#define ZX_SPECTRUM_VIDEO_HIRES_INK(video) (((video) >> 3) & 7)

// Called when a palette entry is written, to convert it to the pixel format of the renderer
typedef void (*zx_spectrum_ulaplus_colour_t)(uint32_t index, uint8_t grb);

class ZxSpectrumUlaPlus {

protected:
  uint8_t _reg;            // Last write to the register port
  uint8_t _timex;          // Last write to port 0xFF
  bool _timexUsed;         // Port 0xFF was written, it has the screen mode from then on
  volatile uint16_t _video; // Read by the renderer on the other core
  uint8_t _palette[64];    // GGGRRRBB
  zx_spectrum_ulaplus_colour_t _colourHandler;

  inline void colour(uint32_t i, uint8_t grb) {
    _palette[i] = grb;
    _colourHandler(i, grb);
  }

  // The screen mode and the hi-res ink are where they are in port 0xFF
  inline void screenMode(uint32_t mode) {
    if (!(mode & ZX_SPECTRUM_VIDEO_HIRES)) mode &= ~ZX_SPECTRUM_VIDEO_INK;
    _video = (_video & ~ZX_SPECTRUM_VIDEO_MODE) | mode;
  }

public:
  ZxSpectrumUlaPlus() :
    _reg(0),
    _timex(0),
    _timexUsed(false),
    _video(0),
    _palette{0},
    _colourHandler(0)
  {
  }

  // The ports are only there if a renderer that can show all this has set a colour handler.
  // The handler needs to start with all 64 colours black.
  inline void colourHandler(zx_spectrum_ulaplus_colour_t colourHandler) { _colourHandler = colourHandler; }
  inline bool present() { return _colourHandler != 0; }

  inline void reset() {
    _reg = 0;
    _timex = 0;
    _timexUsed = false;
    _video = 0;
    if (present()) for (uint32_t i = 0; i < 64; ++i) colour(i, 0);
  }

  inline void writeReg(uint8_t v) {
    _reg = v;
    if (present() && (v >> 6) == 1 && !_timexUsed) {
      static const uint8_t modes[8] = {
        0,
        ZX_SPECTRUM_VIDEO_SCREEN1 | ZX_SPECTRUM_VIDEO_PAGE,
        ZX_SPECTRUM_VIDEO_HICOLOUR | ZX_SPECTRUM_VIDEO_PAGE,
        ZX_SPECTRUM_VIDEO_HICOLOUR | ZX_SPECTRUM_VIDEO_PAGE | ZX_SPECTRUM_VIDEO_PAGE7,
        ZX_SPECTRUM_VIDEO_PAGE | ZX_SPECTRUM_VIDEO_PAGE7,
        ZX_SPECTRUM_VIDEO_SCREEN1 | ZX_SPECTRUM_VIDEO_PAGE | ZX_SPECTRUM_VIDEO_PAGE7,
        ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_EXT | ZX_SPECTRUM_VIDEO_PAGE,
        ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_EXT | ZX_SPECTRUM_VIDEO_PAGE | ZX_SPECTRUM_VIDEO_PAGE7
      };
      screenMode(modes[v & 7] | (v & ZX_SPECTRUM_VIDEO_INK));
    }
  }

  inline void writeData(uint8_t v) {
    if (present()) {
      switch (_reg >> 6) {
        case 0: colour(_reg & 63, v); break;
        case 1: _video = (_video & ~ZX_SPECTRUM_VIDEO_ULAPLUS) | (v & 1 ? ZX_SPECTRUM_VIDEO_ULAPLUS : 0); break;
        default: break;
      }
    }
  }

  inline uint8_t readData() {
    if (present()) {
      switch (_reg >> 6) {
        case 0: return _palette[_reg & 63];
        case 1: return on();
        default: break;
      }
    }
    return 0xFF;
  }

  inline void writeTimex(uint8_t v) {
    if (present()) {
      _timex = v;
      _timexUsed = true;
      screenMode(v & (ZX_SPECTRUM_VIDEO_SCREEN1 | ZX_SPECTRUM_VIDEO_EXT | ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_INK));
    }
  }

  inline uint8_t readTimex() {
    return _timexUsed ? _timex : 0xFF;
  }

  // The last write to port 0xFF, 0 before the first one
  inline uint8_t timex() { return _timex; }

  inline uint32_t video() { return _video; }
  inline bool on() { return (_video & ZX_SPECTRUM_VIDEO_ULAPLUS) != 0; }
  inline uint8_t colour(uint32_t i) { return _palette[i & 63]; }
};
