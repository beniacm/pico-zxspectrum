// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// The system clock of the Next image of the Fruit Jam, see FruitJamClock.h.
//
// 336 MHz (a multiple of 48 MHz): the order is the one a Fruit Jam Doom port uses for its faster
// clock (facts only, the code is our own):
//  1. the core voltage up (1.30 V);
//  2. the flash read slower before the clock goes up (84 MHz: divider 4; the sample delay
//     (RXDELAY) 3 half cycles; 14 cycles between selects), or fetches from the flash fault;
//  3. PLL_SYS to 336 MHz (set_sys_clock_khz);
//  4. USB and the ADC from PLL_SYS divided by 7 (exactly 48 MHz), the peripherals from PLL_SYS
//     undivided, so that nothing uses PLL_USB any more;
//  5. PLL_USB to 135 MHz (VCO 1080 MHz, 4 x 2) for the HSTX alone (FruitJamHstx.c).
// The PSRAM timing comes from the clock later (fj_psram_retime). Everything that counts in CPU
// cycles takes clock_get_hz(clk_sys).

#include "FruitJamClock.h"
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/pll.h"
#include "hardware/vreg.h"
#include "hardware/watchdog.h"
#include "hardware/adc.h"
#include "hardware/sync.h"
#include "hardware/structs/qmi.h"
#include "hardware/regs/qmi.h"

#define FJ_CLOCK_MHZ 336
static bool fj_adc_ready;

// The flash: slower before the clock goes up (divider 4: 84 MHz, RXDELAY 3, 14 cycles between
// selects). Runs from RAM, no fetch from the flash while the timing changes.
static void __no_inline_not_in_flash_func(fj_flash_timing)(void) {
  const uint32_t save = save_and_disable_interrupts();
  uint32_t t = qmi_hw->m[0].timing;
  t &= ~(QMI_M0_TIMING_CLKDIV_BITS | QMI_M0_TIMING_RXDELAY_BITS | QMI_M0_TIMING_MIN_DESELECT_BITS);
  t |= (4u << QMI_M0_TIMING_CLKDIV_LSB) | (3u << QMI_M0_TIMING_RXDELAY_LSB) | (14u << QMI_M0_TIMING_MIN_DESELECT_LSB);
  qmi_hw->m[0].timing = t;
  // A read through the window so that the new timing is in use before going on
  (void)*(volatile uint32_t*)XIP_NOCACHE_NOALLOC_BASE;
  restore_interrupts(save);
}

void fj_clock_init(void) {
  vreg_set_voltage(VREG_VOLTAGE_1_30);
  sleep_ms(10);
  fj_flash_timing();
  sleep_ms(10);
  set_sys_clock_khz(FJ_CLOCK_MHZ * 1000, true);
  sleep_ms(10);
  // 48 MHz for USB and the ADC from PLL_SYS; the peripherals at the full clock (the divider of
  // clk_peri has 2 bits only, it cannot give 48 MHz; the SD card and the others set their
  // dividers from clock_get_hz(clk_peri) when they start)
  const uint32_t hz = FJ_CLOCK_MHZ * 1000000u;
  clock_configure(clk_usb, 0, CLOCKS_CLK_USB_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS, hz, 48000000);
  clock_configure(clk_adc, 0, CLOCKS_CLK_ADC_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS, hz, 48000000);
  clock_configure(clk_peri, 0, CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS, hz, hz);
  // PLL_USB for the HSTX alone: 12 MHz x 90 = 1080 MHz, / 4 / 2 = 135 MHz
  pll_init(pll_usb, 1, 1080000000, 4, 2);
  sleep_ms(10);
}

uint32_t fj_clock_mhz(void) { return clock_get_hz(clk_sys) / 1000000; }
// From the regulator (0.55 V and 50 mV a step up to 1.30 V)
uint32_t fj_clock_mv(void) {
  const uint32_t v = (uint32_t)vreg_get_voltage();
  return v <= (uint32_t)VREG_VOLTAGE_1_30 ? 550 + 50 * v : 0;
}

void fj_clock_restart(void) {
  watchdog_reboot(0, 0, 10);
  while (true) tight_loop_contents();
}

int32_t fj_clock_temp_dc(void) {
  if (!fj_adc_ready) {
    adc_init();
    adc_set_temp_sensor_enabled(true);
    fj_adc_ready = true;
  }
  // The sensor is the last input of the ADC (8 on the RP2350B)
  adc_select_input(NUM_ADC_CHANNELS - 1);
  uint32_t sum = 0;
  for (uint32_t i = 0; i < 16; ++i) sum += adc_read();
  // 27 C at 0.706 V, -1.721 mV a degree, 3.3 V full scale (12 bits)
  const float v = (float)sum / 16.0f * 3.3f / 4096.0f;
  return (int32_t)((27.0f - (v - 0.706f) / 0.001721f) * 10.0f);
}
