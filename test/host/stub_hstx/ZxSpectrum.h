// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

// For test_hstx_text.cpp: what ZxHstxRenderLoop.cpp of the Next image takes from the board and the core
#include "pico/stdlib.h"
#include "ZxNextConfig.h"
#include <stdint.h>
class ZxSpectrum {};
void test_wfe();
inline void tight_loop_contents() {}
#undef __wfe
#undef __sev
#undef __dmb
#define __wfe test_wfe
#define __sev()
#define __dmb()
#ifndef __scratch_x
#define __scratch_x(n)
#endif
#ifndef __scratch_y
#define __scratch_y(n)
#endif
