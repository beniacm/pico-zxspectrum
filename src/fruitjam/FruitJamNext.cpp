// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// The memory of the ZX Spectrum Next tier on the Fruit Jam: pages 16-223 in the PSRAM, a cache of
// pages in the RAM, pins for the picture. See FruitJamNext.h. This file is put into the RAM by
// the linker script of the Next image (src/fruitjam/CMakeLists.txt).

#include "FruitJamNext.h"
#include "FruitJamStats.h"
#include "FruitJamPsram.h"
#include "FruitJamAudio.h"
#include "ZxSpectrum.h"
#include "hardware/dma.h"
#include "hardware/clocks.h"
#include "pico/time.h"
#include <string.h>
#include <stdio.h>
#include <new>
#include "hardware/structs/m33.h"
#include "hardware/structs/systick.h"
#include "hardware/sync.h"

#if !ZX_NEXT_RAM_PAGES
#error "The Next image takes all its pages (the 128K too) from here: build it with ZX_NEXT_RAM_PAGES=1"
#endif
#ifndef FJ_NEXT_PLACES
#define FJ_NEXT_PLACES 30           // Places for pages in the RAM, 8K each (see the RAM budget in README-next-jam.txt)
#endif
#define FJ_NEXT_PAGES ZX_SPECTRUM_MMU_PAGES
#define FJ_NEXT_FIRST 0             // The first page with a home in the PSRAM (all of them)
#define FJ_ALT_ROM_OFFSET (FJ_NEXT_PAGES * FJ_PAGE)   // The 32K of the alternate ROM, after the homes
#define FJ_PAGE 0x2000
#define FJ_NEXT_HOME_OFFSET 0       // Where the homes start in the PSRAM (below the 2 MB that the tests use)
#define FJ_TYPE_OFFSET (FJ_ALT_ROM_OFFSET + 0x8000)   // The 4K of fj_next_type_buf, after it
#define FJ_BUSY 64                  // Samples (in the last 16 to 32 frames) for a page to be busy
#define FJ_DECAY_FRAMES 16          // The counts are halved every so many frames
// A page that leaves the pins keeps its place for FJ_STAY_FRAMES too (1), or is free to go at once
// (0): the pins have the Layer 2 buffer shown before as well now (nextPagesShownAll)
#ifndef FJ_UNPIN_KEEP
#define FJ_UNPIN_KEEP 0
#endif
#ifndef FJ_STAY_FRAMES
#define FJ_STAY_FRAMES 25           // A page that came in for its count stays at least so long (no ping-pong; 25 since 20 December, was 100)
#endif

static ZxSpectrum* fj_zx;
volatile uint32_t fj_prof[FJ_PROF_N];
volatile uint32_t fj_prof_outside;
volatile uint32_t fj_prof_capture;
static uint8_t* fj_table[FJ_NEXT_PAGES];       // Where each page is now (the table of the MMU)
static int16_t fj_where[FJ_NEXT_PAGES];        // The place of a page in the RAM, -1 for its home
static uint32_t fj_heat[FJ_NEXT_PAGES];        // Samples: how often the page was mapped lately
static bool fj_pin[FJ_NEXT_PAGES];
static int16_t fj_owner[FJ_NEXT_PLACES];       // The page in each place, -1 for none
static uint32_t fj_crc[FJ_NEXT_PLACES];        // CRC32 of the page when it came in
static uint32_t fj_since[FJ_NEXT_PLACES];      // The frame when the page came in
static uint8_t fj_place[FJ_NEXT_PLACES][FJ_PAGE] __attribute__((aligned(16)));
static uint8_t fj_pins[ZxNext::PAGES_SHOWN_ALL]; // The pinned pages (the pages the picture reads)
static uint32_t fj_pin_count;
static uint32_t fj_frames;
static int fj_dma = -1;
// Copies by the CPU (core 0), not by the DMA: a DMA channel that reads or writes the PSRAM waits
// for the QMI on every word and holds up the whole DMA, so the channel that feeds the HSTX runs
// dry and the monitor loses the picture. The CPU is as fast here (about 730 us a page either way).
static bool fj_use_dma = false;
static volatile uint32_t fj_dummy;

// Counts
static uint32_t fj_promotions, fj_writebacks, fj_clean;
static uint32_t fj_samples, fj_psram_samples, fj_pc_psram, fj_sp_psram;
static uint32_t fj_copy_us, fj_max_us;
static uint32_t fj_last_promotions, fj_last_writebacks, fj_last_clean;
static FruitJamNextStats fj_second;

static inline uint8_t* fj_home(uint32_t page) {
  return (uint8_t*)FJ_PSRAM_BASE + FJ_NEXT_HOME_OFFSET + (page - FJ_NEXT_FIRST) * FJ_PAGE;
}

#define FJ_DESC_OFFSET (FJ_TYPE_OFFSET + 0x1000)      // The 8K of fj_next_desc_buf, after that
static_assert(FJ_NEXT_HOME_OFFSET + FJ_DESC_OFFSET + 0x2000 <= (2u << 20), "the tests of the PSRAM use it from 2 MB on");
char* fj_next_type_buf() { return (char*)FJ_PSRAM_BASE + FJ_NEXT_HOME_OFFSET + FJ_TYPE_OFFSET; }
uint8_t* fj_next_desc_buf() { return (uint8_t*)FJ_PSRAM_BASE + FJ_NEXT_HOME_OFFSET + FJ_DESC_OFFSET; }

// ---- Copies

static void fj_dma_run(void* dst, const void* src, uint32_t words, bool writeIncrement, bool sniff) {
  dma_channel_config c = dma_channel_get_default_config(fj_dma);
  channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
  channel_config_set_read_increment(&c, true);
  channel_config_set_write_increment(&c, writeIncrement);
  channel_config_set_sniff_enable(&c, sniff);
  if (sniff) {
    dma_sniffer_enable(fj_dma, DMA_SNIFF_CTRL_CALC_VALUE_CRC32, true);
    dma_hw->sniff_data = 0xffffffffu;
  }
  dma_channel_configure(fj_dma, &c, dst, src, words, true);
  dma_channel_wait_for_finish_blocking(fj_dma);
}

// The CRC32 of a page in the RAM, by the DMA (about 2,000 cycles of the bus)
static uint32_t fj_page_crc(const uint8_t* p) {
  fj_dma_run((void*)&fj_dummy, p, FJ_PAGE / 4, false, true);
  return dma_hw->sniff_data;
}

static void fj_copy(uint8_t* dst, const uint8_t* src) {
  if (fj_use_dma) {
    fj_dma_run(dst, src, FJ_PAGE / 4, true, false);
  }
  else {
    uint32_t* d = (uint32_t*)dst;
    const uint32_t* s = (const uint32_t*)src;
    for (uint32_t i = 0; i < FJ_PAGE / 4; i += 8) {
      const uint32_t a = s[0], b = s[1], c = s[2], e = s[3], f = s[4], g = s[5], h = s[6], k = s[7];
      d[0] = a; d[1] = b; d[2] = c; d[3] = e; d[4] = f; d[5] = g; d[6] = h; d[7] = k;
      d += 8; s += 8;
    }
  }
}

// ---- The places

// The page in place n goes home: written back when it has changed
static uint32_t fj_page_cycles;   // Cycles of the page moves (copies and checks), for the cap log
static void fj_evict(uint32_t n) {
  const int32_t page = fj_owner[n];
  if (page < 0) return;
  const uint32_t t0 = m33_hw->dwt_cyccnt;
  if (fj_page_crc(fj_place[n]) != fj_crc[n]) {
    fj_copy(fj_home(page), fj_place[n]);
    ++fj_writebacks;
  }
  else {
    ++fj_clean;
  }
  fj_table[page] = fj_home(page);
  fj_where[page] = -1;
  fj_owner[n] = -1;
  fj_page_cycles += m33_hw->dwt_cyccnt - t0;
}

// Page comes into place n
static void fj_bring(uint32_t page, uint32_t n) {
  const uint32_t t0 = m33_hw->dwt_cyccnt;
  fj_copy(fj_place[n], fj_home(page));
  fj_crc[n] = fj_page_crc(fj_place[n]);
  fj_since[n] = fj_frames;
  fj_owner[n] = page;
  fj_where[page] = n;
  fj_table[page] = fj_place[n];
  ++fj_promotions;
  fj_page_cycles += m33_hw->dwt_cyccnt - t0;
}

// A place for a page with count `need`: a free one, or the one of the page with the lowest count
// that is not pinned, if that count is low enough. -1 for none.
// A page that came in lately, or was shown lately, keeps its place for FJ_STAY_FRAMES (a pin
// needs a place: then, if there is no other, it takes one of those too).
static int32_t fj_find_place(uint32_t need, bool force) {
  for (uint32_t pass = 0; pass < (force ? 2u : 1u); ++pass) {
    int32_t best = -1;
    uint32_t low = 0xffffffffu;
    for (uint32_t n = 0; n < FJ_NEXT_PLACES; ++n) {
      const int32_t p = fj_owner[n];
      if (p < 0) return n;
      if (fj_pin[p]) continue;
      if (pass == 0 && fj_frames - fj_since[n] < FJ_STAY_FRAMES) continue;
      if (fj_heat[p] < low) {
        low = fj_heat[p];
        best = n;
      }
    }
    if (best >= 0 && !force && need <= 2 * low + FJ_BUSY) return -1;
    if (best >= 0) return best;
  }
  return -1;
}

// ---- The interface

static void fj_next_on_line(void*, uint32_t y);

void fj_next_init(ZxSpectrum* zx) {
  fj_zx = zx;
  if (!fj_psram_info()->found) panic("The Next image needs the PSRAM");
  if (fj_dma < 0) fj_dma = dma_claim_unused_channel(true);
  for (uint32_t n = 0; n < FJ_NEXT_PLACES; ++n) fj_owner[n] = -1;
  for (uint32_t p = 0; p < FJ_NEXT_PAGES; ++p) {
    fj_where[p] = -1;
    fj_heat[p] = 0;
    fj_pin[p] = false;
    fj_table[p] = fj_home(p);
  }
  fj_pin_count = 0;
  // Cleared past the cache (nothing of it is in the cache yet), the alternate ROM too
  memset((void*)(FJ_PSRAM_BASE_NOCACHE + FJ_NEXT_HOME_OFFSET), 0, (FJ_NEXT_PAGES - FJ_NEXT_FIRST) * FJ_PAGE + 0x8000);
  // The 128K starts in the RAM (the plain Spectrum after a reset uses it all)
  for (uint32_t p = 0; p < 16 && p < FJ_NEXT_PLACES; ++p) fj_bring(p, p);
  zx->nextPages(fj_table);
  zx->lineHandler(fj_next_on_line, 0);
  m33_hw->demcr |= M33_DEMCR_TRCENA_BITS;
  m33_hw->dwt_ctrl |= M33_DWT_CTRL_CYCCNTENA_BITS;
  fruitJamAudioFollow(true);
  zx->nextAltRom((uint8_t*)FJ_PSRAM_BASE + FJ_NEXT_HOME_OFFSET + FJ_ALT_ROM_OFFSET);
}

void __not_in_flash_func(fj_next_sample)() {
  ZxSpectrumMmu* m = fj_zx->mmu();
  for (uint32_t i = 0; i < 8; ++i) {
    const uint32_t p = m->readReg(i);
    if (p - FJ_NEXT_FIRST < FJ_NEXT_PAGES - FJ_NEXT_FIRST) {
      ++fj_heat[p];
      if (fj_where[p] < 0) ++fj_psram_samples;
    }
  }
  // Where the Z80 is running and where its stack is: the share of the code fetches and of the stack
  // in the PSRAM (an estimate of the accesses that wait for it)
  Z80& z = *fj_zx->z80();
  const uint32_t pc = m->readReg(Z80_PC(z) >> 13), sp = m->readReg(Z80_SP(z) >> 13);
  if (pc - FJ_NEXT_FIRST < FJ_NEXT_PAGES - FJ_NEXT_FIRST && fj_where[pc] < 0) ++fj_pc_psram;
  if (sp - FJ_NEXT_FIRST < FJ_NEXT_PAGES - FJ_NEXT_FIRST && fj_where[sp] < 0) ++fj_sp_psram;
  ++fj_samples;
}

// Frames of the Z80 at each CPU speed (register 0x07: 3.5, 7, 14, 28 MHz), for the batch
static volatile uint32_t fj_speed_frames[4];
void fj_next_speed_frames(uint32_t* out, bool reset) {
  for (uint32_t i = 0; i < 4; ++i) {
    out[i] = fj_speed_frames[i];
    if (reset) fj_speed_frames[i] = 0;
  }
}

// ---- The speed cap (ZxSpectrum::nextMaxSpeed): real time wins
//
// At the end of each frame of the Z80: the time core 0 was busy in it (the time of the frame less
// the time it waited for core 1 and the time in USB, input and the control port; the mean of 4
// frames). Above FJ_CAP_AIM of the display frame the cap goes down by the ratio, at most a fifth,
// as a test (see the step down below); below
// FJ_CAP_LOW it goes up a quarter of the way to what would fit, at most 5 % a frame, up to
// 28 MHz. The cap only matters when the game runs at least as fast as it: only then can it go
// down; while the game is slower it goes up 5 % a frame when there is time to spare.
#define FJ_CAP_AIM 90        // % of 20 ms
#define FJ_CAP_LOW 85
#define FJ_CAP_MIN 3500
// The default is the cap fixed at 28,000 (no cap below the Next's own 28 MHz): at 336 MHz with
// the core of speed10 that ran every game of the test set clean. The controller below is off
// and only "nexcap auto" on the control port turns it on, to compare
static bool fj_cap_auto = false;
// FJ_CAP_CONTROLLER 0 builds the image without the controller: the cap is fixed (28,000 or the
// value of "nexcap <kHz>"), "nexcap auto" is refused
#ifndef FJ_CAP_CONTROLLER
#define FJ_CAP_CONTROLLER 1
#endif
static uint32_t fj_cap_khz = 28000;
static uint32_t fj_cap_last_us, fj_cap_last_wait, fj_cap_last_outside, fj_cap_last_capture;
static uint32_t fj_cap_min_seen = 28000;
// The sum of the cap over the frames since "nexspeed reset" (for the mean), and the steps down
// that were undone (see fj_next_cap)
static uint32_t fj_cap_sum_mhz100, fj_cap_sum_n, fj_cap_undone;
// The tries without a cap and those kept (see fj_next_cap)
static uint32_t fj_cap_free_tries, fj_cap_free_kept;
// The last try: early lines in the 16 frames before and in the frames counted, those frames, the
// mean frame time before and in it (us), the cap before
static uint32_t fj_cap_free_last[6];
static bool fj_cap_free_reset;   // The Z80 starts again: the tries start from the first gap
#if FJ_CAP_CONTROLLER
// The automatic cap sets it (fj_next_cap_set is the fixed cap of the control port)
static void fj_cap_apply(uint32_t cap) {
  fj_cap_khz = cap;
  fj_zx->nextMaxSpeed(cap >= 28000 ? 0 : cap);
}
#endif
#define FJ_CAP_HOLD 100
// Lines drawn before the Z80 got there in 16 frames above which the cap goes down, and the frames
// without one before it may go up
#define FJ_CAP_MISS 64
// The cap for early lines: this share (%) of the speed the board was seen to run the game at
#define FJ_CAP_FIT 92
#define FJ_CAP_UP_CLEAN 50
// The try without a cap (see fj_next_cap): its frames, the first of them not counted, and the
// frames between two tries (doubled after each try that did not help, up to the most)
#ifndef FJ_CAP_FREE
#define FJ_CAP_FREE 1   // (0: no tries, to measure)
#endif
#define FJ_CAP_FREE_FRAMES 40
#define FJ_CAP_FREE_SETTLE 8
#define FJ_CAP_FREE_GAP 100
#define FJ_CAP_FREE_GAP_MAX 4000
#define FJ_CAP_CEIL_FRAMES 500
// The Z80 was stopped: the next 50 frame ends (1 s) only start the time again (it starts behind the
// display and runs flat out for a few frames to catch up: not a measure of what it needs)
#define FJ_CAP_FRESH_FRAMES 50
static volatile uint32_t fj_cap_fresh = FJ_CAP_FRESH_FRAMES;
// The cycles the game really used in each frame (nextBusyCycles), in 10 kHz, for the batch
#define FJ_BUSY_N 512
static uint16_t fj_busy[FJ_BUSY_N];
static uint32_t fj_cap_achieved;   // kHz of the Z80 the board runs the game at (0: not seen)
static bool fj_cap_fit_on = true;  // The cap keeps below it (off: only to compare)
static uint32_t fj_cap_fit_pc = FJ_CAP_FIT;  // The share, "nexcapfit <percent>" to try others
static uint32_t fj_busy_n;
static uint32_t fj_cap_wait_us_total();
static uint32_t fj_rd_missed_total();

// ---- Counts of the zxnDMA (control port "nexspeed", and "nexcaplog")
//
// The core does a block of the DMA at once (ZxNextDma::run) and stops the Z80 for the cycles the
// bytes take (dmaStall). These count the bytes, the time of the host for them, the bytes whose
// page was in the PSRAM (not in a place) and the cycles charged to the Z80.
static uint32_t fj_dma_bytes, fj_dma_psram, fj_dma_cycles, fj_dma_charged, fj_dma_blocks;
static uint32_t fj_dma_t0;

// The bytes of n from address a on (mode 1 up, 0 down, else fixed) that are in the PSRAM
static uint32_t fj_dma_psram_bytes(uint16_t a, uint32_t n, uint8_t mode, bool write) {
  ZxSpectrumMmu* m = fj_zx->mmu();
  uint32_t r = 0;
  while (n) {
    // The bytes up to the end of the 8K slot of a, in the direction of the mode
    uint32_t k = mode == 1 ? 0x2000 - (a & 0x1fff) : mode == 0 ? (a & 0x1fff) + 1 : n;
    if (k > n) k = n;
    const uint8_t* base = write ? m->writeaddr(a) : m->memaddr(a) - a;
    const uintptr_t p = (uintptr_t)base + a;
    if (base && p >= 0x11000000u && p < 0x16000000u) r += k;
    n -= k;
    a = mode == 1 ? (uint16_t)(a + k) : mode == 0 ? (uint16_t)(a - k) : a;
  }
  return r;
}

void __not_in_flash_func(fj_next_dma)(ZxSpectrum* zx, bool end, uint16_t src, uint16_t dst, uint32_t n, bool srcIo, bool dstIo,
  uint8_t srcMode, uint8_t dstMode, uint32_t cycles) {
  (void)zx;
  if (!end) {
    fj_dma_t0 = m33_hw->dwt_cyccnt;
    return;
  }
  fj_dma_cycles += m33_hw->dwt_cyccnt - fj_dma_t0;
  fj_dma_bytes += n;
  fj_dma_charged += cycles;
  fj_dma_blocks++;
  if (!srcIo) fj_dma_psram += fj_dma_psram_bytes(src, n, srcMode, false);
  if (!dstIo) fj_dma_psram += fj_dma_psram_bytes(dst, n, dstMode, true);
}

// The system clock in MHz (the cycle counts of the core are turned into microseconds by it; it is
// 270, 288 or 336, see FruitJamClock.h)
static uint32_t fj_mhz() {
  static uint32_t mhz;
  if (!mhz) mhz = clock_get_hz(clk_sys) / 1000000;
  return mhz;
}

void fj_next_dma_get(uint32_t* blocks, uint32_t* bytes, uint32_t* psramBytes, uint32_t* us, uint32_t* charged, bool reset) {
  *blocks = fj_dma_blocks;
  *bytes = fj_dma_bytes;
  *psramBytes = fj_dma_psram;
  *us = fj_dma_cycles / fj_mhz();
  *charged = fj_dma_charged;
  if (reset) fj_dma_blocks = fj_dma_bytes = fj_dma_psram = fj_dma_cycles = fj_dma_charged = 0;
}

#ifdef FJ_CAP_LOG
// A log of the last frames of the cap, for tuning ("nexcaplog")
struct FjCapLog { uint16_t frameUs, waitUs, busyUs, capDiv10, captureUs, dmaUs; uint32_t dmaBytes, dmaPsram; uint8_t speed, fresh, missed, pad2;
  // Around the early lines: the page moves and their cycles, the busy T-states (in 28 MHz cycles
  // of the core), the board-speed estimate, the line time of core 1 at most, and with
  // ZX_NEXT_PROF_Z80 the z80_run cycles, the step() calls and the longest call
  uint8_t promotions, writebacks; uint16_t achievedDiv10; uint32_t pageCycles, busyCycles, lineMax, runCycles, calls, callMax; };
#define FJ_CAP_LOG_N 64
volatile uint32_t fj_render_max;   // The longest line of core 1 (nextRender, cycles) in the frame
static FjCapLog fj_cap_log[FJ_CAP_LOG_N];
// The log stops 4 frames after the first frame with 20 or more early lines (so the frames before
// a burst can be read); "nexcaplog" prints it and starts it again
static uint32_t fj_cap_log_stop, fj_cap_log_skip = 10;
static uint32_t fj_cap_log_n;
void fj_next_cap_log_skip(uint32_t frames) { fj_cap_log_skip = frames; fj_cap_log_stop = 0; fj_cap_log_n = 0; }
static uint32_t fj_cap_log_missed, fj_cap_log_capture, fj_cap_log_dma[3];
// "nexcaplog poll": the log does not stop at early lines, and each call prints the frames since the
// call before (at most the last 64)
static bool fj_cap_log_poll;
static uint32_t fj_cap_log_printed;
static void fj_next_cap_log_lines(void (*out)(const char*), uint32_t from);
void fj_next_cap_log_poll_print(void (*out)(const char*)) {
  if (!fj_cap_log_poll) { fj_cap_log_poll = true; fj_cap_log_stop = 0; fj_cap_log_skip = 0; fj_cap_log_printed = fj_cap_log_n; return; }
  const uint32_t n = fj_cap_log_n;
  uint32_t from = fj_cap_log_printed;
  if (n - from > FJ_CAP_LOG_N) from = n - FJ_CAP_LOG_N;
  fj_next_cap_log_lines(out, from);
  fj_cap_log_printed = n;
}
void fj_next_cap_log_print(void (*out)(const char*)) {
  const uint32_t n = fj_cap_log_n < FJ_CAP_LOG_N ? fj_cap_log_n : FJ_CAP_LOG_N;
  fj_next_cap_log_lines(out, fj_cap_log_n - n);
  fj_cap_log_stop = 0;
  fj_cap_log_n = 0;
  fj_cap_log_skip = 10;
  fj_cap_log_poll = false;
}
static void fj_next_cap_log_lines(void (*out)(const char*), uint32_t from) {
  char b[360];
  const uint32_t to = fj_cap_log_n;
  for (uint32_t i = from; i != to; ++i) {
    const FjCapLog& e = fj_cap_log[i % FJ_CAP_LOG_N];
    snprintf(b, sizeof(b), "%lu frame_us %u wait_us %u busy_us %u capture_us %u cap %u0 speed %u fresh %u missed %u dma_bytes %lu dma_psram %lu dma_us %u"
      " promotions %u writebacks %u page_cycles %lu busy_cycles %lu board_khz %u0 line_max %lu run_cycles %lu calls %lu call_max %lu\n",
      (unsigned long)i, e.frameUs, e.waitUs, e.busyUs, e.captureUs, e.capDiv10, e.speed, e.fresh, e.missed,
      (unsigned long)e.dmaBytes, (unsigned long)e.dmaPsram, e.dmaUs, e.promotions, e.writebacks, (unsigned long)e.pageCycles,
      (unsigned long)e.busyCycles, e.achievedDiv10, (unsigned long)e.lineMax, (unsigned long)e.runCycles, (unsigned long)e.calls, (unsigned long)e.callMax);
    out(b);
  }
}
#endif

static void fj_next_cap(uint32_t now) {
  const uint32_t wait = fj_cap_wait_us_total();
  const uint32_t frameUs = now - fj_cap_last_us;
  const uint32_t outside = fj_prof_outside;
  const uint32_t capture = fj_prof_capture;
  // The ring waits, the captures (they may wait for a sprite list) and the time in USB, input
  // and the control port are not the Z80's
  const uint32_t waitUs = wait - fj_cap_last_wait + (outside - fj_cap_last_outside) / fj_mhz() + (capture - fj_cap_last_capture) / fj_mhz();
  fj_cap_last_capture = capture;
  fj_cap_last_us = now;
  fj_cap_last_wait = wait;
  fj_cap_last_outside = outside;
  if (fj_stats_on) fj_stats_frame(frameUs, frameUs > waitUs ? frameUs - waitUs : 0);
  const uint32_t ft = fj_zx->frameTStates();
  const uint32_t busyCycles = fj_zx->nextBusyCycles();
  if (ft) {
    const uint32_t mhz100 = (uint32_t)((uint64_t)busyCycles * 350 / ft);
    fj_busy[fj_busy_n % FJ_BUSY_N] = mhz100 > 65535 ? 65535 : mhz100;
    fj_busy_n++;
    // The speed the board runs this game's code at: its cycles of the frame over the time core 0
    // was busy with them (frames with at least 5 ms of work; the mean of about 8 frames). It is
    // low by the fixed part of the busy time (the lines, the sound), so it is used only to step
    // down at once when lines come early, not as a ceiling. (A straight line through busy time
    // over work, to take the fixed part out, came out too noisy in R-Type.)
    const uint32_t hostBusy = frameUs > waitUs ? frameUs - waitUs : 0;
    if (hostBusy > 5000 && frameUs < 100000) {
      const uint32_t workKhz = (uint32_t)((uint64_t)busyCycles * 3500 / ft);
      const uint32_t a = (uint32_t)((uint64_t)workKhz * frameUs / hostBusy);
      if (a > 1000 && a < 200000) fj_cap_achieved = fj_cap_achieved ? (fj_cap_achieved * 7 + a) / 8 : a;
    }
  }
#ifdef FJ_CAP_LOG
  if (fj_cap_log_stop != 1) {
    FjCapLog& e = fj_cap_log[fj_cap_log_n % FJ_CAP_LOG_N];
    e.frameUs = frameUs > 65535 ? 65535 : frameUs;
    e.waitUs = waitUs > 65535 ? 65535 : waitUs;
    e.busyUs = frameUs > waitUs ? (frameUs - waitUs > 65535 ? 65535 : frameUs - waitUs) : 0;
    e.capDiv10 = fj_cap_khz / 10;
    e.captureUs = (capture - fj_cap_log_capture) / fj_mhz();
    fj_cap_log_capture = capture;
    e.speed = fj_zx->speed() & 3;
    e.fresh = fj_cap_fresh;
    const uint32_t m = fj_rd_missed_total();
    e.missed = m - fj_cap_log_missed > 255 ? 255 : m - fj_cap_log_missed;
    fj_cap_log_missed = m;
    e.dmaBytes = fj_dma_bytes - fj_cap_log_dma[0];
    e.dmaPsram = fj_dma_psram - fj_cap_log_dma[1];
    const uint32_t du = (fj_dma_cycles - fj_cap_log_dma[2]) / fj_mhz();
    e.dmaUs = du > 65535 ? 65535 : du;
    fj_cap_log_dma[0] = fj_dma_bytes; fj_cap_log_dma[1] = fj_dma_psram; fj_cap_log_dma[2] = fj_dma_cycles;
    static uint32_t lp, lw, lpc, lrun, lcalls;
    e.promotions = fj_promotions - lp > 255 ? 255 : fj_promotions - lp;
    e.writebacks = fj_writebacks - lw > 255 ? 255 : fj_writebacks - lw;
    e.pageCycles = fj_page_cycles - lpc;
    lp = fj_promotions; lw = fj_writebacks; lpc = fj_page_cycles;
    e.busyCycles = busyCycles;
    e.achievedDiv10 = fj_cap_achieved / 10 > 65535 ? 65535 : fj_cap_achieved / 10;
    e.lineMax = fj_render_max;
    fj_render_max = 0;
#ifdef ZX_NEXT_PROF_Z80
    extern volatile uint32_t zx_prof_run_cycles, fj_prof_steps, fj_prof_step_max;
    e.runCycles = zx_prof_run_cycles - lrun;
    e.calls = fj_prof_steps - lcalls;
    e.callMax = fj_prof_step_max;
    fj_prof_step_max = 0;
    lrun = zx_prof_run_cycles; lcalls = fj_prof_steps;
#else
    (void)lrun; (void)lcalls;
    e.runCycles = e.calls = e.callMax = 0;
#endif
    fj_cap_log_n++;
    if (fj_cap_log_stop > 1) fj_cap_log_stop--;
    else if (fj_cap_log_skip) fj_cap_log_skip--;
    else if (!fj_cap_log_stop && !fj_cap_log_poll && e.missed >= 20 && !e.fresh) fj_cap_log_stop = 5;
  }
#endif
  fj_cap_sum_mhz100 += fj_cap_khz / 10;
  fj_cap_sum_n++;
  if (fj_cap_fresh) {
    fj_cap_fresh = fj_cap_fresh - 1;
    fj_cap_free_reset = true;
    return;
  }
#if FJ_CAP_CONTROLLER
  // The lines core 1 drew before the Z80 had got to them, in this frame
  static uint32_t lastMissed;
  const uint32_t missedTotal = fj_rd_missed_total();
  const uint32_t missedNow = missedTotal - lastMissed;
  lastMissed = missedTotal;
  if (!fj_cap_auto || frameUs > 100000 || frameUs < 5000) return;
  // The mean of the last 4 frames: a frame in which the Z80 has fallen behind the display shows
  // as busy all through (seen: 21 ms in every second frame of Alien 8 even at 3.5 MHz, where the
  // others took 8.6 ms), which alone would push the cap to the floor
  static uint32_t busyHist[4], busyN;
  busyHist[busyN++ & 3] = frameUs > waitUs ? frameUs - waitUs : 0;
  const uint32_t busy = (busyHist[0] + busyHist[1] + busyHist[2] + busyHist[3]) / 4;
  const uint32_t aim = 200 * FJ_CAP_AIM;   // us
  // The lines drawn before the Z80 got there, in the last 16 frames (they come in bursts: R-Type
  // has them in one frame of 4 to 8, the heavy one), and the frames since the last one
  static uint8_t missHist[16];
  static uint32_t missSum, sinceMiss;
  const uint32_t mNow = missedNow > 255 ? 255 : missedNow;
  missSum += mNow - missHist[(busyN - 1) & 15];
  missHist[(busyN - 1) & 15] = mNow;
  const uint32_t miss = missSum;
  sinceMiss = mNow ? 0 : sinceMiss + 1;
  const uint32_t speedKhz = 3500u << (fj_zx->speed() & 3);
  // The cap holds the Z80 back only when the game asks for at least as much
  const bool binding = speedKhz >= fj_cap_khz;
  uint32_t cap = fj_cap_khz;
  // The cap goes down when the Z80 is busy more than FJ_CAP_AIM of the frame, or when more than
  // FJ_CAP_MISS lines in 16 frames were drawn before the Z80 got to them (R-Type: busy about 87 %,
  // but in its heavy frames the Z80 runs late). A step down is a test: after 4 frames (16 for a
  // step for early lines) the busy time must have gone down by at least a quarter of the share the
  // cap went down by, or the early lines by a quarter. If neither, the time goes somewhere the cap
  // does not reach (a page the game reads from the PSRAM, a frame the Z80 is behind the display
  // in): the cap goes back up to where it was and does not go down again for FJ_CAP_HOLD frames.
  // Without this the cap ran down to the floor in Alien 8 while the game needed 15 MHz. After a
  // step that cured early lines, the cap stays below 95 % of the cap they came at for
  // FJ_CAP_CEIL_FRAMES frames; it goes up only after FJ_CAP_UP_CLEAN frames without early lines.
  static uint32_t probe, probeCap, probeBusy, probeMiss, hold, ceil, ceilHold;
  if (hold) --hold;
  if (ceilHold) --ceilHold;
  const bool late = miss > FJ_CAP_MISS;
  // The time of the frames of the Z80, the mean of the last 16 (above 20 ms: slower than the display)
  static uint32_t frameHist[16], frameSum;
  {
    const uint32_t f = frameUs > 40000 ? 40000 : frameUs;
    frameSum += f - frameHist[(busyN - 1) & 15];
    frameHist[(busyN - 1) & 15] = f;
  }
  const uint32_t frameMean = frameSum / 16;
  // A try without a cap. Lines drawn early have two causes that need opposite answers: the board
  // cannot do the work at this cap (a lower cap helps), or the cap itself makes it worse. The
  // second was seen in Pentagram: under any cap, 17 to 27 MHz, the game used all of the cap's
  // cycles (its wait for the frame is skipped by the core only with no cap), the board could not
  // keep up (22 to 31 frames a second, 130,000 lines early in 15 s), while with no cap it used
  // 16 MHz and ran clean at 50. Steps of the cap cannot find that: every cap in between is worse.
  // So when the cap is below 28 MHz and binding and the Z80 is slower than the display (the mean
  // of 16 frames above 23 ms), the cap is lifted for
  // FJ_CAP_FREE_FRAMES frames. If the early lines (counted after FJ_CAP_FREE_SETTLE frames, the
  // time a Z80 that was behind the display needs to catch up) are
  // at most half of those before and the frames are no slower, it stays lifted; if not, it goes
  // back and the next try comes after twice the time (2 s at first, at most 80 s). It also stays
  // lifted when without the cap the game needs under 90 % of the cycles the cap gave it (it spent
  // them in a wait that the core skips only with no cap) and no more lines come early. A try in
  // a game that takes all the cycles it now gets in its first 4 frames, with no fewer early lines,
  // ends then.
  // One try for each start of a program (Chase H.Q. Speed: a second try, kept, gave 125,000
  // early lines in 15 s)
  static bool freeDone;
  static uint32_t freeLeft, freeCap, freeGap = FJ_CAP_FREE_GAP, freeWait = FJ_CAP_FREE_GAP;
  static uint32_t freeMissBefore, freeFrameBefore, freeMiss, freeFrame, freeN, freeCapCycles, freeAchieved;
  static uint64_t freeBusy;
  if (fj_cap_free_reset) {
    // A program starts: the tries start again. (The rest of the state of the cap is kept from
    // the start of the program, as before: reset too, Pentagram ran clean without a try but
    // Alien 8 had 32,000 early lines in 15 s against 0. A matter for the cap pass on the final
    // speed set.)
    fj_cap_free_reset = false;
    freeLeft = 0;
    freeDone = false;
    freeGap = freeWait = FJ_CAP_FREE_GAP;
  }
  if (freeLeft) {
    // A game that needs all the cycles it now gets, in the first 4 frames of the try, with no
    // fewer early lines: the board cannot do the work, the try ends at once (in such a game each
    // frame of it costs early lines)
    static uint32_t aN, aMiss;
    static uint64_t aBusy;
    if (freeLeft == FJ_CAP_FREE_FRAMES) aN = aMiss = 0, aBusy = 0;
    if (aN < 4) {
      aMiss += mNow;
      aBusy += busyCycles;
      if (++aN == 4 && aBusy * 10 >= (uint64_t)freeCapCycles * 9 * 4 && aMiss * 16 * 2 > freeMissBefore * 4) freeLeft = 1;
    }
    if (--freeLeft < FJ_CAP_FREE_FRAMES - FJ_CAP_FREE_SETTLE) {
      freeMiss += mNow;
      freeFrame += frameUs > 40000 ? 40000 : frameUs;
      freeBusy += busyCycles;
      ++freeN;
    }
    if (freeLeft == 0) {
      const uint32_t fm = freeN ? freeFrame / freeN : 0;
      // freeMissBefore is over 16 frames, freeMiss over freeN
      const bool fewer = freeMiss * 16 * 2 <= freeMissBefore * freeN;
      const bool noSlower = fm <= (freeFrameBefore > 20400 ? freeFrameBefore : 20400);
      // Or: without the cap the game needs fewer cycles than the cap gave it (it spent them in a
      // wait the core skips only with no cap), with no more early lines a frame than before (and
      // at most 2 a frame more)
      const bool lessWork = freeN && freeBusy * 10 < (uint64_t)freeCapCycles * 9 * freeN;
      const bool noMoreLate = freeMiss * 16 <= freeMissBefore * freeN + 2 * 16 * freeN;
      fj_cap_free_last[0] = freeMissBefore; fj_cap_free_last[1] = freeMiss; fj_cap_free_last[2] = freeN;
      fj_cap_free_last[3] = freeFrameBefore; fj_cap_free_last[4] = fm; fj_cap_free_last[5] = freeCap;
      if (noSlower && (fewer || (lessWork && noMoreLate))) {
        ++fj_cap_free_kept;
        freeGap = FJ_CAP_FREE_GAP;
        ceilHold = 0;
        hold = FJ_CAP_HOLD;   // and no step down for a while
      }
      else {
        // Back as before the try: the cap, and the speed the board ran the game at (in the try
        // the board was behind, which would push the next step down too far: R-Type then fell to
        // a cap of 9 MHz, with 40,000-70,000 early lines in 15 s)
        fj_cap_apply(freeCap);
        fj_cap_achieved = freeAchieved;
        freeGap = freeGap * 2 > FJ_CAP_FREE_GAP_MAX ? FJ_CAP_FREE_GAP_MAX : freeGap * 2;
      }
      freeWait = freeGap;
      freeDone = true;
      // The early lines of the try do not count for the steps after it
      for (uint32_t i = 0; i < 16; ++i) missHist[i] = 0;
      missSum = 0;
    }
    if (fj_cap_khz < fj_cap_min_seen) fj_cap_min_seen = fj_cap_khz;
    return;
  }
  if (freeWait) --freeWait;
  {
    // The cycles of a frame at the cap (busyCycles counts the Z80's cycles of the frame)
    const uint32_t capCycles = (uint32_t)((uint64_t)fj_cap_khz * ft / 3500);
    // Only when the Z80 is slower than the display: a try in a game whose frames keep time
    // (Martianoids Enhanced: early lines at 20 ms frames) only cost early lines (14,000 in 15 s
    // went to 18,000-26,000 when early lines or a cap used up also started a try)
    // (and only well slower: above 23 ms, 43 frames a second. Pentagram under the cap had 25 to
    // 43 ms; Alien 8 about 21.6 ms, where a kept try gave 9,700-31,700 early lines in 15 s
    // against 0)
    if (FJ_CAP_FREE && !freeDone && !freeWait && !probe && binding && fj_cap_khz < 28000 && frameMean > 23000) {
      ++fj_cap_free_tries;
      freeCap = fj_cap_khz;
      freeMissBefore = miss;
      freeFrameBefore = frameMean;
      freeMiss = freeFrame = freeN = 0;
      freeBusy = 0;
      freeCapCycles = capCycles;
      freeAchieved = fj_cap_achieved;
      freeLeft = FJ_CAP_FREE_FRAMES;
      fj_cap_apply(28000);
      return;
    }
  }
  // A step for early lines is judged over 16 frames, a step for busy time over 4
  static bool probeLate;
  if (probe) {
    if (--probe == 0) {
      const uint32_t capDrop = probeCap > cap ? (probeCap - cap) * 1000 / probeCap : 0;      // per mille
      const uint32_t busyDrop = probeBusy > busy ? (probeBusy - busy) * 1000 / probeBusy : 0;
      const bool missBetter = probeLate && miss * 4 <= probeMiss * 3;
      if (busyDrop * 4 < capDrop && !missBetter) {
        cap = probeCap;
        hold = FJ_CAP_HOLD;
        ++fj_cap_undone;
      }
      else if (missBetter) {
        ceil = probeCap;
        ceilHold = FJ_CAP_CEIL_FRAMES;
      }
    }
  }
  else if (binding && (busy > aim || late) && !hold) {
    // Down by the ratio (for early lines: by a tenth), at most a fifth, then the test
    cap = busy > aim ? (uint32_t)((uint64_t)fj_cap_khz * aim / busy) : fj_cap_khz - fj_cap_khz / 10;
    if (cap < fj_cap_khz - fj_cap_khz / 5) cap = fj_cap_khz - fj_cap_khz / 5;
    // Early lines: a cap above the speed the board runs the game at only lets the Z80 fall behind
    // the display in the heavy part of a frame; at once below that speed (at most half way down)
    if (late && fj_cap_achieved && fj_cap_fit_on) {
      uint32_t fit = fj_cap_achieved * fj_cap_fit_pc / 100;
      if (fit < fj_cap_khz / 2) fit = fj_cap_khz / 2;
      if (fit < cap) cap = fit;
    }
    if (cap < FJ_CAP_MIN) cap = FJ_CAP_MIN;
    if (cap < fj_cap_khz) {
      // (a step for early lines is judged by them over 16 frames: while the Z80 is behind the
      // display every frame is busy all through, whatever the cap)
      probeLate = late || busy <= aim;
      probe = probeLate ? 16 : 4;
      probeCap = fj_cap_khz;
      probeBusy = busy;
      probeMiss = miss;
    }
  }
  else if (binding && busy < 200 * FJ_CAP_LOW && fj_cap_khz < 28000 && sinceMiss >= FJ_CAP_UP_CLEAN) {
    // Up a quarter of the way to what would fit, at most 5 % a frame. While the game runs slower
    // than the cap the cap stays: there is nothing to measure it by, and a game that goes back to
    // 28 MHz (R-Type between its 3.5 MHz parts) finds it where it fitted (it went up to 28 MHz
    // in those parts before, and the heavy part started with 2-3 s of early lines)
    uint32_t up = cap / 20;
    {
      const uint32_t fit = busy ? (uint32_t)((uint64_t)fj_cap_khz * aim / busy) : 28000;
      const uint32_t q = (fit > cap ? fit - cap : 0) / 4;
      if (q < up) up = q;
    }
    if (up < 50) up = 50;
    cap += up;
    if (ceilHold && cap > ceil - ceil / 20) cap = cap - up > ceil - ceil / 20 ? cap - up : ceil - ceil / 20;
  }
  if (cap < FJ_CAP_MIN) cap = FJ_CAP_MIN;
  if (cap > 28000) cap = 28000;
  if (cap != fj_cap_khz) {
    fj_cap_khz = cap;
    fj_zx->nextMaxSpeed(cap >= 28000 ? 0 : cap);
  }
  if (cap < fj_cap_min_seen) fj_cap_min_seen = cap;
#endif
}

uint32_t fj_next_cap_board_khz() { return fj_cap_achieved; }
void fj_next_cap_fit(bool on) { fj_cap_fit_on = on; }
void fj_next_cap_fit_percent(uint32_t pc) { if (pc >= 30 && pc <= 120) fj_cap_fit_pc = pc; }
uint32_t fj_next_cap_fit_percent_get() { return fj_cap_fit_pc; }

void fj_next_cap_set(uint32_t khz) {
#if FJ_CAP_CONTROLLER
  fj_cap_auto = khz == 0;
#else
  if (!khz) khz = 28000;
#endif
  fj_cap_khz = khz ? khz : 28000;
  fj_zx->nextMaxSpeed(khz >= 28000 ? 0 : khz);
}

void fj_next_cap_get(uint32_t* khz, uint32_t* minSeen, bool* autoOn, bool reset, uint32_t* meanKhz, uint32_t* undone) {
  *khz = fj_cap_khz;
  *minSeen = fj_cap_min_seen;
  *autoOn = fj_cap_auto;
  if (meanKhz) *meanKhz = fj_cap_sum_n ? fj_cap_sum_mhz100 / fj_cap_sum_n * 10 : fj_cap_khz;
  if (undone) *undone = fj_cap_undone;
  if (reset) {
    fj_cap_min_seen = fj_cap_khz;
    fj_cap_sum_mhz100 = fj_cap_sum_n = 0;
    fj_cap_undone = 0;
    fj_cap_free_tries = fj_cap_free_kept = 0;
  }
}

void fj_next_cap_free_get(uint32_t* tries, uint32_t* kept, uint32_t* last) {
  *tries = fj_cap_free_tries; *kept = fj_cap_free_kept;
  if (last) for (uint32_t i = 0; i < 6; ++i) last[i] = fj_cap_free_last[i];
}

// The busy MHz (x100) of the last n frames: mean and 95th percentile
void fj_next_busy(uint32_t* frames, uint32_t* mean100, uint32_t* p95_100, bool reset) {
  const uint32_t n = fj_busy_n < FJ_BUSY_N ? fj_busy_n : FJ_BUSY_N;
  *frames = n;
  *mean100 = *p95_100 = 0;
  if (n) {
    uint64_t sum = 0;
    uint32_t hist[64] = {0};   // 0.5 MHz steps up to 32 MHz
    for (uint32_t i = 0; i < n; ++i) {
      sum += fj_busy[i];
      uint32_t b = fj_busy[i] / 50;
      hist[b > 63 ? 63 : b]++;
    }
    *mean100 = (uint32_t)(sum / n);
    uint32_t acc = 0, b = 0;
    for (; b < 64; ++b) { acc += hist[b]; if (acc * 100 >= n * 95) break; }
    *p95_100 = (b + 1) * 50;
  }
  if (reset) fj_busy_n = 0;
}

static bool fj_moves_on = true;
void fj_next_moves(bool on) { fj_moves_on = on; }

void fj_next_frame() {
  fj_speed_frames[fj_zx->speed() & 3] = fj_speed_frames[fj_zx->speed() & 3] + 1;
  const uint32_t t0 = time_us_32();
  fj_next_cap(t0);
  bool changed = false;

  // The pins: the pages that the picture reads now (the ULA screen, Layer 2, the tilemap), and the
  // Layer 2 buffer shown before when the game flips two (it draws into that one, through port
  // 0x123B, which the samples of the MMU slots do not see), as the core says. All that are missing
  // come in at once: the line function cannot wait for the PSRAM.
  uint8_t shown[ZxNext::PAGES_SHOWN_ALL];
  uint32_t shownNow = 0;
  const uint32_t count = fj_zx->nextPagesShownAll(shown, shownNow);
  bool same = count == fj_pin_count;
  for (uint32_t i = 0; same && i < count; ++i) same = shown[i] == fj_pins[i];
  if (!same) {
    // The pages pinned until now may stay a while (FJ_UNPIN_KEEP)
    for (uint32_t i = 0; i < fj_pin_count; ++i) {
      fj_pin[fj_pins[i]] = false;
      if (FJ_UNPIN_KEEP && fj_where[fj_pins[i]] >= 0) fj_since[fj_where[fj_pins[i]]] = fj_frames;
    }
    for (uint32_t i = 0; i < count; ++i) {
      fj_pins[i] = shown[i];
      fj_pin[shown[i]] = true;
    }
    fj_pin_count = count;
  }
  for (uint32_t i = 0; i < fj_pin_count; ++i) {
    const uint32_t p = fj_pins[i];
    if (fj_where[p] >= 0) continue;
    const int32_t n = fj_find_place(0, true);
    if (n < 0) break;
    fj_evict(n);
    fj_bring(p, n);
    changed = true;
  }

  // One busy page from the PSRAM (not with "nexmem moves off")
  uint32_t hot = 0, heat = 0;
  for (uint32_t p = FJ_NEXT_FIRST; p < FJ_NEXT_PAGES; ++p) {
    if (fj_where[p] < 0 && fj_heat[p] > heat) {
      heat = fj_heat[p];
      hot = p;
    }
  }
  if (heat >= FJ_BUSY && fj_moves_on) {
    const int32_t n = fj_find_place(heat, false);
    if (n >= 0) {
      fj_evict(n);
      fj_bring(hot, n);
      changed = true;
    }
  }

  if (++fj_frames % FJ_DECAY_FRAMES == 0) {
    for (uint32_t p = 0; p < FJ_NEXT_PAGES; ++p) fj_heat[p] >>= 1;
  }
  if (changed) {
    fj_zx->nextPages(fj_table);
    const uint32_t dt = time_us_32() - t0;
    fj_copy_us += dt;
    if (dt > fj_max_us) fj_max_us = dt;
  }
}

// The cycle counter of the core (DWT), for timeLines
static uint32_t fj_cycles() { return m33_hw->dwt_cyccnt; }

bool fj_next_time_lines(uint32_t y0, uint32_t n, ZxNext::Timing& t) {
  static_assert(sizeof(ZxNextScratch) <= 2 * FJ_PAGE, "the scratch takes two places");
  // The scratch of the line function goes into the last two places, for the time of the test (the
  // pages there go home; the next frames bring back what is needed)
  for (uint32_t n = FJ_NEXT_PLACES - 2; n < FJ_NEXT_PLACES; ++n) fj_evict(n);
  fj_zx->nextPages(fj_table);
  busy_wait_us(200);   // A line the other core may be drawing from those places
  // (through a pointer the compiler does not follow: the scratch spans two places)
  uint8_t* volatile places = &fj_place[0][0];
  ZxNextScratch* w = new (places + (FJ_NEXT_PLACES - 2) * FJ_PAGE) ZxNextScratch();
  static uint16_t out[ZX_NEXT_LINE_WIDTH_HIRES + 8];
  m33_hw->demcr |= M33_DEMCR_TRCENA_BITS;
  m33_hw->dwt_ctrl |= M33_DWT_CTRL_CYCCNTENA_BITS;
  fj_zx->nextTimeLines(y0, n, *w, out, fj_cycles, t);
  w->~ZxNextScratch();
  return true;
}

static void fj_next_slow_check();

void fj_next_second() {
  fj_next_slow_check();
  FruitJamNextStats& s = fj_second;
  s.promotionsPerSecond = fj_promotions - fj_last_promotions;
  s.writeBacksPerSecond = fj_writebacks - fj_last_writebacks;
  s.cleanDropsPerSecond = fj_clean - fj_last_clean;
  fj_last_promotions = fj_promotions;
  fj_last_writebacks = fj_writebacks;
  fj_last_clean = fj_clean;
  s.copyUsPerSecond = fj_copy_us;
  fj_copy_us = 0;
  s.samplesPerSecond = fj_samples;
  s.psramSamplesPerSecond = fj_psram_samples;
  s.pcPsramPerSecond = fj_pc_psram;
  s.spPsramPerSecond = fj_sp_psram;
  fj_samples = 0;
  fj_psram_samples = 0;
  fj_pc_psram = 0;
  fj_sp_psram = 0;
}

FruitJamNextStats fj_next_stats(bool resetMax) {
  FruitJamNextStats s = fj_second;
  s.places = FJ_NEXT_PLACES;
  s.inRam = 0;
  for (uint32_t n = 0; n < FJ_NEXT_PLACES; ++n) if (fj_owner[n] >= 0) ++s.inRam;
  s.pinned = fj_pin_count;
  s.pinnedMissing = 0;
  for (uint32_t i = 0; i < fj_pin_count; ++i) if (fj_where[fj_pins[i]] < 0) ++s.pinnedMissing;
  s.promotions = fj_promotions;
  s.writeBacks = fj_writebacks;
  s.cleanDrops = fj_clean;
  s.maxCopyUs = fj_max_us;
  s.useDma = fj_use_dma;
  if (resetMax) fj_max_us = 0;
  return s;
}

void fj_next_use_dma(bool dma) { fj_use_dma = dma; }

uint32_t fj_next_page_where(uint32_t n, uint32_t* heat) {
  if (n >= FJ_NEXT_PAGES) return 3;
  if (heat) *heat = fj_heat[n];
  return fj_where[n] >= 0 ? (fj_pin[n] ? 4 : 1) : 2;
}

// Uses the last place and the homes of the last 24 pages (192K, more than the 16K cache of the XIP,
// so that the PSRAM itself is measured). The place is emptied first (its page goes home); each home
// is copied to the place and back, so it keeps its bytes.
void fj_next_copy_test(uint32_t n, uint32_t* us) {
  uint8_t* place = fj_place[FJ_NEXT_PLACES - 1];
  if (fj_owner[FJ_NEXT_PLACES - 1] >= 0) {
    fj_evict(FJ_NEXT_PLACES - 1);
    fj_zx->nextPages(fj_table);
  }
  // Only the way that is chosen (the DMA one disturbs the picture, see fj_use_dma)
  {
    const uint32_t k = fj_use_dma;
    uint32_t tin = 0, tout = 0;
    for (uint32_t i = 0; i < n; ++i) {
      const uint32_t page = FJ_NEXT_PAGES - 1 - (i % 24);
      if (fj_where[page] >= 0) continue;
      const uint32_t t0 = time_us_32();
      fj_copy(place, fj_home(page));
      const uint32_t t1 = time_us_32();
      fj_copy(fj_home(page), place);
      tout += time_us_32() - t1;
      tin += t1 - t0;
    }
    us[k * 2] = tin / n;
    us[k * 2 + 1] = tout / n;
  }
  uint32_t t = time_us_32();
  for (uint32_t i = 0; i < n; ++i) fj_page_crc(place);
  us[4] = (time_us_32() - t) / n;
}

// ---- The picture on two cores
//
// While the Z80 runs, core 0 takes the registers of each line of the picture when the raster
// reaches it (ZxSpectrum::nextCapture, in the line handler) into a ring, and core 1 draws the lines
// from the ring (nextRender) as the display needs them. Core 0 waits when FJ_RING_AHEAD lines are
// not drawn yet, so the Z80 keeps step with the display (the sound follows, see FruitJamAudio.cpp);
// core 1 waits for a line only while the display does not need it yet, then shows the line above
// once more. While the Z80 is stopped (menu, pause, a command), core 1 draws with nextLine from
// the machine as it is.
#ifndef FJ_RING_AHEAD
#define FJ_RING_AHEAD 16
#endif
// The places of the ring, a power of 2: never more than FJ_RING_AHEAD lines are in it
#define FJ_RING (FJ_RING_AHEAD <= 16 ? 16 : 32)
static_assert(FJ_RING_AHEAD <= FJ_RING, "the ring is too small");
// FJ_LINE_COPY 1 (the default): the bytes that the ULA shows on a line are kept with its registers.
// Without it (0) core 1 reads them up to FJ_RING_AHEAD lines later than the border and the registers,
// and a program that changes the screen in step with the raster shows the wrong bars. 64 bytes a line
#ifndef FJ_LINE_COPY
#define FJ_LINE_COPY 1
#endif
static ZxNextLineState fj_ring_s[FJ_RING];
#if FJ_LINE_COPY
static uint32_t fj_ring_ula[FJ_RING][16];
#endif
static volatile uint32_t fj_ring_head;    // Lines captured (core 0)
static volatile uint32_t fj_ring_tail;    // Lines drawn or dropped (core 1)
static volatile bool fj_live = true;      // The Z80 is stopped: core 1 may use nextLine
static volatile bool fj_in_live;          // Core 1 is in nextLine
static volatile bool fj_in_ring;          // Core 1 is taking a line from the ring
static volatile bool fj_hold;
// The Z80 cannot keep step with the display (it runs slower than real time, a game at 28 MHz):
// then core 1 draws with nextLine while the Z80 runs, as the sound sets its pace (see fj_next_second)
static volatile bool fj_slow;
static int fj_draw_mode;                  // 0 auto, 1 always nextLine, 2 always the captured lines
static uint32_t fj_slow_seconds, fj_slow_good, fj_slow_missed, fj_slow_frames, fj_slow_switches;
static ZxNextLineState fj_last;           // The registers of the last line drawn (core 1)
static bool fj_last_ok;             // Core 0 resets or loads the machine: no nextLine
static volatile uint32_t fj_cap_waits, fj_cap_wait_us, fj_cap_skips, fj_rd_missed, fj_rd_stale, fj_rd_live;

static void __not_in_flash_func(fj_next_on_line)(void*, uint32_t y) {
  if (fj_live) return;   // Core 1 draws with nextLine (the Z80 is slow, see fj_next_second)
  FJ_PROF_START(c0);
  const uint32_t h = fj_ring_head;
  if (h - fj_ring_tail >= FJ_RING_AHEAD) {
    const uint32_t t0 = time_us_32();
    fj_cap_waits = fj_cap_waits + 1;
    while (h - fj_ring_tail >= FJ_RING_AHEAD) {
      // Core 1 takes no lines while the display is outside the area (about 4 ms a frame: the
      // border lines and the blanking); longer than a frame means it does not draw: this line is
      // left out
      if (time_us_32() - t0 > 20000) {
        fj_cap_skips = fj_cap_skips + 1;
        return;
      }
    }
    fj_cap_wait_us = fj_cap_wait_us + (time_us_32() - t0);
  }
  FJ_PROF_END(FJ_PROF_CAPTURE_WAIT, c0);
  FJ_PROF_START(c1);
  fj_zx->nextCapture(y, fj_ring_s[h % FJ_RING]);
#if FJ_LINE_COPY
  fj_zx->nextCaptureUla(fj_ring_s[h % FJ_RING], fj_ring_ula[h % FJ_RING]);
#endif
  __dmb();
  fj_ring_head = h + 1;
  FJ_PROF_END(FJ_PROF_CAPTURE, c1);
}

void __not_in_flash_func(fj_next_running)(bool running) {
  if (!running) {
    fj_cap_fresh = FJ_CAP_FRESH_FRAMES;
    if (!fj_live) {
      fj_live = true;
      __dmb();
      // Core 1 is out of the ring now (it looks at fj_live inside fj_in_ring): the lines captured
      // before the Z80 stopped are not needed, their sprite lists are freed here, before anything
      // on this core can reset the machine (a reset starts the lists again)
      while (fj_in_ring) tight_loop_contents();
      for (uint32_t t = fj_ring_tail; t != fj_ring_head; ++t) fj_zx->nextDone(fj_ring_s[t % FJ_RING]);
      fj_ring_tail = fj_ring_head;
      // and the list of the last line drawn (kept for early lines)
      if (fj_last_ok) {
        fj_zx->nextDone(fj_last);
        fj_last.sprOn = false;
      }
    }
  }
  else if (fj_live && !fj_slow) {
    fj_live = false;
    __dmb();
    while (fj_in_live) tight_loop_contents();
  }
}

void fj_next_hold(bool hold) {
  if (hold) {
    fj_next_running(false);   // The lines captured so far are freed
    fj_hold = true;
    __dmb();
    while (fj_in_live) tight_loop_contents();
  }
  else {
    // A new program: it starts drawing from the captured lines again
    if (fj_draw_mode == 0 && fj_slow) {
      fj_slow = false;
      fj_slow_seconds = 0;
      fruitJamAudioFollow(true);
    }
    fj_hold = false;
  }
}

extern bool zx_hstx_can_wait();
extern volatile uint32_t zx_hstx_source_wait;

uint32_t __not_in_flash_func(fj_next_line)(uint32_t nl, uint32_t frame, uint16_t* px) {
  const uint32_t t0 = systick_hw->cvr;
  while (true) {
    if (fj_live) {
      fj_in_live = true;
      __dmb();
      if (fj_live && !fj_hold) {
        // (it may have waited for the Z80 before that was stopped)
        zx_hstx_source_wait = (t0 - systick_hw->cvr) & 0xffffff;
        const uint32_t n = fj_zx->nextLine(nl, px);
        __dmb();
        fj_in_live = false;
        fj_rd_live = fj_rd_live + 1;
        return n;
      }
      fj_in_live = false;
      // (held: the machine is being reset or loaded, the line above once more. Only when the display needs it: such
      // a line takes hardly any room, so the queue would have the lines of three frames, and after the reset the Z80
      // would wait for the display to use them up)
      if (fj_hold && !zx_hstx_can_wait()) {
        zx_hstx_source_wait = (t0 - systick_hw->cvr) & 0xffffff;
        return 0;
      }
      continue;
    }
    fj_in_ring = true;
    __dmb();
    if (fj_live) {
      fj_in_ring = false;
      continue;
    }
    const uint32_t t = fj_ring_tail;
    if (t != fj_ring_head) {
      __dmb();
      ZxNextLineState& s = fj_ring_s[t % FJ_RING];
      // Lines of the area are 0 to 255: the distance from nl, -128 to 127
      const int32_t d = (int8_t)(uint8_t)(s.y - nl);
      if (d <= 0) {
        uint32_t n = 0;
        if (d == 0) {
          zx_hstx_source_wait = (t0 - systick_hw->cvr) & 0xffffff;
#ifdef FJ_CAP_LOG
          {
            extern volatile uint32_t fj_render_max;
            const uint32_t r0 = systick_hw->cvr;
            n = fj_zx->nextRender(s, fj_zx->nextScratch(), px);
            const uint32_t rd = (r0 - systick_hw->cvr) & 0xffffff;
            if (rd > fj_render_max) fj_render_max = rd;
          }
#else
          n = fj_zx->nextRender(s, fj_zx->nextScratch(), px);
#endif
          // The registers of this line, its sprite list too, are kept for a line the Z80 has not
          // got to yet: that line is drawn with the sprites (they do not blink when lines come
          // early). The list of the line kept before is given back.
          if (fj_last_ok) fj_zx->nextDone(fj_last);
          fj_last = s;
          fj_last.ulaCopy = 0;   // (its place in the ring is used again; an early line reads the memory)
          fj_last_ok = true;
        }
        else {
          fj_rd_stale = fj_rd_stale + 1;
          fj_zx->nextDone(s);
        }
        __dmb();
        fj_ring_tail = t + 1;
        fj_in_ring = false;
        if (d == 0) return n;
        continue;
      }
    }
    fj_in_ring = false;
    // Not there yet: wait while the display does not need it
    if (!zx_hstx_can_wait()) {
      // The Z80 is behind the display (it runs slower than real time): the line from the
      // registers and the sprite list of the last line drawn
      fj_rd_missed = fj_rd_missed + 1;
      zx_hstx_source_wait = (t0 - systick_hw->cvr) & 0xffffff;
      if (!fj_last_ok) return 0;
      fj_last.y = nl;
      return fj_zx->nextRender(fj_last, fj_zx->nextScratch(), px);
    }
  }
}

static uint32_t fj_cap_wait_us_total() { return fj_cap_wait_us; }
[[maybe_unused]] static uint32_t fj_rd_missed_total() { return fj_rd_missed; }

FruitJamNextRing fj_next_ring() {
  FruitJamNextRing r;
  r.captureWaits = fj_cap_waits;
  r.captureWaitUs = fj_cap_wait_us;
  r.captureSkips = fj_cap_skips;
  r.renderMissed = fj_rd_missed;
  r.renderStale = fj_rd_stale;
  r.renderLive = fj_rd_live;
  r.inRing = fj_ring_head - fj_ring_tail;
  r.slow = fj_slow;
  r.slowSwitches = fj_slow_switches;
  return r;
}

void fj_next_draw_mode(int mode) {
  fj_draw_mode = mode;
  fj_slow_seconds = 0;
  fj_slow_good = 0;
  fj_slow = mode == 1;
  fruitJamAudioFollow(mode != 1);
  if (fj_slow) fj_next_running(false);
}

static void fj_next_slow_check() {
  // The speed cap keeps the Z80 in step now (fj_next_cap): no going back to nextLine for a slow Z80
  // unless asked (FJ_SLOW_FALLBACK)
#ifndef FJ_SLOW_FALLBACK
  return;
#endif
  if (fj_draw_mode) return;
  const uint32_t missed = fj_rd_missed - fj_slow_missed;
  fj_slow_missed = fj_rd_missed;
  const uint32_t frames = fj_zx->frames() - fj_slow_frames;
  fj_slow_frames = fj_zx->frames();
  if (!fj_slow) {
    // Missed lines in two seconds one after the other (a move of pages misses some once)
    if (missed > 2000) {
      if (++fj_slow_seconds >= 2) {
        fj_slow = true;
        fj_slow_good = 0;
        fj_slow_switches = fj_slow_switches + 1;
        fruitJamAudioFollow(false);
        fj_next_running(false);
      }
    }
    else {
      fj_slow_seconds = 0;
    }
  }
  else {
    // Back when the Z80 makes its frames in time for 3 seconds: frames of the Z80 a second
    // against 3.5 MHz / the T-states of a frame, with 2 % to spare
    const uint32_t ft = fj_zx->frameTStates();
    if (ft && frames * ft * 100 >= 3500000u * 98u) {
      if (++fj_slow_good >= 3) {
        fj_slow = false;
        fj_slow_seconds = 0;
        fruitJamAudioFollow(true);
      }
    }
    else {
      fj_slow_good = 0;
    }
  }
}
