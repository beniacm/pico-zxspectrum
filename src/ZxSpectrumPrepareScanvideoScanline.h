// SPDX-License-Identifier: MIT
// Copyright (c) 2026 fruit-bat
#pragma once

#include "pico/stdlib.h"
#include "pico/scanvideo.h"
#include "ZxSpectrumAudioDriverEnum.h"

#ifdef __cplusplus
extern "C" {
#endif

void __not_in_flash_func(zx_prepare_scanvideo_scanline)(
  struct scanvideo_scanline_buffer *scanline_buffer, 
  uint32_t y, 
  uint32_t frame,
  uint8_t* screenPtr,
  uint8_t* attrPtr,
  uint8_t borderColor
);

// As above, for the ZX_SPECTRUM_VIDEO_... flags of ZxSpectrumUlaPlus.h: the colours of the ULAplus palette,
// attrPtr laid out like the pixels (32 bytes for every line), and these bytes as more pixels (hi-res)
void __not_in_flash_func(zx_prepare_scanvideo_scanline_ex)(
  struct scanvideo_scanline_buffer *scanline_buffer, 
  uint32_t y, 
  uint32_t frame,
  uint8_t* screenPtr,
  uint8_t* attrPtr,
  uint8_t borderColor,
  uint32_t video
);

// Set a colour of the ULAplus palette, index 0 to 63 and colour as GGGRRRBB
void __not_in_flash_func(zx_scanvideo_ulaplus_colour)(
  uint32_t index,
  uint8_t grb
);

void __not_in_flash_func(zx_prepare_scanvideo_blankline)(
  struct scanvideo_scanline_buffer *scanline_buffer
);

#ifdef __cplusplus
}
#endif
