// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// (for test_settings.cpp)
#pragma once
#include <stdint.h>
#include <stdio.h>
#include "SdCardFatFsSpi.h"
class FatFsSpiOutputStream {
  FILE* _f;
public:
  FatFsSpiOutputStream(SdCardFatFsSpi*, const char* n) : _f(fopen(n, "wb")) {}
  ~FatFsSpiOutputStream() { if (_f) fclose(_f); }
  bool closed() { return !_f; }
  int32_t write(uint8_t* b, uint32_t n) { return (int32_t)fwrite(b, 1, n, _f); }
};
