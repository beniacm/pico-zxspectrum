// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// (for test_settings.cpp)
#pragma once
#include <stddef.h>
#include "ZxSpectrumVideoDriverEnum.h"
#include "ZxSpectrumAudioDriverEnum.h"
struct zx_spectrum_video_driver_t { zx_spectrum_audio_driver_enum_t (*audio_default)(); };
inline zx_spectrum_video_driver_t* getZxSpectrumVideoDriver(zx_spectrum_video_driver_enum_t) { static zx_spectrum_video_driver_t d = { NULL }; return &d; }
inline bool isZxSpectrumVideoDriverInstalled(zx_spectrum_video_driver_enum_t) { return true; }
inline uint32_t videoDriverIndex() { return 1; }
