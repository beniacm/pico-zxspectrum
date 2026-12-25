// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

// The memory of the ZX Spectrum Next tier on the Fruit Jam (see README-next-jam.txt).
//
// The Next has 224 pages of 8K. Pages 0 to 15 are the 128K of the Spectrum, in the RAM of the
// RP2350 as always. Pages 16 to 223 live in the PSRAM (their "home") and the RAM has places for
// some of them (the cache). The page table of the MMU (ZxSpectrum::nextPages) says for each page
// where it is now, so a change of an MMU slot never copies anything: it only takes another
// pointer from the table.
//   - A page that is not in the RAM is used where it is, in the PSRAM (slower).
//   - The pages that the Z80 has mapped are counted as the Z80 runs (fj_next_sample). A page that
//     is mapped often (busy) is copied into a place in the RAM, at the end of a frame, at most one
//     page a frame; the place of the page with the lowest count is taken for it.
//   - A page that was changed in the RAM is written back to its home before its place is used
//     for another page. Changed or not is seen by a CRC32 of the 8K, taken by the DMA when the
//     page came in and again before it goes.
//   - The pages that the picture reads are pinned in the RAM: the line function on core 1
//     cannot wait for the PSRAM. In the Next these are the Layer 2 pages (register 0x12, 6 pages
//     for 256x192, 10 for 320x256 and 640x256); the ULA screens, LoRes, the tilemap, the sprite
//     patterns and the palettes are in the 128K or in the ZxSpectrum object, which are always in
//     the RAM. When register 0x12 or 0x70 changes, the pins follow at the next frame.
// All copies are made on core 0 between two steps of the Z80, so the Z80 never sees a page while
// it moves.

#include <stdint.h>

#include "ZxSpectrum.h"
#include "hardware/structs/m33.h"

// Where the time of core 0 goes (control port "core0"): cycles of the processor (DWT counter, on
// in the Next image) in each part, summed; the Z80 is the rest
enum { FJ_PROF_USB, FJ_PROF_INPUT, FJ_PROF_CONTROL, FJ_PROF_SAMPLE, FJ_PROF_FRAME, FJ_PROF_CAPTURE,
  FJ_PROF_CAPTURE_WAIT, FJ_PROF_AUDIO, FJ_PROF_N };
extern volatile uint32_t fj_prof[FJ_PROF_N];
// The cycles in USB, input and the control port, summed and never reset: not time the Z80 needs
// (the speed cap leaves it out)
extern volatile uint32_t fj_prof_outside;
// The cycles in the capture of lines (which waits for the other core when it needs a sprite list
// that lines not drawn yet still use), summed and never reset: for the speed cap a wait
extern volatile uint32_t fj_prof_capture;
#if ZX_SPECTRUM_NEXT
#define FJ_PROF_START(v) const uint32_t v = m33_hw->dwt_cyccnt
#define FJ_PROF_END(i, v) do { \
    const uint32_t d_ = m33_hw->dwt_cyccnt - (v); \
    fj_prof[i] += d_; \
    if ((i) <= FJ_PROF_CONTROL) fj_prof_outside += d_; \
    if ((i) == FJ_PROF_CAPTURE) fj_prof_capture += d_; \
  } while (0)
#else
#define FJ_PROF_START(v)
#define FJ_PROF_END(i, v)
#endif

struct FruitJamNextStats {
  uint32_t places;            // Places for pages in the RAM (8K each)
  uint32_t inRam;             // Pages 16-223 that are in the RAM now
  uint32_t pinned;            // Pages pinned for the picture now
  uint32_t pinnedMissing;     // Pinned pages that are not in the RAM (no place)
  uint32_t promotions;        // Since the start: pages copied into the RAM
  uint32_t writeBacks;        // pages written back to the PSRAM
  uint32_t cleanDrops;        // pages that left the RAM unchanged (no write back)
  uint32_t promotionsPerSecond, writeBacksPerSecond, cleanDropsPerSecond;
  uint32_t copyUsPerSecond;   // Time spent copying and checking in the last second
  uint32_t maxCopyUs;         // The longest single move (since the last "nexmem")
  uint32_t samplesPerSecond;  // Samples of the 8 MMU slots in the last second
  uint32_t psramSamplesPerSecond; // Of those, slots that showed a page in the PSRAM
  uint32_t pcPsramPerSecond;  // Samples where the PC was in a page in the PSRAM (code fetches there)
  uint32_t spPsramPerSecond;  // Samples where the stack was in a page in the PSRAM
  bool useDma;                // Copies by DMA (true) or by the CPU
};

// Set up the table of pages: all pages 16-223 in the PSRAM, cleared. After the PSRAM is set up.
void fj_next_init(ZxSpectrum* zx);

// Often from the loop of the Z80 on core 0: counts the pages that the 8 slots have mapped
void fj_next_sample();

// At the end of each frame of the Z80 on core 0: the pins, and at most one page moved
void fj_next_frame();

// The speed cap of the Z80 (ZxSpectrum::nextMaxSpeed): 0 automatic (from the time core 0 has),
// otherwise fixed in kHz
void fj_next_cap_set(uint32_t khz);
void fj_next_cap_get(uint32_t* khz, uint32_t* minSeen, bool* autoOn, bool reset, uint32_t* meanKhz = 0, uint32_t* undone = 0);
// The tries of the automatic cap without a cap, and those it kept (since "nexspeed reset")
void fj_next_cap_free_get(uint32_t* tries, uint32_t* kept, uint32_t* last = 0);
// The MHz the game used in the last frames (nextBusyCycles), x100: mean and 95th percentile
void fj_next_busy(uint32_t* frames, uint32_t* mean100, uint32_t* p95_100, bool reset);
// 4K of the PSRAM after the alternate ROM, for the text that the control port types (FruitJamInput.cpp). Only the CPU
// may use it, through this address: a DMA channel must not wait for the PSRAM (see fj_use_dma)
char* fj_next_type_buf();

// The zxnDMA since the last reset: blocks, bytes, bytes in the PSRAM, time of the host in us,
// cycles of the CPU the Z80 was stopped for
void fj_next_dma_get(uint32_t* blocks, uint32_t* bytes, uint32_t* psramBytes, uint32_t* us, uint32_t* charged, bool reset);

// Frames of the Z80 at each CPU speed (register 0x07) since the last reset
void fj_next_speed_frames(uint32_t* out, bool reset);

// Once a second: the counts for the stats
void fj_next_second();

FruitJamNextStats fj_next_stats(bool resetMax);

// Copies by DMA or by the CPU
void fj_next_use_dma(bool dma);

// Measures one 8K copy from the PSRAM to the RAM and back, by the CPU and by the DMA, n times
// each: the times in us (cpuIn, cpuOut, dmaIn, dmaOut, crc check)
void fj_next_copy_test(uint32_t n, uint32_t* us);

// The page table entry n (for the control port): 1 cache, 2 PSRAM, 4 cache and pinned; and the count
uint32_t fj_next_page_where(uint32_t n, uint32_t* heat);

// Times lines y0 to y0 + n - 1 of the picture as it is now with the timing routine of the core
// (ZxNext::timeLines), on this core, with a scratch in two places of the cache
bool fj_next_time_lines(uint32_t y0, uint32_t n, ZxNext::Timing& t);

// The line source of ZxHstxRenderLoop for the Next (core 1): the lines captured on core 0 drawn
// with ZxSpectrum::nextRender, or nextLine while the Z80 is stopped (see FruitJamNext.cpp)
uint32_t fj_next_line(uint32_t nl, uint32_t frame, uint16_t* px);

// From the loop of the Z80 on core 0, every time round: whether the Z80 runs now. Before it runs
// again, core 1 is out of nextLine.
void fj_next_running(bool running);

// Around a reset or a load on core 0 (the control port): core 1 does not use nextLine meanwhile
// (a reset starts the sprite lists again, which nextLine also uses)
void fj_next_hold(bool hold);

struct FruitJamNextRing {
  uint32_t captureWaits;   // Lines where core 0 waited for core 1 (the ring was full)
  uint32_t captureWaitUs;  // and the time it waited
  uint32_t captureSkips;   // Lines not captured (core 1 did not take lines for 3 ms)
  uint32_t renderMissed;   // Lines the display needed before the Z80 got to them (line above shown)
  uint32_t renderStale;    // Captured lines dropped (the display had passed them)
  uint32_t renderLive;     // Lines drawn with nextLine (Z80 stopped)
  uint32_t inRing;
  bool slow;               // The Z80 is slower than real time: core 1 draws with nextLine
  uint32_t slowSwitches;   // Times it went to that
};
FruitJamNextRing fj_next_ring();

// How core 1 draws: 0 auto, 1 always nextLine (as before the two cores), 2 always the captured lines
void fj_next_draw_mode(int mode);
