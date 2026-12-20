// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// DVI out of the HSTX of the RP2350 for the Adafruit Fruit Jam, see FruitJamHstx.h.
//
// Written for this emulator from the RP2350 datasheet (chapter 12.11, HSTX) and the register
// definitions of the Pico SDK. The way the DMA is chained (a command channel that writes four
// registers of a data channel from a list, one entry for each part of a line) is the one of the
// dvi_out_hstx_encoder example of pico-examples (BSD-3-Clause, Raspberry Pi) and of the Fruit Jam
// video test that came before this; no code of either is copied here.
//
// The TMDS control symbols carry the syncs on lane 0 (C0 = HSYNC, C1 = VSYNC, DVI 1.0 chapter 3.2.2).
// Both modes have negative syncs: the level is 1 outside the pulse.

#include "FruitJamHstx.h"
#include "hardware/sync.h"

#include "pico/stdlib.h"
#include "hardware/dma.h"
#include "hardware/clocks.h"
#include "hardware/irq.h"
#include "hardware/structs/bus_ctrl.h"
#include "hardware/structs/hstx_ctrl.h"
#include "hardware/structs/hstx_fifo.h"
#include "hardware/structs/systick.h"

typedef struct {
  uint16_t hFront, hSync, hBack, hActive;
  uint16_t vFront, vSync, vBack, vActive;
} hstx_timing_t;

static const hstx_timing_t hstx_timings[2] = {
  // CEA-861 mode 17, 720x576 50 Hz: 864 x 625 at 27 MHz
  { 12, 64, 68, 720,   5, 5, 39, 576 },
  // CEA-861 mode 2, 720x480 59.94 Hz: 858 x 525 at 27 MHz
  { 16, 62, 60, 720,   9, 6, 30, 480 }
};

// HSTX command words
#define HSTX_CMD_RAW_REPEAT (0x1u << 12)
#define HSTX_CMD_TMDS       (0x2u << 12)
#define HSTX_CMD_NOP        (0xfu << 12)

// The 10 bit TMDS control symbols for C1 C0 = 00, 01, 10 and 11
#define TMDS_CTRL_00 0x354u
#define TMDS_CTRL_01 0x0abu
#define TMDS_CTRL_10 0x154u
#define TMDS_CTRL_11 0x2abu

// Lane 0 has the syncs, lanes 1 and 2 send C = 00
#define HSTX_SYNC(c) ((c) | (TMDS_CTRL_00 << 10) | (TMDS_CTRL_00 << 20))
#define SYM_IDLE        HSTX_SYNC(TMDS_CTRL_11) // No sync pulse
#define SYM_HSYNC       HSTX_SYNC(TMDS_CTRL_10) // The hsync pulse
#define SYM_VSYNC       HSTX_SYNC(TMDS_CTRL_01) // A line of the vsync pulse
#define SYM_VSYNC_HSYNC HSTX_SYNC(TMDS_CTRL_00) // and its hsync pulse

#define HSTX_VBLANK_WORDS 6
#define HSTX_ACTIVE_WORDS 9
static uint32_t hstx_vblank_vsync[HSTX_VBLANK_WORDS];
static uint32_t hstx_vblank[HSTX_VBLANK_WORDS];
static uint32_t hstx_active[HSTX_ACTIVE_WORDS];

// A black pixel, for the lines before the renderer has given any
static uint16_t hstx_black[2] __attribute__((aligned(4)));

// The DMA list: one entry of 4 words for each line of the blanking above the picture; then a ring
// for HSTX_RING_LINES lines of pixels (each line twice: the syncs, the pixels, the syncs, the
// pixels), which the DMA goes round until the lines of the frame are out; one entry that sends
// the DMA back to the start of the ring, or on to the blanking below the picture (hstx_ring_next);
// an entry for each line of the blanking below; one at the end that starts the list again. The
// lines of a frame are a multiple of HSTX_RING_LINES. The interrupt writes the pixel entries of
// a line in the ring a line before it is sent (hstx_line_set).
#define HSTX_RING_LINES 8
#define HSTX_LIST_ENTRIES (49 + 4 * HSTX_RING_LINES + 2)
static uint32_t hstx_list[HSTX_LIST_ENTRIES * 4];
static uint32_t *hstx_ring;          // The first entry of the ring
static uint32_t hstx_ring_addr;      // Its address, and that of the blanking below the picture
static uint32_t hstx_below_addr;
static uint32_t hstx_ring_next;      // Where the DMA goes at the end of the ring: one of the two
// The first word (ctrl) of a pixel entry for each kind of line, without and with the interrupt
static uint32_t hstx_px_ctrl[3][2];

static int hstx_dma_data = -1;
static int hstx_dma_list = -1;
static hstx_mode_t hstx_cur_mode = HSTX_MODE_720x576x50;
static uint32_t hstx_cur_lines = 288;

// Counted over all frames since the mode was started:
static volatile uint32_t hstx_sent;   // lines that have been sent twice
static hstx_fill_t hstx_fill;         // fills the buffer of a line, in the interrupt
static volatile uint32_t hstx_filled; // the next line to fill (counted over all frames)
static volatile uint32_t hstx_frames;
static volatile uint32_t hstx_late;
static volatile uint32_t hstx_skipped;    // lines the renderer did not make, because they had gone out
static volatile uint32_t hstx_bad_frames; // frames whose time was not the nominal one (a lost sync)
static volatile uint32_t hstx_frame_us;   // the time of the last frame
static uint32_t hstx_frame_t;             // when the last frame ended, 0 at the start
static uint32_t hstx_nominal_us;          // the time of a frame of the mode
static uint32_t hstx_prev_frame_us;       // the time of the frame before, 0 for none
static volatile bool hstx_need_restart;   // the HSTX has run out of data: start it again
static volatile uint32_t hstx_restarts;
static uint32_t hstx_line_t;              // when the last line interrupt came
volatile uint32_t hstx_bad_lines;         // line interrupts that came more than 1 us off the 64 us
volatile uint32_t hstx_line_min = 0xffffffff, hstx_line_max;
// The time of the fill function in the interrupt (SysTick cycles of the core of the interrupt, if
// it runs): summed, calls, and the longest (control port "status")
volatile uint32_t hstx_fill_sum, hstx_fill_calls, hstx_fill_max;
static volatile bool hstx_stop;
static volatile bool hstx_stopped;
static bool hstx_running;

static uint32_t hstx_active_start;   // The entry of the list of the first line with pixels
static uint32_t hstx_frame_base;     // hstx_sent at the start of this frame
static uint32_t hstx_last_region;    // Where the list channel was at the last interrupt: 0 above the picture, 1 in the ring, 2 below
static uint32_t hstx_last_e;         // The entries of the ring started at the last interrupt, in this time round
static uint32_t hstx_pass;           // The times round the ring in this frame
static uint32_t hstx_list_start;     // The address of the list, for the DMA to read at the end of a frame

// The DMA list runs by itself, frame after frame: its last entry sets the list channel back to the
// start of the list. So the syncs and the timing of the frame never wait for the CPU. This
// interrupt (after each line, and at the end of the frame) only counts: it works out from where
// the list channel is how many lines of this frame have gone out, so an interrupt that comes late,
// or two that come as one, cannot make the count go wrong.
static void __not_in_flash_func(hstx_dma_irq)() {
  dma_hw->intr = 1u << hstx_dma_data;
  const uint32_t lines = hstx_cur_lines;
  const uint32_t ra = dma_hw->ch[hstx_dma_list].read_addr;
  const uint32_t t = time_us_32();
  // Where the list channel is (the entries it has started: the one being sent is the last)
  uint32_t region, e = 0;
  if (ra < hstx_ring_addr) {
    region = 0;
  }
  else if (ra < hstx_below_addr || (ra == hstx_below_addr && hstx_ring_next == hstx_ring_addr)) {
    region = 1;
    e = (ra - hstx_ring_addr + 15) >> 4;
  }
  else {
    region = 2;
  }
  if (region == 0 && hstx_last_region != 0) {
    // The list went back to the start: a new frame
    hstx_frame_base += lines;
    hstx_frames = hstx_frames + 1;
    // Each frame must take the time of the mode. When the HSTX has run out of data (the DMA was
    // held up), the frame was longer, and the monitor has lost the picture: after that the output
    // stays wrong until the HSTX is started again, so the renderer does that (hstx_restart).
    // This interrupt can come late too, which makes one frame look longer and the next shorter by
    // the same time; so two frames are taken together.
    if (hstx_frame_t) {
      uint32_t d = t - hstx_frame_t;
      hstx_frame_us = d;
      if (hstx_prev_frame_us) {
        const uint32_t two = d + hstx_prev_frame_us;
        if (two + 3 < 2 * hstx_nominal_us || two > 2 * hstx_nominal_us + 3) {
          hstx_bad_frames = hstx_bad_frames + 1;
          hstx_need_restart = true;
          d = hstx_nominal_us;   // Not counted again with the next frame
        }
      }
      hstx_prev_frame_us = d;
    }
    hstx_frame_t = t;
    if (hstx_stop) {
      dma_channel_abort(hstx_dma_list);
      dma_channel_abort(hstx_dma_data);
      dma_hw->intr = 1u << hstx_dma_data;
      hstx_stopped = true;
    }
  }
  if (region == 0) {
    // Round the ring when the frame comes to it
    hstx_ring_next = hstx_ring_addr;
    hstx_pass = 0;
  }
  else if (region == 1 && hstx_last_region == 1 && e < hstx_last_e) {
    hstx_pass++;
  }
  hstx_last_region = region;
  hstx_last_e = e;
  // A line (two lines on the screen) has 4 entries; it has gone out when the entry after its last
  // one has been started
  uint32_t done = region == 0 ? 0 : region == 2 ? lines : hstx_pass * HSTX_RING_LINES + (e ? (e - 1) >> 2 : 0);
  if (done > lines) done = lines;
  const uint32_t s = hstx_frame_base + done;
  if (s != hstx_sent) {
    // How long since the last line: 64 us, unless the interrupt was held up
    if (done > 1) {
      const uint32_t d = t - hstx_line_t;
      if (d < hstx_line_min) hstx_line_min = d;
      if (d > hstx_line_max) hstx_line_max = d;
      if (d + 1 < 64 || d > 64 + 1) hstx_bad_lines = hstx_bad_lines + 1;
    }
    hstx_line_t = t;
    hstx_sent = s;
  }
  // The buffer of the line after the one going out now is filled, as late as can be: line s is
  // going out, line s + 1 is filled (HSTX_FILL_AHEAD). The lines of a frame are filled from the
  // end of the blanking before it (an interrupt there too), not during the blanking after
  // the frame before, so the renderer has the time of the blanking to get ahead.
  if (hstx_fill && region != 0 && done < lines) {
    const uint32_t end = hstx_frame_base + lines - 1;
    uint32_t want = s + HSTX_FILL_AHEAD;
    if (want > end) want = end;
    uint32_t f = hstx_filled;
    // Line s is going out once its first entry has started; then it is not filled any more
    const uint32_t first = hstx_pass || e ? s + 1 : s;
    if (f < first) {
      // Behind (an interrupt that came very late): not into the buffer that is going out
      hstx_late = hstx_late + (first - f);
      f = first;
    }
    const uint32_t t0 = systick_hw->cvr;
    uint32_t calls = 0;
    while (f <= want) {
      hstx_fill(f);
      // From the second line of the last time round the ring on, the DMA leaves the ring at its end
      if (f - hstx_frame_base > lines - HSTX_RING_LINES) hstx_ring_next = hstx_below_addr;
      ++f;
      ++calls;
    }
    if (calls) {
      const uint32_t dt = (t0 - systick_hw->cvr) & 0xffffff;
      hstx_fill_sum += dt;
      hstx_fill_calls += calls;
      if (dt > hstx_fill_max) hstx_fill_max = dt;
    }
    hstx_filled = f;
  }
  __sev();
}

hstx_mode_t __not_in_flash_func(hstx_mode)() { return hstx_cur_mode; }

uint32_t __not_in_flash_func(hstx_lines)() { return hstx_cur_lines; }

hstx_stats_t hstx_stats() {
  const hstx_timing_t *t = &hstx_timings[hstx_cur_mode];
  const uint32_t h = t->hFront + t->hSync + t->hBack + t->hActive;
  hstx_stats_t s = { hstx_frames, hstx_late, (uint32_t)((uint64_t)2 * h * clock_get_hz(clk_sys) / 27000000), hstx_skipped, hstx_bad_frames, hstx_frame_us, hstx_restarts };
  return s;
}

bool hstx_init() {
  // 27 MHz pixels, 10 bits each, two bits for each cycle of the HSTX: 135 MHz, half the system
  // clock at 270 MHz; at the other clocks PLL_USB gives 135 MHz for it alone (FruitJamClock.cpp)
  if (clock_get_hz(clk_sys) == 270000000) {
    clock_configure(clk_hstx, 0, CLOCKS_CLK_HSTX_CTRL_AUXSRC_VALUE_CLK_SYS, clock_get_hz(clk_sys), clock_get_hz(clk_sys) / 2);
  }
  else {
    clock_configure(clk_hstx, 0, CLOCKS_CLK_HSTX_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB, 135000000, 135000000);
  }

  hstx_dma_data = dma_claim_unused_channel(false);
  hstx_dma_list = dma_claim_unused_channel(false);
  if (hstx_dma_data < 0 || hstx_dma_list < 0) return false;

  // A pixel is RGB565 in the low half of the word: lane 0 is blue (bits 4-0), lane 1 green (10-5)
  // and lane 2 red (15-11). Each is turned so that its top bit is bit 7, where the TMDS encoder
  // takes NBITS + 1 bits from (the bits below are 0: 31 of 255 is sent as 248).
  hstx_ctrl_hw->expand_tmds =
    4u  << HSTX_CTRL_EXPAND_TMDS_L2_NBITS_LSB |
    8u  << HSTX_CTRL_EXPAND_TMDS_L2_ROT_LSB |
    5u  << HSTX_CTRL_EXPAND_TMDS_L1_NBITS_LSB |
    3u  << HSTX_CTRL_EXPAND_TMDS_L1_ROT_LSB |
    4u  << HSTX_CTRL_EXPAND_TMDS_L0_NBITS_LSB |
    29u << HSTX_CTRL_EXPAND_TMDS_L0_ROT_LSB;
  // Two pixels in each word (the low half first), one command word or symbol in each word
  hstx_ctrl_hw->expand_shift =
    2u << HSTX_CTRL_EXPAND_SHIFT_ENC_N_SHIFTS_LSB |
    16u << HSTX_CTRL_EXPAND_SHIFT_ENC_SHIFT_LSB |
    1u << HSTX_CTRL_EXPAND_SHIFT_RAW_N_SHIFTS_LSB |
    0u << HSTX_CTRL_EXPAND_SHIFT_RAW_SHIFT_LSB;
  hstx_ctrl_hw->csr = 0;

  // The pairs of the Fruit Jam: clock on GPIO 12/13, lane 0 on 14/15, lane 1 on 16/17, lane 2 on 18/19.
  // The lower pin of a pair is the inverted one. bit[n] is GPIO 12 + n.
  hstx_ctrl_hw->bit[0] = HSTX_CTRL_BIT0_CLK_BITS | HSTX_CTRL_BIT0_INV_BITS;
  hstx_ctrl_hw->bit[1] = HSTX_CTRL_BIT0_CLK_BITS;
  for (uint32_t lane = 0; lane < 3; ++lane) {
    const uint32_t sel = (lane * 10) << HSTX_CTRL_BIT0_SEL_P_LSB | (lane * 10 + 1) << HSTX_CTRL_BIT0_SEL_N_LSB;
    hstx_ctrl_hw->bit[2 + lane * 2] = sel | HSTX_CTRL_BIT0_INV_BITS;
    hstx_ctrl_hw->bit[3 + lane * 2] = sel;
  }
  for (uint32_t pin = 12; pin <= 19; ++pin) {
    gpio_set_function(pin, GPIO_FUNC_HSTX);
    gpio_set_drive_strength(pin, GPIO_DRIVE_STRENGTH_4MA);
  }

  dma_hw->irq_ctrl[0].inte = dma_hw->irq_ctrl[0].inte | (1u << hstx_dma_data);
  irq_set_exclusive_handler(DMA_IRQ_0, hstx_dma_irq);
  irq_set_priority(DMA_IRQ_0, PICO_HIGHEST_IRQ_PRIORITY);
  irq_set_enabled(DMA_IRQ_0, true);

  // The DMA goes first on the bus, or the HSTX may run out of data
  bus_ctrl_hw->priority = BUSCTRL_BUS_PRIORITY_DMA_W_BITS | BUSCTRL_BUS_PRIORITY_DMA_R_BITS;
  return true;
}

static void hstx_build(const hstx_timing_t *t) {
  uint32_t *p = hstx_vblank_vsync;
  p[0] = HSTX_CMD_RAW_REPEAT | t->hFront;              p[1] = SYM_VSYNC;
  p[2] = HSTX_CMD_RAW_REPEAT | t->hSync;               p[3] = SYM_VSYNC_HSYNC;
  p[4] = HSTX_CMD_RAW_REPEAT | (t->hBack + t->hActive); p[5] = SYM_VSYNC;
  p = hstx_vblank;
  p[0] = HSTX_CMD_RAW_REPEAT | t->hFront;              p[1] = SYM_IDLE;
  p[2] = HSTX_CMD_RAW_REPEAT | t->hSync;               p[3] = SYM_HSYNC;
  p[4] = HSTX_CMD_RAW_REPEAT | (t->hBack + t->hActive); p[5] = SYM_IDLE;
  p = hstx_active;
  p[0] = HSTX_CMD_RAW_REPEAT | t->hFront; p[1] = SYM_IDLE;
  p[2] = HSTX_CMD_NOP;
  p[3] = HSTX_CMD_RAW_REPEAT | t->hSync;  p[4] = SYM_HSYNC;
  p[5] = HSTX_CMD_NOP;
  p[6] = HSTX_CMD_RAW_REPEAT | t->hBack;  p[7] = SYM_IDLE;
  p[8] = HSTX_CMD_TMDS | t->hActive;

  const uint32_t ctrl =
    hstx_dma_list << DMA_CH0_CTRL_TRIG_CHAIN_TO_LSB |
    DREQ_HSTX << DMA_CH0_CTRL_TRIG_TREQ_SEL_LSB |
    DMA_CH0_CTRL_TRIG_INCR_READ_BITS |
    DMA_SIZE_32 << DMA_CH0_CTRL_TRIG_DATA_SIZE_LSB |
    DMA_CH0_CTRL_TRIG_EN_BITS;
  const uint32_t quiet = ctrl | DMA_CH0_CTRL_TRIG_IRQ_QUIET_BITS;
  const uint32_t fifo = (uintptr_t)&hstx_fifo_hw->fifo;
  // The pixel entries: halfwords (each sent twice), words (two pixels), or one halfword again and again
  const uint32_t px16 = (ctrl & ~DMA_CH0_CTRL_TRIG_DATA_SIZE_BITS) | DMA_SIZE_16 << DMA_CH0_CTRL_TRIG_DATA_SIZE_LSB;
  hstx_px_ctrl[HSTX_LINE_NARROW][1] = px16;
  hstx_px_ctrl[HSTX_LINE_WIDE][1] = ctrl;
  hstx_px_ctrl[HSTX_LINE_SOLID][1] = px16 & ~DMA_CH0_CTRL_TRIG_INCR_READ_BITS;
  for (uint32_t k = 0; k < 3; ++k) hstx_px_ctrl[k][0] = hstx_px_ctrl[k][1] | DMA_CH0_CTRL_TRIG_IRQ_QUIET_BITS;

  const uint32_t activeStart = t->vSync + t->vBack;
  // A data entry that writes the word at *from to the read address of the list channel: the list
  // goes on from there
  const uint32_t jump = hstx_dma_list << DMA_CH0_CTRL_TRIG_CHAIN_TO_LSB | DREQ_FORCE << DMA_CH0_CTRL_TRIG_TREQ_SEL_LSB |
    DMA_SIZE_32 << DMA_CH0_CTRL_TRIG_DATA_SIZE_LSB | DMA_CH0_CTRL_TRIG_EN_BITS;
  uint32_t *e = hstx_list;
  // The blanking above the picture; the line before its last raises the interrupt (the first
  // lines are filled then, a line before they go out)
  for (uint32_t v = 0; v < activeStart; ++v) {
    *e++ = v + 2 == activeStart ? ctrl : quiet; *e++ = fifo; *e++ = HSTX_VBLANK_WORDS;
    *e++ = (uintptr_t)(v < t->vSync ? hstx_vblank_vsync : hstx_vblank);
  }
  // The ring: the sync words, then the pixels (black until the renderer gives them), twice; the
  // interrupt after the second time the line is sent
  hstx_ring = e;
  hstx_ring_addr = (uintptr_t)e;
  for (uint32_t a = 0; a < 2 * HSTX_RING_LINES; ++a) {
    *e++ = quiet; *e++ = fifo; *e++ = HSTX_ACTIVE_WORDS; *e++ = (uintptr_t)hstx_active;
    *e++ = hstx_px_ctrl[HSTX_LINE_SOLID][a & 1]; *e++ = fifo; *e++ = t->hActive / 2; *e++ = (uintptr_t)hstx_black;
  }
  *e++ = jump | DMA_CH0_CTRL_TRIG_IRQ_QUIET_BITS;
  *e++ = (uintptr_t)&dma_hw->ch[hstx_dma_list].read_addr; *e++ = 1; *e++ = (uintptr_t)&hstx_ring_next;
  hstx_below_addr = (uintptr_t)e;
  hstx_ring_next = hstx_ring_addr;
  // The blanking below the picture
  for (uint32_t v = 0; v < t->vFront; ++v) {
    *e++ = quiet; *e++ = fifo; *e++ = HSTX_VBLANK_WORDS; *e++ = (uintptr_t)hstx_vblank;
  }
  // The last entry starts the list again, with the interrupt for the end of the frame
  hstx_list_start = (uintptr_t)hstx_list;
  hstx_active_start = activeStart;
  *e++ = jump;
  *e++ = (uintptr_t)&dma_hw->ch[hstx_dma_list].read_addr; *e++ = 1; *e++ = (uintptr_t)&hstx_list_start;
}

// The number of words of the DMA list and of the sync tables that are not what hstx_build made
// (something else wrote over them), and the FIFO status
uint32_t hstx_check(uint32_t *fifoStat) {
  static uint32_t a[HSTX_ACTIVE_WORDS], b[HSTX_VBLANK_WORDS], c[HSTX_VBLANK_WORDS];
  static uint32_t lsum;
  static bool have = false;
  uint32_t sum = 0;
  // (not the pixel entries of the ring, which change with every line)
  for (uint32_t i = 0; i < HSTX_LIST_ENTRIES * 4; ++i) {
    const uint32_t r = i - (uint32_t)(hstx_ring - hstx_list);
    if (r < 4 * 4 * HSTX_RING_LINES && (r & 4)) continue;
    sum = sum * 31 + hstx_list[i];
  }
  if (!have) {
    for (uint32_t i = 0; i < HSTX_ACTIVE_WORDS; ++i) a[i] = hstx_active[i];
    for (uint32_t i = 0; i < HSTX_VBLANK_WORDS; ++i) { b[i] = hstx_vblank[i]; c[i] = hstx_vblank_vsync[i]; }
    lsum = sum;
    have = true;
  }
  uint32_t bad = sum != lsum ? 1000 : 0;
  for (uint32_t i = 0; i < HSTX_ACTIVE_WORDS; ++i) bad += a[i] != hstx_active[i];
  for (uint32_t i = 0; i < HSTX_VBLANK_WORDS; ++i) bad += (b[i] != hstx_vblank[i]) + (c[i] != hstx_vblank_vsync[i]);
  *fifoStat = hstx_fifo_hw->stat;
  return bad;
}

static void hstx_halt() {
  if (!hstx_running) return;
  hstx_stop = true;
  absolute_time_t until = make_timeout_time_ms(100);
  while (!hstx_stopped && !time_reached(until)) tight_loop_contents();
  // Let the FIFO run empty and the last blank line go out
  while (!(hstx_fifo_hw->stat & HSTX_FIFO_STAT_EMPTY_BITS) && !time_reached(until)) tight_loop_contents();
  busy_wait_us(100);
  hstx_ctrl_hw->csr = 0;
  if (!hstx_stopped) {
    dma_channel_abort(hstx_dma_list);
    dma_channel_abort(hstx_dma_data);
    dma_hw->intr = 1u << hstx_dma_data;
  }
  hstx_running = false;
}

void hstx_start(hstx_mode_t mode) {
  hstx_halt();
  const hstx_timing_t *t = &hstx_timings[mode];
  hstx_cur_mode = mode;
  hstx_cur_lines = t->vActive >> 1;
  hstx_nominal_us = (uint32_t)(((uint64_t)(t->hFront + t->hSync + t->hBack + t->hActive) *
    (t->vFront + t->vSync + t->vBack + t->vActive) + 13) / 27);
  hstx_frame_t = 0;
  hstx_prev_frame_us = 0;
  hstx_need_restart = false;
  hstx_build(t);
  hstx_sent = 0;
  hstx_filled = 0;
  hstx_frame_base = 0;
  hstx_last_region = 0;
  hstx_last_e = 0;
  hstx_pass = 0;
  hstx_stop = false;
  hstx_stopped = false;

  hstx_ctrl_hw->csr =
    HSTX_CTRL_CSR_EXPAND_EN_BITS |
    5u << HSTX_CTRL_CSR_CLKDIV_LSB |
    5u << HSTX_CTRL_CSR_N_SHIFTS_LSB |
    2u << HSTX_CTRL_CSR_SHIFT_LSB |
    HSTX_CTRL_CSR_EN_BITS;

  // The list channel writes 4 registers of the data channel, ctrl to read_addr_trig, from a ring of 16 bytes
  dma_channel_config c = dma_channel_get_default_config(hstx_dma_list);
  channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
  channel_config_set_read_increment(&c, true);
  channel_config_set_write_increment(&c, true);
  channel_config_set_ring(&c, true, 4);
  dma_hw->intr = 1u << hstx_dma_data;
  hstx_running = true;
  dma_channel_configure(hstx_dma_list, &c, &dma_hw->ch[hstx_dma_data].al3_ctrl, hstx_list, 4, true);
}

bool __not_in_flash_func(hstx_restart_needed)() { return hstx_need_restart; }

void hstx_restart() {
  hstx_restarts = hstx_restarts + 1;
  hstx_start(hstx_cur_mode);
}

void hstx_set_fill(hstx_fill_t fill) { hstx_fill = fill; }

uint32_t __not_in_flash_func(hstx_fill_next)() { return hstx_filled; }

uint32_t __not_in_flash_func(hstx_sent_lines)() { return hstx_sent; }

// The two pixel entries of line n (the first one, the second 8 words after it)
static inline uint32_t* hstx_px_entry(uint32_t n) {
  return hstx_ring + 4 * (4 * ((n % hstx_cur_lines) % HSTX_RING_LINES) + 1);
}

void __not_in_flash_func(hstx_line_set)(uint32_t n, const uint16_t *px, uint32_t kind) {
  uint32_t *e = hstx_px_entry(n);
  e[0] = hstx_px_ctrl[kind][0]; e[3] = (uintptr_t)px;
  e[8] = hstx_px_ctrl[kind][1]; e[11] = (uintptr_t)px;
}

void __not_in_flash_func(hstx_line_repeat)(uint32_t n) {
  uint32_t *e = hstx_px_entry(n);
  const uint32_t *p = hstx_px_entry(n - 1);
  e[0] = p[0]; e[3] = p[3];
  e[8] = p[8]; e[11] = p[11];
}
