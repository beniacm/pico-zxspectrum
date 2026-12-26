// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// The statistics line in the renderer for the HSTX (ZxHstxRenderLoop.cpp as the Next image has it): the
// renderer runs against a display that takes a line every 64 us, with a line source of a given cost.
#include "unity.h"
#include "ZxHstxRenderLoop.h"
#include "FruitJamHstx.h"
#include "ZxStatsLine.h"
#include "PicoFontCushion.h"
#include "hardware/structs/systick.h"
#include "pico/scanvideo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LINE 21504u   // Cycles of a line (two on the screen) at 336 MHz

uint16_t zxNextOut565[512];
TestSysTick test_systick;
static uint64_t now;                 // The clock
static uint32_t mode, fillNext;
static hstx_fill_t fillFn;
static uint32_t sourceCost, sourceCalls, otherCost, stopFrame;
static bool asked[288];   // The lines of the area the source was asked for
static struct { const uint16_t* px; uint32_t kind; } sending[2];
static uint16_t screen[HSTX_LINES_MAX][HSTX_PIXELS];   // The last frame that has been sent
struct Stop {};

uint32_t test_cycles() { return (uint32_t)now; }

static uint32_t modeLines() { return mode ? 240 : 288; }
// When line n starts to go out: a frame is 312.5 (262.5) lines, the blanking first
static uint64_t startOf(uint32_t n) {
  const uint32_t l = modeLines();
  const uint32_t whole = mode ? 525 : 625;
  return (uint64_t)(n / l) * whole * LINE / 2 + (whole - 2 * l) * LINE / 2 + (uint64_t)(n % l) * LINE;
}

// The interrupts that are due: line n is asked for a line before it starts to go out, and the pixels of a
// line are taken when it has gone out
static void display() {
  while (now >= startOf(fillNext) - LINE) {
    const uint32_t n = fillNext;
    if (n >= 2) {
      const uint32_t s = n - 2;   // This one has been sent
      const auto& e = sending[s & 1];
      uint16_t* const d = screen[s % modeLines()];
      for (uint32_t i = 0; i < HSTX_PIXELS; ++i) d[i] = !e.px ? 0 : e.kind == HSTX_LINE_WIDE ? e.px[i] : e.kind == HSTX_LINE_NARROW ? e.px[i / 2] : e.px[0];
      if (s + 1 == stopFrame * modeLines()) throw Stop();
    }
    fillFn(n);
    ++fillNext;
  }
}

bool hstx_init() { return true; }
void hstx_start(hstx_mode_t m) { mode = m; fillNext = 0; now = 0; sending[0].px = sending[1].px = 0; }
hstx_mode_t hstx_mode() { return (hstx_mode_t)mode; }
uint32_t hstx_lines() { return modeLines(); }
void hstx_set_fill(hstx_fill_t f) { fillFn = f; }
void hstx_line_set(uint32_t n, const uint16_t* px, uint32_t kind) { sending[n & 1] = { px, kind }; }
void hstx_line_repeat(uint32_t n) { sending[n & 1] = sending[(n - 1) & 1]; }
uint32_t hstx_fill_next() { now += otherCost; display(); return fillNext; }
bool hstx_line_far(uint32_t n, uint32_t lines) { now += otherCost; display(); return n >= fillNext && startOf(n) - LINE >= now + (uint64_t)lines * LINE; }
uint32_t hstx_sent_lines() { return fillNext > 1 ? fillNext - 2 : 0; }
bool hstx_restart_needed() { return false; }
void hstx_restart() {}
hstx_stats_t hstx_stats() { hstx_stats_t s; memset(&s, 0, sizeof(s)); return s; }
void test_wfe() { const uint64_t t = startOf(fillNext) - LINE; if (t > now) now = t; display(); }
bool set_sys_clock_khz(uint32_t, bool) { return true; }
void sleep_ms(uint32_t) {}
void pcw_prepare_scanvideo_scanline_80(struct scanvideo_scanline_buffer* sb, uint32_t, uint32_t) { sb->data[0] = 0xc001u | 0x155u << 16; sb->data[1] = 637; }

// The Z80 as in fruitjam/FruitJamNext.cpp: it takes its lines at a pace of its own into a ring of 16, waits when that
// is full, and stops once for a while (work of the main loop). The line source waits for its line while it may
extern bool zx_hstx_can_wait();
static bool z80On;
static uint64_t z80At, z80StopAt, z80Stop;
static uint32_t z80Line, z80Head, z80Tail, z80Late, z80First;
static uint8_t z80Ring[16];
#define Z80_LINES 311u    // of the 128K
#define Z80_COST 3700u    // Cycles for a line: the 3.4 ms for a frame that the board shows in the 128K's menu
static void z80Run() {
  while (z80At <= now) {
    if (z80StopAt && z80At >= z80StopAt) { z80At += z80Stop; z80StopAt = 0; continue; }
    if (z80Line < 256) {
      if (z80Head - z80Tail >= 16) { z80At = now + 1; return; }
      z80Ring[z80Head++ % 16] = z80Line;
    }
    z80Line = z80Line + 1 < Z80_LINES ? z80Line + 1 : 0;
    z80At += Z80_COST;
  }
}
static void z80Wait(uint32_t nl) {
  while (true) {
    z80Run();
    if (z80Head != z80Tail) {
      const int32_t d = (int8_t)(uint8_t)(z80Ring[z80Tail % 16] - nl);
      if (d <= 0) {
        ++z80Tail;
        if (d == 0) return;
        continue;
      }
    }
    if (!zx_hstx_can_wait()) {
      // (not those of the start)
      if (fillNext > z80First * 240) ++z80Late;
      return;
    }
  }
}

// A line of the area: its number in all pixels
static uint32_t source(uint32_t nl, uint32_t, uint16_t* px) {
  ++sourceCalls;
  asked[nl] = true;
  if (z80On) z80Wait(nl);
  now += sourceCost;
  for (uint32_t i = 0; i < HSTX_PIXELS / 2; ++i) px[i] = 0x1000 + nl;
  return HSTX_PIXELS / 2;
}

struct Result { uint32_t missed, calls; };
static Result runFrames(uint32_t m, uint32_t frames, uint32_t cost, const uint8_t* text, bool menu = false) {
  static ZxSpectrum zx;
  static ZxSpectrumMenu win;
  static volatile uint f;
  static bool showMenu;
  static volatile bool toggle;
  showMenu = menu;
  toggle = false;
  sourceCost = cost;
  // What the renderer itself takes for a line; with the text more for each line than its lines need
  otherCost = text ? 600 : 300;
  stopFrame = frames;
  sourceCalls = 0;
  memset(screen, 0x77, sizeof(screen));
  ZxHstxRenderLoopSource(source);
  ZxHstxRenderLoopStartMode(m);
  ZxHstxRenderLoopOverlay(text);
  const uint32_t before = ZxHstxRenderLoopStats(false).missedLines;
  // (the queue starts empty only once: a change of the mode empties it)
  ZxHstxRenderLoopMode(m);
  try { ZxHstxRenderLoop(zx, f, showMenu, toggle, win); } catch (Stop&) {}
  return { ZxHstxRenderLoopStats(false).missedLines - before, sourceCalls };
}

static uint8_t bits[ZX_STATS_HEIGHT * ZX_STATS_COLS];

void setUp(void) { zxStatsBitmap(bits, "50.0/50fps The quick brown fox", PicoFontCushion); zxStatsBitmap(bits + ZX_STATS_ROWS * ZX_STATS_COLS, "1s/10s/all jumps over", PicoFontCushion); }
void tearDown(void) {}

static void checkFrame(uint32_t top, uint32_t textAt, bool half = false) {
  const uint32_t lines = modeLines();
  for (uint32_t y = 0; y < lines; ++y) {
    uint32_t want[HSTX_PIXELS / 2];
    if (y - textAt < ZX_STATS_HEIGHT) {
      zxStatsPixels(bits, y - textAt, (uint16_t*)want);
    }
    else {
      const int32_t al = (int32_t)y - (int32_t)top;
      uint32_t c = al < 0 ? 0 : al > 255 ? 255 : al;
      if (half) c &= ~1u;
      for (uint32_t& w : want) w = (0x1000 + c) * 0x10001u;
    }
    char s[24];
    snprintf(s, sizeof(s), "line %u", (unsigned)y);
    TEST_ASSERT_EQUAL_HEX16_ARRAY_MESSAGE((uint16_t*)want, screen[y], HSTX_PIXELS, s);
  }
}

// The renderer keeps its state (static), so each case is a process of its own
static int argCase;
static void test_case() {
  switch (argCase) {
    case 0: {   // Off: the picture as before
      const Result r = runFrames(0, 5, 8000, 0);
      TEST_ASSERT_EQUAL(0, r.missed);
      checkFrame(16, 1000);
      break;
    }
    case 1: {   // On at 720x576: the 16 lines below the area, nothing else changed, every line of the area drawn
      const Result r = runFrames(0, 5, 8000, bits);
      TEST_ASSERT_EQUAL(0, r.missed);
      TEST_ASSERT_GREATER_OR_EQUAL(5 * 256, r.calls);
      checkFrame(16, 272);
      break;
    }
    case 2: {   // 720x480: in the border below the paper
      const Result r = runFrames(1, 5, 8000, bits);
      TEST_ASSERT_EQUAL(0, r.missed);
      checkFrame((uint32_t)-8, 224);
      // The lines of the area under the text are taken from the machine too, which waits for that
      for (uint32_t i = 8; i < 248; ++i) TEST_ASSERT_TRUE(asked[i]);
      break;
    }
    case 3: {   // The menu: no text
      runFrames(0, 4, 8000, bits, true);
      for (uint32_t y = 256; y < 288; ++y) for (uint32_t x = 0; x < HSTX_PIXELS; ++x) TEST_ASSERT_EQUAL_HEX16(0, screen[y][x]);
      break;
    }
  }
}

// The dearest line of the area (in cycles) with which the renderer still misses no line in 20 frames
static uint32_t limitOf(uint32_t cost, const uint8_t* text) { return runFrames(0, 20, cost, text).missed; }

// 720x480 with the Z80, which stops for us microseconds at line at of the frame: the lines drawn before it got there
static uint32_t lateOf(uint32_t us, uint32_t at, const uint8_t* text) {
  z80On = true;
  z80First = 3;
  z80Stop = (uint64_t)us * 336;
  z80StopAt = (uint64_t)5 * 525 * LINE / 2 + (uint64_t)at * LINE;
  runFrames(1, 8, 2500, text);
  return z80Late;
}

int main(int argc, char** argv) {
  if (argc > 1 && argv[1][0] == 'z') {   // z <us> <text> <at>: the late lines
    if (argc > 4) { setUp(); printf("%u\n", (unsigned)lateOf(atoi(argv[2]), atoi(argv[4]), argv[3][0] == '1' ? bits : nullptr)); return 0; }
    return 1;
  }
  if (argc > 1 && argv[1][0] == 'm') {   // m <cost> <text>: the missed lines
    printf("%u\n", (unsigned)limitOf((uint32_t)atoi(argv[2]), argv[3][0] == '1' ? bits : (setUp(), nullptr)));
    return 0;
  }
  if (argc > 1) {
    argCase = atoi(argv[1]);
    UNITY_BEGIN();
    RUN_TEST(test_case);
    return UNITY_END();
  }
  int bad = 0;
  char c[600];
  for (int i = 0; i < 4; ++i) { snprintf(c, sizeof(c), "%s %d", argv[0], i); bad |= system(c); }
  // With the text the renderer must stand lines of the same cost as without it (the lead is made after its lines)
  const auto limit = [&](int text) {
    uint32_t lo = 15000, hi = 30000;
    while (hi - lo > 20) {
      const uint32_t mid = (lo + hi) / 2;
      snprintf(c, sizeof(c), "%s m %u %d", argv[0], (unsigned)mid, text);
      FILE* p = popen(c, "r");
      unsigned m = 1;
      if (fscanf(p, "%u", &m) != 1) m = 1;
      pclose(p);
      if (m) hi = mid; else lo = mid;
    }
    return lo;
  };
  // 720x480, the Z80 stopped for 1.5 ms at any place of a frame: no line is drawn before it got there, text or not
  // (the first three lines of the picture were given up before the blanking had begun)
  uint32_t late = 0;
  for (int text = 0; text < 2; ++text) for (int at = 0; at < 264; at += 8) {
    snprintf(c, sizeof(c), "%s z 1500 %d %d", argv[0], text, at);
    FILE* p = popen(c, "r");
    unsigned n = 1;
    if (fscanf(p, "%u", &n) != 1) n = 1;
    pclose(p);
    late += n;
  }
  printf("720x480, the Z80 stopped for 1.5 ms: %u lines late\n", (unsigned)late);
  if (late) bad = 1;
  const uint32_t off = limit(0), on = limit(1);
  printf("dearest line of the area with no line missed: %u cycles without the text, %u with it\n", (unsigned)off, (unsigned)on);
  // (300 of the difference are what the test takes more for each line)
  if (on + 400 < off) bad = 1;
  return bad ? 1 : 0;
}
