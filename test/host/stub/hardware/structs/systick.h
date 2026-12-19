// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// Host stand-in for SysTick: the count goes down by 1000 at every read
#pragma once
#include <stdint.h>
struct HostSysTick {
  uint32_t csr, rvr;
  struct Cvr {
    uint32_t v = 0x00ffffff;
    operator uint32_t() { v = (v - 1000) & 0x00ffffff; return v; }
    Cvr& operator=(uint32_t x) { v = x; return *this; }
  } cvr;
};
static HostSysTick hostSysTick;
static HostSysTick* const systick_hw = &hostSysTick;
