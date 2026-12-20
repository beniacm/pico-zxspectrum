// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

// The 8 MB of PSRAM (APS6404L) of the Adafruit Fruit Jam on chip select 1 of the QMI (GPIO 47).
// After fj_psram_init() it is in the address space at FJ_PSRAM_BASE (through the cache of the XIP)
// and at FJ_PSRAM_BASE_NOCACHE (past the cache).

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FJ_PSRAM_BASE 0x11000000u
#define FJ_PSRAM_BASE_NOCACHE 0x15000000u
#define FJ_PSRAM_CS_PIN 47

typedef struct {
  bool found;          // The chip answered with the ID of a known good die
  uint8_t id[8];       // What the chip sent for the read ID command (0x9F): MF ID, KGD, EID ...
  uint32_t size;       // Bytes, found by looking for where the addresses repeat
  uint32_t clkdiv;     // The divider of the system clock for the clock of the PSRAM
  bool tested;         // fj_psram_test() has run
  bool testOk;         // and found no error
  uint32_t testBytes;  // The bytes it wrote and read back
  uint32_t writeKBs;   // KB a second written past the cache, in 32 bit words
  uint32_t readKBs;    // KB a second read past the cache, in 32 bit words
} fj_psram_info_t;

// Find the chip and set up the QMI for it at the current system clock. True if it was found.
bool fj_psram_init();

// Set the timing again for the current system clock (after the clock has changed)
void fj_psram_retime();

// Write and read back a part of the PSRAM, not the first `keep` bytes, and time it
bool fj_psram_test(uint32_t keep);

const fj_psram_info_t* fj_psram_info();

#ifdef __cplusplus
}
#endif
