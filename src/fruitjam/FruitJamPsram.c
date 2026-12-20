// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// The PSRAM of the Adafruit Fruit Jam, see FruitJamPsram.h.
//
// Written from the RP2350 datasheet (the QMI chapter: direct mode, the M1 timing and the read and
// write formats), the register definitions of the Pico SDK, and the commands of the APS6404L
// datasheet (AP Memory): reset enable 0x66, reset 0x99, read ID 0x9F, enter quad mode 0x35,
// exit quad mode 0xF5, quad read 0xEB (6 wait clocks), quad write 0x38. The chip allows a
// select of at most 8 us and needs at least 18 ns between two.

#include "FruitJamPsram.h"
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/clocks.h"
#include "hardware/sync.h"
#include "hardware/structs/qmi.h"
#include "hardware/structs/xip_ctrl.h"
#include "hardware/regs/qmi.h"
#include <string.h>

#define FJ_PSRAM_MAX_HZ 100000000u      // The fastest clock used for the PSRAM
#define FJ_PSRAM_DIRECT_MAX_HZ 10000000u // and for the commands sent in direct mode

static fj_psram_info_t fj_psram;

// Send a byte in direct mode, 1 or 4 bits at a time, and give what came back
static uint8_t __no_inline_not_in_flash_func(fj_direct_xfer)(uint8_t b, bool quad) {
  qmi_hw->direct_tx = (quad ? (2u << QMI_DIRECT_TX_IWIDTH_LSB) | QMI_DIRECT_TX_OE_BITS : 0) | b;
  while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS) tight_loop_contents();
  while (qmi_hw->direct_csr & QMI_DIRECT_CSR_RXEMPTY_BITS) tight_loop_contents();
  return (uint8_t)qmi_hw->direct_rx;
}

static void __no_inline_not_in_flash_func(fj_direct_select)(bool on) {
  if (on) hw_set_bits(&qmi_hw->direct_csr, QMI_DIRECT_CSR_ASSERT_CS1N_BITS);
  else hw_clear_bits(&qmi_hw->direct_csr, QMI_DIRECT_CSR_ASSERT_CS1N_BITS);
  // A little time with the chip select as it is now
  for (volatile int i = 0; i < 20; ++i);
}

// A command of one byte on its own
static void __no_inline_not_in_flash_func(fj_direct_command)(uint8_t c, bool quad) {
  fj_direct_select(true);
  fj_direct_xfer(c, quad);
  fj_direct_select(false);
}

static void __no_inline_not_in_flash_func(fj_psram_setup)(uint32_t sys_hz, bool full) {
  const uint32_t save = save_and_disable_interrupts();

  if (full) {
    // Direct mode, with a slow clock, while the cache and XIP of the flash wait
    uint32_t div = (sys_hz + FJ_PSRAM_DIRECT_MAX_HZ - 1) / FJ_PSRAM_DIRECT_MAX_HZ;
    if (div > 255) div = 255;
    qmi_hw->direct_csr = (div << QMI_DIRECT_CSR_CLKDIV_LSB) | QMI_DIRECT_CSR_EN_BITS;
    while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS) tight_loop_contents();

    // The chip can still be in quad mode after a reset of the RP2350 alone: leave it first
    fj_direct_command(0xf5, true);
    fj_direct_command(0x66, false);
    fj_direct_command(0x99, false);
    // At least 50 us after the reset; nothing from the flash may run here
    for (volatile uint32_t i = 0; i < sys_hz / 50000; ++i);

    // Read ID: the command, 3 bytes of address, then the ID
    fj_direct_select(true);
    fj_direct_xfer(0x9f, false);
    for (int i = 0; i < 3; ++i) fj_direct_xfer(0, false);
    for (int i = 0; i < 8; ++i) fj_psram.id[i] = fj_direct_xfer(0xff, false);
    fj_direct_select(false);

    // 0x0D is AP Memory, 0x5D a known good die
    fj_psram.found = fj_psram.id[0] == 0x0d && fj_psram.id[1] == 0x5d;
    if (fj_psram.found) fj_direct_command(0x35, false);

    qmi_hw->direct_csr = 0;
  }

  if (fj_psram.found) {
    uint32_t clkdiv = (sys_hz + FJ_PSRAM_MAX_HZ - 1) / FJ_PSRAM_MAX_HZ;
    if (clkdiv < 2) clkdiv = 2;
    const uint32_t mhz = sys_hz / 1000000;
    // 8 us at most in units of 64 cycles, 18 ns at least between selects, in cycles
    const uint32_t maxSelect = (8 * mhz) / 64;
    const uint32_t minDeselect = (18 * mhz + 999) / 1000 + 1;
    // When to sample what the chip sends, in half cycles of the system clock (4 at 270 MHz and 90 MHz,
    // which was found to work on this board)
    const uint32_t rxdelay = sys_hz > 150000000 ? clkdiv + 1 : 2;
    qmi_hw->m[1].timing =
      (1u << QMI_M1_TIMING_COOLDOWN_LSB) |
      (QMI_M1_TIMING_PAGEBREAK_VALUE_1024 << QMI_M1_TIMING_PAGEBREAK_LSB) |
      (maxSelect << QMI_M1_TIMING_MAX_SELECT_LSB) |
      (minDeselect << QMI_M1_TIMING_MIN_DESELECT_LSB) |
      (rxdelay << QMI_M1_TIMING_RXDELAY_LSB) |
      (clkdiv << QMI_M1_TIMING_CLKDIV_LSB);
    // Quad read 0xEB: command, address, 6 wait clocks (24 bits), data, all 4 bits at a time
    qmi_hw->m[1].rfmt =
      (QMI_M1_RFMT_PREFIX_WIDTH_VALUE_Q << QMI_M1_RFMT_PREFIX_WIDTH_LSB) |
      (QMI_M1_RFMT_ADDR_WIDTH_VALUE_Q << QMI_M1_RFMT_ADDR_WIDTH_LSB) |
      (QMI_M1_RFMT_SUFFIX_WIDTH_VALUE_Q << QMI_M1_RFMT_SUFFIX_WIDTH_LSB) |
      (QMI_M1_RFMT_DUMMY_WIDTH_VALUE_Q << QMI_M1_RFMT_DUMMY_WIDTH_LSB) |
      (QMI_M1_RFMT_DATA_WIDTH_VALUE_Q << QMI_M1_RFMT_DATA_WIDTH_LSB) |
      (QMI_M1_RFMT_PREFIX_LEN_VALUE_8 << QMI_M1_RFMT_PREFIX_LEN_LSB) |
      (QMI_M1_RFMT_DUMMY_LEN_VALUE_24 << QMI_M1_RFMT_DUMMY_LEN_LSB);
    qmi_hw->m[1].rcmd = 0xeb;
    // Quad write 0x38: command, address, data, no wait
    qmi_hw->m[1].wfmt =
      (QMI_M1_WFMT_PREFIX_WIDTH_VALUE_Q << QMI_M1_WFMT_PREFIX_WIDTH_LSB) |
      (QMI_M1_WFMT_ADDR_WIDTH_VALUE_Q << QMI_M1_WFMT_ADDR_WIDTH_LSB) |
      (QMI_M1_WFMT_SUFFIX_WIDTH_VALUE_Q << QMI_M1_WFMT_SUFFIX_WIDTH_LSB) |
      (QMI_M1_WFMT_DUMMY_WIDTH_VALUE_Q << QMI_M1_WFMT_DUMMY_WIDTH_LSB) |
      (QMI_M1_WFMT_DATA_WIDTH_VALUE_Q << QMI_M1_WFMT_DATA_WIDTH_LSB) |
      (QMI_M1_WFMT_PREFIX_LEN_VALUE_8 << QMI_M1_WFMT_PREFIX_LEN_LSB);
    qmi_hw->m[1].wcmd = 0x38;
    hw_set_bits(&xip_ctrl_hw->ctrl, XIP_CTRL_WRITABLE_M1_BITS);
    fj_psram.clkdiv = clkdiv;
  }

  restore_interrupts(save);
}

static uint32_t fj_psram_size() {
  // Write the number of each power of two at its address, from the top down; where the
  // addresses repeat, a lower one overwrites a higher one. The window is 16 MB, so 8 MB is the
  // highest address tried: if nothing repeats up to it, the chip has 16 MB.
  volatile uint32_t* const p = (volatile uint32_t*)FJ_PSRAM_BASE_NOCACHE;
  const uint32_t save0 = p[0];
  for (uint32_t s = 1u << 23; s >= 1u << 16; s >>= 1) p[s >> 2] = s;
  p[0] = 0;
  uint32_t size = 1u << 16;
  for (uint32_t s = 1u << 16; s <= 1u << 23; s <<= 1) {
    if (p[s >> 2] != s) break;
    size = s << 1;
  }
  p[0] = save0;
  return size;
}

bool fj_psram_init() {
  memset(&fj_psram, 0, sizeof(fj_psram));
  gpio_set_function(FJ_PSRAM_CS_PIN, GPIO_FUNC_XIP_CS1);
  fj_psram_setup(clock_get_hz(clk_sys), true);
  if (fj_psram.found) fj_psram.size = fj_psram_size();
  return fj_psram.found;
}

void fj_psram_retime() {
  if (fj_psram.found) fj_psram_setup(clock_get_hz(clk_sys), false);
}

const fj_psram_info_t* fj_psram_info() { return &fj_psram; }

bool fj_psram_test(uint32_t keep) {
  if (!fj_psram.found || keep >= fj_psram.size) return false;
  volatile uint32_t* const p = (volatile uint32_t*)(FJ_PSRAM_BASE_NOCACHE + keep);
  const uint32_t n = (fj_psram.size - keep) >> 2;
  // A part of 256K is timed, the rest is only written and read back
  const uint32_t nt = n < (1u << 16) ? n : (1u << 16);
  uint32_t errors = 0;
  uint32_t t0 = time_us_32();
  for (uint32_t i = 0; i < nt; ++i) p[i] = i * 0x9e3779b9u;
  uint32_t t1 = time_us_32();
  for (uint32_t i = 0; i < nt; ++i) errors += p[i] != i * 0x9e3779b9u;
  uint32_t t2 = time_us_32();
  if (t1 == t0) t1 = t0 + 1;
  if (t2 == t1) t2 = t1 + 1;
  fj_psram.writeKBs = (uint32_t)(((uint64_t)nt * 4 * 1000000 / 1024) / (t1 - t0));
  fj_psram.readKBs = (uint32_t)(((uint64_t)nt * 4 * 1000000 / 1024) / (t2 - t1));
  // Every 4K the rest of the chip, so that every address bit is used
  for (uint32_t i = nt; i < n; i += 1024) p[i] = ~i;
  for (uint32_t i = nt; i < n; i += 1024) errors += p[i] != ~i;
  fj_psram.tested = true;
  fj_psram.testOk = errors == 0;
  fj_psram.testBytes = nt * 4 + ((n - nt) / 1024) * 4;
  return fj_psram.testOk;
}
