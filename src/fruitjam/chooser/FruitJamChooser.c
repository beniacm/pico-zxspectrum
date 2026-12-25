// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// The boot chooser of the Fruit Jam: at the start of the flash, with the partition table in its
// block loop (pt.json). It starts one of the firmware images ("personalities") in the partitions:
// the one asked for by the last one before its restart, else the one of the button held (button 2
// element, button 3 classic, button 3 held until the red LED blinks (2 s) sam, both next), else the
// saved one, else next. An empty or broken partition is passed over. See FruitJamBoot.h for what it
// shares with the images.
//
// No failure may need a hand at the board. The watchdog runs from the first line and through the
// start of the image. The state of the starts is in a register that a reset keeps:
//  - the restart is a failed start when the watchdog ran out (not asked for with watchdog_reboot)
//    within 30 s; after 3 of them the image is given up and the next one is tried; with none left,
//    BOOTSEL. The chooser itself counts as an image here;
//  - besides, 10 starts one after the other that were short (15 s) or ended in the watchdog (within
//    10 minutes), whatever the reason, end in BOOTSEL.
// Both counts only go up until a start that lasts, a wanted restart (the first count) or
// power-off, so an image that hangs cannot be started for ever.

#include "pico/stdlib.h"
#include "pico/bootrom.h"
#include "boot/picobin.h"
#include "hardware/flash.h"
#include "hardware/powman.h"
#include "hardware/sync.h"
#include "hardware/structs/psm.h"
#include "hardware/structs/watchdog.h"
#include "FruitJamBoot.h"
#include "FruitJamBootCfg.h"

#define CHOOSER_WATCHDOG_US 8000000u
#define CHOOSER_FAILS 3u
#define CHOOSER_FAIL_MS 30000u
#define CHOOSER_SHORTS 10u
#define CHOOSER_SHORT_MS 15000u
#define CHOOSER_SHORT_CRASH_MS 600000u
#define CHOOSER_SELF 15u
#define CHOOSER_HOLD 200u                   // Button 3 this long (in 10 ms): sam
#define CHOOSER_LED 29u

#define SDK_WATCHDOG_MAGIC 0x6ab73121u      // scratch[4] after watchdog_enable (hardware_watchdog)
#define CHOOSER_WATCHDOG_MAGIC 0x4d500004u  // The same from here: the image did not get to its own

#define CFG_OFFSET 0x10000u                 // The partition "config" in pt.json
#define CFG_RECORDS ((const FjCfgRec*)(XIP_NOCACHE_NOALLOC_BASE + CFG_OFFSET))

typedef struct { uint32_t bad, shorts, fails, slot; } State;

static uint8_t __attribute__((aligned(4))) work[4096];

static void state_put(const State* s) {
  const uint32_t v = (s->bad << 12) | (s->shorts << 8) | (s->fails << 4) | s->slot;
  powman_hw->scratch[1] = (v << 16) | (~v & 0xffff);
}

static bool state_get(State* s) {
  const uint32_t r = powman_hw->scratch[1], v = r >> 16;
  if (((r ^ ~v) & 0xffff) || !(powman_hw->timer & POWMAN_TIMER_RUN_BITS)) return false;
  *s = (State){ v >> 12, (v >> 8) & 15, (v >> 4) & 15, v & 15 };
  return true;
}

// watchdog_enable of the SDK would write scratch[4], which the image reads for its own count
static void watchdog_on(void) {
  hw_clear_bits(&watchdog_hw->ctrl, WATCHDOG_CTRL_ENABLE_BITS);
  hw_set_bits(&psm_hw->wdsel, PSM_WDSEL_BITS & ~(PSM_WDSEL_ROSC_BITS | PSM_WDSEL_XOSC_BITS));
  watchdog_hw->load = CHOOSER_WATCHDOG_US;
  hw_set_bits(&watchdog_hw->ctrl, WATCHDOG_CTRL_ENABLE_BITS);
}

static void __attribute__((noreturn)) bootsel(void) {
  powman_hw->scratch[0] = powman_hw->scratch[1] = powman_hw->scratch[2] = powman_hw->scratch[3] = 0;
  watchdog_hw->scratch[5] = 0;
  rom_reset_usb_boot_extra(-1, 0, false);
  while (true) tight_loop_contents();
}

static void cfg_erase(uint32_t sector) {
  const uint32_t save = save_and_disable_interrupts();
  flash_range_erase(CFG_OFFSET + sector * FJ_CFG_SECTOR, FJ_CFG_SECTOR);
  restore_interrupts(save);
}

static void cfg_program(uint32_t offset, const uint8_t* page) {
  const uint32_t save = save_and_disable_interrupts();
  flash_range_program(CFG_OFFSET + offset, page, 256);
  restore_interrupts(save);
}

static uint32_t buttons(void) {
  return (gpio_get(4) ? 0 : 1) | (gpio_get(5) ? 0 : 2);
}

// The place of a partition; false when it is erased (no search by the boot ROM then)
static bool partition(uint32_t slot, uint32_t* base, uint32_t* size) {
  uint32_t b[4];
  if (rom_get_partition_table_info(b, 4, PT_INFO_PARTITION_LOCATION_AND_FLAGS | PT_INFO_SINGLE_PARTITION | (slot << 24)) != 3) return false;
  const uint32_t first = (b[1] & PICOBIN_PARTITION_LOCATION_FIRST_SECTOR_BITS) >> PICOBIN_PARTITION_LOCATION_FIRST_SECTOR_LSB;
  const uint32_t last = (b[1] & PICOBIN_PARTITION_LOCATION_LAST_SECTOR_BITS) >> PICOBIN_PARTITION_LOCATION_LAST_SECTOR_LSB;
  *base = XIP_BASE + first * FLASH_SECTOR_SIZE;
  *size = (last + 1 - first) * FLASH_SECTOR_SIZE;
  return *(const uint32_t*)(*base + (XIP_NOCACHE_NOALLOC_BASE - XIP_BASE)) != 0xffffffffu;
}

int main(void) {
  const uint32_t reason = watchdog_hw->reason;
  watchdog_on();
  const uint32_t t0 = time_us_32();
  const uint32_t w4 = watchdog_hw->scratch[4];
  bool crash = reason && (w4 == SDK_WATCHDOG_MAGIC || w4 == CHOOSER_WATCHDOG_MAGIC);

  State s;
  if (state_get(&s)) {
    const uint64_t ms = powman_timer_get_ms();
    if (ms < CHOOSER_SHORT_MS || (crash && ms < CHOOSER_SHORT_CRASH_MS)) s.shorts++;
    else s.shorts = 0;
    if (!crash) s.fails = s.bad = 0;
    else if (ms >= CHOOSER_FAIL_MS) s.fails = 0;
    else s.fails++;
  }
  else s = (State){ 0, 0, 0, CHOOSER_SELF };
  if (s.shorts >= CHOOSER_SHORTS) bootsel();
  if (s.fails >= CHOOSER_FAILS) {
    if (s.slot >= FJ_BOOT_SLOTS) bootsel();
    s.bad |= 1u << s.slot;
    s.fails = 0;
    crash = false;
    watchdog_hw->scratch[5] = 0;   // The next image does not take over the count of this one
  }
  const uint32_t lastSlot = s.slot, fails = s.fails;
  s.slot = CHOOSER_SELF;
  state_put(&s);
  if (!crash || w4 != SDK_WATCHDOG_MAGIC) watchdog_hw->scratch[4] = CHOOSER_WATCHDOG_MAGIC;
  powman_timer_set_ms(0);
  powman_timer_start();
#ifdef CHOOSER_TEST_HANG
  // Only for a test of the escape on the board: the chooser itself hangs
  while (true) tight_loop_contents();
#endif

  // The choice
  uint32_t slot = 0, why = FJ_WHY_DEFAULT;
  const uint32_t req = powman_hw->scratch[0];
  powman_hw->scratch[0] = 0;
  const uint32_t rq = req & 0xff;
  const bool asked = (req & 0xffff0000u) == FJ_BOOT_REQ_MAGIC && ((req >> 8) & 0xff) == (~rq & 0xff) &&
                     (rq & 0x7f) < FJ_BOOT_SLOTS;
  if (asked && (rq & FJ_BOOT_SAVE)) fj_cfg_write(CFG_RECORDS, rq & 0x7f, cfg_erase, cfg_program);
  const int c = fj_cfg_find(CFG_RECORDS);
  const uint32_t saved = c >= 0 && CFG_RECORDS[c].value < FJ_BOOT_SLOTS ? CFG_RECORDS[c].value : FJ_BOOT_NONE;

  for (uint32_t pin = 4; pin <= 5; ++pin) {
    gpio_init(pin);
    gpio_pull_up(pin);
  }
  sleep_us(200);
  uint32_t held = buttons();
  if (held) {
    sleep_ms(5);
    held &= buttons();
  }

  if (saved != FJ_BOOT_NONE) { slot = saved; why = FJ_WHY_SAVED; }
  if (held) {
    slot = held == 3 ? FJ_SLOT_NEXT : held == 2 ? FJ_SLOT_CLASSIC : FJ_SLOT_ELEMENT;
    why = FJ_WHY_BUTTON;
    // The images read these buttons at their start too (the video mode): wait for the release
    for (uint32_t i = 0; i < 300 && buttons(); ++i) {
      uint32_t b, n;
      if (i == CHOOSER_HOLD && held == 2 && partition(FJ_SLOT_SAM, &b, &n)) {
        slot = FJ_SLOT_SAM;
        gpio_init(CHOOSER_LED);
        gpio_set_dir(CHOOSER_LED, GPIO_OUT);
      }
      if (slot == FJ_SLOT_SAM) gpio_put(CHOOSER_LED, i / 10 & 1);
      sleep_ms(10);
    }
  }
  if (asked) { slot = rq & 0x7f; why = FJ_WHY_REQUEST; }
  // After a failed start the same image again (a request is gone by now)
  if (crash && lastSlot < FJ_BOOT_SLOTS) {
    const uint32_t info = fj_boot_info();
    slot = lastSlot;
    if (info) why = FJ_BOOT_INFO_WHY(info);
  }

  uint32_t base[FJ_BOOT_SLOTS], size[FJ_BOOT_SLOTS], present = 0;
  for (uint32_t p = 0; p < FJ_BOOT_SLOTS; ++p) present |= partition(p, &base[p], &size[p]) ? 1u << p : 0;
  powman_hw->scratch[3] = FJ_BOOT_PRESENT_MAGIC | present;

  for (uint32_t i = 0; i <= FJ_BOOT_SLOTS; ++i) {
    // The choice first, then the others in their order
    const uint32_t p = i ? i - 1 : slot;
    if ((i && p == slot) || (s.bad & (1u << p)) || !(present & (1u << p))) continue;
    s.slot = p;
    s.fails = p == lastSlot ? fails : 0;
    state_put(&s);
    powman_hw->scratch[2] = FJ_BOOT_INFO_MAGIC | ((p == slot ? why : FJ_WHY_FALLBACK) << 12) | (saved << 8) | (p << 4) | s.bad;
    powman_hw->scratch[4] = time_us_32() - t0;
    watchdog_hw->load = CHOOSER_WATCHDOG_US;
    // Returns when the partition holds no image that the boot ROM starts
    rom_chain_image(work, sizeof work, base[p], size[p]);
  }
  bootsel();
}
