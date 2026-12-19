// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#include "ZxSpectrumBuiltinTapes.h"

// The bytes and the table, made by the build (see builtin_tapes.cmake). Without it there are none.
#ifdef ZX_SPECTRUM_BUILTIN_TAPES
#include "zx_builtin_tapes.h"
#else
#define ZX_SPECTRUM_BUILTIN_TAPE_COUNT 0
static const ZxSpectrumBuiltinTape zx_builtin_tape_table[1] = { { 0, 0, 0 } };
#endif

uint32_t zx_spectrum_builtin_tapes() {
  return ZX_SPECTRUM_BUILTIN_TAPE_COUNT;
}

const ZxSpectrumBuiltinTape* zx_spectrum_builtin_tape(uint32_t i) {
  return i < ZX_SPECTRUM_BUILTIN_TAPE_COUNT ? &zx_builtin_tape_table[i] : 0;
}

const ZxSpectrumBuiltinTape* zx_spectrum_builtin_tape(const char* name) {
  for (uint32_t i = 0; i < ZX_SPECTRUM_BUILTIN_TAPE_COUNT; ++i) {
    const char* a = zx_builtin_tape_table[i].name;
    const char* b = name;
    while (*a) {
      char c = *b;
      if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
      if (c != *a) break;
      ++a;
      ++b;
    }
    if (!*a && !*b) return &zx_builtin_tape_table[i];
  }
  return 0;
}
