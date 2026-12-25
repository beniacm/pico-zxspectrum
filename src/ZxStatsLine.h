// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

// Two lines of statistics on the picture: the numbers of the past second, their text, the text as a
// bitmap, and the bitmap as pixels. Nothing here knows the board (fruitjam/FruitJamStats.cpp does).
// The text and the bitmap are made once a second; the renderer only turns the bits of one line into
// pixels (zxStatsPixels), for the 16 lines of the text.

#include <stdint.h>
#include <string.h>

#define ZX_STATS_COLS 90    // Characters: 720 pixels
#define ZX_STATS_ROWS 8     // Lines of a character
#define ZX_STATS_LINES 2    // Lines of text
#define ZX_STATS_HEIGHT (ZX_STATS_ROWS * ZX_STATS_LINES)
#define ZX_STATS_WINDOW 10  // Seconds of the longer window of the counts

// Smallest, mean and largest of a time in us
struct ZxStatsSpan {
  uint32_t min, max, sum;
  void clear() { min = 0xffffffffu; max = 0; sum = 0; }
  void add(uint32_t v) {
    if (v < min) min = v;
    if (v > max) max = v;
    sum = sum + v < sum ? 0xffffffffu : sum + v;
  }
};

// A count that only goes up: what the past second added, the past ten seconds (or fewer, after the
// start), and all since the start of the statistics. take() is for once a second
struct ZxStatsCount {
  uint32_t start, last, second, ten, total;
  uint16_t ring[ZX_STATS_WINDOW];   // The seconds (at most 65535 each)
  uint16_t at;
  void begin(uint32_t now) { memset(this, 0, sizeof(*this)); start = last = now; }
  void take(uint32_t now) {
    second = now - last;
    total = now - start;
    last = now;
    const uint16_t c = second > 65535 ? 65535 : second;
    ten = ten - ring[at] + c;
    ring[at] = c;
    at = at + 1 < ZX_STATS_WINDOW ? at + 1 : 0;
  }
};

struct ZxStatsValues {
  uint32_t frames;          // Frames of the emulated machine in the second (those with a time)
  ZxStatsSpan frame;        // The time from the end of one to the end of the next
  ZxStatsSpan work;         // The part of it the emulator needed (the rest it waited for the display)
  uint32_t display;         // Frames of the display in the second
  uint32_t khz;             // The CPU speed the program has set
  uint32_t capKhz;          // The speed it gets when that is less, or 0
  ZxStatsCount missed;      // Lines the display repeated because they were not there
  ZxStatsCount late;        // Lines drawn before the CPU had got to them
  ZxStatsCount sound;       // Blocks of sound that were not there in time (silence was sent)
  ZxStatsCount cut;         // Samples left out, because there was no room for them
  bool hasCut;              // The machine counts these
  uint32_t freeRam;         // Bytes
  const char* extra;        // Shown before the free RAM (blending on, for example), or 0
};

// The text (at most ZX_STATS_COLS characters and the 0); returns its length. The free RAM
// and extra are left out when there is no room, the rest is cut off at the end
uint32_t zxStatsText(char* to, const ZxStatsValues& v);
// The second line: the counts, each for the last second / the last ten / since the start
uint32_t zxStatsEvents(char* to, const ZxStatsValues& v);

// A line of text as a bitmap (ZX_STATS_ROWS * ZX_STATS_COLS bytes), a byte for 8 pixels, the highest bit at the left. font: 8 bytes for each
// character from the space on (96 characters)
void zxStatsBitmap(uint8_t* bits, const char* text, const uint8_t* font);

// One row of the bitmap (of all the lines of text, one after the other) to 720 pixels of 16 bits, white on black. px is aligned to 4 bytes
static inline __attribute__((always_inline)) void zxStatsPixels(const uint8_t* bits, uint32_t row, uint16_t* px) {
  const uint8_t* b = bits + row * ZX_STATS_COLS;
  uint32_t* w = (uint32_t*)px;
  // Two pixels a word, the left one in the low half (bit n of c as 16 bits: all ones or 0)
#define ZX_STATS_2(n) (((uint32_t)((int32_t)(c << (32 - (n))) >> 31) & 0xffffu) | ((uint32_t)((int32_t)(c << (33 - (n))) >> 31) & 0xffff0000u))
  for (uint32_t i = 0; i < ZX_STATS_COLS; ++i) {
    const uint32_t c = *b++;
    w[0] = ZX_STATS_2(8);
    w[1] = ZX_STATS_2(6);
    w[2] = ZX_STATS_2(4);
    w[3] = ZX_STATS_2(2);
    w += 4;
  }
#undef ZX_STATS_2
}
