// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// The boot chooser on the PC: FruitJamChooser.c as it is, with a made-up RP2350 around it (registers, flash,
// buttons, time), run through chains of starts. choosertest.sh builds and runs it.
#define _GNU_SOURCE
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include "sdk.h"

int chooser_main(void);

Hw hw;
static jmp_buf out;
enum { BOOTSEL = 99, HANG = 98 };

// The world of a start
typedef struct { uint32_t base, size; bool broken; } Part;
static Part parts[5];
static int nParts;
static uint64_t us;
static uint32_t press, from, until;    // The buttons held (bit 0: 2, bit 1: 3), in ms of the start
static uint32_t ranBase, ranSize, ledWrites, bad;

static uint32_t inFlash(uint32_t base) { return base; }
void sleep_us(uint64_t n) { us += n; }
void sleep_ms(uint32_t n) { us += n * 1000ull; }
uint32_t time_us_32(void) { return (uint32_t)us; }
void tight_loop_contents(void) { longjmp(out, HANG); }
void gpio_init(uint32_t p) { (void)p; }
void gpio_pull_up(uint32_t p) { (void)p; }
void gpio_set_dir(uint32_t p, bool o) { if (p != 29 || !o) ++bad; }
void gpio_put(uint32_t p, bool v) { (void)v; if (p != 29) ++bad; ++ledWrites; }
bool gpio_get(uint32_t p) {
  const uint32_t ms = us / 1000;
  return !(p >= 4 && p <= 5 && (press & (1u << (p - 4))) && ms >= from && ms < until);
}
uint32_t save_and_disable_interrupts(void) { return 0; }
void restore_interrupts(uint32_t s) { (void)s; }
static void place(uint32_t o, uint32_t n) { if (o < 0x10000 || o + n > 0x12000) { ++bad; printf("a write outside of config: %x\n", o); } }
void flash_range_erase(uint32_t o, uint32_t n) { place(o, n); memset((void*)(uintptr_t)(XIP_BASE + o), 0xff, n); us += 40000; }
void flash_range_program(uint32_t o, const uint8_t* d, uint32_t n) {
  place(o, n);
  uint8_t* const p = (uint8_t*)(uintptr_t)(XIP_BASE + o);
  for (uint32_t i = 0; i < n; ++i) p[i] &= d[i];
}
uint64_t powman_timer_get_ms(void) { return hw.ms; }
void powman_timer_set_ms(uint64_t ms) { hw.ms = ms; }
void powman_timer_start(void) { hw.powman.timer |= POWMAN_TIMER_RUN_BITS; }
void rom_reset_usb_boot_extra(int a, uint32_t b, bool c) { (void)a; (void)b; (void)c; longjmp(out, BOOTSEL); }
int rom_get_partition_table_info(uint32_t* b, uint32_t n, uint32_t what) {
  const uint32_t i = what >> 24;
  if (n < 3 || (what & 0xffffff) != (PT_INFO_PARTITION_LOCATION_AND_FLAGS | PT_INFO_SINGLE_PARTITION)) { ++bad; return -1; }
  if ((int)i >= nParts) return -1;
  b[0] = what & 0xffffff;
  b[1] = (parts[i].base >> 12) | ((parts[i].base + parts[i].size - 1) >> 12) << PICOBIN_PARTITION_LOCATION_LAST_SECTOR_LSB;
  b[2] = 0;
  return 3;
}
int rom_chain_image(uint8_t* w, uint32_t n, uint32_t base, uint32_t size) {
  (void)w; (void)n;
  for (int i = 0; i < nParts; ++i) {
    if (inFlash(XIP_BASE + parts[i].base) != base) continue;
    if (size != parts[i].size) ++bad;
    if (parts[i].broken) return -1;
    ranBase = base; ranSize = size;
    longjmp(out, i + 1);
  }
  ++bad;
  return -1;
}

// A start: which partition ran (0 ..), or BOOTSEL, HANG
static int boot(int (*chooser)(void)) {
  us = 1000;
  const int r = setjmp(out);
  if (!r) { chooser(); return HANG; }
  return r >= HANG ? r : r - 1;
}
static void power(void) { memset(&hw, 0, sizeof(hw)); }
// How a start ended: the watchdog of the image after ms, or a wanted restart
static void crashed(uint64_t ms, bool own) { hw.watchdog.reason = 1; if (own) hw.watchdog.scratch[4] = 0x6ab73121u; hw.ms += ms; }
static void restarted(uint64_t ms) { hw.watchdog.reason = 1; hw.watchdog.scratch[4] = 0; hw.ms += ms; }
static void ask(uint32_t slot, bool save) { const uint32_t v = slot | (save ? 0x80 : 0); hw.powman.scratch[0] = 0x4d500000u | ((~v & 0xff) << 8) | v; }
static void hold(uint32_t b, uint32_t t0, uint32_t t1) { press = b; from = t0; until = t1; }

static void image(int i, bool there) { memset((void*)(uintptr_t)(XIP_BASE + parts[i].base), there ? 0x20 : 0xff, 256); }
static void table(int n, const Part* p) { nParts = n; memcpy(parts, p, n * sizeof(Part)); }
static const Part tNew[5] = { { 0x20000, 0x800000 }, { 0x820000, 0x400000 }, { 0xC20000, 0x1E8000 }, { 0xE08000, 0x1E8000 }, { 0x10000, 0x2000 } };

static int checks, wrong;
static void is(const char* what, int got, int want) {
  ++checks;
  if (got != want) { ++wrong; printf("WRONG %s: %d, not %d\n", what, got, want); }
}
static uint32_t why(void) { return hw.powman.scratch[2] >> 12 & 15; }

static void directed(void) {
  static const char* const names[] = { "next", "element", "classic", "sam" };
  char t[80];
  table(5, tNew);
  memset((void*)(uintptr_t)(XIP_BASE + 0x10000), 0xff, 0x2000);
  for (int i = 0; i < 4; ++i) image(i, true);
  hold(0, 0, 0);
  power(); is("nothing chosen", boot(chooser_main), 0); is("present", hw.powman.scratch[3], 0x5052000f);
  // Asked for once, then as before
  for (int i = 0; i < 4; ++i) {
    snprintf(t, sizeof(t), "machine %s", names[i]);
    restarted(60000); ask(i, false); is(t, boot(chooser_main), i); is("why request", why(), 2);
    restarted(60000); is("and the next start", boot(chooser_main), 0);
  }
  // Kept over a power-off, then a button beats it
  for (int i = 0; i < 4; ++i) {
    snprintf(t, sizeof(t), "machine %s save", names[i]);
    restarted(60000); ask(i, true); is(t, boot(chooser_main), i);
    power(); is("after the power", boot(chooser_main), i); is("why saved", why(), 1); is("saved", hw.powman.scratch[2] >> 8 & 15, i);
    static const struct { uint32_t b, ms; int slot, led; } h[] = { { 1, 300, 1, 0 }, { 1, 9000, 1, 0 }, { 2, 300, 2, 0 }, { 2, 1900, 2, 0 }, { 2, 2300, 3, 1 }, { 2, 9000, 3, 1 },
      { 3, 300, 0, 0 }, { 3, 9000, 0, 0 } };
    for (unsigned k = 0; k < sizeof(h) / sizeof(*h); ++k) {
      power(); hold(h[k].b, 0, h[k].ms); ledWrites = 0;
      snprintf(t, sizeof(t), "buttons %u for %u ms, saved %s", (unsigned)h[k].b, (unsigned)h[k].ms, names[i]);
      is(t, boot(chooser_main), h[k].slot); is("why button", why(), 3); is("the LED", ledWrites > 0, h[k].led); is("within 4 s", us < 4000000, 1);
      hold(0, 0, 0);
    }
  }
  // Button 3 for long with no "sam": classic
  image(3, false); power(); hold(2, 0, 9000); ledWrites = 0; is("held long, sam empty", boot(chooser_main), 2); is("no LED", ledWrites, 0); hold(0, 0, 0);
  image(3, true);
  restarted(60000); ask(0, true); is("saved next", boot(chooser_main), 0);
  // Three failed starts, of each image, and the order of the others
  for (int i = 0; i < 4; ++i) {
    power(); boot(chooser_main); restarted(60000); ask(i, false); boot(chooser_main);
    snprintf(t, sizeof(t), "%s fails", names[i]);
    crashed(8000, false); is(t, boot(chooser_main), i); crashed(8000, true); is(t, boot(chooser_main), i);
    crashed(8000, true); is("given up", boot(chooser_main), i ? 0 : 1); is("given up bits", hw.powman.scratch[2] & 15, 1 << i);
  }
  // All fail: each three times, then BOOTSEL (10 short starts end it before)
  power(); int n = 0, r; for (r = boot(chooser_main); r < 4 && n < 50; ++n) { crashed(8000, true); r = boot(chooser_main); }
  is("all fail", r, BOOTSEL); is("starts until then", n, 10);
  // Broken images are passed over; none left: BOOTSEL
  for (int i = 0; i < 4; ++i) { parts[i].broken = true; power(); is("broken ones passed over", boot(chooser_main), i < 3 ? i + 1 : BOOTSEL); }
  // A request for a slot that is not there
  table(5, tNew); power(); boot(chooser_main); restarted(60000); ask(4, false); is("slot 4", boot(chooser_main), 0);
}

int main(void) {
  // (the flash twice, cached and not: one memory)
  const int fd = memfd_create("flash", 0);
  if (fd < 0 || ftruncate(fd, 0x1000000) || mmap((void*)(uintptr_t)XIP_BASE, 0x1000000, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED_NOREPLACE, fd, 0) == MAP_FAILED ||
      mmap((void*)(uintptr_t)XIP_NOCACHE_NOALLOC_BASE, 0x1000000, PROT_READ, MAP_SHARED | MAP_FIXED_NOREPLACE, fd, 0) == MAP_FAILED) { perror("flash"); return 2; }
  directed();
  printf("choosertest: %d checks, %d wrong, %u calls that must not be\n", checks, wrong, bad);
  return wrong || bad;
}
