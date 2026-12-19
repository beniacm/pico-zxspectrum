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

// With the flags and the other things of ZxSpectrumNextReg.h: the colours of the ULA palette
// of the ZX Spectrum Next, ULANext attributes and LoRes, which is in the RAM page at loresPtr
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
);

// As above, when ZX_SPECTRUM_VIDEO_LAYERS is set: the line of zx_prepare_scanvideo_scanline_layers
// with the registers that zx_scanvideo_next_layers gave. It is timed for the menu, see
// zxSpectrumLayersLineCycles in ZxSpectrum.h.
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
);

// What a line of the layers needs of Layer 2, from ZxSpectrumNextReg.h
typedef struct {
  uint32_t control;     // layerControl
  uint32_t scroll;      // l2Scroll
  uint32_t clip;        // l2Clip
  const uint8_t* ram;   // The 8 banks of 16K of RAM, one after the other
  const uint16_t* ula;  // ulaPalettes, for the colours that are added up
} zx_next_layer2_t;

// As above, when ZX_SPECTRUM_VIDEO_LAYERS is set: the ULA with the scroll and the clip window
// of ZxSpectrumNextReg.h, and Layer 2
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
);

// Set a colour of the ULA palette of the ZX Spectrum Next that is shown, index 0 to 255,
// or the fallback colour with index 256, or a colour of the Layer 2 palette that is shown,
// index 257 to 512. The colour is RRRGGGBBB with the flags ZX_SPECTRUM_NEXT_COLOUR_TRANSPARENT
// and ZX_SPECTRUM_NEXT_COLOUR_PRIORITY
void __not_in_flash_func(zx_scanvideo_next_colour)(
  uint32_t index,
  uint32_t rgb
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

#ifdef __cplusplus
// The registers of the Next and its RAM, the 8 banks of 16K, for the lines of the layers.
// Called by the render loop on its core, before the first line: it starts SysTick there too.
class ZxSpectrumNextReg;
void zx_scanvideo_next_layers(ZxSpectrumNextReg* nextReg, const uint8_t* ram);
#endif
