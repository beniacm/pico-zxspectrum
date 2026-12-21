// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* pico/time.h for test_jobs.c: a clock that the test moves on (see test_jobs.c). */
#pragma once
#include <stdint.h>
typedef uint64_t absolute_time_t;
extern uint64_t fake_us;
static inline absolute_time_t get_absolute_time(void) { return fake_us; }
static inline uint32_t to_ms_since_boot(absolute_time_t t) { return (uint32_t)(t / 1000); }
static inline uint32_t time_us_32(void) { return (uint32_t)(fake_us += 5); }
static inline void sleep_us(uint64_t us) { fake_us += us; }
