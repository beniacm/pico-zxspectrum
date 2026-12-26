// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* pico/time.h for test/remote: the clock of the PC, in microseconds. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <time.h>
#include <unistd.h>
typedef uint64_t absolute_time_t;
static inline absolute_time_t get_absolute_time(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  static uint64_t t0;
  const uint64_t n = (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
  if (!t0) t0 = n;
  return n - t0;
}
static inline uint32_t to_ms_since_boot(absolute_time_t t) { return (uint32_t)(t / 1000); }
static inline uint32_t time_us_32(void) { return (uint32_t)get_absolute_time(); }
static inline absolute_time_t make_timeout_time_ms(uint32_t ms) { return get_absolute_time() + (uint64_t)ms * 1000u; }
static inline bool time_reached(absolute_time_t t) { return get_absolute_time() >= t; }
static inline void sleep_us(uint64_t us) { usleep((useconds_t)us); }
static inline void sleep_ms(uint32_t ms) { usleep(ms * 1000); }
