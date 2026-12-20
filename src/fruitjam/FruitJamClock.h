// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

// The system clock of the Next image of the Fruit Jam: one clock, 336 MHz at 1.30 V
// (fj_clock_init, called in place of set_sys_clock_khz through ZX_HSTX_CLOCK_INIT). There is no
// other step, no setting and no fallback: a restart by the watchdog or after a fault starts at
// 336 again. The picture keeps its own clock (135 MHz for the HSTX, from PLL_USB). The other
// Fruit Jam images do not call fj_clock_init and run at the clock their render loop sets.

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// At the start, in place of set_sys_clock_khz: 336 MHz at 1.30 V. Needs nothing else started.
void fj_clock_init(void);

// The clock the board runs at, in MHz
uint32_t fj_clock_mhz(void);
// The core voltage in mV
uint32_t fj_clock_mv(void);
// The temperature of the chip in tenths of a degree C (the sensor of the ADC)
int32_t fj_clock_temp_dc(void);

// A restart on purpose (the control port "reboot", a restart asked by picotool)
void fj_clock_restart(void);

#ifdef __cplusplus
}
#endif
