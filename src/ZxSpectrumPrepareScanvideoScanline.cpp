// SPDX-License-Identifier: MIT
// Copyright (c) 2026 fruit-bat
#include "ZxSpectrumPrepareScanvideoScanline.h"
#include "pico/scanvideo/composable_scanline.h"
#include "ZxSpectrumDisplay.h"
#include "ZxSpectrumNextReg.h"
#include "hardware/structs/systick.h"

// The time of the longest line of the layers, which the menu shows. It is in ZxSpectrum.cpp.
extern volatile uint32_t zxSpectrumLayersLineCycles;

#define VGA_RGB_555(r,g,b) ((r##UL<<0)|(g##UL<<6)|(b##UL << 11))
#define VGA_BGYR_1111(r,g,b,y) ((y##UL<<2)|(r##UL<<3)|(g##UL<<1)|b##UL)
#define VGA_RGBY_1111(r,g,b,y) ((y##UL<<3)|(r##UL<<2)|(g##UL<<1)|b##UL)
#define VGA_RGB_332(r,g,b) ((r##UL<<5)|(g##UL<<2)|b##UL)
#define VGA_RGB_222(r,g,b) ((r##UL<<4)|(g##UL<<2)|b##UL)
#define VGA_RGB_333(r,g,b) ((r##UL<<6)|(g##UL<<3)|b##UL)

#define X2(a) ((a) | (a << 16))

static uint32_t zxd_colour_words[16] = {
#if defined(VGA_ENC_BGYR_1111)
  X2(VGA_BGYR_1111(0,0,0,0)), // Black
  X2(VGA_BGYR_1111(0,0,1,0)), // Blue
  X2(VGA_BGYR_1111(1,0,0,0)), // Red
  X2(VGA_BGYR_1111(1,0,1,0)), // Magenta
  X2(VGA_BGYR_1111(0,1,0,0)), // Green
  X2(VGA_BGYR_1111(0,1,1,0)), // Cyan
  X2(VGA_BGYR_1111(1,1,0,0)), // Yellow
  X2(VGA_BGYR_1111(1,1,1,0)), // White
  X2(VGA_BGYR_1111(0,0,0,0)), // Bright Black
  X2(VGA_BGYR_1111(0,0,1,1)), // Bright Blue
  X2(VGA_BGYR_1111(1,0,0,1)), // Bright Red
  X2(VGA_BGYR_1111(1,0,1,1)), // Bright Magenta
  X2(VGA_BGYR_1111(0,1,0,1)), // Bright Green
  X2(VGA_BGYR_1111(0,1,1,1)), // Bright Cyan
  X2(VGA_BGYR_1111(1,1,0,1)), // Bright Yellow
  X2(VGA_BGYR_1111(1,1,1,1))  // Bright White
#elif defined(VGA_ENC_RGBY_1111)
  X2(VGA_RGBY_1111(0,0,0,0)), // Black
  X2(VGA_RGBY_1111(0,0,1,0)), // Blue
  X2(VGA_RGBY_1111(1,0,0,0)), // Red
  X2(VGA_RGBY_1111(1,0,1,0)), // Magenta
  X2(VGA_RGBY_1111(0,1,0,0)), // Green
  X2(VGA_RGBY_1111(0,1,1,0)), // Cyan
  X2(VGA_RGBY_1111(1,1,0,0)), // Yellow
  X2(VGA_RGBY_1111(1,1,1,0)), // White
  X2(VGA_RGBY_1111(0,0,0,0)), // Bright Black
  X2(VGA_RGBY_1111(0,0,1,1)), // Bright Blue
  X2(VGA_RGBY_1111(1,0,0,1)), // Bright Red
  X2(VGA_RGBY_1111(1,0,1,1)), // Bright Magenta
  X2(VGA_RGBY_1111(0,1,0,1)), // Bright Green
  X2(VGA_RGBY_1111(0,1,1,1)), // Bright Cyan
  X2(VGA_RGBY_1111(1,1,0,1)), // Bright Yellow
  X2(VGA_RGBY_1111(1,1,1,1))  // Bright White
#elif defined(VGA_ENC_RGB_222)
  X2(VGA_RGB_222(0,0,0)), // Black
  X2(VGA_RGB_222(0,0,2)), // Blue
  X2(VGA_RGB_222(2,0,0)), // Red
  X2(VGA_RGB_222(2,0,2)), // Magenta
  X2(VGA_RGB_222(0,2,0)), // Green
  X2(VGA_RGB_222(0,2,2)), // Cyan
  X2(VGA_RGB_222(2,2,0)), // Yellow
  X2(VGA_RGB_222(2,2,2)), // White
  X2(VGA_RGB_222(0,0,0)), // Bright Black
  X2(VGA_RGB_222(0,0,3)), // Bright Blue
  X2(VGA_RGB_222(3,0,0)), // Bright Red
  X2(VGA_RGB_222(3,0,3)), // Bright Magenta
  X2(VGA_RGB_222(0,3,0)), // Bright Green
  X2(VGA_RGB_222(0,3,3)), // Bright Cyan
  X2(VGA_RGB_222(3,3,0)), // Bright Yellow
  X2(VGA_RGB_222(3,3,3))  // Bright White
#elif defined(VGA_ENC_RGB_332)
  X2(VGA_RGB_332(0,0,0)), // Black
  X2(VGA_RGB_332(0,0,2)), // Blue
  X2(VGA_RGB_332(5,0,0)), // Red
  X2(VGA_RGB_332(5,0,2)), // Magenta
  X2(VGA_RGB_332(0,5,0)), // Green
  X2(VGA_RGB_332(0,5,2)), // Cyan
  X2(VGA_RGB_332(5,5,0)), // Yellow
  X2(VGA_RGB_332(5,5,2)), // White
  X2(VGA_RGB_332(0,0,0)), // Bright Black
  X2(VGA_RGB_332(0,0,3)), // Bright Blue
  X2(VGA_RGB_332(7,0,0)), // Bright Red
  X2(VGA_RGB_332(7,0,3)), // Bright Magenta
  X2(VGA_RGB_332(0,7,0)), // Bright Green
  X2(VGA_RGB_332(0,7,3)), // Bright Cyan
  X2(VGA_RGB_332(7,7,0)), // Bright Yellow
  X2(VGA_RGB_332(7,7,3))  // Bright White  
#elif defined(VGA_ENC_RGB_333)
  // RRRGGGBBB as the Next has it, the colours of its first ULA palette after a reset
  X2(VGA_RGB_333(0,0,0)), // Black
  X2(VGA_RGB_333(0,0,5)), // Blue
  X2(VGA_RGB_333(5,0,0)), // Red
  X2(VGA_RGB_333(5,0,5)), // Magenta
  X2(VGA_RGB_333(0,5,0)), // Green
  X2(VGA_RGB_333(0,5,5)), // Cyan
  X2(VGA_RGB_333(5,5,0)), // Yellow
  X2(VGA_RGB_333(5,5,5)), // White
  X2(VGA_RGB_333(0,0,0)), // Bright Black
  X2(VGA_RGB_333(0,0,7)), // Bright Blue
  X2(VGA_RGB_333(7,0,0)), // Bright Red
  X2(VGA_RGB_333(7,0,7)), // Bright Magenta
  X2(VGA_RGB_333(0,7,0)), // Bright Green
  X2(VGA_RGB_333(0,7,7)), // Bright Cyan
  X2(VGA_RGB_333(7,7,0)), // Bright Yellow
  X2(VGA_RGB_333(7,7,7))  // Bright White
#else    
  X2(VGA_RGB_555(0, 0, 0 )), // Black
  X2(VGA_RGB_555(0, 0, 20)), // Blue
  X2(VGA_RGB_555(20,0, 0 )), // Red
  X2(VGA_RGB_555(20,0, 20)), // Magenta
  X2(VGA_RGB_555(0, 20,0 )), // Green
  X2(VGA_RGB_555(0, 20,20)), // Cyan
  X2(VGA_RGB_555(20,20,0 )), // Yellow
  X2(VGA_RGB_555(20,20,20)), // White
  X2(VGA_RGB_555(0, 0, 0 )), // Bright Black
  X2(VGA_RGB_555(0, 0, 31)), // Bright Blue
  X2(VGA_RGB_555(31,0, 0 )), // Bright Red
  X2(VGA_RGB_555(31,0, 31)), // Bright Magenta
  X2(VGA_RGB_555(0, 31,0 )), // Bright Green
  X2(VGA_RGB_555(0, 31,31)), // Bright Cyan
  X2(VGA_RGB_555(31,31,0 )), // Bright Yellow
  X2(VGA_RGB_555(31,31,31))  // Bright White
#endif
};

// The ULAplus palette as colour words: 4 CLUTs of 8 ink colours followed by 8 paper colours.
// Written by the core running the Z80 and read by the core rendering the scanlines.
static volatile uint32_t zxd_ulaplus_colour_words[64];

// The ULA palette of the ZX Spectrum Next that is shown, as colour words, followed by the fallback colour.
// Written by the core running the Z80 and read by the core rendering the scanlines.
static volatile uint32_t zxd_next_colour_words[ZX_SPECTRUM_NEXT_FALLBACK + 1];

// The colour word for 3 bits of red, green and blue
static constexpr inline __attribute__((always_inline)) uint32_t zx_colour_word(uint32_t r, uint32_t g, uint32_t b) {
#if defined(VGA_ENC_BGYR_1111) || defined(VGA_ENC_RGBY_1111)
  // Approximate with the top bit of each colour, bright if any of them is at its maximum
  const uint32_t y = ((r + 1) | (g + 1) | (b + 1)) >> 3;
#endif
#if defined(VGA_ENC_BGYR_1111)
  const uint32_t cw = (y << 2) | ((r >> 2) << 3) | ((g >> 2) << 1) | (b >> 2);
#elif defined(VGA_ENC_RGBY_1111)
  const uint32_t cw = (y << 3) | ((r >> 2) << 2) | ((g >> 2) << 1) | (b >> 2);
#elif defined(VGA_ENC_RGB_222)
  const uint32_t cw = ((r >> 1) << 4) | ((g >> 1) << 2) | (b >> 1);
#elif defined(VGA_ENC_RGB_332)
  const uint32_t cw = (r << 5) | (g << 2) | (b >> 1);
#elif defined(VGA_ENC_RGB_333)
  const uint32_t cw = (r << 6) | (g << 3) | b;
#else
  // Scale 3 bits to 5 by repeating the bits
  const uint32_t cw = ((r << 2) | (r >> 1)) | (((g << 2) | (g >> 1)) << 6) | (((b << 2) | (b >> 1)) << 11);
#endif
  return X2(cw);
}

void __not_in_flash_func(zx_scanvideo_ulaplus_colour)(uint32_t index, uint8_t grb) {
  const uint32_t g = grb >> 5;
  const uint32_t r = (grb >> 2) & 7;
  // The missing lowest blue bit is the OR of the other two
  const uint32_t b = ((grb & 3) << 1) | ((grb | (grb >> 1)) & 1);
  zxd_ulaplus_colour_words[index & 63] = zx_colour_word(r, g, b);
}

// The Layer 2 palette that is shown: the colour word of one pixel in the low 16 bits, then the
// two flags and RRRGGGBBB
#define ZX_NEXT_L2_TRANSPARENT 0x10000
#define ZX_NEXT_L2_PRIORITY    0x20000
#define ZX_NEXT_L2_RGB(w)      ((w) >> 18)
static volatile uint32_t zxd_next_l2_words[256];

void __not_in_flash_func(zx_scanvideo_next_colour)(uint32_t index, uint32_t rgb) {
  const uint32_t cw = zx_colour_word((rgb >> 6) & 7, (rgb >> 3) & 7, rgb & 7);
  if (index <= ZX_SPECTRUM_NEXT_FALLBACK) {
    zxd_next_colour_words[index] = cw;
  }
  else if (index < ZX_SPECTRUM_NEXT_LAYER2_COLOURS + 256) {
    zxd_next_l2_words[index - ZX_SPECTRUM_NEXT_LAYER2_COLOURS] = (cw & 0xffff) |
      (rgb & ZX_SPECTRUM_NEXT_COLOUR_TRANSPARENT ? ZX_NEXT_L2_TRANSPARENT : 0) |
      (rgb & ZX_SPECTRUM_NEXT_COLOUR_PRIORITY ? ZX_NEXT_L2_PRIORITY : 0) |
      ((rgb & 0x1ff) << 18);
  }
}

static uint32_t zx_invert_masks[] = {
  0x00,
  0xff
};

inline uint32_t* single_color_run(uint32_t *buf, uint32_t width, uint32_t cw) {
  // | jmp color_run | color | count-3 |  buf[0] =
  *buf++ = COMPOSABLE_COLOR_RUN | (cw << 16);
  *buf++ = (width - 3 - 2) | (COMPOSABLE_RAW_2P << 16);
  *buf++ = cw;
  return buf;
}

inline uint32_t* end_run(uint32_t *buf) {
  // end with a black pixel
  *buf++ = COMPOSABLE_RAW_1P;
  *buf++ = COMPOSABLE_EOL_SKIP_ALIGN;
  return buf;
}

// What the scanline is made of with the ULA palette of the ZX Spectrum Next
#define ZX_NEXT_ULA     1 // Standard attributes
#define ZX_NEXT_ULAPLUS 2 // ULAplus attributes
#define ZX_NEXT_ULANEXT 3 // ULANext attributes
#define ZX_NEXT_LORES   4 // LoRes pixels

// The number of ink bits of a ULANext attribute, 8 if the format is not one that leaves bits for the paper
static inline __attribute__((always_inline)) uint32_t zx_next_ink_bits(uint32_t format) {
  uint32_t n = 0;
  while (format & 1) {
    format >>= 1;
    ++n;
  }
  return format || !n ? 8 : n;
}

// The index of the colour word of the paper of an attribute, which is what the border is made of too
static inline __attribute__((always_inline)) uint32_t zx_next_paper(uint32_t video, uint32_t format, uint32_t c, const bool border) {
  if (video & ZX_SPECTRUM_VIDEO_ULANEXT) {
    if (border) return format == 0xff ? ZX_SPECTRUM_NEXT_FALLBACK : 128 + ((c >> 3) & 7);
    const uint32_t n = zx_next_ink_bits(format);
    return n < 8 ? 128 + (c >> n) : ZX_SPECTRUM_NEXT_FALLBACK;
  }
  if (video & ZX_SPECTRUM_VIDEO_ULAPLUS) return 192 + ((c >> 6) << 4) + 8 + ((c >> 3) & 7);
  return 16 + ((c >> 3) & 0xf);
}

// and of the ink of an attribute, ULAplus has the ink of hi-res with the paper colours
static inline __attribute__((always_inline)) uint32_t zx_next_ink(uint32_t video, uint32_t format, uint32_t c, const bool hiRes) {
  if (video & ZX_SPECTRUM_VIDEO_ULANEXT) return c & format;
  if (video & ZX_SPECTRUM_VIDEO_ULAPLUS) return 192 + ((c >> 6) << 4) + (hiRes ? 8 : 0) + (c & 7);
  return ((c >> 3) & 8) | (c & 7);
}

// A LoRes pixel is a byte with the palette offset added to its high nibble, or a nibble in Radastan mode
static inline __attribute__((always_inline)) uint32_t zx_next_lores_pixel(const uint8_t *l, uint32_t x, uint32_t offset, const bool radastan) {
  x &= 127;
  return zxd_next_colour_words[radastan ? offset + ((l[x >> 1] >> (x & 1 ? 0 : 4)) & 0xf) : (l[x] + offset) & 0xff];
}

// A line of LoRes is 128 pixels of 4 in one run, scrolled left by halves of them
static inline __attribute__((always_inline)) uint32_t* zx_next_lores_run(uint32_t *buf, const uint8_t *l, uint32_t scroll, uint32_t offset, const bool radastan) {
  uint32_t x = scroll >> 1;
  uint32_t cw = zx_next_lores_pixel(l, x, offset, radastan);
  *buf++ = COMPOSABLE_RAW_RUN | (cw << 16);
  *buf++ = (512 - 3) | (cw << 16);
  if (!(scroll & 1)) *buf++ = cw;
  for (int i = 0; i < 127; ++i) {
    cw = zx_next_lores_pixel(l, ++x, offset, radastan);
    *buf++ = cw;
    *buf++ = cw;
  }
  // The other half of the first pixel
  if (scroll & 1) *buf++ = zx_next_lores_pixel(l, ++x, offset, radastan);
  return buf;
}

// Always inlined, so that there is a copy of the code for each value of ulaPlus, hiRes and next that it is used with
static inline __attribute__((always_inline)) void zx_prepare_scanline(
  struct scanvideo_scanline_buffer *scanline_buffer,
  uint32_t y, 
  uint32_t frame,
  uint8_t* screenPtr,
  uint8_t* attrPtr,
  uint8_t borderColor,
  const bool ulaPlus,
  const bool hiRes,
  const uint32_t video,
  const uint32_t next,
  const uint32_t nextVideo,
  const uint8_t* loresPtr
) {
  uint32_t* buf = scanline_buffer->data;
  uint32_t hcw[2] = {0, 0}; // The paper and ink colour words of hi-res
  uint32_t bcw;
  if (next) {
    // The border is the paper of an attribute, which has the border colour or is the one of hi-res
    const uint32_t format = ZX_SPECTRUM_NEXT_VIDEO_FORMAT(nextVideo);
    const uint32_t hci = ZX_SPECTRUM_VIDEO_HIRES_INK(video);
    const uint32_t c = video & ZX_SPECTRUM_VIDEO_HIRES ? 0x40 | ((7 - hci) << 3) | hci : (borderColor << 3) | borderColor;
    bcw = zxd_next_colour_words[zx_next_paper(video, format, c, true)];
    if (hiRes) {
      hcw[0] = zxd_next_colour_words[zx_next_paper(video, format, c, false)];
      hcw[1] = zxd_next_colour_words[zx_next_ink(video, format, c, true)];
    }
  }
  else if (hiRes) {
    // Hi-res is a bright ink on its complement as paper, both from the paper colours of the second CLUT of ULAplus
    const uint32_t hci = ZX_SPECTRUM_VIDEO_HIRES_INK(video);
    hcw[0] = ulaPlus ? zxd_ulaplus_colour_words[16 + 8 + 7 - hci] : zxd_colour_words[8 + 7 - hci];
    hcw[1] = ulaPlus ? zxd_ulaplus_colour_words[16 + 8 + hci] : zxd_colour_words[8 + hci];
    // and the border is its paper
    bcw = hcw[0];
  }
  else {
    // The ULAplus border is the paper colour of the first CLUT
    bcw = ulaPlus ? zxd_ulaplus_colour_words[8 + borderColor] : zxd_colour_words[borderColor];
  }

  if (y < (24) || y >= (24 + 192)) {
#if DISPLAY_BORDER_PIXELS_LEFT_BLANK      
    buf = single_color_run(buf, DISPLAY_BORDER_PIXELS_LEFT_BLANK << 1, 0);     
#endif
    buf = single_color_run(
      buf, 
      (DISPLAY_BORDER_PIXELS
          - DISPLAY_BORDER_PIXELS_LEFT_BLANK
          - DISPLAY_BORDER_PIXELS_RIGHT_BLANK ) << 1
      , bcw);

#if DISPLAY_BORDER_PIXELS_RIGHT_BLANK      
    buf = single_color_run(buf, DISPLAY_BORDER_PIXELS_RIGHT_BLANK << 1, 0);     
#endif   
  } 
  else {
#if DISPLAY_BORDER_PIXELS_LEFT_BLANK      
    buf = single_color_run(buf, DISPLAY_BORDER_PIXELS_LEFT_BLANK << 1, 0);     
#endif
    buf = single_color_run(buf, DISPLAY_BORDER_PIXELS_LEFT_COLORED << 1, bcw);
    
    const uint v = y - 24;
    const uint8_t *s = screenPtr + ((v & 0x7) << 8) + ((v & 0x38) << 2) + ((v & 0xc0) << 5);
    // The second bytes can be laid out like the pixels, hi-colour has attributes for every line
    const uint8_t *a = video & ZX_SPECTRUM_VIDEO_EXT ? attrPtr + (s - screenPtr) : attrPtr+((v>>3)<<5);
    const int m = ulaPlus || next > ZX_NEXT_ULA ? 0 : (frame >> 5) & 1; // ULAplus and ULANext have no flash
    // The ULANext colour words of the paper are from here, with the ink bits shifted out of the attribute
    const uint32_t unn = next == ZX_NEXT_ULANEXT ? zx_next_ink_bits(ZX_SPECTRUM_NEXT_VIDEO_FORMAT(nextVideo)) : 0;
    const volatile uint32_t* unp = zxd_next_colour_words + (unn < 8 ? 128 : ZX_SPECTRUM_NEXT_FALLBACK);
    
    if (next == ZX_NEXT_LORES) {
      // The lines wrap around at the bottom. A scroll of more than 191 leaves lines after them, as on the Next
      uint32_t ly = v + ZX_SPECTRUM_NEXT_VIDEO_SCROLL_Y(nextVideo);
      if (ly >= 192) ly -= 192;
      const uint32_t lx = ZX_SPECTRUM_NEXT_VIDEO_SCROLL_X(nextVideo);
      const uint32_t offset = ZX_SPECTRUM_NEXT_VIDEO_OFFSET(nextVideo) << 4;
      if (video & ZX_SPECTRUM_VIDEO_RADASTAN) {
        // 64 bytes for a line, in the first or the second screen. ULAplus has it in its palette
        const bool dfile = !(video & ZX_SPECTRUM_VIDEO_SCREEN1) != !(video & ZX_SPECTRUM_VIDEO_RADASTAN_XOR);
        const bool ulaPlusOn = (video & (ZX_SPECTRUM_VIDEO_ULAPLUS | ZX_SPECTRUM_VIDEO_ULANEXT)) == ZX_SPECTRUM_VIDEO_ULAPLUS;
        buf = zx_next_lores_run(buf, loresPtr + (dfile ? 0x2000 : 0) + ((ly >> 1) << 6), lx, ulaPlusOn ? 192 + (offset & 0x30) : offset, true);
      }
      else {
        // 128 bytes for a line, the lower half of the lines is 0x800 further on
        buf = zx_next_lores_run(buf, loresPtr + ((((ly >> 1) << 7) + (ly >= 96 ? 0x800 : 0)) & 0x3fff), lx, offset, false);
      }
    }
    else if (hiRes) {
      // Two pixels in a word, the first one in the low half, for the 4 values of two bits
      const uint32_t cw[4] = {
        hcw[0],
        (hcw[0] & 0xffff) | (hcw[1] & 0xffff0000),
        (hcw[1] & 0xffff) | (hcw[0] & 0xffff0000),
        hcw[1]
      };
      for (int i = 0; i < 32; ++i) {
        const uint32_t p = (*s++ << 8) | *a++; // 16 pixels, the second byte is not an attribute

        uint32_t cwb = cw[(p >> 14) & 3];
        *buf++ = COMPOSABLE_RAW_RUN | (cwb << 16);
        *buf++ = (16 - 3) | (cwb & 0xffff0000);
        *buf++ = cw[(p >> 12) & 3];
        *buf++ = cw[(p >> 10) & 3];
        *buf++ = cw[(p >> 8) & 3];
        *buf++ = cw[(p >> 6) & 3];
        *buf++ = cw[(p >> 4) & 3];
        *buf++ = cw[(p >> 2) & 3];
        *buf++ = cw[(p >> 0) & 3];
      }
    }
    else for (int i = 0; i < 32; ++i) {
      uint8_t c = *a++; // Fetch the attribute for the character
      uint8_t p = *s++ ^ zx_invert_masks[(c >> 7) & m]; // fetch a byte of pixel data
      uint8_t bci = (c >> 3) & 0xf; // The background colour index
      uint8_t fci = (c & 7) | (bci & 0x8); // The foreground colour index

      uint32_t cw[2];
      if (next == ZX_NEXT_ULANEXT) {
        cw[0] = unp[c >> unn]; // The paper colour word
        cw[1] = zxd_next_colour_words[c & ZX_SPECTRUM_NEXT_VIDEO_FORMAT(nextVideo)]; // The ink colour word
      }
      else if (next == ZX_NEXT_ULAPLUS) {
        // The ULAplus palette is the last 64 colours
        const uint8_t clut = 192 + ((c >> 6) << 4);
        cw[0] = zxd_next_colour_words[clut + 8 + (bci & 7)]; // The paper colour word
        cw[1] = zxd_next_colour_words[clut + (c & 7)]; // The ink colour word
      }
      else if (next) {
        cw[0] = zxd_next_colour_words[16 + bci]; // The paper colour word
        cw[1] = zxd_next_colour_words[fci]; // The ink colour word
      }
      else if (ulaPlus) {
        // FLASH and BRIGHT select the CLUT
        const uint8_t clut = (c >> 6) << 4;
        cw[0] = zxd_ulaplus_colour_words[clut + 8 + (bci & 7)]; // The paper colour word
        cw[1] = zxd_ulaplus_colour_words[clut + (c & 7)]; // The ink colour word
      }
      else {
        cw[0] = zxd_colour_words[bci]; // The background colour word
        cw[1] = zxd_colour_words[fci]; // The foreground colour word
      }
      
      uint32_t cwb = cw[(p >> 7) & 1];
      *buf++ = COMPOSABLE_RAW_RUN | (cwb << 16);
      *buf++ = (16 - 3) | (cwb << 16);
      *buf++ = cw[(p >> 6) & 1];
      *buf++ = cw[(p >> 5) & 1];
      *buf++ = cw[(p >> 4) & 1];
      *buf++ = cw[(p >> 3) & 1];
      *buf++ = cw[(p >> 2) & 1];
      *buf++ = cw[(p >> 1) & 1];
      *buf++ = cw[(p >> 0) & 1];
    }
    
    buf = single_color_run(buf, DISPLAY_BORDER_PIXELS_RIGHT_COLORED << 1, bcw);
#if DISPLAY_BORDER_PIXELS_RIGHT_BLANK      
    buf = single_color_run(buf, DISPLAY_BORDER_PIXELS_RIGHT_BLANK << 1, 0);     
#endif    
  }
  buf = end_run(buf);
  
  scanline_buffer->data_used = buf - scanline_buffer->data;
  scanline_buffer->status = SCANLINE_OK;  
}

void __not_in_flash_func(zx_prepare_scanvideo_scanline)(
  struct scanvideo_scanline_buffer *scanline_buffer,
  uint32_t y, 
  uint32_t frame,
  uint8_t* screenPtr,
  uint8_t* attrPtr,
  uint8_t borderColor
) {
  zx_prepare_scanline(scanline_buffer, y, frame, screenPtr, attrPtr, borderColor, false, false, 0, 0, 0, 0);
}

void __not_in_flash_func(zx_prepare_scanvideo_scanline_ex)(
  struct scanvideo_scanline_buffer *scanline_buffer,
  uint32_t y, 
  uint32_t frame,
  uint8_t* screenPtr,
  uint8_t* attrPtr,
  uint8_t borderColor,
  uint32_t video
) {
  const bool ulaPlus = video & ZX_SPECTRUM_VIDEO_ULAPLUS;
  if (video & ZX_SPECTRUM_VIDEO_HIRES) {
    if (ulaPlus) {
      zx_prepare_scanline(scanline_buffer, y, frame, screenPtr, attrPtr, borderColor, true, true, video, 0, 0, 0);
    }
    else {
      zx_prepare_scanline(scanline_buffer, y, frame, screenPtr, attrPtr, borderColor, false, true, video, 0, 0, 0);
    }
  }
  else if (ulaPlus) {
    zx_prepare_scanline(scanline_buffer, y, frame, screenPtr, attrPtr, borderColor, true, false, video, 0, 0, 0);
  }
  else {
    zx_prepare_scanline(scanline_buffer, y, frame, screenPtr, attrPtr, borderColor, false, false, video, 0, 0, 0);
  }
}

void __not_in_flash_func(zx_prepare_scanvideo_scanline_next)(
  struct scanvideo_scanline_buffer *scanline_buffer,
  uint32_t y, 
  uint32_t frame,
  uint8_t* screenPtr,
  uint8_t* attrPtr,
  uint8_t borderColor,
  uint32_t video,
  uint32_t nextVideo,
  uint8_t* loresPtr
) {
  if (video & ZX_SPECTRUM_VIDEO_LORES) {
    zx_prepare_scanline(scanline_buffer, y, frame, screenPtr, attrPtr, borderColor, false, false, video, ZX_NEXT_LORES, nextVideo, loresPtr);
  }
  else if (video & ZX_SPECTRUM_VIDEO_HIRES) {
    zx_prepare_scanline(scanline_buffer, y, frame, screenPtr, attrPtr, borderColor, false, true, video, ZX_NEXT_ULA, nextVideo, 0);
  }
  else if (video & ZX_SPECTRUM_VIDEO_ULANEXT) {
    zx_prepare_scanline(scanline_buffer, y, frame, screenPtr, attrPtr, borderColor, false, false, video, ZX_NEXT_ULANEXT, nextVideo, 0);
  }
  else if (video & ZX_SPECTRUM_VIDEO_ULAPLUS) {
    zx_prepare_scanline(scanline_buffer, y, frame, screenPtr, attrPtr, borderColor, false, false, video, ZX_NEXT_ULAPLUS, nextVideo, 0);
  }
  else {
    zx_prepare_scanline(scanline_buffer, y, frame, screenPtr, attrPtr, borderColor, false, false, video, ZX_NEXT_ULA, nextVideo, 0);
  }
}

// ---- The layers of the Next: the ULA with its scroll and clip window
//
// The line is made in two steps. First the pixels of the ULA or of LoRes are put in a list of
// 256 words, one for each pixel of 256x192, as they are in memory: a word has the palette index
// of the left half of the pixel in its low 16 bits and the one of the right half in its high
// 16 bits (they are not the same in hi-res). Then the pixels are taken from the list with the
// scroll, the clip window puts the fallback colour in place of some of them, and they go into the
// scanline as one run of 512 halves. The list is at the end of the scanline buffer, past what
// the scanline needs.

#define ZX_NEXT_LAYER_FALLBACK (ZX_SPECTRUM_NEXT_FALLBACK | (ZX_SPECTRUM_NEXT_FALLBACK << 16))

// The palette indices of the 8 pixels of a byte, from the paper and ink indices
static inline __attribute__((always_inline)) uint32_t* zx_next_layer_byte(uint32_t* l, uint32_t p, uint32_t paper, uint32_t ink) {
  const uint32_t w[2] = { paper | (paper << 16), ink | (ink << 16) };
  for (int b = 7; b >= 0; --b) *l++ = w[(p >> b) & 1];
  return l;
}

// The pixels of a line of the ULA, line v of 192 after the scroll
static inline __attribute__((always_inline)) void zx_next_layer_ula(
  uint32_t* l,
  uint32_t v,
  uint32_t frame,
  const uint8_t* screenPtr,
  const uint8_t* attrPtr,
  const uint32_t video,
  const uint32_t nextVideo
) {
  const uint8_t *s = screenPtr + ((v & 0x7) << 8) + ((v & 0x38) << 2) + ((v & 0xc0) << 5);
  const uint8_t *a = video & ZX_SPECTRUM_VIDEO_EXT ? attrPtr + (s - screenPtr) : attrPtr + ((v >> 3) << 5);
  const uint32_t format = ZX_SPECTRUM_NEXT_VIDEO_FORMAT(nextVideo);
  if (video & ZX_SPECTRUM_VIDEO_HIRES) {
    // 16 pixels of hi-res for two bytes, two of them in each word
    const uint32_t hci = ZX_SPECTRUM_VIDEO_HIRES_INK(video);
    const uint32_t c = 0x40 | ((7 - hci) << 3) | hci;
    const uint32_t i[2] = { zx_next_paper(video, format, c, false), zx_next_ink(video, format, c, true) };
    for (int x = 0; x < 32; ++x) {
      const uint32_t p = (*s++ << 8) | *a++;
      for (int b = 14; b >= 0; b -= 2) *l++ = i[(p >> (b + 1)) & 1] | (i[(p >> b) & 1] << 16);
    }
  }
  else if (video & ZX_SPECTRUM_VIDEO_ULANEXT) {
    const uint32_t n = zx_next_ink_bits(format);
    for (int x = 0; x < 32; ++x) {
      const uint32_t c = *a++;
      l = zx_next_layer_byte(l, *s++, n < 8 ? 128 + (c >> n) : ZX_SPECTRUM_NEXT_FALLBACK, c & format);
    }
  }
  else if (video & ZX_SPECTRUM_VIDEO_ULAPLUS) {
    for (int x = 0; x < 32; ++x) {
      const uint32_t c = *a++;
      const uint32_t clut = 192 + ((c >> 6) << 4);
      l = zx_next_layer_byte(l, *s++, clut + 8 + ((c >> 3) & 7), clut + (c & 7));
    }
  }
  else {
    const uint32_t m = (frame >> 5) & 1;
    for (int x = 0; x < 32; ++x) {
      const uint32_t c = *a++;
      const uint32_t p = *s++ ^ zx_invert_masks[(c >> 7) & m];
      const uint32_t bci = (c >> 3) & 0xf;
      l = zx_next_layer_byte(l, p, 16 + bci, (c & 7) | (bci & 8));
    }
  }
}

// The pixels of a line of LoRes, which has its own scroll: a pixel of LoRes is two pixels here
static inline __attribute__((always_inline)) void zx_next_layer_lores(
  uint32_t* l,
  uint32_t v,
  const uint8_t* loresPtr,
  const uint32_t video,
  const uint32_t nextVideo
) {
  uint32_t ly = v + ZX_SPECTRUM_NEXT_VIDEO_SCROLL_Y(nextVideo);
  if (ly >= 192) ly -= 192;
  uint32_t x = ZX_SPECTRUM_NEXT_VIDEO_SCROLL_X(nextVideo);
  const uint32_t offset = ZX_SPECTRUM_NEXT_VIDEO_OFFSET(nextVideo) << 4;
  if (video & ZX_SPECTRUM_VIDEO_RADASTAN) {
    const bool dfile = !(video & ZX_SPECTRUM_VIDEO_SCREEN1) != !(video & ZX_SPECTRUM_VIDEO_RADASTAN_XOR);
    const bool ulaPlusOn = (video & (ZX_SPECTRUM_VIDEO_ULAPLUS | ZX_SPECTRUM_VIDEO_ULANEXT)) == ZX_SPECTRUM_VIDEO_ULAPLUS;
    const uint8_t* p = loresPtr + (dfile ? 0x2000 : 0) + ((ly >> 1) << 6);
    const uint32_t o = ulaPlusOn ? 192 + (offset & 0x30) : offset;
    for (int i = 0; i < 256; ++i, ++x) {
      const uint32_t q = (x >> 1) & 127;
      const uint32_t c = o + ((p[q >> 1] >> (q & 1 ? 0 : 4)) & 0xf);
      *l++ = c | (c << 16);
    }
  }
  else {
    const uint8_t* p = loresPtr + ((((ly >> 1) << 7) + (ly >= 96 ? 0x800 : 0)) & 0x3fff);
    for (int i = 0; i < 256; ++i, ++x) {
      const uint32_t c = (p[(x >> 1) & 127] + offset) & 0xff;
      *l++ = c | (c << 16);
    }
  }
}

// From the list to the scanline: n pixels from pixel x of the list on, moved left by half a pixel
// when fine is set. The left half of a pixel is the low half of its word in the scanline too.
static inline __attribute__((always_inline)) uint32_t* zx_next_layer_out(uint32_t* buf, const uint32_t* l, uint32_t x, uint32_t n, const bool fine) {
  const volatile uint32_t* cw = zxd_next_colour_words;
  for (uint32_t i = 0; i < n; ++i, ++x) {
    const uint32_t w = l[x & 255];
    if (fine) {
      const uint32_t w2 = l[(x + 1) & 255];
      *buf++ = (cw[w >> 16] & 0xffff) | (cw[w2 & 0xffff] << 16);
    }
    else {
      *buf++ = (cw[w & 0xffff] & 0xffff) | (cw[w >> 16] << 16);
    }
  }
  return buf;
}


// ---- Layer 2 with the ULA
//
// When Layer 2 is on, or the order of the layers is one that adds them up, the line is made of
// parts: in a part the ULA is in its clip window or not, and Layer 2 is in its own clip window
// or not. The ULA is in the list as above, Layer 2 is a line of 256 bytes in RAM, one for each
// pixel. The palette offset of register 0x70 is added to the high nibble of the byte. A pixel is
// what the order of register 0x15 makes of the two layers, as the Next has it without sprites
// and the tilemap:
//   000, 001 and 011, Layer 2 in front: Layer 2, where it is transparent the ULA, and where that
//      is transparent too the fallback colour.
//   010, 100 and 101, the ULA in front: Layer 2 where its colour has the priority bit (bit 7 of
//      the second write to register 0x44), otherwise the ULA, where it is transparent Layer 2,
//      and where that is transparent too the fallback colour.
//   110 and 111, added up: where Layer 2 is not transparent the two colours added up, red, green
//      and blue on their own. With 111 the sum is 5 less. A sum below 0 is 0, one above 7 is 7.
//      Where the ULA is transparent it is Layer 2 alone. Where Layer 2 is transparent it is the
//      fallback colour: the ULA is not shown on its own then, and the border is the fallback
//      colour too. This is the blending of register 0x68 at 00, the ULA, the only one here.
// The ULA has half pixels in hi-res, Layer 2 does not. A ULA pixel outside its clip window is
// transparent, and so is a pixel of Layer 2 outside its own.

// The parts of a line
#define ZX_NEXT_PART_ULA 1 // The ULA is in its clip window
#define ZX_NEXT_PART_L2  2 // Layer 2 is in its clip window

// RRRGGGBBB from the 8 bits of a register, the lowest blue bit is the OR of the other two
static inline __attribute__((always_inline)) uint32_t zx_next_rgb9(uint32_t rgb) {
  return (rgb << 1) | ((rgb | (rgb >> 1)) & 1);
}

// The colour word of the two halves of a word of the list
static inline __attribute__((always_inline)) uint32_t zx_next_ula_cw(const volatile uint32_t* cw, uint32_t w) {
  return (cw[w & 0xffff] & 0xffff) | (cw[w >> 16] << 16);
}

// The colour word of both halves of a pixel of Layer 2
static inline __attribute__((always_inline)) uint32_t zx_next_l2_cw(uint32_t e) {
  return (e & 0xffff) | (e << 16);
}

// The colour of Layer 2 for the byte of a pixel, see zxd_next_l2_words
static inline __attribute__((always_inline)) uint32_t zx_next_l2(const uint8_t* p, uint32_t x, uint32_t offset) {
  return zxd_next_l2_words[(p[x & 255] + offset) & 255];
}

// A colour of the ULA is transparent. A ULA pixel can be the fallback colour too, which is
// transparent when it is the transparent colour.
static inline __attribute__((always_inline)) bool zx_next_ula_clear(const uint16_t* up, uint32_t i, uint32_t t, bool fbClear) {
  return i < 256 ? ((up[i] >> 1) & 0xff) == t : fbClear;
}

// RRRGGGBBB as three fields of 5 bits, blue in the lowest one, so that two colours can be added up
static inline __attribute__((always_inline)) uint32_t zx_next_fields(uint32_t rgb) {
  return (rgb & 7) | ((rgb & 0x38) << 2) | ((rgb & 0x1c0) << 4);
}
#define ZX_NEXT_FIELDS_7  0x1ce7 // 7 in each field
#define ZX_NEXT_FIELDS_8  0x2108 // 8 in each field
#define ZX_NEXT_FIELDS_11 0x2d6b // 11 in each field
#define ZX_NEXT_FIELDS_15 0x3def // 15 in each field
#define ZX_NEXT_FIELDS_16 0x4210 // 16 in each field

// The colour words of red, green and blue on their own, which make a colour word when they are ORed
struct ZxNextBlendWords {
  uint32_t r[8], g[8], b[8];
  constexpr ZxNextBlendWords() : r(), g(), b() {
    for (uint32_t i = 0; i < 8; ++i) {
      r[i] = zx_colour_word(i, 0, 0);
      g[i] = zx_colour_word(0, i, 0);
      b[i] = zx_colour_word(0, 0, i);
    }
  }
};
// Volatile, so that it is in RAM and not in the flash with the constants
static volatile ZxNextBlendWords zxd_next_blend_words;

// The colour word of the fields of Layer 2 added to ULA colour i
template<bool minus5>
static inline __attribute__((always_inline)) uint32_t zx_next_blend(uint32_t f, const uint16_t* up, uint32_t i, uint32_t t, uint32_t fb9) {
  const uint32_t rgb = i < 256 ? up[i] & 0x1ff : fb9;
  if ((rgb >> 1) != t) {
    f += zx_next_fields(rgb);
    if (minus5) {
      // 11 more is 16 or more from 5 on: then the low 4 bits are 5 less, otherwise it is 0
      const uint32_t s = f + ZX_NEXT_FIELDS_11;
      f = s & ZX_NEXT_FIELDS_15 & (((s & ZX_NEXT_FIELDS_16) >> 4) * 15);
    }
    // 7 from 8 on
    const uint32_t o = f & ZX_NEXT_FIELDS_8;
    f = (f | (o - (o >> 3))) & ZX_NEXT_FIELDS_7;
  }
  const volatile ZxNextBlendWords& bw = zxd_next_blend_words;
  return bw.r[f >> 10] | bw.g[(f >> 5) & 7] | bw.b[f & 7];
}

// A part with Layer 2 and without the ULA: Layer 2, or the fallback colour where it is transparent
static uint32_t* __noinline __not_in_flash_func(zx_next_mix_l2)(uint32_t* buf, const uint8_t* p, uint32_t lx, uint32_t offset, uint32_t n, uint32_t fb) {
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t e = zx_next_l2(p, lx + i, offset);
    *buf++ = e & ZX_NEXT_L2_TRANSPARENT ? fb : zx_next_l2_cw(e);
  }
  return buf;
}

// A part with both, Layer 2 in front
static uint32_t* __noinline __not_in_flash_func(zx_next_mix_over)(uint32_t* buf, const uint32_t* l, uint32_t ux, const uint8_t* p, uint32_t lx, uint32_t offset, uint32_t n) {
  const volatile uint32_t* cw = zxd_next_colour_words;
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t e = zx_next_l2(p, lx + i, offset);
    *buf++ = e & ZX_NEXT_L2_TRANSPARENT ? zx_next_ula_cw(cw, l[(ux + i) & 255]) : zx_next_l2_cw(e);
  }
  return buf;
}

// A part with both, the ULA in front
static uint32_t* __noinline __not_in_flash_func(zx_next_mix_under)(uint32_t* buf, const uint32_t* l, uint32_t ux, const uint8_t* p, uint32_t lx, uint32_t offset, uint32_t n,
  const uint16_t* up, uint32_t t, bool fbClear) {
  const volatile uint32_t* cw = zxd_next_colour_words;
  // The ULA has runs of the same pixel: its colour word and which halves are transparent are
  // worked out once for a run
  uint32_t lastW = l[ux & 255] ^ 1, ulaCw = 0, clear = 0;
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t e = zx_next_l2(p, lx + i, offset);
    const uint32_t w = l[(ux + i) & 255];
    if (w != lastW) {
      lastW = w;
      ulaCw = zx_next_ula_cw(cw, w);
      const uint32_t lo = w & 0xffff;
      const uint32_t hi = w >> 16;
      clear = zx_next_ula_clear(up, lo, t, fbClear) ? 0x0000ffff : 0;
      if (lo == hi ? clear : zx_next_ula_clear(up, hi, t, fbClear)) clear |= 0xffff0000;
    }
    uint32_t c = ulaCw;
    if (!(e & ZX_NEXT_L2_TRANSPARENT)) {
      // Layer 2 where it has the priority, or where the ULA is transparent
      const uint32_t m = e & ZX_NEXT_L2_PRIORITY ? 0xffffffff : clear;
      c = (c & ~m) | (zx_next_l2_cw(e) & m);
    }
    *buf++ = c;
  }
  return buf;
}

// A part with both, added up
template<bool minus5>
static uint32_t* __noinline __not_in_flash_func(zx_next_mix_blend)(uint32_t* buf, const uint32_t* l, uint32_t ux, const uint8_t* p, uint32_t lx, uint32_t offset, uint32_t n,
  const uint16_t* up, uint32_t t, uint32_t fb9, uint32_t fb) {
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t e = zx_next_l2(p, lx + i, offset);
    if (e & ZX_NEXT_L2_TRANSPARENT) {
      *buf++ = fb;
    }
    else {
      const uint32_t f = zx_next_fields(ZX_NEXT_L2_RGB(e));
      const uint32_t w = l[(ux + i) & 255];
      const uint32_t lo = w & 0xffff;
      const uint32_t hi = w >> 16;
      const uint32_t c = zx_next_blend<minus5>(f, up, lo, t, fb9);
      // Both halves are the same pixel but in hi-res
      *buf++ = lo == hi ? c : (c & 0xffff) | (zx_next_blend<minus5>(f, up, hi, t, fb9) << 16);
    }
  }
  return buf;
}

// The 256 pixels of a line with Layer 2, as one run of 512 halves. The list has the ULA from
// pixel ux on (and half a pixel more with fine), x1 and x2 are its clip window on this line.
static uint32_t* __noinline __not_in_flash_func(zx_next_layers_mix)(
  uint32_t* buf,
  uint32_t* l,
  uint32_t ux,
  bool fine,
  uint32_t x1,
  uint32_t x2,
  uint32_t v,
  const zx_next_layer2_t* layer2
) {
  const uint32_t control = layer2->control;
  const uint32_t order = ZX_SPECTRUM_NEXT_PRIORITIES(control);
  const bool blend = order >= ZX_SPECTRUM_NEXT_BLEND;
  const uint32_t offset = ZX_SPECTRUM_NEXT_L2_OFFSET(control) << 4;
  const uint32_t t = ZX_SPECTRUM_NEXT_TRANSPARENT(control);
  const uint32_t fb9 = zx_next_rgb9(ZX_SPECTRUM_NEXT_FALLBACK_RGB(control));
  const bool fbClear = (fb9 >> 1) == t;
  const uint32_t fb = zxd_next_colour_words[ZX_SPECTRUM_NEXT_FALLBACK];
  const uint16_t* up = layer2->ula + (ZX_SPECTRUM_NEXT_ULA_PALETTE(control) << 8);
  if (x2 <= x1) x1 = x2 = 256;

  // The line of Layer 2. As the Next has it, a scroll from 192 on can show lines from 192 on,
  // which are in a fourth bank. A bank from 8 on has no RAM here: Layer 2 is transparent there.
  const uint8_t* p = 0;
  uint32_t lx = 0;
  uint32_t lx1 = 256;
  uint32_t lx2 = 256;
  if (control & ZX_SPECTRUM_NEXT_L2_ON) {
    const uint32_t clip = layer2->clip;
    if (v >= ZX_SPECTRUM_NEXT_CLIP_Y1(clip) && v <= ZX_SPECTRUM_NEXT_CLIP_Y2(clip) &&
        ZX_SPECTRUM_NEXT_CLIP_X2(clip) >= ZX_SPECTRUM_NEXT_CLIP_X1(clip)) {
      uint32_t ly = v + ZX_SPECTRUM_NEXT_L2_SCROLL_Y(layer2->scroll);
      if (ly >= 192) ly -= 192;
      const uint32_t bank = ZX_SPECTRUM_NEXT_L2_BANK(control) + (ly >> 6);
      if (bank < 8) {
        p = layer2->ram + (bank << 14) + ((ly & 63) << 8);
        // The ninth bit of the scroll does nothing with 256 pixels
        lx = ZX_SPECTRUM_NEXT_L2_SCROLL_X(layer2->scroll) & 0xff;
        lx1 = ZX_SPECTRUM_NEXT_CLIP_X1(clip);
        lx2 = ZX_SPECTRUM_NEXT_CLIP_X2(clip) + 1;
      }
    }
  }

  // Half a pixel more of the ULA: each word of the list gets the halves that it shows
  if (fine) {
    const uint32_t w0 = l[0];
    for (uint32_t i = 0; i < 255; ++i) l[i] = (l[i] >> 16) | (l[i + 1] << 16);
    l[255] = (l[255] >> 16) | (w0 << 16);
  }

  // The words of the 256 pixels from run + 1 on
  uint32_t* const run = buf++;
  for (uint32_t x = 0; x < 256;) {
    uint32_t e = 256;
    uint32_t part = 0;
    if (x < x1) e = x1;
    else if (x < x2) {
      e = x2;
      part |= ZX_NEXT_PART_ULA;
    }
    if (x < lx1) {
      if (lx1 < e) e = lx1;
    }
    else if (x < lx2) {
      if (lx2 < e) e = lx2;
      part |= ZX_NEXT_PART_L2;
    }
    const uint32_t n = e - x;
    switch (part) {
      case ZX_NEXT_PART_ULA:
        if (!blend) {
          buf = zx_next_layer_out(buf, l, ux + x, n, false);
          break;
        }
        // The ULA on its own is not shown when the layers are added up
        [[fallthrough]];
      case 0:
        for (uint32_t i = 0; i < n; ++i) *buf++ = fb;
        break;
      case ZX_NEXT_PART_L2:
        buf = zx_next_mix_l2(buf, p, lx + x, offset, n, fb);
        break;
      default:
        switch (order) {
          case 2: case 4: case 5:
            buf = zx_next_mix_under(buf, l, ux + x, p, lx + x, offset, n, up, t, fbClear);
            break;
          case ZX_SPECTRUM_NEXT_BLEND:
            buf = zx_next_mix_blend<false>(buf, l, ux + x, p, lx + x, offset, n, up, t, fb9, fb);
            break;
          case ZX_SPECTRUM_NEXT_BLEND_5:
            buf = zx_next_mix_blend<true>(buf, l, ux + x, p, lx + x, offset, n, up, t, fb9, fb);
            break;
          default:
            buf = zx_next_mix_over(buf, l, ux + x, p, lx + x, offset, n);
            break;
        }
        break;
    }
    x = e;
  }

  // The first two halves are in the words of the run
  const uint32_t w0 = run[1];
  run[0] = COMPOSABLE_RAW_RUN | (w0 << 16);
  run[1] = (512 - 3) | (w0 & 0xffff0000);
  return buf;
}

void __not_in_flash_func(zx_prepare_scanvideo_scanline_layers)(
  struct scanvideo_scanline_buffer *scanline_buffer,
  uint32_t y,
  uint32_t frame,
  uint8_t* screenPtr,
  uint8_t* attrPtr,
  uint8_t borderColor,
  uint32_t video,
  uint32_t nextVideo,
  uint8_t* loresPtr,
  uint32_t ulaScroll,
  uint32_t ulaClip,
  const zx_next_layer2_t* layer2
) {
  uint32_t* buf = scanline_buffer->data;
  // The border is as it is without the layers, but when they are added up
  const uint32_t control = layer2->control;
  const bool mix = (control & ZX_SPECTRUM_NEXT_L2_ON) || ZX_SPECTRUM_NEXT_PRIORITIES(control) >= ZX_SPECTRUM_NEXT_BLEND;
  const uint32_t format = ZX_SPECTRUM_NEXT_VIDEO_FORMAT(nextVideo);
  const uint32_t hci = ZX_SPECTRUM_VIDEO_HIRES_INK(video);
  const uint32_t c = video & ZX_SPECTRUM_VIDEO_HIRES ? 0x40 | ((7 - hci) << 3) | hci : (borderColor << 3) | borderColor;
  const uint32_t bcw = zxd_next_colour_words[ZX_SPECTRUM_NEXT_PRIORITIES(control) >= ZX_SPECTRUM_NEXT_BLEND ?
    ZX_SPECTRUM_NEXT_FALLBACK : zx_next_paper(video, format, c, true)];

#if DISPLAY_BORDER_PIXELS_LEFT_BLANK
  buf = single_color_run(buf, DISPLAY_BORDER_PIXELS_LEFT_BLANK << 1, 0);
#endif
  if (y < (24) || y >= (24 + 192)) {
    buf = single_color_run(
      buf,
      (DISPLAY_BORDER_PIXELS
          - DISPLAY_BORDER_PIXELS_LEFT_BLANK
          - DISPLAY_BORDER_PIXELS_RIGHT_BLANK ) << 1
      , bcw);
  }
  else {
    buf = single_color_run(buf, DISPLAY_BORDER_PIXELS_LEFT_COLORED << 1, bcw);
    const uint32_t v = y - 24;
    uint32_t* l = scanline_buffer->data + scanline_buffer->data_max - 256;
    uint32_t x = 0;
    bool fine = false;
    if (video & ZX_SPECTRUM_VIDEO_LORES) {
      zx_next_layer_lores(l, v, loresPtr, video, nextVideo);
    }
    else {
      uint32_t ly = v + ZX_SPECTRUM_NEXT_ULA_SCROLL_Y(ulaScroll);
      // The sum is up to 446
      if (ly >= 192) ly -= 192;
      if (ly >= 192) ly -= 192;
      zx_next_layer_ula(l, ly, frame, screenPtr, attrPtr, video, nextVideo);
      x = ZX_SPECTRUM_NEXT_ULA_SCROLL_X(ulaScroll);
      fine = ZX_SPECTRUM_NEXT_ULA_FINE(ulaScroll);
    }
    // The clip window: the pixels from x1 to x2 of the lines from y1 to y2. When x2 is left of x1
    // the loops below show nothing of the window.
    uint32_t x1 = ZX_SPECTRUM_NEXT_CLIP_X1(ulaClip);
    uint32_t x2 = ZX_SPECTRUM_NEXT_CLIP_X2(ulaClip) + 1;
    if (v < ZX_SPECTRUM_NEXT_CLIP_Y1(ulaClip) || v > ZX_SPECTRUM_NEXT_CLIP_Y2(ulaClip)) x1 = x2 = 256;
    if (mix) {
      buf = zx_next_layers_mix(buf, l, x, fine, x1, x2, v, layer2);
    }
    else {
      // The first two halves are in the words of the run
      const uint32_t first = x1 ? ZX_NEXT_LAYER_FALLBACK : (fine ? (l[x & 255] >> 16) | (l[(x + 1) & 255] << 16) : l[x & 255]);
      const uint32_t fw = (zxd_next_colour_words[first & 0xffff] & 0xffff) | (zxd_next_colour_words[first >> 16] << 16);
      *buf++ = COMPOSABLE_RAW_RUN | (fw << 16);
      *buf++ = (512 - 3) | (fw & 0xffff0000);
      const uint32_t fb = zxd_next_colour_words[ZX_SPECTRUM_NEXT_FALLBACK];
      uint32_t i = 1;
      for (; i < x1; ++i) *buf++ = fb;
      if (i < x2) {
        buf = fine ? zx_next_layer_out(buf, l, x + i, x2 - i, true) : zx_next_layer_out(buf, l, x + i, x2 - i, false);
        i = x2;
      }
      for (; i < 256; ++i) *buf++ = fb;
    }
  }
  if (y >= 24 && y < 24 + 192) {
    buf = single_color_run(buf, DISPLAY_BORDER_PIXELS_RIGHT_COLORED << 1, bcw);
  }
#if DISPLAY_BORDER_PIXELS_RIGHT_BLANK
  buf = single_color_run(buf, DISPLAY_BORDER_PIXELS_RIGHT_BLANK << 1, 0);
#endif
  buf = end_run(buf);

  scanline_buffer->data_used = buf - scanline_buffer->data;
  scanline_buffer->status = SCANLINE_OK;
}

void __not_in_flash_func(zx_prepare_scanvideo_blankline)(
  struct scanvideo_scanline_buffer *scanline_buffer
) {
  uint32_t* buf = scanline_buffer->data;
  buf = single_color_run(buf, DISPLAY_WIDTH_PIXELS, 0);
  buf = end_run(buf);  
  scanline_buffer->data_used = buf - scanline_buffer->data;
  scanline_buffer->status = SCANLINE_OK;  
}

// ---- The layers for the render loop

// The registers of the layers and the RAM, from zx_scanvideo_next_layers
static ZxSpectrumNextReg* zxd_next_reg = 0;
static const uint8_t* zxd_next_ram = 0;
// The longest line of the layers in the frame zxd_layers_frame, in cycles
static uint32_t zxd_layers_cycles = 0;
static uint32_t zxd_layers_frame = 0;

void zx_scanvideo_next_layers(ZxSpectrumNextReg* nextReg, const uint8_t* ram) {
  zxd_next_reg = nextReg;
  zxd_next_ram = ram;
  // SysTick of this core counts the cycles of a line of the layers down, see zxSpectrumLayersLineCycles
  systick_hw->rvr = 0x00ffffff;
  systick_hw->cvr = 0;
  systick_hw->csr = 0x5; // On, with the clock of the processor
}

// A line of the layers, which is timed. The first line of a frame gives the longest line of the
// frame before it to the menu.
void __not_in_flash_func(zx_prepare_scanvideo_scanline_next_layers)(
  struct scanvideo_scanline_buffer *scanline_buffer,
  uint32_t y,
  uint32_t frame,
  uint8_t* screenPtr,
  uint8_t* attrPtr,
  uint8_t borderColor,
  uint32_t video,
  uint32_t nextVideo,
  uint8_t* loresPtr
) {
  const uint32_t t0 = systick_hw->cvr;
  ZxSpectrumNextReg* nextReg = zxd_next_reg;
  const zx_next_layer2_t layer2 = {
    nextReg->layerControl(),
    nextReg->l2Scroll(),
    nextReg->l2Clip(),
    zxd_next_ram,
    nextReg->ulaPalettes()
  };
  zx_prepare_scanvideo_scanline_layers(scanline_buffer, y, frame, screenPtr, attrPtr, borderColor, video, nextVideo, loresPtr,
    nextReg->ulaScroll(), nextReg->ulaClip(), &layer2);
  const uint32_t t = (t0 - systick_hw->cvr) & 0x00ffffff;
  if (frame != zxd_layers_frame) {
    if (zxd_layers_cycles) zxSpectrumLayersLineCycles = zxd_layers_cycles;
    zxd_layers_cycles = 0;
    zxd_layers_frame = frame;
  }
  if (t > zxd_layers_cycles) zxd_layers_cycles = t;
}
