// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#include "ZxStatsLine.h"

#include <stdio.h>
#include <string.h>

// A time in us as ms: 7.1, 20.0, 143 (from 100 ms on without the tenth), at most 9999
static const char* zx_stats_ms(char* b, uint32_t n, uint32_t us) {
  const uint32_t t = us > 9999000 ? 99990 : (us + 50) / 100;
  if (t < 1000) snprintf(b, n, "%lu.%lu", (unsigned long)(t / 10), (unsigned long)(t % 10));
  else snprintf(b, n, "%lu", (unsigned long)(t / 10));
  return b;
}

static const char* zx_stats_span(char* b, uint32_t n, const ZxStatsSpan& s, uint32_t count) {
  char t[3][8];
  snprintf(b, n, "%s/%s/%s", zx_stats_ms(t[0], sizeof(t[0]), s.min), zx_stats_ms(t[1], sizeof(t[1]), s.sum / count),
    zx_stats_ms(t[2], sizeof(t[2]), s.max));
  return b;
}

// A count: 0 to 9999, then 12k, 3456k, 99M
static const char* zx_stats_n(char* b, uint32_t n, uint32_t v) {
  if (v < 10000) snprintf(b, n, "%lu", (unsigned long)v);
  else if (v < 10000000) snprintf(b, n, "%luk", (unsigned long)(v / 1000));
  else snprintf(b, n, "%luM", (unsigned long)(v / 1000000));
  return b;
}

static const char* zx_stats_count(char* b, uint32_t n, const ZxStatsCount& c) {
  char t[3][8];
  snprintf(b, n, "%s/%s/%s", zx_stats_n(t[0], sizeof(t[0]), c.second), zx_stats_n(t[1], sizeof(t[1]), c.ten), zx_stats_n(t[2], sizeof(t[2]), c.total));
  return b;
}

static const char* zx_stats_mhz(char* b, uint32_t n, uint32_t khz) {
  const uint32_t t = (khz + 50) / 100;
  if (t % 10) snprintf(b, n, "%lu.%lu", (unsigned long)(t / 10), (unsigned long)(t % 10));
  else snprintf(b, n, "%lu", (unsigned long)(t / 10));
  return b;
}

uint32_t zxStatsText(char* to, const ZxStatsValues& v) {
  char a[24], b[24];
  const uint32_t size = ZX_STATS_COLS + 1;
  uint32_t n = 0;
  const auto add = [&](int k) { n += k < 0 ? 0 : (uint32_t)k; if (n > size - 1) n = size - 1; };
  to[0] = 0;
  if (v.frames) {
    // Frames a second from the mean time of a frame
    const uint32_t mean = v.frame.sum / v.frames;
    const uint32_t f = mean ? (10000000u + mean / 2) / mean : 0;
    add(snprintf(to, size, "%lu.%lu/%lufps %sms cpu %s ", (unsigned long)(f / 10), (unsigned long)(f % 10), (unsigned long)v.display,
      zx_stats_span(a, sizeof(a), v.frame, v.frames), zx_stats_span(b, sizeof(b), v.work, v.frames)));
  }
  else add(snprintf(to, size, "0/%lufps no frame ended ", (unsigned long)v.display));
  if (v.capKhz && v.capKhz < v.khz) add(snprintf(to + n, size - n, "%lu/", (unsigned long)((v.capKhz + 500) / 1000)));
  add(snprintf(to + n, size - n, "%sMHz", zx_stats_mhz(b, sizeof(b), v.khz)));
  // These two whole or not at all
  if (v.extra && n + 1 + strlen(v.extra) < size) add(snprintf(to + n, size - n, " %s", v.extra));
  if (snprintf(a, sizeof(a), " free %lu.%luK", (unsigned long)(v.freeRam / 1024), (unsigned long)(v.freeRam % 1024 * 10 / 1024)) < (int)(size - n)) add(snprintf(to + n, size - n, "%s", a));
  return n;
}

uint32_t zxStatsEvents(char* to, const ZxStatsValues& v) {
  char a[24], b[24], c[24];
  const uint32_t size = ZX_STATS_COLS + 1;
  int n = snprintf(to, size, "1s/10s/all miss %s late %s snd gap %s", zx_stats_count(a, sizeof(a), v.missed),
    zx_stats_count(b, sizeof(b), v.late), zx_stats_count(c, sizeof(c), v.sound));
  if (v.hasCut && n < (int)size) n += snprintf(to + n, size - n, " cut %s", zx_stats_count(a, sizeof(a), v.cut));
  return n < (int)size ? n : size - 1;
}

void zxStatsBitmap(uint8_t* bits, const char* text, const uint8_t* font) {
  bool end = false;
  for (uint32_t x = 0; x < ZX_STATS_COLS; ++x) {
    const uint8_t c = end ? 0 : (uint8_t)text[x];
    if (!c) end = true;
    const uint8_t* const f = font + (c < 32 || c > 127 ? 0 : (c - 32) * 8);
    for (uint32_t y = 0; y < ZX_STATS_ROWS; ++y) bits[y * ZX_STATS_COLS + x] = f[y];
  }
}
