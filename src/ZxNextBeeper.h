// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once
// The beeper filter of the Next tier (ZxSpectrumNext.cpp): two filters of the level of the
// beeper, one round for each 4 T-states at 3.5 MHz: x -= x >> s, x += c (s 6 and 10).
#include <stdint.h>

// n rounds of x -= x >> s, x += c, with the same result as one round at a time: while x >> s
// stays the same, each round adds the same, so those rounds are added at once; when it adds
// nothing, x has settled and stays.
static inline int32_t zxNextFilterRounds(int32_t x, uint32_t n, uint32_t s, int32_t c) {
  const int32_t span = (int32_t)1 << s;
  // Settled (as the filters are often): no round changes it
  if (c == (x >> s)) return x;
  // A few rounds (a step of the Z80 has about 8): one by one, two at a time
  if (n <= 16) {
    for (; n >= 2; n -= 2) { x += c - (x >> s); x += c - (x >> s); }
    if (n) x += c - (x >> s);
    return x;
  }
  while (n) {
    const int32_t q = x >> s;
    const int32_t d = c - q;
    if (d == 0) return x;
    // Far from settled a round leaves this x >> s after a few rounds: rounds one by one, up to
    // 8 of them, four at a time
    if (d >= (span >> 2) || d <= -(span >> 2)) {
      uint32_t k = n < 8 ? n : 8;
      n -= k;
      for (; k >= 4; k -= 4) { x += c - (x >> s); x += c - (x >> s); x += c - (x >> s); x += c - (x >> s); }
      for (; k; --k) x += c - (x >> s);
      continue;
    }
    uint32_t m = d > 0 ? (uint32_t)((q * span + span - 1 - x) / d) + 1 : (uint32_t)((x - q * span) / -d) + 1;
    if (m > n) m = n;
    x += (int32_t)m * d;
    n -= m;
  }
  return x;
}

// The rounds of T more T-states (f: the T-states not yet filtered), with j +1 or -1 the level now
static inline void zxNextBeeperFilter(int32_t& buzzer, int32_t& buzzerl, int32_t& f, int32_t T, int32_t j) {
  f += T;
  if (f > 4) {
    const uint32_t n = (uint32_t)(f - 1) >> 2;
    f -= (int32_t)(4 * n);
    buzzer = zxNextFilterRounds(buzzer, n, 6, j * 95);
    buzzerl = zxNextFilterRounds(buzzerl, n, 10, j * 1024);
  }
}
