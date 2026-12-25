// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once
// SysTick with the clock of the test
#include <stdint.h>
extern uint32_t test_cycles();
struct TestCvr { operator uint32_t() const { return 0u - test_cycles(); } void operator=(uint32_t) {} };
struct TestSysTick { uint32_t rvr, csr; TestCvr cvr; };
extern TestSysTick test_systick;
#define systick_hw (&test_systick)
