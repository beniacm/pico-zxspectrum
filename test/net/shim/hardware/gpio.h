// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* hardware/gpio.h for test_jobs.c: the chip select and the ready line of the fake ESP. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#define GPIO_FUNC_SPI 1
#define GPIO_FUNC_SIO 5
#define GPIO_OUT 1
#define GPIO_IN 0
#ifdef __cplusplus
extern "C" {
#endif
void gpio_put(unsigned pin, bool value);
bool gpio_get(unsigned pin);
static inline void gpio_init(unsigned pin) { (void)pin; }
static inline void gpio_set_dir(unsigned pin, bool out) { (void)pin; (void)out; }
static inline void gpio_set_function(unsigned pin, unsigned f) { (void)pin; (void)f; }
static inline unsigned gpio_get_function(unsigned pin) { (void)pin; return GPIO_FUNC_SPI; }
static inline bool gpio_is_dir_out(unsigned pin) { (void)pin; return false; }
static inline void gpio_pull_up(unsigned pin) { (void)pin; }
static inline void gpio_pull_down(unsigned pin) { (void)pin; }
static inline void gpio_disable_pulls(unsigned pin) { (void)pin; }
#ifdef __cplusplus
}
#endif
