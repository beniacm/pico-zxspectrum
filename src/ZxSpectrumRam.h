// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

#include <stdint.h>

// The RAM of the emulated machine: banks of 16K, bank n is the pages 2n and 2n + 1 of 8K of ZxSpectrumMmu.h.
#define ZX_SPECTRUM_RAM_BANK_SIZE (1 << 14)
#define ZX_SPECTRUM_RAM_BANKS 8

// Where the RAM is. Without ZX_SPECTRUM_RAM_FROM_PLATFORM the 128K are an array in ZxSpectrum, as
// they always were (the Pico 1 boards). A board that defines ZX_SPECTRUM_RAM_FROM_PLATFORM=1 gives
// them with this function (the default, in ZxSpectrum.cpp, is an array in the RAM of the Pico); it is
// asked once, when the machine is made, for bank 0. The 8 banks must be one after the other
// (bank n at bank 0 + n * 16K): the MMU, Layer 2 and the snapshots read across banks from bank 0.
uint8_t* zx_spectrum_ram_bank(uint32_t bank);

// Page n of 8K: the half of bank n / 2
static inline uint8_t* zx_spectrum_ram_page(uint32_t page) {
  return zx_spectrum_ram_bank(page >> 1) + ((page & 1) << 13);
}
