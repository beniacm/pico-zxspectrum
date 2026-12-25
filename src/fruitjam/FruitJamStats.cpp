// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#include "FruitJamStats.h"
#include "FruitJamAudio.h"
#include "FruitJamNext.h"
#include "ZxHstxRenderLoop.h"
#include "ZxStatsLine.h"
#include "PicoFontCushion.h"
#include "pico/stdlib.h"
#include <string.h>

volatile bool fj_stats_on;
bool fj_stats_skip;

static uint8_t fj_stats_bits[ZX_STATS_HEIGHT * ZX_STATS_COLS];   // (core 1 reads it: in the RAM)
static char fj_stats_line[ZX_STATS_LINES][ZX_STATS_COLS + 1];
static ZxStatsValues fj_stats;

static void fj_stats_draw(const char* a, const char* b) {
  zxStatsBitmap(fj_stats_bits, a, PicoFontCushion);
  zxStatsBitmap(fj_stats_bits + ZX_STATS_ROWS * ZX_STATS_COLS, b, PicoFontCushion);
}

static void fj_stats_clear() {
  fj_stats.frames = 0;
  fj_stats.frame.clear();
  fj_stats.work.clear();
}

void fj_stats_set(bool on) {
  if (on == fj_stats_on) return;
  if (!on) {
    ZxHstxRenderLoopOverlay(0);
    fj_stats_on = false;
    fj_stats_line[0][0] = fj_stats_line[1][0] = 0;
    return;
  }
  const ZxHstxRenderStats v = ZxHstxRenderLoopStats(false);
  fj_stats.missed.begin(v.missedLines);
  fj_stats.late.begin(fj_next_ring().renderMissed);
  fj_stats.sound.begin(fruitJamAudioStats().underruns);
  fj_stats_clear();
  fj_stats_skip = true;
  // Until the first second is over: what the numbers are
  fj_stats_draw("fps: machine/display; min/mean/max ms of a frame, cpu: work in it; CPU speed",
    "events in 1 s/10 s/since on: lines missed, lines late, sound gaps (blocks)");
  fj_stats_on = true;
  ZxHstxRenderLoopOverlay(fj_stats_bits);
}

void fj_stats_frame(uint32_t frameUs, uint32_t workUs) {
  if (fj_stats_skip) { fj_stats_skip = false; return; }
  fj_stats.frame.add(frameUs);
  fj_stats.work.add(workUs);
  ++fj_stats.frames;
}

void fj_stats_second(uint32_t displayFrames, uint32_t khz, uint32_t freeRam) {
  uint32_t cap, capMin;
  bool capAuto;
  fj_next_cap_get(&cap, &capMin, &capAuto, false);
  fj_stats.missed.take(ZxHstxRenderLoopStats(false).missedLines);
  fj_stats.late.take(fj_next_ring().renderMissed);
  fj_stats.sound.take(fruitJamAudioStats().underruns);
  fj_stats.display = displayFrames;
  fj_stats.khz = khz;
  fj_stats.capKhz = cap;
  fj_stats.freeRam = freeRam;
  // (This image does not count samples left out: hasCut stays false)
  zxStatsText(fj_stats_line[0], fj_stats);
  zxStatsEvents(fj_stats_line[1], fj_stats);
  fj_stats_draw(fj_stats_line[0], fj_stats_line[1]);
  fj_stats_clear();
}

void fj_stats_key(const hid_keyboard_report_t* report, const hid_keyboard_report_t* prev) {
  if (report->modifier) return;   // (left Ctrl or Alt: quick save and load 7)
  bool now = false, was = false;
  for (uint32_t i = 0; i < 6; ++i) {
    now |= report->keycode[i] == HID_KEY_F7;
    was |= prev->keycode[i] == HID_KEY_F7;
  }
  if (now && !was) fj_stats_set(!fj_stats_on);
}

const char* fj_stats_text(uint32_t line) { return fj_stats_line[line]; }

// For the menu (ZxSpectrumMenu.cpp)
bool zx_menu_stats() { return fj_stats_on; }
void zx_menu_stats_next() { fj_stats_set(!fj_stats_on); }
