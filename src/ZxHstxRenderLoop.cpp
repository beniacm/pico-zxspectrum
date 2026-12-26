// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#include "ZxHstxRenderLoop.h"
#include "ZxSpectrum.h"
#if ZX_NEXT_RAM_PAGES
// The Next image draws all pictures (the plain Spectrum ones too) with the line function of the
// core, which reads the RAM through the page table; the plain line code is not used there.
#include "ZxSpectrumPrepareScanvideoScanline.h"
#else
#include "ZxSpectrumScanvideoLine.h"
#endif
#include "PicoCharRendererScanvideo.h"
#include "pico/scanvideo/composable_scanline.h"
#include "FruitJamHstx.h"
#include "hardware/clocks.h"
#include "hardware/structs/systick.h"
#include <string.h>
#if ZX_HSTX_OVERLAY
#include "ZxStatsLine.h"
#endif

// The system clock: 10 cycles for each pixel of 27 MHz
#define ZX_HSTX_SYS_KHZ 270000

// The area of the Next in the picture
#define ZX_HSTX_MARGIN ((HSTX_PIXELS - ZX_HSTX_AREA_PIXELS) / 2)  // 40 pixels at the left and the right
#define ZX_HSTX_TOP_576 16                                         // Lines above the area at 720x576
#define ZX_HSTX_TOP_480 (-8)                                       // At 720x480 the area starts 8 lines above the picture

zx_spectrum_audio_driver_enum_t ZxHstxRenderLoopAudioDefault() {
  return zx_spectrum_audio_driver_i2s_index;
}

#ifdef ZX_HSTX_CLOCK_INIT
// The board sets the clock (FruitJamClock.cpp: 336 MHz in the Next image of the Fruit Jam)
extern "C" void ZX_HSTX_CLOCK_INIT(void);
#endif

void ZxHstxRenderLoopInit() {
#ifdef ZX_HSTX_CLOCK_INIT
  ZX_HSTX_CLOCK_INIT();
#else
  set_sys_clock_khz(ZX_HSTX_SYS_KHZ, true);
  sleep_ms(10);
#endif
}

// ---- RRRGGGBBB to the pixels of the HSTX (RGB565)

// The 3 bits of a colour as 5 or 6, the bits repeated (as the Next does it on HDMI, to 8 bits)
#define ZX_HSTX_C5(c) ((((c) << 2) | ((c) >> 1)) & 0x1f)
#define ZX_HSTX_C6(c) ((((c) << 3) | (c)) & 0x3f)

// The Next image with ZX_NEXT_OUT_RGB565: the line function of the core gives the lines in RGB565
// with the border at the sides (360 or 720 pixels, ZX_NEXT_OUT_PAD 20) as they are sent; only the
// menu is turned from RRRGGGBBB here, with the table of the core
#if ZX_SPECTRUM_NEXT && ZX_NEXT_OUT_RGB565
#define ZX_HSTX_OUT565 1
static_assert(ZX_NEXT_OUT_PAD == ZX_HSTX_MARGIN / 2, "the core must give lines of 360 and 720 pixels");
#define ZX_HSTX_RGB zxNextOut565
#else
#define ZX_HSTX_OUT565 0
struct ZxHstxRgbTable {
  uint16_t w[512];
  constexpr ZxHstxRgbTable() : w() {
    for (uint32_t i = 0; i < 512; ++i) {
      w[i] = (uint16_t)((ZX_HSTX_C5(i >> 6) << 11) | (ZX_HSTX_C6((i >> 3) & 7) << 5) | ZX_HSTX_C5(i & 7));
    }
  }
};
// Not const, so that it is in RAM and not in the flash with the constants; in the scratch RAM of
// core 1 (which does the lookup), out of the way of core 0 and the DMA
static ZxHstxRgbTable __scratch_x("zx_hstx_rgb") zx_hstx_rgb;
#define ZX_HSTX_RGB zx_hstx_rgb.w
#endif

uint32_t ZxHstxRgb(uint32_t rgb9) { return ZX_HSTX_RGB[rgb9 & 511]; }

// Where the source puts the pixels of a line in the queue: after this many halfwords, so that
// the line can be turned into the pixels that are sent in place (zx_hstx_out)
#define ZX_HSTX_SRC_AT ZX_HSTX_MARGIN

// The n (320 or 640) pixels RRRGGGBBB at q + ZX_HSTX_SRC_AT to the pixels of the HSTX at q, in
// place: 320 pixels to 360 (sent twice each), 640 to 720, the border colours at the edges. The
// halfwords that are sent; q is aligned to 4 bytes. Only the low 9 bits of a pixel are used.
static uint32_t __not_in_flash_func(zx_hstx_out)(uint16_t* q, uint32_t n) {
  const uint16_t* const t = ZX_HSTX_RGB;
  const uint16_t* px = q + ZX_HSTX_SRC_AT;
  const uint32_t margin = n == ZX_HSTX_AREA_PIXELS ? ZX_HSTX_MARGIN : ZX_HSTX_MARGIN / 2;
  const uint32_t l = t[px[0] & 511];
  const uint32_t r = t[px[n - 1] & 511];
  // Forward: the pixel written is never after the one read
  uint16_t* o = q + margin;
  const uint32_t* p = (const uint32_t*)px;
  uint32_t* o32 = (uint32_t*)o;   // margin is even: o is aligned
  for (uint32_t i = 0; i < n / 8; ++i) {
    const uint32_t a = p[0], b = p[1], c = p[2], d = p[3];
    p += 4;
    o32[0] = t[a & 511] | (t[(a >> 16) & 511] << 16);
    o32[1] = t[b & 511] | (t[(b >> 16) & 511] << 16);
    o32[2] = t[c & 511] | (t[(c >> 16) & 511] << 16);
    o32[3] = t[d & 511] | (t[(d >> 16) & 511] << 16);
    o32 += 4;
  }
  const uint32_t l2 = l | (l << 16), r2 = r | (r << 16);
  uint32_t* m = (uint32_t*)q;
  for (uint32_t i = 0; i < margin / 2; ++i) m[i] = l2;
  m = o32;
  for (uint32_t i = 0; i < margin / 2; ++i) m[i] = r2;
  return n + 2 * margin;
}

// ---- The source of this stage: the lines of the VGA renderer

// The tokens of a line, as pico_scanvideo has them, and room for the list of the layers
// (zx_prepare_scanvideo_scanline_layers keeps it in the last 256 words)
#if ZX_NEXT_RAM_PAGES
// The Next image: only the menu (9 words for 2 characters: 362 words for 80)
static uint32_t zx_hstx_tokens[384];
#else
static uint32_t zx_hstx_tokens[1024];
#endif
static struct scanvideo_scanline_buffer zx_hstx_sb;

// n pixels from s to o
static inline __attribute__((always_inline)) uint16_t* zx_hstx_copy(uint16_t* o, const uint16_t* s, uint32_t n) {
  while (n >= 4) {
    const uint16_t a = s[0], b = s[1], c = s[2], d = s[3];
    o[0] = a; o[1] = b; o[2] = c; o[3] = d;
    o += 4; s += 4; n -= 4;
  }
  while (n--) *o++ = *s++;
  return o;
}

// n pixels of colour c
static inline __attribute__((always_inline)) uint16_t* zx_hstx_fill(uint16_t* o, uint32_t c, uint32_t n) {
  if (n && ((uintptr_t)o & 2)) { *o++ = c; --n; }
  const uint32_t c2 = c | (c << 16);
  uint32_t* w = (uint32_t*)o;
  while (n >= 8) {
    w[0] = c2; w[1] = c2; w[2] = c2; w[3] = c2;
    w += 4; n -= 8;
  }
  while (n >= 2) { *w++ = c2; n -= 2; }
  o = (uint16_t*)w;
  if (n) *o++ = c;
  return o;
}

// The tokens of a line to its 640 pixels. Pixels after the 640th (the black one at the end) are left out.
static uint32_t __not_in_flash_func(zx_hstx_decode)(const uint32_t* data, uint16_t* px) {
  const uint16_t* t = (const uint16_t*)data;
  uint16_t* o = px;
  uint16_t* const e = px + ZX_HSTX_AREA_PIXELS;
  while (o < e) {
    const uint32_t k = *t++;
    const uint32_t left = e - o;
    if (k == COMPOSABLE_RAW_RUN) {
      // The first pixel, the count less 3, the other pixels
      *o++ = t[0];
      uint32_t n = t[1] + 3 - 1;
      t += 2;
      const uint32_t m = n < left - 1 ? n : left - 1;
      if (m == 15) {
        // A cell of the Spectrum or two characters of the menu
        o[0] = t[0]; o[1] = t[1]; o[2] = t[2]; o[3] = t[3]; o[4] = t[4];
        o[5] = t[5]; o[6] = t[6]; o[7] = t[7]; o[8] = t[8]; o[9] = t[9];
        o[10] = t[10]; o[11] = t[11]; o[12] = t[12]; o[13] = t[13]; o[14] = t[14];
        o += 15;
      }
      else {
        o = zx_hstx_copy(o, t, m);
      }
      t += n;
    }
    else if (k == COMPOSABLE_COLOR_RUN) {
      const uint32_t c = t[0];
      const uint32_t n = t[1] + 3;
      t += 2;
      o = zx_hstx_fill(o, c, n < left ? n : left);
    }
    else if (k == COMPOSABLE_RAW_2P) {
      *o++ = *t++;
      if (o < e) *o++ = *t;
      ++t;
    }
    else if (k == COMPOSABLE_RAW_1P) {
      *o++ = *t++;
    }
    else {
      // The end of the line, or a token that is not made here
      break;
    }
  }
  // A line that is too short is filled with its last pixel
  if (o < e) zx_hstx_fill(o, o > px ? o[-1] : 0, e - o);
  return ZX_HSTX_AREA_PIXELS;
}

static ZxSpectrum* zx_hstx_zx;
volatile uint32_t zx_hstx_dbg_prep, zx_hstx_dbg_dec;
#if !ZX_NEXT_RAM_PAGES
static unsigned char* zx_hstx_screen;
static unsigned char* zx_hstx_attr;

// Line nl of the area of the Next. The VGA renderer has 240 lines with the paper from line 24 on,
// the area has it from line 32 on: line nl is line nl - 8 of the VGA renderer. The lines above and
// below those have the border colour of the first or the last line.
static uint32_t __not_in_flash_func(zx_hstx_spectrum_line)(uint32_t nl, uint32_t frame, uint16_t* px) {
  ZxSpectrum& zxSpectrum = *zx_hstx_zx;
  const int32_t vy = (int32_t)nl - 8;
  const uint32_t y = vy < 0 ? 0 : vy > 239 ? 239 : vy;

  // Ringo mode: the screens of RAM page 5 and 7 change every 4 lines
  const uint32_t fpf = zxSpectrum.flipsPerFrame();
  const bool ringoMode = fpf > 46 && fpf < 52;
  if (ringoMode) {
    zx_hstx_screen = zxSpectrum.memPtr(y & 4 ? 7 : 5);
    zx_hstx_attr = zx_hstx_screen + (32 * 24 * 8);
  }
  else if (nl == 0) {
    zx_hstx_screen = zxSpectrum.screenPtr();
    zx_hstx_attr = zx_hstx_screen + (32 * 24 * 8);
  }

  // The modes count FLASH in 32nds of the frames, it changes every 16 frames on the Spectrum
  const uint32_t t0 = systick_hw->cvr;
  zx_prepare_scanvideo_line(&zx_hstx_sb, zxSpectrum, y, frame << 1, zx_hstx_screen, zx_hstx_attr);
  const uint32_t t1 = systick_hw->cvr;
  const uint32_t r = zx_hstx_decode(zx_hstx_sb.data, px);
  const uint32_t t2 = systick_hw->cvr;
  zx_hstx_dbg_prep = (t0 - t1) & 0xffffff;
  zx_hstx_dbg_dec = (t1 - t2) & 0xffffff;
  return r;
}
#endif

// The menu: 80 x 30 characters in the lines 8 to 247 of the area, as on VGA
static uint32_t __not_in_flash_func(zx_hstx_menu_line)(uint32_t nl, uint32_t frame, uint16_t* px) {
  const uint32_t my = nl - 8;
  if (my >= PCS_ROWS * 8) {
    for (uint32_t i = 0; i < ZX_HSTX_AREA_PIXELS / 2; ++i) px[i] = 0;
    return ZX_HSTX_AREA_PIXELS / 2;
  }
  pcw_prepare_scanvideo_scanline_80(&zx_hstx_sb, my, frame << 1);
  return zx_hstx_decode(zx_hstx_sb.data, px);
}

// ---- The loop

static zx_hstx_line_source_t zx_hstx_source = 0;
volatile uint32_t zx_hstx_test_delay = 0;

// For a source that waits for its lines (the Next image: the lines the Z80 has reached, see
// FruitJamNext.cpp): the line being made, and the time the source waited in it (SysTick cycles,
// not counted as the time of the line)
static volatile uint32_t zx_hstx_ln;
volatile uint32_t zx_hstx_source_wait;
static uint16_t __attribute__((unused)) zx_hstx_edge[2];   // The border colour of the first and last line of the area

// The source may wait for its line while it is at least ZX_HSTX_WAIT_LINES ahead of the line the
// DMA takes next. A line the source then draws without waiting (from the registers of the line
// before) has the time of the lines in between: with 2 the heaviest lines (Layer 2 and many
// sprites, Chase H.Q.) were sometimes late and the display missed them.
#ifndef ZX_HSTX_WAIT_LINES
#define ZX_HSTX_WAIT_LINES 3
#endif
bool __not_in_flash_func(zx_hstx_can_wait)() {
#if ZX_SPECTRUM_NEXT
  // (in time, not in lines: at 720x480 the first line of the picture is one of the area, and the Z80 has the blanking
  // to get to it. Counted in lines, the first three were given up before the blanking had begun)
  return hstx_line_far(zx_hstx_ln, ZX_HSTX_WAIT_LINES);
#else
  return (int32_t)(zx_hstx_ln - hstx_fill_next()) >= ZX_HSTX_WAIT_LINES;
#endif
}

// ---- The queue of finished lines
//
// The renderer makes the lines ahead of the output, into this ring, already as the pixels that
// are sent (RGB565: 360 pixels for a line of 320, each sent twice, 720 for a line of 640, or one
// pixel for a line of one colour); the DMA of the HSTX reads them from here (zx_hstx_fill gives
// it the address shortly before the line goes out). So a slow line eats into the lead the
// renderer has built up (in the blanking, in the border lines and in lines that were fast)
// instead of being late. Each line has a header of two words: the line number (over all frames)
// and the number of pixels the source gave (320, 640, 1, or 0 for "the line before once more").
// A header with the number ZX_HSTX_Q_WRAP says that the rest up to the end of the ring is not
// used. The space of a line is free again only when the DMA has sent it (and every line that
// repeats it).
//
// The lead is limited to ZX_HSTX_LEAD lines after the line going out. The Next image (which takes
// the frame interrupt of the Z80 from its T-states) uses all the ring. The other images keep the
// lead as it was before the queue (3 lines): they take the frame interrupt from the display, and
// the line source reads the live screen.
#if ZX_SPECTRUM_NEXT
#define ZX_HSTX_Q_WORDS 4096
#define ZX_HSTX_LEAD 1000
#else
#define ZX_HSTX_Q_WORDS 2048
#define ZX_HSTX_LEAD 4
#endif
#define ZX_HSTX_Q_MAX (2 + HSTX_PIXELS / 2)   // The most words of a line
#define ZX_HSTX_Q_WRAP 0xffffffffu
static uint32_t zx_hstx_q[ZX_HSTX_Q_WORDS];
static volatile uint32_t zx_hstx_q_head;   // Words written, counted since the start (the renderer)
static volatile uint32_t zx_hstx_q_tail;   // Words free again (the interrupt: lines sent)
static uint32_t zx_hstx_q_scan;            // The next header the interrupt looks at
// The start (in words, counted since the start) of the line that the pixel entries of the lines
// n and n - 1 of the HSTX (n % 2) read, ZX_HSTX_Q_NONE for none: the space from the oldest of
// them on is not free yet
#define ZX_HSTX_Q_NONE 0xffffffffu
static uint32_t zx_hstx_q_ref[2] = { ZX_HSTX_Q_NONE, ZX_HSTX_Q_NONE };
static volatile uint32_t zx_hstx_q_missed; // Lines that were not there when they were needed (the line before was repeated)
static volatile uint32_t zx_hstx_q_lead_min = 0xffffffff;  // The least lead, in lines, since the last look
static volatile uint32_t zx_hstx_q_lead_frame_min;         // The same, for the frame before
static uint32_t zx_hstx_q_lead_cur = 0xffffffff;

// Words of the queue that a line takes after its header
static inline uint32_t zx_hstx_q_words(uint32_t w) {
  return w == 0 ? 0 : w == 1 ? 1 : w == ZX_HSTX_AREA_PIXELS ? HSTX_PIXELS / 2 : HSTX_PIXELS / 4;
}

// A line that is shown for a line that was not made in time: a copy of the line before, so that
// its space in the queue is not held (the renderer needs it to catch up)
// (The Next image: in the main RAM, so that the stack of core 0 has all of scratch Y: loading a
// .nex from the menu goes about 4K deep)
#if ZX_SPECTRUM_NEXT
static uint32_t zx_hstx_spare[HSTX_PIXELS / 2];
#else
static uint32_t __scratch_y("zx_hstx_spare") zx_hstx_spare[HSTX_PIXELS / 2];
#endif

// Line n (in the interrupt): the address of its pixels to the DMA list. Lines before it that
// are still in the queue were not needed (made too late).
static void __not_in_flash_func(zx_hstx_fill)(uint32_t n) {
  uint32_t scan = zx_hstx_q_scan;
  const uint32_t head = zx_hstx_q_head;
  uint32_t ref = ZX_HSTX_Q_NONE;
  bool found = false;
  while (scan != head) {
    const uint32_t pos = scan % ZX_HSTX_Q_WORDS;
    const uint32_t ln = zx_hstx_q[pos];
    if (ln == ZX_HSTX_Q_WRAP) {
      scan += ZX_HSTX_Q_WORDS - pos;
      continue;
    }
    const uint32_t w = zx_hstx_q[pos + 1];
    if ((int32_t)(ln - n) > 0) break;
    const uint32_t start = scan;
    scan += 2 + zx_hstx_q_words(w);
    if (ln == n) {
      const uint16_t* px = (const uint16_t*)&zx_hstx_q[pos + 2];
      if (w == 0) {
        // The line before once more (half the lines, see zx_hstx_half)
        hstx_line_repeat(n);
        ref = zx_hstx_q_ref[(n - 1) & 1];
      }
      else {
        hstx_line_set(n, px, w == 1 ? HSTX_LINE_SOLID : w == ZX_HSTX_AREA_PIXELS ? HSTX_LINE_WIDE : HSTX_LINE_NARROW);
        ref = start;
      }
      found = true;
      break;
    }
  }
  zx_hstx_q_scan = scan;
  if (!found) {
    // Not made yet: the line before once more
    zx_hstx_q_missed = zx_hstx_q_missed + 1;
    const uint32_t r = zx_hstx_q_ref[(n - 1) & 1];
    if (r == ZX_HSTX_Q_NONE) {
      // The line before is not in the queue (the spare line, or black)
      hstx_line_repeat(n);
    }
    else {
      // Copied out of the queue (line n - 1 is still being sent from there; it is not changed)
      const uint32_t pos = r % ZX_HSTX_Q_WORDS;
      const uint32_t w = zx_hstx_q[pos + 1];
      const uint32_t k = zx_hstx_q_words(w);
      const uint32_t* s = &zx_hstx_q[pos + 2];
      for (uint32_t i = 0; i < k; ++i) zx_hstx_spare[i] = s[i];
      hstx_line_set(n, (const uint16_t*)zx_hstx_spare, w == 1 ? HSTX_LINE_SOLID : w == ZX_HSTX_AREA_PIXELS ? HSTX_LINE_WIDE : HSTX_LINE_NARROW);
    }
    ref = ZX_HSTX_Q_NONE;
  }
  zx_hstx_q_ref[n & 1] = ref;
  // Free: all before the oldest line still read (line n - 1 may be going out now), or all that
  // has been looked at
  const uint32_t r0 = zx_hstx_q_ref[0], r1 = zx_hstx_q_ref[1];
  uint32_t keep = scan;
  if (r0 != ZX_HSTX_Q_NONE && (int32_t)(r0 - keep) < 0) keep = r0;
  if (r1 != ZX_HSTX_Q_NONE && (int32_t)(r1 - keep) < 0) keep = r1;
  zx_hstx_q_tail = keep;
}

// Half the lines (Next image only): when lines were missed in a frame, the next frames make only
// every second line of the area and show each of them twice, which is the same in every frame and
// so does not shake. It goes back to all lines when the lines it makes show that a whole frame would
// take less than 85 % of the time of a frame.
static bool zx_hstx_half;
static volatile uint32_t zx_hstx_half_frames;
#if ZX_SPECTRUM_NEXT
// About the time a line costs besides the source: the interrupt (about 150 cycles), and the
// lookup when the core does not give RGB565 (zx_hstx_out, about 1,700)
#define ZX_HSTX_CONVERT_CYCLES (ZX_HSTX_OUT565 ? 150 : 1850)
static uint32_t zx_hstx_half_missed;
static uint64_t zx_hstx_half_sum;
static uint32_t zx_hstx_half_n;
#endif

// Words free in the ring
static inline uint32_t zx_hstx_q_free() {
  return ZX_HSTX_Q_WORDS - (zx_hstx_q_head - zx_hstx_q_tail);
}

static volatile uint32_t zx_hstx_max_cycles;
static volatile uint32_t zx_hstx_skipped;     // Lines not made, because they were needed before they could be
static volatile uint32_t zx_hstx_max_source;   // The part of the source in the longest line
static volatile uint32_t zx_hstx_sum_cycles;   // All lines of the last frame
static uint32_t zx_hstx_sum;
// The times of each line of the area (control port "lineprof"): the source, summed and its
// longest, and the rest of the line (the conversion to HSTX words), summed
// (in bands of 16 lines)
uint32_t zx_hstx_lp_src[ZX_HSTX_AREA_LINES / 16];
uint16_t zx_hstx_lp_max[ZX_HSTX_AREA_LINES / 16];
uint32_t zx_hstx_lp_cnt[ZX_HSTX_AREA_LINES / 16];
uint32_t zx_hstx_lp_rest;
volatile bool zx_hstx_lp_reset;
static volatile uint32_t zx_hstx_max_cycles_all;
static volatile uint32_t zx_hstx_mode_request = 0xffffffff;
static uint32_t zx_hstx_start_mode = HSTX_MODE_720x576x50;

// The screen dump: 0 idle, 1 asked for, 2 copying in frame zx_hstx_dump_frame, 3 ready
static volatile uint32_t zx_hstx_dump_state;
static volatile uint32_t zx_hstx_dump_first;
static volatile uint32_t zx_hstx_dump_count;
static uint32_t zx_hstx_dump_frame;
static uint32_t zx_hstx_dump_mask;   // The lines of the dump that are there
#if ZX_HSTX_OUT565
// (in the scratch RAM of core 1, with its stack; the other images have the colour table there)
static uint16_t __scratch_x("zx_hstx_dump") zx_hstx_dump[ZX_HSTX_DUMP_LINES][HSTX_PIXELS];
#else
static uint16_t zx_hstx_dump[ZX_HSTX_DUMP_LINES][HSTX_PIXELS];
#endif

#if ZX_HSTX_OVERLAY
static_assert(ZX_HSTX_OUT565 && ZX_STATS_COLS * 8 == HSTX_PIXELS, "the text is made as pixels that are sent");
// The two lines of text. Below the area: their 16 lines take as much of the queue as 32 of 320 pixels, and there
// they are sent before the blanking, in which the lead for the next picture is made
#define ZX_HSTX_OVERLAY_576 (ZX_HSTX_TOP_576 + ZX_HSTX_AREA_LINES)
#define ZX_HSTX_OVERLAY_480 (ZX_HSTX_TOP_480 + 232)
static const uint8_t* volatile zx_hstx_overlay;
void ZxHstxRenderLoopOverlay(const uint8_t* bits) { zx_hstx_overlay = bits; }
#endif

void ZxHstxRenderLoopSource(zx_hstx_line_source_t source) {
  zx_hstx_source = source;
}

bool ZxHstxDumpRequest(uint32_t first, uint32_t count) {
  if (count == 0 || count > ZX_HSTX_DUMP_LINES || first + count > hstx_lines()) return false;
  zx_hstx_dump_state = 0;
  zx_hstx_dump_first = first;
  zx_hstx_dump_count = count;
  zx_hstx_dump_mask = 0;
  __dmb();
  zx_hstx_dump_state = 1;
  return true;
}

bool ZxHstxDumpReady() { return zx_hstx_dump_state == 3; }

const uint16_t* ZxHstxDumpLine(uint32_t i) { return zx_hstx_dump[i % ZX_HSTX_DUMP_LINES]; }

// The line as it is sent, as RRRGGGBBB
static void zx_hstx_dump_line(uint16_t* d, const uint16_t* px, uint32_t n) {
  for (uint32_t i = 0; i < ZX_HSTX_MARGIN; ++i) *d++ = px[0];
  if (n == ZX_HSTX_AREA_PIXELS) {
    for (uint32_t i = 0; i < n; ++i) *d++ = px[i];
  }
  else {
    for (uint32_t i = 0; i < n; ++i) { *d++ = px[i]; *d++ = px[i]; }
  }
  for (uint32_t i = 0; i < ZX_HSTX_MARGIN; ++i) *d++ = px[n - 1];
}

// The same for a line of the core in RGB565 (360 or 720 pixels with the border, or 1): back to
// RRRGGGBBB (the top 3 bits of each part; the core makes RGB565 by repeating them)
static inline uint16_t zx_hstx_565to9(uint32_t p) {
  return (uint16_t)((((p >> 13) & 7) << 6) | (((p >> 8) & 7) << 3) | ((p >> 2) & 7));
}
static void __attribute__((unused)) zx_hstx_dump_line565(uint16_t* d, const uint16_t* px, uint32_t n) {
  if (n == HSTX_PIXELS) {
    for (uint32_t i = 0; i < HSTX_PIXELS; ++i) d[i] = zx_hstx_565to9(px[i]);
  }
  else if (n == HSTX_PIXELS / 2) {
    for (uint32_t i = 0; i < HSTX_PIXELS / 2; ++i) d[2 * i] = d[2 * i + 1] = zx_hstx_565to9(px[i]);
  }
  else {
    for (uint32_t i = 0; i < HSTX_PIXELS; ++i) d[i] = zx_hstx_565to9(px[0]);
  }
}

ZxHstxRenderStats ZxHstxRenderLoopStats(bool reset) {
  const hstx_stats_t h = hstx_stats();
  ZxHstxRenderStats s;
  s.frames = h.frames;
  s.lateLines = h.lateLines;
  s.lineCycles = h.lineCycles;
  s.maxCycles = zx_hstx_max_cycles;
  s.maxCyclesAll = zx_hstx_max_cycles_all;
  s.lines = hstx_lines();
  s.maxSource = zx_hstx_max_source;
  s.frameCycles = zx_hstx_sum_cycles;
  s.mode = hstx_mode();
  s.skippedLines = zx_hstx_skipped;
  s.missedLines = zx_hstx_q_missed;
  s.halfFrames = zx_hstx_half_frames;
  s.half = zx_hstx_half;
  s.leadMin = zx_hstx_q_lead_min;
  s.leadFrameMin = zx_hstx_q_lead_frame_min;
  if (reset) zx_hstx_q_lead_min = 0xffffffff;
  s.badFrames = h.badFrames;
  s.frameUs = h.frameUs;
  s.restarts = h.restarts;
  s.lateFrames = h.lateFrames;
  if (reset) zx_hstx_max_cycles = 0;
  return s;
}

void ZxHstxRenderLoopMode(uint32_t mode) {
  zx_hstx_mode_request = mode ? HSTX_MODE_720x480x60 : HSTX_MODE_720x576x50;
}

void ZxHstxRenderLoopStartMode(uint32_t mode) {
  zx_hstx_start_mode = mode ? HSTX_MODE_720x480x60 : HSTX_MODE_720x576x50;
}

void __not_in_flash_func(ZxHstxRenderLoop)(
  ZxSpectrum &zxSpectrum,
  volatile uint &frames,
  bool &showMenu,
  volatile bool &toggleMenu,
  ZxSpectrumMenu& picoRootWin
) {
  if (!hstx_init()) return;

  zx_hstx_zx = &zxSpectrum;
#if !ZX_NEXT_RAM_PAGES
  zx_hstx_screen = zxSpectrum.screenPtr();
  zx_hstx_attr = zx_hstx_screen + (32 * 24 * 8);
#endif
  zx_hstx_sb.data = zx_hstx_tokens;
  zx_hstx_sb.data_max = sizeof(zx_hstx_tokens) / sizeof(zx_hstx_tokens[0]);

  // This renderer can show the ULAplus palette, the Timex screen modes and what there is of the
  // ZX Spectrum Next, as the VGA one. This starts SysTick on this core too, which times the lines.
#if !ZX_NEXT_RAM_PAGES
  zxSpectrum.nextReg()->colourHandler(zx_scanvideo_ulaplus_colour);
  zxSpectrum.nextReg()->nextColourHandler(zx_scanvideo_next_colour);
  zx_scanvideo_next_layers(zxSpectrum.nextReg(), zxSpectrum.memPtr(0));
#else
  // The handlers of nextInit, which do nothing, stay: the line function reads the palettes itself, and nothing in this
  // image reads the tables that the other two fill (2.3 KB, which are not in the image so)
  // SysTick of this core times the lines (zx_scanvideo_next_layers starts it in the other images)
  systick_hw->rvr = 0x00ffffff;
  systick_hw->cvr = 0;
  systick_hw->csr = 0x5;
#endif

  hstx_set_fill(zx_hstx_fill);
  hstx_start((hstx_mode_t)zx_hstx_start_mode);
  uint32_t lastFrame = 0xffffffff;
  uint32_t ln = 0;   // The next line to make, counted over all frames

  while (true) {
    if (hstx_restart_needed()) {
      hstx_restart();
      zx_hstx_q_head = 0;
      zx_hstx_q_tail = 0;
      zx_hstx_q_scan = 0;
      zx_hstx_q_ref[0] = zx_hstx_q_ref[1] = ZX_HSTX_Q_NONE;
      ln = 0;
      lastFrame = 0xffffffff;
    }
    // Lines that have been filled already (shown as the line before) are not made
    uint32_t f = hstx_fill_next();
    if ((int32_t)(f - ln) > 0) {
      zx_hstx_skipped += f - ln;
      ln = f;
    }
    // Room in the ring, and not more lead than allowed
    uint32_t pos = zx_hstx_q_head % ZX_HSTX_Q_WORDS;
    const uint32_t need = ZX_HSTX_Q_WORDS - pos < ZX_HSTX_Q_MAX ? ZX_HSTX_Q_WORDS - pos + ZX_HSTX_Q_MAX : ZX_HSTX_Q_MAX;
    if (zx_hstx_q_free() < need || (int32_t)(ln - hstx_sent_lines()) >= ZX_HSTX_LEAD) {
      __wfe();
      continue;
    }
    // The lead: lines made ahead of the one the interrupt fills next
    const uint32_t lead = ln - f;
    if (lead < zx_hstx_q_lead_cur) zx_hstx_q_lead_cur = lead;
    if (pos + ZX_HSTX_Q_MAX > ZX_HSTX_Q_WORDS) {
      zx_hstx_q[pos] = ZX_HSTX_Q_WRAP;
      __dmb();
      zx_hstx_q_head = zx_hstx_q_head + (ZX_HSTX_Q_WORDS - pos);
      pos = 0;
    }
    const uint32_t lines = hstx_lines();
    const uint32_t line = ln % lines;
    const uint32_t frame = ln / lines;
    const uint32_t t0 = systick_hw->cvr;

    // The first line of a frame that is made (line 0 unless it was late and left out)
    const bool firstLine = frame != lastFrame;
    if (firstLine) {
      lastFrame = frame;
      if (toggleMenu) {
        showMenu = !showMenu;
        toggleMenu = false;
        ZxRenderLoopCallbackMenu(showMenu);
      }
      if (zx_hstx_dump_state == 1) {
        zx_hstx_dump_frame = frame;
        zx_hstx_dump_state = 2;
      }
      // The interrupt of the Z80 for this frame
      frames = frame;
      zx_hstx_q_lead_frame_min = zx_hstx_q_lead_cur;
      if (zx_hstx_q_lead_cur < zx_hstx_q_lead_min) zx_hstx_q_lead_min = zx_hstx_q_lead_cur;
      zx_hstx_q_lead_cur = 0xffffffff;
#if ZX_SPECTRUM_NEXT
      // Half the lines of the area when the renderer cannot keep up (see zx_hstx_half)
      if (!zx_hstx_half) {
        if (zx_hstx_q_missed != zx_hstx_half_missed) zx_hstx_half = true;
      }
      else if (zx_hstx_half_n) {
        // What a whole frame would take: twice the lines made, and the conversion of all lines
        const uint64_t full = (uint64_t)(zx_hstx_half_sum / zx_hstx_half_n) * ZX_HSTX_AREA_LINES + lines * ZX_HSTX_CONVERT_CYCLES;
        if (full < (uint64_t)ZX_HSTX_SYS_KHZ * 20 * 85 / 100) zx_hstx_half = false;
      }
      if (zx_hstx_half) zx_hstx_half_frames = zx_hstx_half_frames + 1;
      zx_hstx_half_missed = zx_hstx_q_missed;
      zx_hstx_half_sum = 0;
      zx_hstx_half_n = 0;
#endif
    }

    // The line of the area of the Next, which can be above or below it
    const int32_t al = (int32_t)line - (hstx_lines() == HSTX_LINES_MAX ? ZX_HSTX_TOP_576 : ZX_HSTX_TOP_480);
    const bool inArea = al >= 0 && al < ZX_HSTX_AREA_LINES;
    const uint32_t nl = al < 0 ? 0 : al >= ZX_HSTX_AREA_LINES ? ZX_HSTX_AREA_LINES - 1 : al;
#if ZX_NEXT_RAM_PAGES
    const zx_hstx_line_source_t source = showMenu ? zx_hstx_menu_line : zx_hstx_source;
#else
    const zx_hstx_line_source_t source = showMenu ? zx_hstx_menu_line : zx_hstx_source ? zx_hstx_source : zx_hstx_spectrum_line;
#endif
    uint16_t* const q = (uint16_t*)&zx_hstx_q[pos + 2];   // The pixels that are sent
#if ZX_HSTX_OVERLAY
    // The text: 0 when it is off, and on all but its lines
    const uint8_t* text = zx_hstx_overlay;
    const uint32_t textRow = line - (lines == HSTX_LINES_MAX ? ZX_HSTX_OVERLAY_576 : ZX_HSTX_OVERLAY_480);
    if (text && (textRow >= ZX_STATS_HEIGHT || showMenu)) text = 0;
#define ZX_HSTX_NO_TEXT (!text)
#else
#define ZX_HSTX_NO_TEXT true
#endif
    // The pixels of the source: RRRGGGBBB after ZX_HSTX_SRC_AT, or (the core with RGB565) the
    // pixels that are sent; out565: the line (and the border colour of the edges) is in RGB565
    const bool out565 = ZX_HSTX_OUT565 && !showMenu;
    uint16_t* px = out565 ? q : q + ZX_HSTX_SRC_AT;
#if ZX_SPECTRUM_NEXT
    // Half the lines: every second line of the area is the line above once more (not while a dump
    // is taken, and not the lines of the text)
    const bool halfSkip = zx_hstx_half && inArea && (nl & 1) && zx_hstx_dump_state != 2;
    if (ZX_HSTX_NO_TEXT && halfSkip) {
      zx_hstx_q[pos] = ln;
      zx_hstx_q[pos + 1] = 0;
      __dmb();
      zx_hstx_q_head = zx_hstx_q_head + 2;
      __sev();
      ++ln;
      continue;
    }
#endif
#if ZX_SPECTRUM_NEXT
    // Above and below the area the line function is not asked (it would take the line of the Z80
    // for that line): the border colour of the first or last line of the area as it was last made
    uint32_t n;
    zx_hstx_source_wait = 0;
#if ZX_HSTX_OVERLAY
    // (A line of the area under the text is asked for all the same: the Z80 waits when its lines are not taken)
    if (text && (!inArea || halfSkip)) n = HSTX_PIXELS;
    else
#endif
    if (!inArea && !showMenu) {
      px[0] = zx_hstx_edge[al < 0 ? 0 : 1];
      n = 1;
    }
    else {
      zx_hstx_ln = ln;
      n = source(nl, frame, px);
      if (!showMenu && n > 1 && (nl == 0 || nl == ZX_HSTX_AREA_LINES - 1)) zx_hstx_edge[nl ? 1 : 0] = px[0];
    }
#else
    uint32_t n = source(nl, frame, px);
#endif
#if ZX_HSTX_OVERLAY
    if (text) {
      zxStatsPixels(text, textRow, px);
      n = HSTX_PIXELS;
    }
#endif
    // For tests of slow lines (control port "linedelay"): the source takes at least this long
    if (zx_hstx_test_delay) while (((t0 - systick_hw->cvr) & 0xffffff) < zx_hstx_test_delay) tight_loop_contents();
#if ZX_SPECTRUM_NEXT
    const uint32_t ts = ((t0 - systick_hw->cvr) & 0xffffff) - zx_hstx_source_wait;
#else
    const uint32_t ts = (t0 - systick_hw->cvr) & 0xffffff;
#endif
    // Above and below the area: the border colour of its first or last line
    if (!inArea && ZX_HSTX_NO_TEXT) {
      px[0] = showMenu ? 0 : px[0];
      n = 1;
    }
    // The lines of a dump (as RRRGGGBBB, before they are turned into the pixels that are sent); a
    // line that was left out is taken from a later frame
    if (zx_hstx_dump_state == 2 && frame >= zx_hstx_dump_frame) {
      const uint32_t d = line - zx_hstx_dump_first;
      // (a line the source did not have, n 0, is taken from a later frame)
      if (d < zx_hstx_dump_count && n != 0) {
        if (out565) {
          zx_hstx_dump_line565(zx_hstx_dump[d], px, n);
        }
        else if (n == 1) {
          for (uint32_t i = 0; i < HSTX_PIXELS; ++i) zx_hstx_dump[d][i] = px[0];
        }
        else {
          zx_hstx_dump_line(zx_hstx_dump[d], px, n);
        }
        zx_hstx_dump_mask |= 1u << d;
        if (zx_hstx_dump_mask == (1u << zx_hstx_dump_count) - 1) zx_hstx_dump_state = 3;
      }
    }
    // To the pixels that are sent (the queue counts lines of 320 and 640)
    if (out565) n = n == HSTX_PIXELS / 2 ? ZX_HSTX_AREA_PIXELS / 2 : n == HSTX_PIXELS ? ZX_HSTX_AREA_PIXELS : n;
    else if (n == 1) q[0] = ZX_HSTX_RGB[px[0] & 511];
    else if (n) {
      zx_hstx_out(q, n);
#if ZX_SPECTRUM_NEXT
      // The menu is black at the sides (not the first pixel of each line: a W at the edge has one that is set)
      if (showMenu && n == ZX_HSTX_AREA_PIXELS) for (uint32_t i = 0; i < ZX_HSTX_MARGIN / 2; ++i) {
        ((uint32_t*)q)[i] = 0;
        ((uint32_t*)q)[(ZX_HSTX_AREA_PIXELS + ZX_HSTX_MARGIN) / 2 + i] = 0;
      }
#endif
    }
    zx_hstx_q[pos] = ln;
    zx_hstx_q[pos + 1] = n;
    __dmb();
    zx_hstx_q_head = zx_hstx_q_head + 2 + zx_hstx_q_words(n);
    __sev();

#if ZX_SPECTRUM_NEXT
    const uint32_t dt = ((t0 - systick_hw->cvr) & 0xffffff) - zx_hstx_source_wait;
#else
    const uint32_t dt = (t0 - systick_hw->cvr) & 0xffffff;
#endif
    if (dt > zx_hstx_max_cycles) {
      zx_hstx_max_cycles = dt;
      zx_hstx_max_source = ts;
    }
    zx_hstx_sum += dt;
    if (firstLine) {
      zx_hstx_sum_cycles = zx_hstx_sum;
      zx_hstx_sum = 0;
    }
    if (dt > zx_hstx_max_cycles_all) zx_hstx_max_cycles_all = dt;
    if (zx_hstx_lp_reset) {
      zx_hstx_lp_reset = false;
      for (uint32_t i = 0; i < ZX_HSTX_AREA_LINES / 16; ++i) { zx_hstx_lp_src[i] = 0; zx_hstx_lp_max[i] = 0; zx_hstx_lp_cnt[i] = 0; }
      zx_hstx_lp_rest = 0;
    }
    if (inArea && ZX_HSTX_NO_TEXT) {
#if ZX_SPECTRUM_NEXT
      zx_hstx_half_sum += ts;
      zx_hstx_half_n++;
#endif
      zx_hstx_lp_src[nl >> 4] += ts;
      if (ts > zx_hstx_lp_max[nl >> 4]) zx_hstx_lp_max[nl >> 4] = ts > 0xffff ? 0xffff : ts;
      zx_hstx_lp_cnt[nl >> 4]++;
      zx_hstx_lp_rest += dt - ts;
    }

    ++ln;

    ZxRenderLoopCallbackLine(line);

    // A change of mode waits for the end of the frame
    if (line + 1 == hstx_lines() && zx_hstx_mode_request != 0xffffffff) {
      const uint32_t m = zx_hstx_mode_request;
      zx_hstx_mode_request = 0xffffffff;
      if (m != (uint32_t)hstx_mode()) {
        hstx_start((hstx_mode_t)m);
        zx_hstx_q_head = 0;
        zx_hstx_q_tail = 0;
        zx_hstx_q_scan = 0;
        zx_hstx_q_ref[0] = zx_hstx_q_ref[1] = ZX_HSTX_Q_NONE;
        ln = 0;
        lastFrame = 0xffffffff;
        zx_hstx_max_cycles_all = 0;
      }
    }
  }

  __builtin_unreachable();
}
