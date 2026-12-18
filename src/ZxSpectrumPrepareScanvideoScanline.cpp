// SPDX-License-Identifier: MIT
// Copyright (c) 2026 fruit-bat
#include "ZxSpectrumPrepareScanvideoScanline.h"
#include "pico/scanvideo/composable_scanline.h"
#include "ZxSpectrumDisplay.h"
#include "ZxSpectrumUlaPlus.h"

#define VGA_RGB_555(r,g,b) ((r##UL<<0)|(g##UL<<6)|(b##UL << 11))
#define VGA_BGYR_1111(r,g,b,y) ((y##UL<<2)|(r##UL<<3)|(g##UL<<1)|b##UL)
#define VGA_RGBY_1111(r,g,b,y) ((y##UL<<3)|(r##UL<<2)|(g##UL<<1)|b##UL)
#define VGA_RGB_332(r,g,b) ((r##UL<<5)|(g##UL<<2)|b##UL)
#define VGA_RGB_222(r,g,b) ((r##UL<<4)|(g##UL<<2)|b##UL)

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

void __not_in_flash_func(zx_scanvideo_ulaplus_colour)(uint32_t index, uint8_t grb) {
  const uint32_t g = grb >> 5;
  const uint32_t r = (grb >> 2) & 7;
  // The missing lowest blue bit is the OR of the other two
  const uint32_t b = ((grb & 3) << 1) | ((grb | (grb >> 1)) & 1);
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
#else
  // Scale 3 bits to 5 by repeating the bits
  const uint32_t cw = ((r << 2) | (r >> 1)) | (((g << 2) | (g >> 1)) << 6) | (((b << 2) | (b >> 1)) << 11);
#endif
  zxd_ulaplus_colour_words[index & 63] = X2(cw);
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

// Always inlined, so that there is a copy of the code for each value of ulaPlus and hiRes that it is used with
static inline __attribute__((always_inline)) void zx_prepare_scanline(
  struct scanvideo_scanline_buffer *scanline_buffer,
  uint32_t y, 
  uint32_t frame,
  uint8_t* screenPtr,
  uint8_t* attrPtr,
  uint8_t borderColor,
  const bool ulaPlus,
  const bool hiRes,
  const uint32_t video
) {
  uint32_t* buf = scanline_buffer->data;
  uint32_t hcw[2] = {0, 0}; // The paper and ink colour words of hi-res
  uint32_t bcw;
  if (hiRes) {
    // Hi-res is a bright ink on its complement as paper, from the second CLUT of ULAplus
    const uint32_t hci = ZX_SPECTRUM_VIDEO_HIRES_INK(video);
    hcw[0] = ulaPlus ? zxd_ulaplus_colour_words[16 + 8 + 7 - hci] : zxd_colour_words[8 + 7 - hci];
    hcw[1] = ulaPlus ? zxd_ulaplus_colour_words[16 + hci] : zxd_colour_words[8 + hci];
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
    const int m = ulaPlus ? 0 : (frame >> 5) & 1; // ULAplus has no flash
    
    if (hiRes) {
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
      if (ulaPlus) {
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
  zx_prepare_scanline(scanline_buffer, y, frame, screenPtr, attrPtr, borderColor, false, false, 0);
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
      zx_prepare_scanline(scanline_buffer, y, frame, screenPtr, attrPtr, borderColor, true, true, video);
    }
    else {
      zx_prepare_scanline(scanline_buffer, y, frame, screenPtr, attrPtr, borderColor, false, true, video);
    }
  }
  else if (ulaPlus) {
    zx_prepare_scanline(scanline_buffer, y, frame, screenPtr, attrPtr, borderColor, true, false, video);
  }
  else {
    zx_prepare_scanline(scanline_buffer, y, frame, screenPtr, attrPtr, borderColor, false, false, video);
  }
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
