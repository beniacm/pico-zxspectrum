// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// The statistics line (ZxStatsLine.h): its numbers, its text, the bitmap and the pixels
#include "unity.h"
#include "ZxStatsLine.h"
#include "PicoFontCushion.h"
#include <string.h>
#include <initializer_list>

void setUp(void) {}
void tearDown(void) {}

static ZxStatsValues steady() {
  ZxStatsValues v;
  memset(&v, 0, sizeof(v));
  v.frame.clear();
  v.work.clear();
  for (uint32_t i = 0; i < 50; ++i) { v.frame.add(i == 7 ? 21312 : i == 8 ? 18688 : 20000); v.work.add(7000 + i * 10); ++v.frames; }
  v.display = 50;
  v.khz = 28000;
  v.freeRam = 11160;
  return v;
}

static void test_span() {
  ZxStatsSpan s;
  s.clear();
  s.add(20000); s.add(19900); s.add(143000);
  TEST_ASSERT_EQUAL(19900, s.min);
  TEST_ASSERT_EQUAL(143000, s.max);
  TEST_ASSERT_EQUAL(182900, s.sum);
  s.add(0xffffff00u);   // (no wrap: a machine stopped for more than an hour)
  TEST_ASSERT_EQUAL_UINT32(0xffffffffu, s.sum);
}

static void test_count() {
  ZxStatsCount c;
  c.begin(1000);
  c.take(1003);
  TEST_ASSERT_EQUAL(3, c.second); TEST_ASSERT_EQUAL(3, c.total);
  c.take(1003);
  TEST_ASSERT_EQUAL(0, c.second); TEST_ASSERT_EQUAL(3, c.ten); TEST_ASSERT_EQUAL(3, c.total);
  // The window: the last ten seconds, against a plain sum
  c.begin(77);
  uint32_t now = 77, all[40];
  for (uint32_t i = 0; i < 40; ++i) {
    all[i] = i % 7 == 3 ? i * 100 : i & 1;
    now += all[i];
    c.take(now);
    uint32_t ten = 0;
    for (uint32_t k = i < 9 ? 0 : i - 9; k <= i; ++k) ten += all[k];
    TEST_ASSERT_EQUAL(all[i], c.second); TEST_ASSERT_EQUAL(ten, c.ten); TEST_ASSERT_EQUAL(now - 77, c.total);
  }
  // A second beyond the ring's 16 bits: the window holds 65535 of it and lets go of the same
  c.begin(0);
  c.take(100000);
  TEST_ASSERT_EQUAL(100000, c.second); TEST_ASSERT_EQUAL(65535, c.ten);
  for (uint32_t i = 0; i < 10; ++i) c.take(100000);
  TEST_ASSERT_EQUAL(0, c.ten); TEST_ASSERT_EQUAL(100000, c.total);
  c.begin(0xfffffffeu);
  c.take(1);
  TEST_ASSERT_EQUAL(3, c.second); TEST_ASSERT_EQUAL(3, c.total);
}

static void test_text_steady() {
  char t[ZX_STATS_COLS + 1];
  ZxStatsValues v = steady();
  zxStatsText(t, v);
  TEST_ASSERT_EQUAL_STRING("50.0/50fps 18.7/20.0/21.3ms cpu 7.0/7.2/7.5 28MHz free 10.8K", t);
  v.khz = 3500; v.capKhz = 28000;
  zxStatsText(t, v);
  TEST_ASSERT_NOT_NULL(strstr(t, " 3.5MHz "));
  v.khz = 28000; v.capKhz = 21400; v.extra = "mix";
  zxStatsText(t, v);
  TEST_ASSERT_NOT_NULL(strstr(t, " 21/28MHz "));
  TEST_ASSERT_NOT_NULL(strstr(t, "MHz mix free 10.8K"));
}

// One long frame: the mean hardly moves, the largest shows it; a Pentagon has 20.5 ms
static void test_text_stall() {
  char t[ZX_STATS_COLS + 1];
  ZxStatsValues v = steady();
  v.frame.clear(); v.work.clear(); v.frames = 0;
  for (uint32_t i = 0; i < 43; ++i) { v.frame.add(i == 20 ? 143000 : 20480); v.work.add(9000); ++v.frames; }
  zxStatsText(t, v);
  TEST_ASSERT_EQUAL_STRING("42.9/50fps 20.5/23.3/143ms cpu 9.0/9.0/9.0 28MHz free 10.8K", t);
}

static void test_text_stopped() {
  char t[ZX_STATS_COLS + 1];
  ZxStatsValues v = steady();
  v.frames = 0; v.frame.clear(); v.work.clear();
  zxStatsText(t, v);
  TEST_ASSERT_EQUAL_STRING("0/50fps no frame ended 28MHz free 10.8K", t);
}

static void test_events() {
  char t[ZX_STATS_COLS + 1];
  ZxStatsValues v = steady();
  zxStatsEvents(t, v);
  TEST_ASSERT_EQUAL_STRING("1s/10s/all miss 0/0/0 late 0/0/0 snd gap 0/0/0", t);
  v.missed.begin(0); v.missed.take(12); v.missed.take(15);
  for (uint32_t i = 0; i < 9; ++i) v.missed.take(15);
  v.sound.begin(5); v.sound.take(7);
  v.hasCut = true;
  v.cut.begin(0); v.cut.take(56789);
  zxStatsEvents(t, v);
  TEST_ASSERT_EQUAL_STRING("1s/10s/all miss 0/3/15 late 0/0/0 snd gap 2/2/2 cut 56k/56k/56k", t);
}

// The largest numbers there can be: cut off at the end, nothing written after it
static void test_text_long() {
  char t[ZX_STATS_COLS + 1 + 16];
  ZxStatsValues v = steady();
  v.frames = 1; v.display = 0xffffffffu; v.khz = v.freeRam = 0xffffffffu; v.capKhz = 0xfffffffeu;
  v.frame.clear(); v.frame.add(0xffffffffu); v.work.clear(); v.work.add(0xffffffffu);
  v.extra = "mix"; v.hasCut = true;
  for (ZxStatsCount* c : { &v.missed, &v.late, &v.sound, &v.cut }) c->second = c->ten = c->total = 9999999;
  for (uint32_t line = 0; line < 2; ++line) {
    memset(t, 0x55, sizeof(t));
    const uint32_t n = line ? zxStatsEvents(t, v) : zxStatsText(t, v);
    TEST_ASSERT_LESS_OR_EQUAL(ZX_STATS_COLS, n);
    TEST_ASSERT_EQUAL(n, strlen(t));
    for (uint32_t i = ZX_STATS_COLS + 1; i < sizeof(t); ++i) TEST_ASSERT_EQUAL_HEX8(0x55, t[i]);
  }
  TEST_ASSERT_EQUAL(ZX_STATS_COLS, strlen(t));   // (the counts are longer than the line here)
  // A bad second of a heavy game: all of it has room
  v = steady();
  v.capKhz = 21400; v.extra = "mix"; v.hasCut = true;
  v.frame.max = 143000; v.work.max = 141000;
  v.missed.second = 312; v.missed.ten = 3120; v.missed.total = 9999; v.late.second = 1234; v.late.ten = 9876; v.late.total = 56789;
  v.sound.second = 9; v.sound.ten = 99; v.sound.total = 999; v.cut.second = 123; v.cut.ten = 1234; v.cut.total = 12345;
  zxStatsText(t, v);
  TEST_ASSERT_EQUAL_STRING("50.0/50fps 18.7/20.0/143ms cpu 7.0/7.2/141 21/28MHz mix free 10.8K", t);
  zxStatsEvents(t, v);
  TEST_ASSERT_EQUAL_STRING("1s/10s/all miss 312/3120/9999 late 1234/9876/56k snd gap 9/99/999 cut 123/1234/12k", t);
}

static void test_pixels() {
  static uint8_t bits[ZX_STATS_ROWS * ZX_STATS_COLS + 4];
  static uint32_t line[ZX_STATS_COLS * 4 + 1];
  memset(bits, 0x55, sizeof(bits));
  zxStatsBitmap(bits, "A1 \xff~", PicoFontCushion);
  for (uint32_t i = 0; i < 4; ++i) TEST_ASSERT_EQUAL_HEX8(0x55, bits[ZX_STATS_ROWS * ZX_STATS_COLS + i]);
  const char shown[] = "A1  ~";
  for (uint32_t y = 0; y < ZX_STATS_ROWS; ++y) {
    line[ZX_STATS_COLS * 4] = 0x12345678;
    zxStatsPixels(bits, y, (uint16_t*)line);
    TEST_ASSERT_EQUAL_HEX32(0x12345678, line[ZX_STATS_COLS * 4]);
    for (uint32_t x = 0; x < ZX_STATS_COLS * 8; ++x) {
      const uint32_t c = x / 8 < 5 ? shown[x / 8] : ' ';
      const bool on = PicoFontCushion[(c - 32) * 8 + y] & (0x80 >> (x & 7));
      TEST_ASSERT_EQUAL_HEX16(on ? 0xffff : 0, ((uint16_t*)line)[x]);
    }
  }
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_span);
  RUN_TEST(test_count);
  RUN_TEST(test_text_steady);
  RUN_TEST(test_text_stall);
  RUN_TEST(test_text_stopped);
  RUN_TEST(test_events);
  RUN_TEST(test_text_long);
  RUN_TEST(test_pixels);
  return UNITY_END();
}
