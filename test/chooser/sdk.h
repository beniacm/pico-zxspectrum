// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// What FruitJamChooser.c takes from the pico-sdk, for choosertest.c
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <unistd.h>

typedef struct {
  struct { uint32_t scratch[8], timer; } powman;
  struct { uint32_t ctrl, load, reason, scratch[8]; } watchdog;
  struct { uint32_t wdsel; } psm;
  uint64_t ms;
} Hw;
extern Hw hw;
#define powman_hw (&hw.powman)
#define watchdog_hw (&hw.watchdog)
#define psm_hw (&hw.psm)
#define POWMAN_TIMER_RUN_BITS 2u
#define WATCHDOG_CTRL_ENABLE_BITS 0x40000000u
#define PSM_WDSEL_BITS 0x01ffffffu
#define PSM_WDSEL_ROSC_BITS 4u
#define PSM_WDSEL_XOSC_BITS 8u
#define XIP_BASE 0x10000000u
#define XIP_NOCACHE_NOALLOC_BASE 0x14000000u
#define FLASH_SECTOR_SIZE 4096u
#define GPIO_OUT 1
#define PT_INFO_PARTITION_LOCATION_AND_FLAGS 0x10u
#define PT_INFO_SINGLE_PARTITION 0x8000u
#define PICOBIN_PARTITION_LOCATION_FIRST_SECTOR_LSB 0u
#define PICOBIN_PARTITION_LOCATION_FIRST_SECTOR_BITS 0x00001fffu
#define PICOBIN_PARTITION_LOCATION_LAST_SECTOR_LSB 13u
#define PICOBIN_PARTITION_LOCATION_LAST_SECTOR_BITS 0x03ffe000u

static inline void hw_set_bits(uint32_t* r, uint32_t v) { *r |= v; }
static inline void hw_clear_bits(uint32_t* r, uint32_t v) { *r &= ~v; }
void sleep_us(uint64_t n);
void sleep_ms(uint32_t n);
uint32_t time_us_32(void);
void tight_loop_contents(void);
void gpio_init(uint32_t p);
void gpio_pull_up(uint32_t p);
void gpio_set_dir(uint32_t p, bool o);
void gpio_put(uint32_t p, bool v);
bool gpio_get(uint32_t p);
uint32_t save_and_disable_interrupts(void);
void restore_interrupts(uint32_t s);
void flash_range_erase(uint32_t o, uint32_t n);
void flash_range_program(uint32_t o, const uint8_t* d, uint32_t n);
uint64_t powman_timer_get_ms(void);
void powman_timer_set_ms(uint64_t ms);
void powman_timer_start(void);
void rom_reset_usb_boot_extra(int a, uint32_t b, bool c);
int rom_get_partition_table_info(uint32_t* b, uint32_t n, uint32_t what);
int rom_chain_image(uint8_t* w, uint32_t n, uint32_t base, uint32_t size);
