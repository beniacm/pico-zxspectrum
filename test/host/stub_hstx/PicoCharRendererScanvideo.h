// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

#include "pico/scanvideo.h"
#define PCS_ROWS 30
void pcw_prepare_scanvideo_scanline_80(struct scanvideo_scanline_buffer* sb, uint32_t y, uint32_t frame);
