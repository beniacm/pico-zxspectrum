// SPDX-License-Identifier: MIT
// Copyright (c) 2026 fruit-bat
#pragma once

// A line of the Spectrum picture in the token format of pico_scanvideo, with the screen mode that
// is shown. Used by the VGA render loop, and by the DVI renderer of the RP2350 (ZxHstxRenderLoop),
// which turns the tokens into pixels, so that both have the same code for the modes.

#include "ZxSpectrum.h"
#include "ZxSpectrumPrepareScanvideoScanline.h"

// The screen mode that is shown. When port 0x7FFD shows the screen of RAM page 7 the Next shows
// it as a standard screen, without the Timex modes of port 0xFF, which are for RAM page 5 only.
// A mode of the mode group of ULAplus has its own RAM page and stays. Radastan mode takes its
// screen from bit 0 of port 0xFF all the same.
static inline __attribute__((always_inline)) uint32_t zx_shown_video(ZxSpectrum &zxSpectrum) {
  const uint32_t video = zxSpectrum.nextReg()->video();
  if (!zxSpectrum.shadowScreen() || (video & ZX_SPECTRUM_VIDEO_PAGE)) return video;
  const uint32_t timex = ZX_SPECTRUM_VIDEO_EXT | ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_INK;
  return video & ~(video & ZX_SPECTRUM_VIDEO_LORES ? timex : timex | ZX_SPECTRUM_VIDEO_SCREEN1);
}

// Line y of the 240 (the paper from line 24 on), with the border colour of that line.
// screenPtr and attrPtr are those of the standard screen. The border colour is read in each
// call below (not once before), as the VGA loop of round 4b did, so the Pico 1 image stays the same.
static inline __attribute__((always_inline)) void zx_prepare_scanvideo_line(
  struct scanvideo_scanline_buffer *scanline_buffer,
  ZxSpectrum &zxSpectrum,
  uint32_t y,
  uint32_t frame_num,
  unsigned char* screenPtr,
  unsigned char* attrPtr
) {
  if (const uint32_t video = zx_shown_video(zxSpectrum)) {
    unsigned char* p = screenPtr;
    if (video & ZX_SPECTRUM_VIDEO_PAGE) p = zxSpectrum.memPtr(video & ZX_SPECTRUM_VIDEO_PAGE7 ? 7 : 5);
    // The second screen is 0x2000 above the first one
    unsigned char* s = video & ZX_SPECTRUM_VIDEO_SCREEN1 ? p + 0x2000 : p;
    unsigned char* a = video & ZX_SPECTRUM_VIDEO_EXT ? p + 0x2000 : s + (32 * 24 * 8);
    if (video & ZX_SPECTRUM_VIDEO_NEXT) {
      // LoRes is in RAM page 5. The layers are in a function of their own, so that this loop is the
      // same for the other lines.
      if (video & ZX_SPECTRUM_VIDEO_LAYERS) {
        zx_prepare_scanvideo_scanline_next_layers(
          scanline_buffer, 
          y, 
          frame_num,
          s,
          a,
          zxSpectrum.borderColour(y),
          video,
          zxSpectrum.nextReg()->nextVideo(),
          zxSpectrum.memPtr(5)
        );
      }
      else {
        zx_prepare_scanvideo_scanline_next(
          scanline_buffer, 
          y, 
          frame_num,
          s,
          a,
          zxSpectrum.borderColour(y),
          video,
          zxSpectrum.nextReg()->nextVideo(),
          zxSpectrum.memPtr(5)
        );
      }
    }
    else {
      zx_prepare_scanvideo_scanline_ex(
        scanline_buffer, 
        y, 
        frame_num,
        s,
        a,
        zxSpectrum.borderColour(y),
        video
      );
    }
  }
  else { 
    zx_prepare_scanvideo_scanline(
      scanline_buffer, 
      y, 
      frame_num,
      screenPtr,
      attrPtr,
      zxSpectrum.borderColour(y)
    );
  }
}
