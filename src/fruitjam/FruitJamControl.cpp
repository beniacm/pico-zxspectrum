// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// The control port, see FruitJamControl.h and README-fruitjam.txt.
//
// A command is a line of text. The answer is zero or more lines and then a line "OK" or
// "ERR <why>". Binary data (upload, download, dump) is sent as a line that gives its length,
// the bytes, and a line with the CRC-32 of the bytes (the one of zlib).

#ifndef FJ_NET_DIAG
#define FJ_NET_DIAG 0   // see FruitJamNet.c
#endif
#include "FruitJamControl.h"
#include "FruitJamUsb.h"
#include "FruitJamInput.h"
#include "FruitJamAudio.h"
#include "FruitJamPsram.h"
#include "FruitJamClock.h"
#include "ZxSpectrum.h"
#include "ZxSpectrumMenu.h"
#include "ZxSpectrumAudioVol.h"
#include "QuickSave.h"
#include "ZxHstxRenderLoop.h"
#if FJ_HDMI_AUDIO
#include "FruitJamHstx.h"
#endif
#include "hardware/structs/hstx_ctrl.h"
extern "C" uint32_t hstx_check(uint32_t *fifoStat);
#if ZX_SPECTRUM_NEXT
#include "FruitJamNext.h"
#include "FruitJamStats.h"
#endif
#if FJ_WIFI
#include "FruitJamNet.h"
#include "FruitJamWifi.h"
#include "FruitJamRemote.h"
#include "FruitJamWeb.h"
#endif
#include "ff.h"
#include "hardware/xip_cache.h"
#include "hardware/structs/qmi.h"
#include "pico/stdlib.h"
#include "pico/bootrom.h"
#include "hardware/watchdog.h"
#ifdef ZX_MENU_MACHINE
#include "chooser/FruitJamBoot.h"
#endif
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/pio.h"
#include <malloc.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <unistd.h>
#include "FruitJamSend.h"
#include <stdarg.h>

static FruitJamControlContext* fj_ctx;

// ---- Output

#if FJ_WIFI
// Who the command came from and gets the answer: the USB port, or the session over WiFi
// (FruitJamRemote.h). FJ_NOBODY: the session of a command that still ran is over.
enum FjLink : uint8_t { FJ_USB, FJ_REMOTE, FJ_NOBODY };
static FjLink fj_link = FJ_USB;       // of the command or the transfer worked on now
static FjLink fj_mode_link = FJ_USB;  // of the transfer or job that runs (fj_mode)
static uint32_t fj_mode_session;
#define FJ_FAR (fj_link != FJ_USB)
static bool fj_link_connected() { return FJ_FAR ? fj_link == FJ_REMOTE && fj_remote_connected() : fj_usb_connected(); }
static uint32_t fj_link_drops() { return FJ_FAR ? fj_remote_drops() : fj_usb_drops(); }
static int fj_link_peek() { return FJ_FAR ? fj_remote_peek() : fj_usb_peek(); }
static uint32_t fj_link_space() { return FJ_FAR ? fj_remote_space() : fj_usb_write_space(); }
static void fj_link_clear() { if (FJ_FAR) fj_remote_clear(); else fj_usb_write_clear(); }
#else
#define FJ_FAR false
#define fj_link_connected fj_usb_connected
#define fj_link_drops fj_usb_drops
#define fj_link_peek fj_usb_peek
#define fj_link_space fj_usb_write_space
#define fj_link_clear fj_usb_write_clear
#endif

// The PC took nothing for 2 s: until it reads again nothing is waited for
static bool fj_out_stuck;

// False: not all of it went out
static bool fj_out(const char* s, uint32_t n) {
  const uint8_t* p = (const uint8_t*)s;
#if FJ_WIFI
  if (FJ_FAR) return fj_link == FJ_REMOTE && fj_remote_out(p, n);
#endif
  absolute_time_t until = make_timeout_time_ms(2000);
  while (n) {
    if (!fj_usb_connected()) return false;
    const uint32_t w = fj_usb_write(p, n);
    if (w) fj_out_stuck = false;
    p += w;
    n -= w;
    if (n) {
      if (fj_out_stuck || time_reached(until)) { fj_out_stuck = true; return false; }
      sleep_us(100);
    }
  }
  return true;
}

static void fj_puts(const char* s) { fj_out(s, strlen(s)); }

static void __attribute__((format(printf, 1, 2))) fj_printf(const char* f, ...) {
  char b[256];
  va_list a;
  va_start(a, f);
  const int n = vsnprintf(b, sizeof(b), f, a);
  va_end(a);
  fj_out(b, n < (int)sizeof(b) ? n : sizeof(b) - 1);
}

static void fj_ok() { fj_puts("OK\n"); }
#if FJ_WIFI
// Before a restart: over WiFi it must leave now
static void fj_ok_now() { fj_ok(); if (FJ_FAR) fj_remote_flush(); }
#else
#define fj_ok_now fj_ok
#endif
static void fj_err(const char* why) { fj_printf("ERR %s\n", why); }

// ---- CRC-32 as zlib has it

static uint32_t fj_crc_table[256];

static void fj_crc_init() {
  for (uint32_t i = 0; i < 256; ++i) {
    uint32_t c = i;
    for (int k = 0; k < 8; ++k) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
    fj_crc_table[i] = c;
  }
}

static uint32_t fj_crc(uint32_t crc, const uint8_t* p, uint32_t n) {
  crc = ~crc;
  while (n--) crc = fj_crc_table[(crc ^ *p++) & 0xff] ^ (crc >> 8);
  return ~crc;
}

// ---- Paths: everything may be read, writing only in /zxspectrum

static bool fj_writable(const char* path) {
  if (strstr(path, "..")) return false;
  const char* p = path;
  while (*p == '/') ++p;
  return strncasecmp(p, "zxspectrum/", 11) == 0 && p[11];
}

// Make the folders of a path, inside /zxspectrum only
static void fj_make_folders(const char* path) {
  char b[256];
  strncpy(b, path, sizeof(b) - 1);
  b[sizeof(b) - 1] = 0;
  for (char* p = b + 1; *p; ++p) {
    if (*p == '/') {
      *p = 0;
      if (fj_writable(b) || strcasecmp(b, "/zxspectrum") == 0 || strcasecmp(b, "zxspectrum") == 0) f_mkdir(b);
      *p = '/';
    }
  }
}

// ---- The state of the transfers

#if FJ_WIFI
enum FjMode { FJ_LINE, FJ_UPLOAD, FJ_DOWNLOAD, FJ_DUMP, FJ_NET, FJ_WEB };
// Lines are read as commands (in FJ_NET only a few are taken)
#define FJ_READS_LINES(m) ((m) == FJ_LINE || (m) == FJ_NET)
#else
enum FjMode { FJ_LINE, FJ_UPLOAD, FJ_DOWNLOAD, FJ_DUMP };
#define FJ_READS_LINES(m) ((m) == FJ_LINE)
#endif
static FjMode fj_mode = FJ_LINE;
static FIL fj_file;
static uint32_t fj_left, fj_total, fj_xcrc, fj_crc_want;
static uint8_t fj_buf[4096] __attribute__((aligned(4)));

// Byte o (0 to 0x3fff) of 16K RAM bank b (0 to 7) of the 128K
static uint8_t* fj_bank_ptr(uint32_t b, uint32_t o) {
#if ZX_NEXT_RAM_PAGES
  return fj_ctx->zx->mmu()->page((b << 1) + (o >> 13)) + (o & 0x1fff);
#else
  return fj_ctx->zx->memPtr(b) + o;
#endif
}
static uint32_t fj_buf_n;
static absolute_time_t fj_deadline;
static FjSendWatch fj_watch;

// The screen dump
static uint32_t fj_dump_line, fj_dump_lines;
static bool fj_dump_asked;

// A key of the simulated keyboard to let go of later
static uint8_t fj_tap_usage;
static absolute_time_t fj_tap_until;
static uint8_t fj_tap_line, fj_tap_mask;
static absolute_time_t fj_zxtap_until;
static bool fj_zxtap;

static char fj_line[1024];
static uint32_t fj_line_n;

// ---- Helpers for the commands

static char* fj_next(char** s) {
  char* p = *s;
  while (*p == ' ' || *p == '\t') ++p;
  if (!*p) { *s = p; return 0; }
  char* w;
  if (*p == '"') {
    // A quoted word, with \" and \\ in it
    w = ++p;
    char* o = p;
    while (*p && *p != '"') {
      if (*p == '\\' && (p[1] == '"' || p[1] == '\\')) ++p;
      *o++ = *p++;
    }
    if (*p) ++p;
    *o = 0;
  }
  else {
    w = p;
    while (*p && *p != ' ' && *p != '\t') ++p;
    if (*p) *p++ = 0;
  }
  *s = p;
  return w;
}

static bool fj_num(const char* s, uint32_t* v) {
  if (!s || !*s) return false;
  char* e;
  *v = strtoul(s, &e, 0);
  return *e == 0;
}

static uint32_t fj_hex_bytes(char* s, uint8_t* out, uint32_t max) {
  uint32_t n = 0;
  char* w;
  while ((w = fj_next(&s)) && n < max) {
    // "0a1b2c" or "0a 1b 2c"
    for (char* p = w; p[0] && p[1] && n < max; p += 2) {
      char h[3] = { p[0], p[1], 0 };
      out[n++] = strtoul(h, 0, 16);
    }
  }
  return n;
}

// "left fire" or "left+fire" or a number to the bits of the joystick
static bool fj_joy_bits(char* s, uint8_t* bits) {
  uint32_t v;
  if (fj_num(s, &v)) { *bits = v; return true; }
  uint8_t b = 0;
  for (char* p = s; *p; ++p) if (*p == '+' || *p == ',') *p = ' ';
  char* w;
  while ((w = fj_next(&s))) {
    if (!strcasecmp(w, "left")) b |= FJ_JOY_LEFT;
    else if (!strcasecmp(w, "right")) b |= FJ_JOY_RIGHT;
    else if (!strcasecmp(w, "up")) b |= FJ_JOY_UP;
    else if (!strcasecmp(w, "down")) b |= FJ_JOY_DOWN;
    else if (!strcasecmp(w, "fire") || !strcasecmp(w, "fire1")) b |= FJ_JOY_FIRE;
    else if (!strcasecmp(w, "fire2")) b |= FJ_JOY_FIRE2;
    else if (!strcasecmp(w, "fire3")) b |= FJ_JOY_FIRE3;
    else if (!strcasecmp(w, "none")) b |= 0;
    else return false;
  }
  *bits = b;
  return true;
}

static const char* fj_machine() {
  switch (fj_ctx->zx->type()) {
    case ZxSpectrum48k: return "48K";
    case ZxSpectrum128k: return "128K";
    case ZxSpectrumRom48k: return "48K (extra ROM)";
    case ZxSpectrumRom128k: return "128K (extra ROM)";
    default: return "?";
  }
}

// main.cpp: the depth the stacks went to (they are filled with a pattern at the start)
extern "C" uint32_t fj_stack_used(uint32_t core);
extern uint32_t fj_low_sp;
extern uint32_t __StackBottom, __StackTop, __StackOneBottom, __StackOneTop;

#if !ZX_SPECTRUM_NEXT
static   // (in the Next image the statistics line shows it too)
#endif
uint32_t fj_free_ram() {
  extern char __StackLimit;
  const struct mallinfo m = mallinfo();
  return (uint32_t)(&__StackLimit - (char*)sbrk(0)) + m.fordblks;
}

// ---- The commands

static uint32_t __not_in_flash_func(fj_bench_loop)(uint32_t n) {
  uint32_t a = 0;
  for (uint32_t i = 0; i < n; ++i) { a += i; __asm volatile("" : "+r"(a)); }
  return a;
}

static uint32_t __not_in_flash_func(fj_bench_mem)(const volatile uint32_t* p, uint32_t n) {
  uint32_t a = 0;
  for (uint32_t i = 0; i < n; ++i) a += p[i & 1023];
  return a;
}

// n byte reads at addresses in a window of the given size (a power of two), in the order of a
// simple random sequence, or one after the other
static uint32_t __not_in_flash_func(fj_bench_bytes)(const volatile uint8_t* p, uint32_t size, uint32_t n, bool random) {
  uint32_t a = 0, x = 12345;
  const uint32_t mask = size - 1;
  for (uint32_t i = 0; i < n; ++i) {
    x = random ? x * 1664525u + 1013904223u : x + 1;
    a += p[(random ? x >> 8 : x) & mask];
  }
  return a;
}

static uint32_t __not_in_flash_func(fj_bench_write)(volatile uint8_t* p, uint32_t size, uint32_t n) {
  uint32_t x = 12345;
  const uint32_t mask = size - 1;
  for (uint32_t i = 0; i < n; ++i) {
    x = x * 1664525u + 1013904223u;
    p[(x >> 8) & mask] = (uint8_t)i;
  }
  return x;
}

static void fj_bench_line(const char* what, const volatile uint8_t* p, uint32_t size, bool random) {
  const uint32_t n = 1000000;
  const uint32_t t0 = time_us_32();
  fj_bench_bytes(p, size, n, random);
  const uint32_t t = time_us_32() - t0;
  fj_printf("%s: %lu ns per byte read\n", what, (unsigned long)(t * 1000 / n));
}

static void fj_cmd_bench() {
  // The buffer of the uploads (not in use while a command runs)
  uint32_t* buf = (uint32_t*)fj_buf;
  uint32_t t0 = time_us_32();
  fj_bench_loop(1000000);
  uint32_t t1 = time_us_32();
  fj_bench_mem(buf, 1000000);
  uint32_t t2 = time_us_32();
  fj_printf("loop 1M iterations %lu us, 1M SRAM word reads %lu us, clk_sys %lu\n", (unsigned long)(t1 - t0), (unsigned long)(t2 - t1), (unsigned long)clock_get_hz(clk_sys));
  // The memory of the Spectrum (128K) and PSRAM above the first 2 MB, which the emulator may use.
  // The loop itself (the random numbers and the sum) takes the time of the SRAM sequential line.
#if !ZX_NEXT_RAM_PAGES
  uint8_t* ram = fj_ctx->zx->memPtr(0);
  fj_bench_line("spectrum RAM 128K sequential", ram, 1u << 17, false);
  fj_bench_line("spectrum RAM 128K random", ram, 1u << 17, true);
#endif
  if (fj_psram_info()->found) {
    const volatile uint8_t* ps = (const volatile uint8_t*)(FJ_PSRAM_BASE + (2u << 20));
    fj_bench_line("psram cached 16K random", ps, 1u << 14, true);
    fj_bench_line("psram cached 64K random", ps, 1u << 16, true);
    fj_bench_line("psram cached 128K random", ps, 1u << 17, true);
    fj_bench_line("psram cached 2M random", ps, 1u << 21, true);
    fj_bench_line("psram cached 2M sequential", ps, 1u << 21, false);
    const volatile uint8_t* pu = (const volatile uint8_t*)(FJ_PSRAM_BASE_NOCACHE + (2u << 20));
    fj_bench_line("psram uncached 2M random", pu, 1u << 21, true);
    const uint32_t n = 1000000;
    t0 = time_us_32();
    fj_bench_write((volatile uint8_t*)(FJ_PSRAM_BASE + (2u << 20)), 1u << 21, n);
    t1 = time_us_32();
    fj_printf("psram cached 2M random: %lu ns per byte write\n", (unsigned long)((t1 - t0) * 1000 / n));
  }
  fj_ok();
}

static void fj_cmd_hw() {
  // The state of the PIO blocks and the DMA channels, to find what uses what
  PIO pios[3] = { pio0, pio1, pio2 };
  for (uint32_t i = 0; i < 3; ++i) {
    fj_printf("pio%lu ctrl %08lx", (unsigned long)i, (unsigned long)pios[i]->ctrl);
    for (uint32_t sm = 0; sm < 4; ++sm) fj_printf(" sm%lu pc %02lx clk %08lx exec %08lx", (unsigned long)sm,
      (unsigned long)pios[i]->sm[sm].addr, (unsigned long)pios[i]->sm[sm].clkdiv, (unsigned long)pios[i]->sm[sm].execctrl);
    fj_printf("\n");
  }
  for (uint32_t c = 0; c < 16; ++c) {
    fj_printf("dma%lu ctrl %08lx count %08lx read %08lx write %08lx\n", (unsigned long)c, (unsigned long)dma_hw->ch[c].ctrl_trig,
      (unsigned long)dma_hw->ch[c].transfer_count, (unsigned long)dma_hw->ch[c].read_addr, (unsigned long)dma_hw->ch[c].write_addr);
  }
  fj_printf("dma claimed");
  for (uint32_t c = 0; c < 16; ++c) if (dma_channel_is_claimed(c)) fj_printf(" %lu", (unsigned long)c);
  fj_printf("\n");
  fj_ok();
}

static void fj_cmd_status() {
  FruitJamControlContext* c = fj_ctx;
  const ZxHstxRenderStats v = ZxHstxRenderLoopStats(true);
  const FruitJamAudioStats a = fruitJamAudioStats();
  const fj_psram_info_t* p = fj_psram_info();
  const uint32_t tps = c->tstatesPerSecond;
  fj_printf("machine %s\n", fj_machine());
#if ZX_MENU_WIFI
  fj_printf("menu %s%s\n", *c->showMenu ? "shown" : "hidden", *c->showMenu && fj_dlwin_typing() ? " typing" : "");
  {
    char d[120];
    fj_dlwin_state(d, sizeof(d));
    if (d[0]) fj_printf("%s\n", d);
  }
#else
  fj_printf("menu %s\n", *c->showMenu ? "shown" : "hidden");
#endif
  fj_printf("video %s fps %lu frames %lu\n", v.mode ? "720x480x60" : "720x576x50", (unsigned long)c->framesPerSecond, (unsigned long)v.frames);
  fj_printf("tstates_per_second %lu speed %lu.%lu%% of 3.5 MHz moderate %lu cpu_speed_reg %lu\n",
    (unsigned long)tps, (unsigned long)(tps / 35000), (unsigned long)((tps / 3500) % 10),
    (unsigned long)c->zx->moderate(), (unsigned long)c->zx->speed());
#if ZX_SPECTRUM_NEXT
  {
    uint32_t cap, capMin;
    bool capAuto;
    fj_next_cap_get(&cap, &capMin, &capAuto, false);
    fj_printf("z80_cap_khz %lu cap_min_khz %lu cap %s\n", (unsigned long)cap, (unsigned long)capMin, capAuto ? "auto" : "fixed");
  }
#endif
  fj_printf("tstates_total %llu at_ms %lu\n", (unsigned long long)c->tstates, (unsigned long)c->tstatesMs);
  fj_printf("line_cycles_max %lu since_start %lu budget %lu late_lines %lu lines %lu source_in_max %lu average %lu\n",
    (unsigned long)v.maxCycles, (unsigned long)v.maxCyclesAll, (unsigned long)v.lineCycles, (unsigned long)v.lateLines, (unsigned long)v.lines,
    (unsigned long)v.maxSource, (unsigned long)(v.lines ? v.frameCycles / v.lines : 0));
  extern volatile uint32_t hstx_bad_lines, hstx_line_min, hstx_line_max;
  {
    // The time the interrupt of the HSTX spends giving lines, since the last status
    extern volatile uint32_t hstx_fill_sum, hstx_fill_calls, hstx_fill_max;
    const uint32_t s = hstx_fill_sum, n = hstx_fill_calls, m = hstx_fill_max;
    hstx_fill_sum = 0; hstx_fill_calls = 0; hstx_fill_max = 0;
    fj_printf("hstx_fill lines %lu cycles_avg %lu cycles_max %lu\n", (unsigned long)n, (unsigned long)(n ? s / n : 0), (unsigned long)m);
  }
  uint32_t fifoStat;
  const uint32_t hbad = hstx_check(&fifoStat);
  fj_printf("hstx_tables_changed %lu fifo_stat %08lx csr %08lx\n", (unsigned long)hbad, (unsigned long)fifoStat, (unsigned long)hstx_ctrl_hw->csr);
  fj_printf("video_queue missed_lines %lu skipped_lines %lu lead_min %ld lead_min_last_frame %ld half_lines %s half_frames %lu\n", (unsigned long)v.missedLines,
    (unsigned long)v.skippedLines, (long)(int32_t)v.leadMin, (long)(int32_t)v.leadFrameMin, v.half ? "on" : "off", (unsigned long)v.halfFrames);
  fj_printf("video_frames ran_dry %lu restarts %lu frame_us %lu late_line_irqs %lu line_irq_us %lu..%lu late_frames %lu\n",
    (unsigned long)v.badFrames, (unsigned long)v.restarts, (unsigned long)v.frameUs, (unsigned long)hstx_bad_lines, (unsigned long)hstx_line_min, (unsigned long)hstx_line_max, (unsigned long)v.lateFrames);
  hstx_line_min = 0xffffffff;
  hstx_line_max = 0;
  fj_printf("audio rate %lu samples %lu underruns %lu silent_blocks %lu codec %s speaker %s headphones %s volume %lu\n",
    (unsigned long)a.rate, (unsigned long)a.samples, (unsigned long)a.underruns, (unsigned long)a.silent,
    a.codec ? "ok" : "missing", fruitJamAudioSpeaker() ? "on" : "off", fruitJamAudioHeadphones() ? "on" : "off",
    (unsigned long)zxSpectrumAudioGetVolume());
  fj_printf("audio_out since_last_status peak %lu max_step %lu nonzero_samples %lu gap_steps %lu\n",
    (unsigned long)a.peak, (unsigned long)a.step, (unsigned long)a.nonzero, (unsigned long)a.gapSteps);
  fruitJamAudioOutputReset();
  fj_printf("psram %s size %lu clkdiv %lu test %s write_kbs %lu read_kbs %lu\n",
    p->found ? "found" : "missing", (unsigned long)p->size, (unsigned long)p->clkdiv,
    p->tested ? (p->testOk ? "ok" : "failed") : "not run", (unsigned long)p->writeKBs, (unsigned long)p->readKBs);
  extern uint32_t fj_last_boot[7];
  fj_printf("last_start stage %08lx fault %08lx pc %08lx lr %08lx by_watchdog %lu fault_sp %08lx lowest_sp %08lx\n", (unsigned long)fj_last_boot[0],
    (unsigned long)fj_last_boot[1], (unsigned long)fj_last_boot[2], (unsigned long)fj_last_boot[3], (unsigned long)fj_last_boot[4],
    (unsigned long)fj_last_boot[5], (unsigned long)fj_last_boot[6]);
  uint32_t msplim;
  asm volatile("mrs %0, msplim" : "=r"(msplim));
  fj_printf("stack used %lu of %lu lowest_sp_sampled %08lx core1_used %lu of %lu limit %08lx\n", (unsigned long)fj_stack_used(0),
    (unsigned long)((char*)&__StackTop - (char*)&__StackBottom), (unsigned long)fj_low_sp,
    (unsigned long)fj_stack_used(1), (unsigned long)((char*)&__StackOneTop - (char*)&__StackOneBottom), (unsigned long)msplim);
  extern uint32_t fj_hang_info[16];
  if (fj_hang_info[0] == 0x48414e47) {
    fj_printf("hang");
    for (uint32_t i = 1; i < 16; ++i) fj_printf(" %08lx", (unsigned long)fj_hang_info[i]);
    fj_printf("\n");
  }
  extern volatile uint32_t zx_hstx_dbg_prep, zx_hstx_dbg_dec;
  fj_printf("last_spectrum_line token_cycles %lu decode_cycles %lu\n", (unsigned long)zx_hstx_dbg_prep, (unsigned long)zx_hstx_dbg_dec);
  fj_printf("sd %s\n", c->sdMounted ? "mounted" : "not mounted");
  fj_printf("free_ram %lu uptime_ms %lu main_loops_per_second %lu\n", (unsigned long)fj_free_ram(),
    (unsigned long)to_ms_since_boot(get_absolute_time()), (unsigned long)c->loopsPerSecond);
  {
    const int32_t t = fj_clock_temp_dc();
    fj_printf("clock sys_mhz %lu hstx_mhz %lu core_mv %lu temp_c %ld.%ld\n", (unsigned long)(clock_get_hz(clk_sys) / 1000000),
      (unsigned long)(clock_get_hz(clk_hstx) / 1000000), (unsigned long)fj_clock_mv(),
      (long)(t / 10), (long)(t < 0 ? -t % 10 : t % 10));
  }
  fj_printf("tape %s %s\n", c->menu->tapeName(), c->zx->tapePaused() ? "paused" : "");
  fj_printf("type_pending %lu\n", (unsigned long)fj_input_type_pending());
}

static void fj_cmd_ls(const char* path) {
  DIR d;
  FILINFO f;
  if (f_opendir(&d, path) != FR_OK) { fj_err("cannot open the folder"); return; }
  while (f_readdir(&d, &f) == FR_OK && f.fname[0]) {
    if (f.fattrib & AM_DIR) fj_printf("D - %s\n", f.fname);
    else fj_printf("F %lu %s\n", (unsigned long)f.fsize, f.fname);
  }
  f_closedir(&d);
  fj_ok();
}

#if FJ_WIFI
static const char fj_not_far[] = "not over WiFi (USB only)";
static bool fj_upload_bad;   // the card did not take all of the upload
#endif

static void fj_cmd_upload(char* args) {
  char* path = fj_next(&args);
  uint32_t len, crc;
  if (!path || !fj_num(fj_next(&args), &len) || !args) { fj_err("upload <path> <length> <crc32 hex>"); return; }
  char* c = fj_next(&args);
  if (!c) { fj_err("no crc"); return; }
  crc = strtoul(c, 0, 16);
  if (!fj_writable(path)) { fj_err("only inside /zxspectrum"); return; }
#if FJ_WIFI
  if (fj_net_busy()) { fj_err("busy with the network"); return; }
#endif
  fj_make_folders(path);
#if FJ_WIFI
  // wifi.cfg can be written by USB, never over WiFi
  if (FJ_FAR && fj_private_file(path)) { fj_err(fj_not_far); return; }
  fj_upload_bad = false;
  if (!FJ_FAR) ++fj_private_ok;
  const FRESULT o = f_open(&fj_file, path, FA_CREATE_ALWAYS | FA_WRITE);
  if (!FJ_FAR) --fj_private_ok;
  if (o != FR_OK) { fj_err("cannot write the file"); return; }
#else
  if (f_open(&fj_file, path, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) { fj_err("cannot write the file"); return; }
#endif
  fj_mode = FJ_UPLOAD;
  fj_left = fj_total = len;
  fj_xcrc = 0;
  fj_crc_want = crc;
  fj_buf_n = 0;
  fj_deadline = make_timeout_time_ms(5000);
  fj_puts("READY\n");
}

static void fj_cmd_download(const char* path) {
#if FJ_WIFI
  // The WiFi password is in wifi.cfg: it is not given out
  if (fj_private_file(path)) { fj_err("wifi.cfg is private"); return; }
  if (fj_net_busy()) { fj_err("busy with the network"); return; }
#endif
  if (f_open(&fj_file, path, FA_READ) != FR_OK) { fj_err("cannot read the file"); return; }
  fj_mode = FJ_DOWNLOAD;
  fj_left = fj_total = f_size(&fj_file);
  fj_xcrc = 0;
  fj_watch.begin(fj_link_drops(), to_ms_since_boot(get_absolute_time()));
  fj_printf("DATA %lu\n", (unsigned long)fj_total);
}

static void fj_cmd_dump() {
  fj_dump_lines = ZxHstxRenderLoopStats(false).lines;
  fj_dump_line = 0;
  fj_dump_asked = false;
  fj_xcrc = 0;
  fj_mode = FJ_DUMP;
  fj_deadline = make_timeout_time_ms(5000);
  fj_watch.begin(fj_link_drops(), to_ms_since_boot(get_absolute_time()));
  fj_printf("DUMP %u %lu rgb333 %lu\n", 720, (unsigned long)fj_dump_lines, (unsigned long)(fj_dump_lines * 720 * 2));
}

static void fj_cmd_peek(char* args) {
  uint32_t a, n = 1;
  char* w = fj_next(&args);
  if (!w) { fj_err("peek <address> [count] or peek <bank>:<offset> [count]"); return; }
  char* colon = strchr(w, ':');
  uint32_t bank = 0xff;
  if (colon) {
    *colon = 0;
    if (!fj_num(w, &bank) || bank > 7 || !fj_num(colon + 1, &a)) { fj_err("bad address"); return; }
  }
  else if (!fj_num(w, &a)) { fj_err("bad address"); return; }
  if ((w = fj_next(&args)) && !fj_num(w, &n)) { fj_err("bad count"); return; }
  if (n > 4096) n = 4096;
  char line[16 * 3 + 16];
  for (uint32_t i = 0; i < n; i += 16) {
    int o = snprintf(line, sizeof(line), "%04lx:", (unsigned long)(a + i));
    for (uint32_t j = i; j < n && j < i + 16; ++j) {
      const uint8_t b = bank <= 7 ? *fj_bank_ptr(bank, (a + j) & 0x3fff) : fj_ctx->zx->peek((a + j) & 0xffff);
      o += snprintf(line + o, sizeof(line) - o, " %02x", b);
    }
    fj_printf("%s\n", line);
  }
  fj_ok();
}

static void fj_cmd_poke(char* args) {
  uint32_t a;
  char* w = fj_next(&args);
  if (!w) { fj_err("poke <address> <hex bytes>"); return; }
  char* colon = strchr(w, ':');
  uint32_t bank = 0xff;
  if (colon) {
    *colon = 0;
    if (!fj_num(w, &bank) || bank > 7 || !fj_num(colon + 1, &a)) { fj_err("bad address"); return; }
  }
  else if (!fj_num(w, &a)) { fj_err("bad address"); return; }
  uint8_t b[256];
  const uint32_t n = fj_hex_bytes(args, b, sizeof(b));
  for (uint32_t i = 0; i < n; ++i) {
    if (bank <= 7) *fj_bank_ptr(bank, (a + i) & 0x3fff) = b[i];
    else fj_ctx->zx->poke((a + i) & 0xffff, b[i]);
  }
  fj_printf("poked %lu\n", (unsigned long)n);
  fj_ok();
}

#if ZX_SPECTRUM_NEXT
// FruitJamFsGuard.c: the last list of the menu made again ("dcache"), and a limit for tests
extern "C" void fj_dcache_set_limit(uint32_t n);
extern "C" void fj_dcache_stats(uint32_t* v);
static void fj_cmd_dcache(char* args) {
  char* w = fj_next(&args);
  uint32_t n;
  if (w && !strcmp(w, "limit") && fj_num(fj_next(&args), &n)) { fj_dcache_set_limit(n); fj_ok(); return; }
  if (w) { fj_err("dcache [limit <n>]"); return; }
  uint32_t v[9];
  fj_dcache_stats(v);
  fj_printf("dcache made %lu entries %lu reads %lu ms %lu ok %lu too_big %lu feed_ended %lu limit %lu free_ram %lu\n",
    (unsigned long)v[0], (unsigned long)v[1], (unsigned long)v[2], (unsigned long)v[3], (unsigned long)v[4],
    (unsigned long)v[5], (unsigned long)v[6], (unsigned long)v[7], (unsigned long)v[8]);
  fj_ok();
}

// The esxDOS calls of the program (FruitJamNextFiles.cpp) and the longest turn of the main loop
// (main.cpp): "esx" the figures, "esx log" also the last calls, "esx reset" the figures, then 0
#include "FruitJamNextFiles.h"
void fj_loop_max(uint32_t* us, uint32_t* frame, bool reset);
static void fj_cmd_esx(char* args) {
  char* w = fj_next(&args);
  const bool reset = w && !strcmp(w, "reset");
  const bool log = w && !strcmp(w, "log");
  if (w && !reset && !log) { fj_err("esx [log|reset]"); return; }
  const FjEsxStats& s = *fj_esx_stats();
  uint32_t loopUs, loopFrame;
  fj_loop_max(&loopUs, &loopFrame, reset);
  fj_printf("esx opens %lu reads %lu seeks %lu closes %lu others %lu errors %lu bytes %lu total_us %lu\n",
    (unsigned long)s.opens, (unsigned long)s.reads, (unsigned long)s.seeks, (unsigned long)s.closes,
    (unsigned long)s.others, (unsigned long)s.errors, (unsigned long)s.bytes, (unsigned long)s.totalUs);
  fj_printf("esx_max us %lu code %02lX bytes %lu frame %lu open_now %lu loop_max_us %lu loop_max_frame %lu free_ram %lu\n",
    (unsigned long)s.maxUs, (unsigned long)s.maxCode, (unsigned long)s.maxBytes, (unsigned long)s.maxFrame,
    (unsigned long)s.openNow, (unsigned long)loopUs, (unsigned long)loopFrame, (unsigned long)fj_free_ram());
  if (log) {
    // The last calls, oldest first
    const uint32_t n = s.calls < FJ_ESX_LOG ? s.calls : FJ_ESX_LOG;
    for (uint32_t k = 0; k < n; ++k) {
      const uint32_t i = (s.calls - n + k) % FJ_ESX_LOG;
      fj_printf("call frame %lu code %02X bytes %u us %lu result %d\n", (unsigned long)s.log[i].frame, s.log[i].code,
        s.log[i].bytes, (unsigned long)s.log[i].us, s.log[i].result);
    }
  }
  if (reset) fj_esx_reset();
  fj_ok();
}
#endif

static void fj_cmd_key(char* args) {
  // hidkey <usage> down|up|tap
  uint32_t u;
  char* w = fj_next(&args);
  char* how = fj_next(&args);
  if (!fj_num(w, &u) || u > 255) { fj_err("hidkey <usage> down|up|tap"); return; }
  if (!how || !strcmp(how, "tap")) {
    fj_input_sim_key(u, true);
    fj_tap_usage = u;
    fj_tap_until = make_timeout_time_ms(120);
  }
  else if (!strcmp(how, "down")) fj_input_sim_key(u, true);
  else if (!strcmp(how, "up")) fj_input_sim_key(u, false);
  else { fj_err("down, up or tap"); return; }
  fj_ok();
}

#ifdef ZX_PORT_LOG
// Test only: the log of the port reads (ZX_PORT_LOG in ZxSpectrum.h) in the PSRAM past the cache,
// from 6 MB on (the homes of the pages end below 2 MB)
struct FjPortLog { uint32_t frame, lineCycle, zcycles, portValue; };
static FjPortLog* const fj_pl = (FjPortLog*)(FJ_PSRAM_BASE_NOCACHE + 0x600000u);
static const uint32_t FJ_PL_MAX = 0x100000u / sizeof(FjPortLog);
static uint32_t fj_pl_from = 1, fj_pl_to = 0, fj_pl_n = 0;
void __not_in_flash_func(zx_port_log)(uint32_t frame, uint32_t line, uint32_t cycle, uint32_t zcycles, uint16_t port, uint8_t value) {
  if (frame < fj_pl_from || frame > fj_pl_to || fj_pl_n >= FJ_PL_MAX) return;
  FjPortLog& e = fj_pl[fj_pl_n++];
  e.frame = frame;
  e.lineCycle = (line & 0xffff) | (cycle << 16);
  e.zcycles = zcycles;
  e.portValue = port | ((uint32_t)value << 16);
}
// "portlog <from> <to>": the reads of those frames from now on; "portlog": how many;
// "portlog get <first> <count>": that part of the list (at most 1000 lines a time, so that the
// main loop and its watchdog go on)
static void fj_cmd_portlog(char* args) {
  uint32_t a, b;
  char* w = fj_next(&args);
  uint32_t first = 0, count = 0;
  if (w && !strcmp(w, "get")) {
    if (!fj_num(fj_next(&args), &first) || !fj_num(fj_next(&args), &count)) { fj_err("portlog get <first> <count>"); return; }
    if (count > 1000) count = 1000;
  }
  else if (w && fj_num(w, &a) && fj_num(fj_next(&args), &b)) { fj_pl_n = 0; fj_pl_from = a; fj_pl_to = b; fj_ok(); return; }
  fj_printf("portlog frames %lu..%lu reads %lu\n", (unsigned long)fj_pl_from, (unsigned long)fj_pl_to, (unsigned long)fj_pl_n);
  for (uint32_t i = first; i < fj_pl_n && i < first + count; ++i) {
    const FjPortLog& e = fj_pl[i];
    fj_printf("%lu %lu %lu %lu %04lx %02lx\n", (unsigned long)e.frame, (unsigned long)(e.lineCycle & 0xffff), (unsigned long)(e.lineCycle >> 16),
      (unsigned long)e.zcycles, (unsigned long)(e.portValue & 0xffff), (unsigned long)(e.portValue >> 16));
  }
  fj_ok();
}
#endif

static void fj_cmd_zxkey(char* args) {
  uint8_t line, mask;
  char* w = fj_next(&args);
  char* how = fj_next(&args);
  if (!w || !fj_zx_key(w, &line, &mask)) { fj_err("zxkey <a..z 0..9 enter space caps sym> down|up|tap"); return; }
  if (!how || !strcmp(how, "tap")) {
    fj_input_zx_key(line, mask, true);
    fj_tap_line = line;
    fj_tap_mask = mask;
    fj_zxtap = true;
    fj_zxtap_until = make_timeout_time_ms(120);
  }
  else if (!strcmp(how, "down")) fj_input_zx_key(line, mask, true);
  else if (!strcmp(how, "up")) fj_input_zx_key(line, mask, false);
  else { fj_err("down, up or tap"); return; }
  fj_ok();
}

static void fj_cmd_joy(char* args) {
  // joy [pad 0|1] <bits or names> [ms]
  uint32_t pad = 0, ms = 0;
  char* w = fj_next(&args);
  if (w && !strcmp(w, "pad")) {
    if (!fj_num(fj_next(&args), &pad) || pad > 1) { fj_err("pad 0 or 1"); return; }
    w = fj_next(&args);
  }
  uint8_t bits;
  if (!w || !fj_joy_bits(w, &bits)) { fj_err("joy [pad 0|1] <left+right+up+down+fire+fire2+fire3 or bits> [ms]"); return; }
  if ((w = fj_next(&args)) && !fj_num(w, &ms)) { fj_err("bad time"); return; }
  fj_input_sim_joy(pad, bits, ms);
  fj_ok();
}

static void fj_cmd_hid(char* args) {
  // hid kbd <8 hex bytes> | hid pad [0|1] <hex bytes>
  char* w = fj_next(&args);
  uint8_t b[64];
  if (w && !strcmp(w, "kbd")) {
    memset(b, 0, 8);
    if (fj_hex_bytes(args, b, 8) < 1) { fj_err("hid kbd <modifier> 00 <key codes>"); return; }
    fj_input_sim_kbd_report(b);
    fj_ok();
    return;
  }
  if (w && !strcmp(w, "pad")) {
    // An optional pad number first: a single 0 or 1 on its own
    uint32_t pad = 0;
    while (*args == ' ') ++args;
    if ((args[0] == '0' || args[0] == '1') && args[1] == ' ') {
      pad = args[0] - '0';
      args += 2;
    }
    const uint32_t n = fj_hex_bytes(args, b, sizeof(b));
    if (!fj_input_sim_pad_report(pad, b, n)) { fj_err("a report of 7 or 8 bytes"); return; }
    fj_ok();
    return;
  }
  fj_err("hid kbd ... or hid pad ...");
}

static void fj_cmd_reset(char* args) {
  char* w = fj_next(&args);
  uint32_t r;
  if (!w || !strcmp(w, "128")) fj_ctx->zx->reset(ZxSpectrum128k);
  else if (!strcmp(w, "48")) fj_ctx->zx->reset(ZxSpectrum48k);
  else if (!strcmp(w, "rom") && fj_num(fj_next(&args), &r)) fj_ctx->zx->resetExtraRom(r);
  else { fj_err("reset 48|128|rom <n>"); return; }
  fj_printf("machine %s\n", fj_machine());
  fj_ok();
}

static void fj_cmd_tape(char* args) {
  char* w = fj_next(&args);
  if (!w || !strcmp(w, "status")) {
    fj_printf("tape %s %s\n", fj_ctx->menu->tapeName(), fj_ctx->zx->tapePaused() ? "paused" : "playing or idle");
#if ZX_SPECTRUM_NEXT
    fj_printf("tape_trap_state 0x%02lx\n", (unsigned long)fj_ctx->zx->tapeTrapState());
#endif
  }
  else if (!strcmp(w, "pause")) fj_ctx->zx->pauseTape(true);
  else if (!strcmp(w, "play")) fj_ctx->zx->pauseTape(false);
  else if (!strcmp(w, "eject")) fj_ctx->zx->ejectTape();
  else if (!strcmp(w, "traps")) {
    // "tape traps on|off": the ROM's tape routines done at once (the menu setting), or the tape
    // played as pulses at the real speed
    char* v = fj_next(&args);
    if (v) fj_ctx->zx->tapeTraps(!strcmp(v, "on"));
    fj_printf("traps %s\n", fj_ctx->zx->tapeTraps() ? "on" : "off");
  }
  else { fj_err("tape status|play|pause|eject|traps [on|off]"); return; }
  fj_ok();
}

static void fj_cmd_nextreg(char* args) {
  uint32_t r, v;
  if (!fj_num(fj_next(&args), &r) || r > 255) { fj_err("nextreg <reg> [value]"); return; }
  char* w = fj_next(&args);
  if (w) {
    if (!fj_num(w, &v) || v > 255) { fj_err("bad value"); return; }
    fj_ctx->zx->nextRegWrite(r, v);
  }
  fj_printf("nextreg 0x%02lx = 0x%02x\n", (unsigned long)r, fj_ctx->zx->nextRegRead(r));
  fj_ok();
}

static void fj_cmd_speed(char* args) {
  char* w = fj_next(&args);
  uint32_t v;
  if (!w) {}
  else if (!strcmp(w, "normal") || !strcmp(w, "100")) fj_ctx->zx->moderate(9);
  else if (!strcmp(w, "fast")) fj_ctx->zx->moderate(8);
  else if (!strcmp(w, "max") || !strcmp(w, "off")) fj_ctx->zx->moderate(0);
  else if (!strcmp(w, "turbo") && fj_num(fj_next(&args), &v) && v <= 3) fj_ctx->zx->nextRegWrite(0x07, v);
  else { fj_err("speed normal|fast|max|turbo <0..3>"); return; }
  fj_printf("moderate %lu cpu_speed_reg %lu\n", (unsigned long)fj_ctx->zx->moderate(), (unsigned long)fj_ctx->zx->speed());
  fj_ok();
}

static void fj_cmd_volume(char* args) {
  char* w = fj_next(&args);
  uint32_t v;
  if (w) {
#if ZX_SPECTRUM_NEXT
    if (!fj_num(w, &v) || v > 0x200) { fj_err("volume <0..512>, 192 is the default"); return; }
#else
    if (!fj_num(w, &v) || v > 0x200) { fj_err("volume <0..512>, 256 is the default"); return; }
#endif
    zxSpectrumAudioSetVolume(v);
  }
  fj_printf("volume %lu\n", (unsigned long)zxSpectrumAudioGetVolume());
  fj_ok();
}

static void fj_cmd_codec(char* args) {
  uint32_t page, reg, v;
  if (!fj_num(fj_next(&args), &page) || !fj_num(fj_next(&args), &reg)) { fj_err("codec <page> <reg> [value]"); return; }
  char* w = fj_next(&args);
  if (w) {
    if (!fj_num(w, &v)) { fj_err("bad value"); return; }
    fruitJamAudioCodecWrite(page, reg, v);
  }
  fj_printf("codec %lu 0x%02lx = %d\n", (unsigned long)page, (unsigned long)reg, fruitJamAudioCodecRead(page, reg));
  fj_ok();
}

static void fj_cmd_codecdump() {
  static const uint8_t p0[] = {0x04, 0x05, 0x06, 0x07, 0x08, 0x0b, 0x0c, 0x0d, 0x0e, 0x1b, 0x1c, 0x24, 0x25, 0x26, 0x27, 0x2c, 0x3c, 0x3f, 0x40, 0x41, 0x42};
  static const uint8_t p1[] = {0x1f, 0x20, 0x21, 0x23, 0x24, 0x25, 0x26, 0x28, 0x29, 0x2a, 0x2e};
  for (uint32_t i = 0; i < sizeof(p0); ++i) fj_printf("p0 0x%02x 0x%02x\n", p0[i], fruitJamAudioCodecRead(0, p0[i]) & 0xff);
  for (uint32_t i = 0; i < sizeof(p1); ++i) fj_printf("p1 0x%02x 0x%02x\n", p1[i], fruitJamAudioCodecRead(1, p1[i]) & 0xff);
  fj_ok();
}

// /zxspectrum/fruitjam.cfg: the lines video=576|480 and sound=phones|speaker|both|off (a clock=
// line of an older image is not read, and goes when the file is written again)
static const char* const fj_sound_names[4] = { "off", "speaker", "phones", "both" };
static uint32_t fj_cfg_video = 0;
static uint32_t fj_cfg_sound = 2;
#if FJ_HDMI_AUDIO
// The sound in the HDMI signal (line hdmi=on|off), off by default: a monitor with DVI only loses
// the picture with it
static uint32_t fj_cfg_hdmi = 0;
#endif

static void fj_cfg_read() {
  FIL f;
  char b[64] = {0};
  if (f_open(&f, "/zxspectrum/fruitjam.cfg", FA_READ) != FR_OK) return;
  UINT r;
  f_read(&f, b, sizeof(b) - 1, &r);
  f_close(&f);
  fj_cfg_video = strstr(b, "video=480") ? 1 : 0;
#if FJ_HDMI_AUDIO
  fj_cfg_hdmi = strstr(b, "hdmi=on") ? 1 : 0;
#endif
  const char* s = strstr(b, "sound=");
  if (s) {
    for (uint32_t i = 0; i < 4; ++i) {
      const size_t n = strlen(fj_sound_names[i]);
      if (!strncmp(s + 6, fj_sound_names[i], n) && (s[6 + n] == '\n' || s[6 + n] == '\r' || s[6 + n] == 0)) fj_cfg_sound = i;
    }
  }
}

#if FJ_HDMI_AUDIO
static int fj_cfg_write_result = -1;   // The last f_open of the cfg (0 FR_OK), shown by "hdmiaudio"
#endif
static void fj_cfg_write() {
  FIL f;
  const FRESULT fr = f_open(&f, "/zxspectrum/fruitjam.cfg", FA_CREATE_ALWAYS | FA_WRITE);
#if FJ_HDMI_AUDIO
  fj_cfg_write_result = (int)fr;
#endif
  if (fr == FR_OK) {
    char b[80];
#if FJ_HDMI_AUDIO
    int n = snprintf(b, sizeof(b), "video=%s\nsound=%s\nhdmi=%s\n", fj_cfg_video ? "480" : "576", fj_sound_names[fj_cfg_sound], fj_cfg_hdmi ? "on" : "off");
#else
    int n = snprintf(b, sizeof(b), "video=%s\nsound=%s\n", fj_cfg_video ? "480" : "576", fj_sound_names[fj_cfg_sound]);
#endif
    UINT w;
    f_write(&f, b, n, &w);
    f_close(&f);
  }
}

static void fj_save_video_mode(uint32_t m) {
  fj_cfg_video = m;
  fj_cfg_write();
}

uint32_t fj_control_saved_video_mode() {
  fj_cfg_read();
  return fj_cfg_video;
}

void fj_control_sound_out(uint32_t m, bool save) {
  fj_cfg_sound = m & 3;
  fruitJamAudioOutputs(fj_cfg_sound & 1, (fj_cfg_sound >> 1) & 1);
  if (save && fj_ctx && fj_ctx->sdMounted) fj_cfg_write();
}

uint32_t fj_control_sound_out_get() { return fj_cfg_sound; }

void fj_control_sound_load() {
  fj_cfg_read();
  fj_control_sound_out(fj_cfg_sound, false);
#if FJ_HDMI_AUDIO
  if (fj_cfg_hdmi) hstx_hdmi_audio_set(1);
#endif
}

#if FJ_HDMI_AUDIO
// The menu's choice "HDMI sound": turned on, it asks for a key within 10 s (the picture may be gone
// on a monitor with DVI only); without one it goes back to off. Off, or kept, it is saved.
static bool fj_hdmi_trial;
static absolute_time_t fj_hdmi_trial_until;
static uint32_t fj_hdmi_trial_keys;
// The cfg is written from the main loop (fj_control_poll), again each second until it works
// ("hdmiaudio" shows the last result as cfg_write)
static bool fj_hdmi_save_pending;
static absolute_time_t fj_hdmi_save_next;
static void fj_hdmi_save(uint32_t on) {
  fj_cfg_hdmi = on;
  fj_hdmi_save_pending = true;
  fj_hdmi_save_next = get_absolute_time();
}
static void fj_hdmi_save_poll() {
  if (!fj_hdmi_save_pending || !time_reached(fj_hdmi_save_next)) return;
  fj_hdmi_save_next = make_timeout_time_ms(1000);
  if (!fj_ctx || !fj_ctx->sdMounted) return;
  fj_cfg_write();
  if (fj_cfg_write_result == 0) fj_hdmi_save_pending = false;
}
const char* zx_menu_hdmi_audio_name() {
  if (fj_hdmi_trial) return "On - press a key to keep";
  static const char* const names[6] = { "Off", "On", "Silence (test)", "Tone (test)", "AVI only (test)", "Null (test)" };
  return names[hstx_hdmi_audio_get() % 6];
}
void zx_menu_hdmi_audio_next() {
  if (hstx_hdmi_audio_get() == 0) {
    hstx_hdmi_audio_set(1);
    fj_hdmi_trial = true;
    fj_hdmi_trial_until = make_timeout_time_ms(10000);
    fj_hdmi_trial_keys = fj_input_key_presses();
  }
  else {
    fj_hdmi_trial = false;
    hstx_hdmi_audio_set(0);
    fj_hdmi_save(0);
  }
}
static void fj_hdmi_trial_poll() {
  if (!fj_hdmi_trial) return;
  if (fj_input_key_presses() != fj_hdmi_trial_keys) {
    fj_hdmi_trial = false;
    fj_hdmi_save(1);
    if (fj_ctx && fj_ctx->menu) fj_ctx->menu->repaint();
  }
  else if (time_reached(fj_hdmi_trial_until)) {
    fj_hdmi_trial = false;
    hstx_hdmi_audio_set(0);
    if (fj_ctx && fj_ctx->menu) fj_ctx->menu->repaint();
  }
}

// "hdmiaudio [off|on|silence|tone|avi|null] [save]": the sound in the HDMI signal
static void fj_cmd_hdmiaudio(char* args) {
  static const char* const names[6] = { "off", "on", "silence", "tone", "avi", "null" };
  char* w = fj_next(&args);
  if (w) {
    uint32_t m = 6;
    for (uint32_t i = 0; i < 6; ++i) if (!strcmp(w, names[i])) m = i;
    if (m > 5) { fj_err("hdmiaudio off|on|silence|tone [kHz]|avi|null [save]"); return; }
    fj_hdmi_trial = false;
    char* v = fj_next(&args);
    // "hdmiaudio tone 8": the tone at 8 kHz (1 to 23)
    if (m == 3 && v && isdigit((unsigned char)*v)) { hstx_hdmi_audio_tone((uint32_t)atoi(v)); v = fj_next(&args); }
    hstx_hdmi_audio_set(m);
    if (v && !strcmp(v, "save") && m <= 1) fj_hdmi_save(m);
  }
  uint32_t run, lines, late, resets;
  hstx_hdmi_audio_stats(&run, &lines, &late, &resets);
  fj_printf("hdmiaudio want %s running %s saved %s lines %lu late %lu resets %lu cfg_write %d%s\n", names[hstx_hdmi_audio_get() % 6], names[run % 6],
    fj_cfg_hdmi ? "on" : "off", (unsigned long)lines, (unsigned long)late, (unsigned long)resets, fj_cfg_write_result,
    fj_hdmi_save_pending ? " pending" : "");
  fj_ok();
}
#endif

// For the menu (ZX_MENU_SOUND_OUT): the name of the choice, and the next choice (kept on the card)
const char* zx_menu_sound_out_name() {
  static const char* const names[4] = { "Off", "Speaker", "Headphones", "Both" };
  return names[fj_cfg_sound];
}
void zx_menu_sound_out_next() {
  // Headphones, both, speaker, off
  static const uint8_t next[4] = { 2, 0, 3, 1 };
  fj_control_sound_out(next[fj_cfg_sound], true);
}

static void fj_cmd_video(char* args) {
  char* w = fj_next(&args);
  if (w) {
    uint32_t m;
    if (!strcmp(w, "576")) m = 0;
    else if (!strcmp(w, "480")) m = 1;
    else { fj_err("video 576|480"); return; }
    ZxHstxRenderLoopMode(m);
    if (fj_ctx->sdMounted) fj_save_video_mode(m);
    // The change is made at the end of the frame
    fj_printf("video %s from the next frame\n", m ? "480" : "576");
    fj_ok();
    return;
  }
  fj_printf("video %s\n", ZxHstxRenderLoopStats(false).mode ? "480" : "576");
  fj_ok();
}

// A test of the clock steps (FruitJamClock.h): one round of a full pattern over the PSRAM the
// emulator does not use (from 2.25 MB to the end, past the cache), the pattern different in each
// round; then reads through the cache at random places of it
#ifdef ZX_NEXT_PROF_Z80
volatile uint32_t fj_prof_step_cycles, fj_prof_steps, fj_prof_step_max;
#endif

static void fj_cmd_psramfull(char* args) {
  const fj_psram_info_t* p = fj_psram_info();
  uint32_t round = 0;
  fj_num(fj_next(&args), &round);
  if (!p->found) { fj_err("no PSRAM"); return; }
  const uint32_t from = (2u << 20) + (256u << 10);
  volatile uint32_t* const w = (volatile uint32_t*)(FJ_PSRAM_BASE_NOCACHE + from);
  const uint32_t n = (p->size - from) >> 2;
  const uint32_t k = 0x9e3779b9u * (round + 1);
  uint32_t errors = 0;
  const uint32_t t0 = time_us_32();
  for (uint32_t i = 0; i < n; ++i) w[i] = (i * k) ^ (round & 1 ? 0xffffffffu : 0) ^ (i << 7);
  const uint32_t t1 = time_us_32();
  for (uint32_t i = 0; i < n; ++i) errors += w[i] != ((i * k) ^ (round & 1 ? 0xffffffffu : 0) ^ (i << 7));
  const uint32_t t2 = time_us_32();
  // Random reads through the cache (the window at 0x11000000); lines of this part left in the
  // cache by the round before would be stale (written past the cache): put out of the cache first
  // (only this part: other lines may hold writes of the emulator)
  xip_cache_invalidate_range(FJ_PSRAM_BASE - XIP_BASE + from, n * 4);
  const volatile uint32_t* const c = (const volatile uint32_t*)(FJ_PSRAM_BASE + from);
  uint32_t x = 12345 + round, cerr = 0;
  const uint32_t t3 = time_us_32();
  for (uint32_t j = 0; j < 100000; ++j) {
    x = x * 1664525u + 1013904223u;
    const uint32_t i = (x >> 8) % n;
    cerr += c[i] != ((i * k) ^ (round & 1 ? 0xffffffffu : 0) ^ (i << 7));
  }
  const uint32_t t4 = time_us_32();
  fj_printf("psramfull round %lu bytes %lu errors %lu write_kbs %lu read_kbs %lu random_cached_reads 100000 errors %lu ns_each %lu\n",
    (unsigned long)round, (unsigned long)(n * 4), (unsigned long)errors,
    (unsigned long)((uint64_t)n * 4 * 1000000 / 1024 / (t1 - t0 + 1)), (unsigned long)((uint64_t)n * 4 * 1000000 / 1024 / (t2 - t1 + 1)),
    (unsigned long)cerr, (unsigned long)((t4 - t3) / 100));
  fj_ok();
}

// For the test of the clock steps: the sample delay (RXDELAY, half cycles) of the flash (0) or the
// PSRAM (1); from the RAM, with the interrupts off, as the flash may be read while it changes
static uint32_t __no_inline_not_in_flash_func(fj_qmi_rx)(uint32_t m, uint32_t rx) {
  const uint32_t save = save_and_disable_interrupts();
  uint32_t t = qmi_hw->m[m].timing;
  if (rx <= 7) {
    t = (t & ~QMI_M0_TIMING_RXDELAY_BITS) | (rx << QMI_M0_TIMING_RXDELAY_LSB);
    qmi_hw->m[m].timing = t;
    (void)*(volatile uint32_t*)XIP_NOCACHE_NOALLOC_BASE;
  }
  restore_interrupts(save);
  return t;
}

static void fj_cmd_qmirx(char* args) {
  uint32_t m = 9, rx = 99;
  fj_num(fj_next(&args), &m);
  fj_num(fj_next(&args), &rx);
  if (m > 1) { fj_err("qmirx 0|1 [rxdelay 0-7]"); return; }
  const uint32_t t = fj_qmi_rx(m, rx);
  fj_printf("qmi m%lu timing %08lx clkdiv %lu rxdelay %lu\n", (unsigned long)m, (unsigned long)t,
    (unsigned long)((t & QMI_M0_TIMING_CLKDIV_BITS) >> QMI_M0_TIMING_CLKDIV_LSB), (unsigned long)((t & QMI_M0_TIMING_RXDELAY_BITS) >> QMI_M0_TIMING_RXDELAY_LSB));
  fj_ok();
}

// The CRC32 (the sniffer of the DMA) of the image in the flash, read past the cache
static void fj_cmd_flashsum() {
  extern char __flash_binary_end;
  const uint32_t len = ((uint32_t)&__flash_binary_end - XIP_BASE + 3) & ~3u;
  const int ch = dma_claim_unused_channel(false);
  if (ch < 0) { fj_err("no DMA channel"); return; }
  static uint32_t dummy;
  dma_channel_config cfg = dma_channel_get_default_config(ch);
  channel_config_set_transfer_data_size(&cfg, DMA_SIZE_32);
  channel_config_set_read_increment(&cfg, true);
  channel_config_set_write_increment(&cfg, false);
  channel_config_set_sniff_enable(&cfg, true);
  dma_sniffer_enable(ch, DMA_SNIFF_CTRL_CALC_VALUE_CRC32, true);
  dma_hw->sniff_data = 0xffffffffu;
  const uint32_t t0 = time_us_32();
  dma_channel_configure(ch, &cfg, &dummy, (const void*)XIP_NOCACHE_NOALLOC_BASE, len / 4, true);
  dma_channel_wait_for_finish_blocking(ch);
  const uint32_t crc = dma_hw->sniff_data;
  const uint32_t t1 = time_us_32();
  dma_sniffer_disable();
  dma_channel_unclaim(ch);
  fj_printf("flashsum bytes %lu crc %08lx us %lu\n", (unsigned long)len, (unsigned long)crc, (unsigned long)(t1 - t0));
  fj_ok();
}

static void fj_cmd_psram() {
  const fj_psram_info_t* p = fj_psram_info();
  fj_printf("id %02x %02x %02x %02x %02x %02x %02x %02x\n", p->id[0], p->id[1], p->id[2], p->id[3], p->id[4], p->id[5], p->id[6], p->id[7]);
  if (p->found) {
    // Not the first 2 MB, which the emulator may use in later stages
    const bool ok = fj_psram_test(2u << 20);
    fj_printf("test %s bytes %lu write_kbs %lu read_kbs %lu\n", ok ? "ok" : "failed",
      (unsigned long)p->testBytes, (unsigned long)p->writeKBs, (unsigned long)p->readKBs);
  }
  fj_ok();
}

#if ZX_SPECTRUM_NEXT
// ---- The Next tier

// The frames of the Z80 a second, measured between two calls
static uint32_t fj_next_last_frames, fj_next_last_ms;

static void fj_cmd_nexstate() {
  FruitJamControlContext* c = fj_ctx;
  ZxSpectrum* zx = c->zx;
  Z80& z = *zx->z80();
  const uint32_t f = zx->frames();
  const uint32_t ms = to_ms_since_boot(get_absolute_time());
  const uint32_t fps100 = ms > fj_next_last_ms && fj_next_last_ms ? (f - fj_next_last_frames) * 100000u / (ms - fj_next_last_ms) : 0;
  fj_next_last_frames = f;
  fj_next_last_ms = ms;
  fj_printf("frame %lu run_frames %ld z80_fps %lu.%02lu frame_tstates %lu\n", (unsigned long)f, (long)c->runFrames,
    (unsigned long)(fps100 / 100), (unsigned long)(fps100 % 100), (unsigned long)zx->frameTStates());
  fj_printf("PC %04X SP %04X AF %04X BC %04X DE %04X HL %04X IX %04X IY %04X I %02X IM %u IFF %u halt %u\n",
    Z80_PC(z), Z80_SP(z), Z80_AF(z), Z80_BC(z), Z80_DE(z), Z80_HL(z), Z80_IX(z), Z80_IY(z), z.i, z.im, z.iff1, z.halt_line);
  fj_printf("MMU");
  for (uint32_t i = 0; i < 8; ++i) fj_printf(" %02X", zx->mmu()->readReg(i));
  fj_printf(" 7FFD %02X speed %lu NR03 %02X NR12 %02X NR15 %02X L2 %u NR70 %02X\n", zx->portMem(), (unsigned long)zx->speed(),
    zx->nextRegRead(0x03), zx->nextRegRead(0x12), zx->nextRegRead(0x15), zx->nextReg()->l2On(), zx->nextReg()->l2Control());
  // The two cores of the picture (counts since the start), and the rate of the sound (1.0 = 65536)
  const FruitJamNextRing r = fj_next_ring();
  fj_printf("ring capture_waits %lu wait_us %lu skips %lu render_missed %lu stale %lu live %lu in_ring %lu audio_rate %lu slow %u slow_switches %lu\n",
    (unsigned long)r.captureWaits, (unsigned long)r.captureWaitUs, (unsigned long)r.captureSkips, (unsigned long)r.renderMissed,
    (unsigned long)r.renderStale, (unsigned long)r.renderLive, (unsigned long)r.inRing, (unsigned long)fruitJamAudioRateStep(),
    r.slow, (unsigned long)r.slowSwitches);
  // The pace routine of converted games (ZxNextPace.h): found at head, skips made, cycles not run
  const ZxNextPace& pc = zx->nextPace();
  fj_printf("pace head %04X skips %lu skipped_cycles %lu aborts %lu\n", pc.head, (unsigned long)pc.skips,
    (unsigned long)pc.skipped, (unsigned long)pc.aborts);
}

// Where the time of core 0 went since the last "core0": the share of each part, the Z80 the rest
static void fj_cmd_core0(char*) {
  static uint32_t last[FJ_PROF_N], lastCyc;
  static const char* names[FJ_PROF_N] = { "usb", "input", "control", "page_sample", "page_frame", "capture", "capture_wait", "audio" };
  const uint32_t cyc = m33_hw->dwt_cyccnt;
  const uint32_t all = cyc - lastCyc;
  lastCyc = cyc;
  uint32_t sum = 0;
  fj_printf("core0 cycles %lu", (unsigned long)all);
  for (uint32_t i = 0; i < FJ_PROF_N; ++i) {
    const uint32_t v = fj_prof[i];
    const uint32_t d = v - last[i];
    last[i] = v;
    sum += d;
    fj_printf(" %s %lu.%lu%%", names[i], (unsigned long)((uint64_t)d * 100 / all), (unsigned long)((uint64_t)d * 1000 / all % 10));
  }
  const uint32_t z = all - sum;
  fj_printf(" z80_and_rest %lu.%lu%%\n", (unsigned long)((uint64_t)z * 100 / all), (unsigned long)((uint64_t)z * 1000 / all % 10));
  fj_ok();
}

static void fj_cmd_nexmem(char* args) {
  char* w = fj_next(&args);
  // Page copies by the DMA are not offered: a DMA channel that reads the PSRAM through the cache
  // can hang, and one past the cache waits for the QMI on every word and holds up the channel of
  // the HDMI (the picture is lost). The CPU copies at the same speed.
  if (w && !strcmp(w, "dma")) { fj_err("page copies by the DMA are not offered (see FruitJamNext.cpp)"); return; }
  else if (w && !strcmp(w, "cpu")) fj_next_use_dma(false);
  else if (w && !strcmp(w, "moves")) {
    // "nexmem moves off": no busy page comes in from the PSRAM (the pages the picture reads still
    // do), to test whether a result depends on the page moves; "nexmem moves on" as normal
    extern void fj_next_moves(bool on);
    char* v = fj_next(&args);
    fj_next_moves(!(v && !strcmp(v, "off")));
  }
  else if (w && !strcmp(w, "test")) {
    uint32_t n = 20, us[5] = { 0, 0, 0, 0, 0 };
    fj_num(fj_next(&args), &n);
    if (n < 1) n = 1;
    if (n > 200) n = 200;
    fj_next_copy_test(n, us);
    fj_printf("copy_us (0 = not tried, only the chosen way runs) psram_to_ram cpu %lu dma %lu ram_to_psram cpu %lu dma %lu crc_dma %lu (8K, %lu times)\n",
      (unsigned long)us[0], (unsigned long)us[2], (unsigned long)us[1], (unsigned long)us[3], (unsigned long)us[4], (unsigned long)n);
  }
  else if (w && !strcmp(w, "pages")) {
    // Every page that is in the RAM or was mapped lately: page, where (cache, pinned, psram), count
    static const char* where[] = { "ram128", "cache", "psram", "-", "pinned" };
    uint32_t k = 0;
    for (uint32_t p = 0; p < ZX_SPECTRUM_MMU_PAGES; ++p) {
      uint32_t heat = 0;
      const uint32_t wh = fj_next_page_where(p, &heat);
      if (wh == 1 || wh == 4 || heat) {
        fj_printf("%3lu %-6s %-5lu%s", (unsigned long)p, where[wh], (unsigned long)heat, (++k % 6) ? " | " : "\n");
      }
    }
    if (k % 6) fj_printf("\n");
  }
  const FruitJamNextStats s = fj_next_stats(w && !strcmp(w, "reset"));
  fj_printf("places %lu in_ram %lu pinned %lu pinned_missing %lu copy %s\n", (unsigned long)s.places, (unsigned long)s.inRam,
    (unsigned long)s.pinned, (unsigned long)s.pinnedMissing, s.useDma ? "dma" : "cpu");
  fj_printf("total promotions %lu write_backs %lu clean_drops %lu\n", (unsigned long)s.promotions, (unsigned long)s.writeBacks,
    (unsigned long)s.cleanDrops);
  fj_printf("per_second promotions %lu write_backs %lu clean_drops %lu copy_us %lu samples %lu psram_samples %lu max_move_us %lu\n",
    (unsigned long)s.promotionsPerSecond, (unsigned long)s.writeBacksPerSecond, (unsigned long)s.cleanDropsPerSecond,
    (unsigned long)s.copyUsPerSecond, (unsigned long)s.samplesPerSecond, (unsigned long)s.psramSamplesPerSecond,
    (unsigned long)s.maxCopyUs);
  fj_printf("per_second samples_with_pc_in_psram %lu (%lu%%) with_sp_in_psram %lu (%lu%%)\n", (unsigned long)s.pcPsramPerSecond,
    (unsigned long)(s.samplesPerSecond ? s.pcPsramPerSecond * 100 / s.samplesPerSecond : 0), (unsigned long)s.spPsramPerSecond,
    (unsigned long)(s.samplesPerSecond ? s.spPsramPerSecond * 100 / s.samplesPerSecond : 0));
  fj_ok();
}
#endif

#ifdef ZX_MENU_MACHINE
// ---- The other personalities (chooser/FruitJamBoot.h): the menu and "machine"
static const char* const fj_slot_names[FJ_BOOT_SLOTS] = FJ_BOOT_NAMES;

// The name of the personality of a partition that can be started from here, or 0
const char* zx_menu_machine_name(uint32_t slot) {
  const uint32_t v = fj_boot_info();
  return v && slot < FJ_BOOT_SLOTS && slot != FJ_BOOT_INFO_SLOT(v) && (fj_boot_present() & (1u << slot)) ? fj_slot_names[slot] : 0;
}
void zx_menu_machine_start(uint32_t slot) {
  fj_boot_request(slot, true);
  fj_clock_restart();
}

static void __attribute__((noinline)) fj_cmd_machine(char* s) {
  static const char* const why[] = FJ_WHY_NAMES;
  const uint32_t v = fj_boot_info();
  if (!v) { fj_err("started without the boot chooser"); return; }
  const char* w = fj_next(&s);
  if (!w) {
    const uint32_t saved = FJ_BOOT_INFO_SAVED(v);
    fj_printf("machine running %s why %s saved %s present %lx given_up %lx chooser_us %lu\n", fj_slot_names[FJ_BOOT_INFO_SLOT(v) % FJ_BOOT_SLOTS],
      why[FJ_BOOT_INFO_WHY(v) % 5], saved < FJ_BOOT_SLOTS ? fj_slot_names[saved] : "none", (unsigned long)fj_boot_present(),
      (unsigned long)FJ_BOOT_INFO_BAD(v), (unsigned long)powman_hw->scratch[4]);
    fj_ok();
    return;
  }
  const char* o = fj_next(&s);
  for (uint32_t i = 0; i < FJ_BOOT_SLOTS; ++i) {
    if (strcmp(w, fj_slot_names[i]) || (o && strcmp(o, "save"))) continue;
    if (!(fj_boot_present() & (1u << i))) { fj_err("no image in that partition"); return; }
    fj_ok_now();
    sleep_ms(50);
    fj_boot_request(i, o != 0);
    fj_clock_restart();
  }
  fj_err("machine [next|element|classic|sam [save]]");
}
#endif

static void fj_cmd_help() {
  fj_puts(
#if FJ_WIFI
    "status | hangclear | usb [desc] | menu | reset 48|128|rom <n> | load <path> | tape status|play|pause|eject|traps [on|off]\n"
#else
    "status | usb | menu | reset 48|128|rom <n> | load <path> | tape status|play|pause|eject|traps [on|off]\n"
#endif
    "type <text> | typetiming <hold> <gap> | zxkey <key> down|up|tap | hidkey <usage> down|up|tap\n"
    "hidmod <bits> down|up | hid kbd <hex> | hid pad [0|1] <hex> | joy [pad 0|1] <bits|names> [ms]\n"
    "ls <path> | upload <path> <len> <crc> | download <path> | mkdir <path> | rm <path>\n"
    "peek <addr>|<bank>:<off> [n] | poke <addr>|<bank>:<off> <hex> | nextreg <reg> [value]\n"
    "dump | speed normal|fast|max|turbo <n> | volume [n] | clock | speaker on|off | phones on|off | sound [off|speaker|phones|both] | stereo on|off\n"
    "codec <page> <reg> [value] | codecdump | video 576|480 | psram | quicksave <n> | quickload <n>\n"
    "bootsel | reboot | bench | hw | audiosteps | beepfreq\n"
#ifdef ZX_MENU_MACHINE
    "machine [next|element|classic|sam [save]]\n"
#endif
#if FJ_WIFI
    "wifi status|ver|mac|scan|join <ssid> <password> [save]|leave|resolve <host>|get <host[:port]> <path> [file]|stats|abort\n"
    "dl search <term> [page] | dl get <id> [name] | dl list | dl host [<host> [port] [save]]\n"
    "remote [status|on [port] [save]|off [save]]\n"
#endif
#if ZX_SPECTRUM_NEXT
    "load <file.nex> | pause | run | frames <n> | nexstate | nexmem [pages|test [n]|dma|cpu|reset] | dcache [limit <n>]\n"
    "stats [on|off] | esx [log|reset] | padb [fire|up|only] [a|b|x|y|l|r|select] | padfire [hold|tap] | padkeys [on|off|preset n|<control> <key>]\n"
#endif
    );
  fj_ok();
}

// (Not inline: their buffers would be in the stack of every command, and "hidkey" can load a .nex
// from the menu, which goes deep)
static void __attribute__((noinline)) fj_cmd_audiosteps() {
    FruitJamAudioStep st[16];
    const uint32_t n = fruitJamAudioSteps(st);
    for (uint32_t i = 0; i < n; ++i) {
      fj_printf("sample %lu out %ld step %ld ay %lu %lu %lu beeper %ld buzzer %lu\n",
        (unsigned long)st[i].sample, (long)st[i].out, (long)st[i].step, (unsigned long)st[i].vA,
        (unsigned long)st[i].vB, (unsigned long)st[i].vC, (long)st[i].s, (unsigned long)st[i].buzzer);
    }
    fj_printf("steps %lu\n", (unsigned long)n);
    fj_ok();
}

static void __attribute__((noinline)) fj_cmd_usb() {
    char b[600];
    int n = fj_input_usb_list(b, sizeof(b));
    fj_out(b, n);
    n = fj_input_usb_report(b, sizeof(b));
    fj_out(b, n);
    fj_ok();
}

#if ZX_SPECTRUM_NEXT
// usb desc: the HID report descriptors of the devices, as they were mounted
static void __attribute__((noinline)) fj_cmd_usb_desc() {
  for (uint8_t d = 1; d <= CFG_TUH_DEVICE_MAX + CFG_TUH_HUB; ++d) {
    for (uint8_t i = 0; i < 4; ++i) {
      uint32_t n;
      const uint8_t* p = fj_input_usb_desc(d, i, &n);
      if (!p) continue;
      fj_printf("desc dev %u inst %u len %lu:", d, i, (unsigned long)n);
      for (uint32_t k = 0; k < n && k < FJ_USB_DESC_MAX; ++k) fj_printf(k & 31 ? " %02x" : "\n %02x", p[k]);
      fj_printf("\n");
    }
  }
  fj_ok();
}

// A test of the card guard (FruitJamFsGuard.c) that cannot change the card: each call is on a
// path outside /zxspectrum that does not exist, in a way that creates nothing; with the guard the
// answer is FR_DENIED (7), without it FR_NO_FILE (4) or FR_NO_PATH (5)
static void __attribute__((noinline)) fj_cmd_fsguard() {
  FIL f;
  const int o = f_open(&f, "/fj_guard_test_none.txt", FA_WRITE | FA_OPEN_EXISTING);
  if (o == FR_OK) f_close(&f);
  const int u = f_unlink("/fj_guard_test_none.txt");
  const int r = f_rename("/fj_guard_test_none.txt", "/fj_guard_test_none2.txt");
  const int m = f_mkdir("/fj_guard_test_none_dir/sub");
  const int i = f_unlink("/zxspectrum/fj_guard_test_none.txt");
  fj_printf("fsguard open_write %d unlink %d rename %d mkdir %d (7 = refused) inside_unlink %d (4 = no file)\n", o, u, r, m, i);
  fj_ok();
}
#endif


#if FJ_WIFI
// ---- WiFi and downloads (FruitJamNet.c). The work of a job runs in fj_control_poll; the port
// answers when it has ended. The password is never printed.

// (A screen dump uses neither the buffer nor the file, so it may run during a job)
extern "C" uint8_t* fj_control_net_buffer(uint32_t* size) {
  if (fj_mode == FJ_UPLOAD || fj_mode == FJ_DOWNLOAD || fj_mode == FJ_WEB) return 0;
  *size = sizeof(fj_buf);
  return fj_buf;
}

extern "C" void* fj_control_net_file(void) {
  if (fj_mode == FJ_UPLOAD || fj_mode == FJ_DOWNLOAD || fj_mode == FJ_WEB) return 0;
  return &fj_file;
}

extern "C" uint32_t fj_control_crc(uint32_t crc, const uint8_t* p, uint32_t n) {
  return fj_crc(crc, p, n);
}

static void fj_ip_text(uint32_t ip, char* t) {
  sprintf(t, "%u.%u.%u.%u", (unsigned)(ip & 255), (unsigned)((ip >> 8) & 255), (unsigned)((ip >> 16) & 255), (unsigned)(ip >> 24));
}

static void fj_net_header_line(void*, const char* line) {
  fj_printf("H %s\n", line);
}

static void __attribute__((noinline)) fj_net_print_list() {
  const FjZxdb* z = fj_net_list();
  for (uint32_t i = 0; i < z->n; ++i) {
    const FjZxdbItem* it = &z->item[i];
    fj_printf("%lu %lu %u %s %s | %s\n", (unsigned long)it->id, (unsigned long)it->size, (unsigned)it->year,
      it->machine == '1' ? "128K" : it->machine == '4' ? "48K" : "?", it->title, it->file);
  }
  fj_printf("list term %s page %lu items %u%s\n", fj_net_list_term(), (unsigned long)fj_net_list_page(), (unsigned)z->n,
    z->n == FJ_ZXDB_PAGE ? " more" : "");
}

// A job of the port has ended
static void __attribute__((noinline)) fj_net_report() {
  const FjNetResult* r = fj_net_result();
  char ip[16];
  switch (r->kind) {
    case FJ_NET_SCAN:
      for (int i = 0; i < r->scanCount; ++i) {
        int32_t rssi;
        uint32_t l;
        const char* n = fj_net_scan_ssid(i, &rssi, &l);
        char t[34];
        uint32_t k = 0;
        while (n && k < l && k < 32) { t[k] = n[k] >= 32 && n[k] < 127 ? n[k] : '?'; ++k; }
        t[k] = 0;
        fj_printf("net %ld %s\n", (long)rssi, t);
      }
      break;
    case FJ_NET_RESOLVE:
      fj_ip_text(r->ip, ip);
      if (!r->err) fj_printf("ip %s ms %lu\n", ip, (unsigned long)r->ms);
      break;
    case FJ_NET_GET:
      fj_ip_text(r->ip, ip);
      fj_printf("get status %d length %ld chunked %u bytes %lu crc %08lx ms %lu ip %s tries %u\n", r->status, (long)r->length,
        (unsigned)r->chunked, (unsigned long)r->bytes, (unsigned long)r->crc, (unsigned long)r->ms, ip, (unsigned)r->tries);
      if (!r->err && r->sink == FJ_NET_LIST) fj_net_print_list();
      if (!r->err && r->sink == FJ_NET_FILE) fj_printf("saved %s\n", fj_net_saved());
      break;
    default:
      break;
  }
  if (r->err) fj_err(r->why ? r->why : "failed");
  else fj_ok();
}

static void fj_net_started(bool ok, const char* why) {
  if (ok) fj_mode = FJ_NET;
  else fj_err(why);
}

// host or host:port
static uint16_t fj_host_port(char* h, uint16_t def) {
  char* c = strchr(h, ':');
  if (!c) return def;
  *c = 0;
  const long p = strtol(c + 1, 0, 10);
  return p > 0 && p < 65536 ? (uint16_t)p : def;
}

static void __attribute__((noinline)) fj_cmd_wifi(char* s) {
  char* w = fj_next(&s);
  const char* why = "?";
  if (FJ_FAR && !fj_remote_allows("wifi", w)) { fj_err(fj_not_far); return; }
  if (!w || !strcmp(w, "status")) {
    uint8_t st;
    char ssid[34];
    uint32_t ip;
    int32_t rssi;
    if (!fj_net_status(&st, ssid, sizeof(ssid), &ip, &rssi)) { fj_err(fj_net_busy() ? "busy" : "the ESP does not answer"); return; }
    char t[16];
    fj_ip_text(ip, t);
    fj_printf("wifi %s ssid %s ip %s rssi %ld configured %u host %s:%u\n", fj_net_state_name(st), !ssid[0] ? "-" : FJ_FAR ? "(not shown)" : ssid, t, (long)rssi,
      (unsigned)fj_net_configured(), fj_net_host(), (unsigned)fj_net_port());
    fj_ok();
  }
  else if (!strcmp(w, "ver")) {
    char v[24];
    if (fj_net_version(v, sizeof(v))) { fj_printf("nina %s\n", v); fj_ok(); }
    else fj_err("the ESP does not answer");
  }
  else if (!strcmp(w, "mac")) {
    uint8_t m[6];
    if (fj_net_mac(m)) { fj_printf("mac %02x:%02x:%02x:%02x:%02x:%02x\n", m[0], m[1], m[2], m[3], m[4], m[5]); fj_ok(); }
    else fj_err("the ESP does not answer");
  }
  else if (!strcmp(w, "scan")) { const bool ok = fj_net_scan(&why); fj_net_started(ok, why); }
  else if (!strcmp(w, "join")) {
    char* ssid = fj_next(&s);
    char* pass = fj_next(&s);
    char* save = fj_next(&s);
    if (!ssid) {
      // The network of wifi.cfg again
      const bool ok = fj_net_join_cfg(&why);
      fj_net_started(ok, why);
      return;
    }
    if (!pass) pass = (char*)"";
    if (save && !strcmp(save, "save")) {
      const int r = fj_net_save(ssid, pass);
      if (r) { memset(pass, 0, strlen(pass)); fj_err("cannot write wifi.cfg"); return; }
    }
    const bool ok = fj_net_join(ssid, pass, &why);
    memset(pass, 0, strlen(pass));
    fj_net_started(ok, why);
  }
  else if (!strcmp(w, "leave")) { fj_net_leave(); fj_ok(); }
  else if (!strcmp(w, "abort")) { fj_net_abort(); fj_ok(); }
  else if (!strcmp(w, "resolve")) {
    char* h = fj_next(&s);
    const bool ok = fj_net_resolve(h, &why);
    fj_net_started(ok, why);
  }
  else if (!strcmp(w, "get")) {
    char* h = fj_next(&s);
    char* path = fj_next(&s);
    char* file = fj_next(&s);
    if (!h || !path) { fj_err("wifi get <host[:port]> <path> [card file]"); return; }
    const uint16_t port = fj_host_port(h, 80);
    const bool ok = fj_net_get(h, port, path, file, fj_net_header_line, &why);
    fj_net_started(ok, why);
  }
  else if (!strcmp(w, "stats")) {
    uint32_t jobs, cmds, errors, bytes;
    int last;
    fj_net_stats(&jobs, &cmds, &errors, &last, &bytes);
    char* r = fj_next(&s);
    extern uint32_t fj_main_loop_ms;
    fj_printf("wifi boot_ms %lu jobs %lu spi_commands %lu spi_errors %lu last_error %d bytes %lu busy %u poll_max_us %lu free_ram %lu\n",
      (unsigned long)fj_main_loop_ms, (unsigned long)jobs,
      (unsigned long)cmds, (unsigned long)errors, last, (unsigned long)bytes, (unsigned)fj_net_busy(),
      (unsigned long)fj_net_poll_max(r && !strcmp(r, "reset")), (unsigned long)fj_free_ram());
    uint32_t misframed, longestUs;
    fj_nina_reply_stats(&misframed, &longestUs, r && !strcmp(r, "reset"));
    fj_printf("wifi misframed_replies %lu longest_reply_us %lu\n", (unsigned long)misframed, (unsigned long)longestUs);
    // What the NINA version chose: paced reads below 3.2.0, the ESP reset before a second join below 3.4.0
    const uint32_t nn = fj_net_nina_num();
    fj_printf("wifi nina_num %lu paced_reads %u reset_before_join %u asked_again %lu\n", (unsigned long)nn, nn < 302 ? 1u : 0u,
      nn < 304 ? 1u : 0u, (unsigned long)fj_net_reasks());
#if FJ_NET_DIAG
    extern char fj_net_diag[];
    if (fj_net_diag[0]) fj_printf("diag %s\n", fj_net_diag);
    extern uint8_t fj_nina_errlog[16];
    extern uint32_t fj_nina_errlog_n;
    if (fj_nina_errlog_n) {
      fj_printf("diag errlog %lu:", (unsigned long)fj_nina_errlog_n);
      for (uint32_t i = 0; i < 8 && i < fj_nina_errlog_n; ++i) fj_printf(" %02x/-%u", fj_nina_errlog[i * 2], fj_nina_errlog[i * 2 + 1]);
      fj_printf("\n");
    }
    if (r && !strcmp(r, "reset")) fj_net_diag[0] = 0;
#endif
    fj_ok();
  }
#if FJ_NET_DIAG
  else if (!strcmp(w, "joinreset")) {
    // wifi joinreset [0|1] (diagnostic builds): 0 = a second join without the reset of the ESP
    extern uint32_t fj_net_join_reset;
    uint32_t a;
    if (fj_num(fj_next(&s), &a)) fj_net_join_reset = a ? 1 : 0;
    fj_printf("joinreset %lu\n", (unsigned long)fj_net_join_reset);
    fj_ok();
  }
  else if (!strcmp(w, "pace")) {
    // wifi pace <mode> <gap_us> <steady_us> (diagnostic builds)
    extern uint32_t fj_net_pace_mode, fj_net_pace_gap_us, fj_net_pace_steady_us, fj_net_reads;
    uint32_t a;
    if (fj_num(fj_next(&s), &a)) fj_net_pace_mode = a;
    if (fj_num(fj_next(&s), &a)) fj_net_pace_gap_us = a;
    if (fj_num(fj_next(&s), &a)) fj_net_pace_steady_us = a;
    fj_printf("pace mode %lu gap_us %lu steady_us %lu reads %lu\n", (unsigned long)fj_net_pace_mode, (unsigned long)fj_net_pace_gap_us,
      (unsigned long)fj_net_pace_steady_us, (unsigned long)fj_net_reads);
    fj_ok();
  }
#endif
  else if (!strcmp(w, "pins")) {
    uint32_t r[12];
    fj_remote_settle(2000000);   // (the select line moves: no reply may be on its way)
    fj_nina_pins(r);
    fj_printf("pins ready %lu up %lu down %lu reset %lu func %lu out %lu cs_high %lu/%lu cs %lu cs_func %lu sck_func %lu irq23 %lu\n",
      (unsigned long)r[0], (unsigned long)r[1], (unsigned long)r[2], (unsigned long)r[3], (unsigned long)r[4], (unsigned long)r[5],
      (unsigned long)r[6], (unsigned long)r[7], (unsigned long)r[8], (unsigned long)r[9], (unsigned long)r[10], (unsigned long)r[11]);
    fj_ok();
  }
  else if (!strcmp(w, "raw")) {
    uint8_t cmd, b[24];
    const uint32_t n = fj_nina_last_raw(&cmd, b, sizeof(b));
    fj_printf("raw cmd %02x bytes %lu:", cmd, (unsigned long)n);
    for (uint32_t i = 0; i < n && i < sizeof(b); ++i) fj_printf(" %02x", b[i]);
    fj_puts("\n");
    fj_ok();
  }
  else if (!strcmp(w, "ready")) {
    fj_printf("ready_line %u\n", (unsigned)!fj_nina_ready());
    fj_ok();
  }
  else fj_err("wifi status|ver|mac|scan|join <ssid> <password> [save]|leave|resolve <host>|get <host[:port]> <path> [file]|stats|abort");
}

// remote [status] | on [port] [save] | off [save]: for this run, or kept in remote.cfg
static void __attribute__((noinline)) fj_cmd_remote(char* s) {
  static const char usage[] = "remote [status|on [port] [save]|off [save]]";
  char* w = fj_next(&s);
  if (w && strcmp(w, "status")) {
    const bool on = !strcmp(w, "on");
    uint32_t port = 0;
    char* a = fj_next(&s);
    if (!on && strcmp(w, "off")) { fj_err(usage); return; }
    if (on && a && fj_num(a, &port)) {
      if (!port || port > 65535) { fj_err(usage); return; }
      a = fj_next(&s);
    }
    if (a && strcmp(a, "save")) { fj_err(usage); return; }
    fj_remote_switch(on, (uint16_t)port);
    if (a && !fj_remote_save()) { fj_err("cannot write remote.cfg"); return; }
  }
  char t[32];
  uint32_t n;
  bool open;
  fj_remote_text(t, sizeof(t));
  fj_remote_stats(&n, &open);
  fj_printf("remote %s: %s session %s sessions %lu drops %lu%s\n", fj_remote_is_on() ? "on" : "off", t,
    open ? "open" : "none", (unsigned long)n, (unsigned long)fj_remote_drops(), fj_remote_unsaved() ? " (not saved)" : "");
  uint32_t g[5];
  fj_remote_figures(&g[0], &g[1], &g[2], &g[3], &g[4]);
  fj_printf("remote bytes_in %lu bytes_out %lu short_reads %lu sent_again %lu longest_gap_ms %lu\n",
    (unsigned long)g[0], (unsigned long)g[1], (unsigned long)g[2], (unsigned long)g[3], (unsigned long)g[4]);
  fj_ok();
}

static void __attribute__((noinline)) fj_cmd_dl(char* s) {
  char* w = fj_next(&s);
  const char* why = "?";
  if (w && !strcmp(w, "search")) {
    // The words of the term; a number after them is the page
    char t[64];
    uint32_t n = 0, page = 0, words = 0;
    char* last = 0;
    t[0] = 0;
    for (char* p; (p = fj_next(&s));) {
      if (words && fj_num(p, &page) && !*s) { last = p; break; }
      const uint32_t l = strlen(p);
      if (n + l + 2 > sizeof(t)) break;
      if (n) t[n++] = ' ';
      memcpy(t + n, p, l);
      n += l;
      t[n] = 0;
      ++words;
    }
    (void)last;
    const bool ok = fj_net_search(t, page, &why);
    fj_net_started(ok, why);
  }
  else if (w && !strcmp(w, "get")) {
    uint32_t id;
    if (!fj_num(fj_next(&s), &id)) { fj_err("dl get <id> [name]"); return; }
    char* name = fj_next(&s);
    const bool ok = fj_net_download(id, name, &why);
    fj_net_started(ok, why);
  }
  else if (w && !strcmp(w, "list")) { fj_net_print_list(); fj_ok(); }
  else if (w && !strcmp(w, "host")) {
    char* h = fj_next(&s);
    if (h) {
      uint32_t port = 80;
      char* p = fj_next(&s);
      char* save = p && !strcmp(p, "save") ? p : fj_next(&s);
      if (p && p != save && (!fj_num(p, &port) || port == 0 || port > 65535)) { fj_err("dl host <host> [port] [save]"); return; }
      if (fj_net_busy()) { fj_err("busy"); return; }
      fj_net_set_host(h, (uint16_t)port);
      if (save && !strcmp(save, "save") && fj_net_save(0, 0)) { fj_err("cannot write wifi.cfg"); return; }
    }
    fj_printf("dl host %s port %u\n", fj_net_host(), (unsigned)fj_net_port());
    fj_ok();
  }
  else fj_err("dl search <term> [page]|get <id> [name]|list|host [<host> [port] [save]]");
}
#endif

static void fj_command(char* s) {
  char* cmd = fj_next(&s);
  if (!cmd) return;
  FruitJamControlContext* c = fj_ctx;
#if FJ_WIFI
  // While a job of the port runs, only these
  if (fj_mode == FJ_NET) {
    char* w = fj_next(&s);
    if (FJ_FAR && !strcmp(cmd, "wifi") && !fj_remote_allows("wifi", w)) { fj_err(fj_not_far); return; }
    const bool word = !strcmp(cmd, "wifi") && w && (!strcmp(w, "leave") || !strcmp(w, "abort") || !strcmp(w, "stats"));
    if (word) { if (!strcmp(w, "leave")) fj_net_leave(); else if (!strcmp(w, "abort")) fj_net_abort(); else { char st[] = "stats"; fj_cmd_wifi(st); return; } fj_ok(); }
    else fj_err("busy with the network (wifi abort)");
    return;
  }
#endif
#if FJ_WIFI
  if (FJ_FAR && !fj_remote_allows(cmd, 0)) { fj_err(fj_not_far); return; }
#endif
  if (!strcmp(cmd, "help")) fj_cmd_help();
  else if (!strcmp(cmd, "status")) { fj_cmd_status(); fj_ok(); }
#if FJ_WIFI
  else if (!strcmp(cmd, "hangclear")) {
    // The record of a hang stays in the RAM over restarts (not over power-off): cleared before a
    // check, so an old one does not count
    extern uint32_t fj_hang_info[16];
    fj_hang_info[0] = 0;
    fj_ok();
  }
#endif
#if FJ_WIFI
  else if (!strcmp(cmd, "bench") && fj_net_busy()) fj_err("busy with the network");
#endif
  else if (!strcmp(cmd, "bench")) fj_cmd_bench();
  else if (!strcmp(cmd, "hw")) fj_cmd_hw();
  else if (!strcmp(cmd, "audiosteps")) fj_cmd_audiosteps();
  else if (!strcmp(cmd, "beepfreq")) {
    // The tone in the output since the last "beepfreq": call it, wait, call it again
    const FruitJamAudioFrequency f = fruitJamAudioFrequency();
    fj_printf("beepfreq hz %lu.%03lu crossings %lu samples %lu out_rate %lu\n", (unsigned long)(f.milliHz / 1000),
      (unsigned long)(f.milliHz % 1000), (unsigned long)f.crossings, (unsigned long)f.samples, (unsigned long)f.rateHz);
    fj_ok();
  }
#if ZX_SPECTRUM_NEXT
  else if (!strcmp(cmd, "usb") && !strncmp(s, "desc", 4)) fj_cmd_usb_desc();
#endif
  else if (!strcmp(cmd, "usb")) fj_cmd_usb();
#if ZX_SPECTRUM_NEXT
  else if (!strcmp(cmd, "fsguard")) fj_cmd_fsguard();
#endif
  else if (!strcmp(cmd, "menu")) { *c->toggleMenu = true; fj_ok(); }
  else if (!strcmp(cmd, "reset")) {
#if ZX_SPECTRUM_NEXT
    fj_next_hold(true);
#endif
    fj_cmd_reset(s);
#if ZX_SPECTRUM_NEXT
    fj_next_hold(false);
#endif
  }
  else if (!strcmp(cmd, "load")) {
    char* p = fj_next(&s);
#if ZX_SPECTRUM_NEXT
    fj_next_hold(true);
#endif
    if (!p) fj_err("load <path>");
    else if (!c->menu->loadFile(p)) fj_err("cannot load it");
    else fj_ok();
#if ZX_SPECTRUM_NEXT
    fj_next_hold(false);
#endif
  }
  else if (!strcmp(cmd, "tape")) fj_cmd_tape(s);
  else if (!strcmp(cmd, "type")) {
    // The rest of the line, or one quoted word
    while (*s == ' ') ++s;
    char* t = s;
    if (*s == '"') t = fj_next(&s);
    if (!fj_input_type(t)) fj_err("too much to type at once");
    else fj_ok();
  }
  else if (!strcmp(cmd, "typetiming")) {
    uint32_t h, g;
    if (!fj_num(fj_next(&s), &h) || !fj_num(fj_next(&s), &g)) fj_err("typetiming <hold frames> <gap frames>");
    else { fj_input_type_timing(h, g); fj_ok(); }
  }
  else if (!strcmp(cmd, "zxkey")) fj_cmd_zxkey(s);
#ifdef ZX_PORT_LOG
  else if (!strcmp(cmd, "portlog")) fj_cmd_portlog(s);
#endif
  else if (!strcmp(cmd, "hidkey")) fj_cmd_key(s);
#if ZX_SPECTRUM_NEXT
  else if (!strcmp(cmd, "dcache")) fj_cmd_dcache(s);
  else if (!strcmp(cmd, "esx")) fj_cmd_esx(s);
  else if (!strcmp(cmd, "stats")) {
    // The statistics on the picture: stats [on|off]; the text of the last second
    char* w = fj_next(&s);
    if (w && strcmp(w, "on") && strcmp(w, "off")) { fj_err("stats [on|off]"); return; }
    if (w) fj_stats_set(!strcmp(w, "on"));
    fj_printf("stats %s %s\n", fj_stats_on ? "on" : "off", fj_stats_text(0));
    if (*fj_stats_text(1)) fj_printf("events %s\n", fj_stats_text(1));
    fj_ok();
  }
  else if (!strcmp(cmd, "padb")) {
    // The settings "Button B" and "Button for up" for this run (the menu items save them):
    // padb [fire|up|only] [a|b|x|y|l|r|select], either or both
    static const char* const names[3] = { "fire", "up", "only" };
    uint8_t mode = fj_input_pad_b(), button = fj_input_pad_jump();
    while (char* w = fj_next(&s)) {
      uint8_t m = 0, b = 0;
      while (m < 3 && strcmp(w, names[m])) ++m;
      while (b < FJ_PAD_JUMPS && strcasecmp(w, fj_pad_jump_name(b))) ++b;
      if (m < 3) mode = m;
      else if (b < FJ_PAD_JUMPS) button = b;
      else { fj_err("padb [fire|up|only] [a|b|x|y|l|r|select]"); return; }
    }
    fj_input_pad_b(mode);
    fj_input_pad_jump(button);
    fj_printf("padb %s button %s\n", names[mode], fj_pad_jump_name(button));
    fj_ok();
  }
  else if (!strcmp(cmd, "padfire")) {
    // The setting "Fire button" for this run (the menu item saves it): padfire [hold|tap]
    char* w = fj_next(&s);
    if (w && strcmp(w, "hold") && strcmp(w, "tap")) { fj_err("padfire [hold|tap]"); return; }
    if (w) fj_input_fire_tap(!strcmp(w, "tap"));
    fj_printf("padfire %s\n", fj_input_fire_tap() ? "tap" : "hold");
    fj_ok();
  }
  else if (!strcmp(cmd, "padkeys")) {
    // The joystick type Keys for this run (the menu saves it):
    //   padkeys [on|off] | padkeys preset 0|1 | padkeys <control> <key|none>
    // controls: up down left right a b x y l r select; keys as zxkey (a, 1, enter, space, caps, sym)
    static const char* const ctl[FJ_PAD_KEYS] = { "up", "down", "left", "right", "a", "b", "x", "y", "l", "r", "select" };
    char* w = fj_next(&s);
    if (w && !strcmp(w, "on")) fj_input_pad_keys_on(true);
    else if (w && !strcmp(w, "off")) fj_input_pad_keys_on(false);
    else if (w && !strcmp(w, "preset")) {
      char* n = fj_next(&s);
      if (!n || n[0] < '0' || n[0] >= '0' + FJ_PAD_PRESETS) { fj_err("padkeys preset 0|1"); return; }
      fj_pad_preset((uint32_t)(n[0] - '0'), fj_input_pad_table());
      fj_input_pad_table_changed();
    }
    else if (w) {
      int32_t c = -1;
      for (int32_t i = 0; i < FJ_PAD_KEYS; ++i) if (!strcmp(w, ctl[i])) c = i;
      char* k = fj_next(&s);
      uint8_t line, mask;
      if (c < 0 || !k) { fj_err("padkeys [on|off] | preset 0|1 | <control> <key|none>"); return; }
      if (!strcmp(k, "none")) fj_input_pad_table()[c] = FJ_KEY_NONE;
      else if (fj_zx_key(k, &line, &mask)) {
        uint8_t bit = 0;
        while (bit < 5 && !(mask & (1 << bit))) ++bit;
        fj_input_pad_table()[c] = FJ_KEY(line, bit);
      }
      else { fj_err("no such key"); return; }
      fj_input_pad_table_changed();
    }
    fj_printf("padkeys %s screen %s:", fj_input_pad_keys_on() ? "on" : "off", fj_input_pad_screen() ? "open" : "closed");
    for (uint32_t i = 0; i < FJ_PAD_KEYS; ++i) fj_printf(" %s=%s", ctl[i], fj_pad_key_name(fj_input_pad_table()[i]));
    fj_printf("\n");
    fj_ok();
  }
#endif
  else if (!strcmp(cmd, "hidmod")) {
    uint32_t b;
    char* how;
    if (!fj_num(fj_next(&s), &b) || !(how = fj_next(&s))) fj_err("hidmod <bits> down|up");
    else { fj_input_sim_modifier(b, !strcmp(how, "down")); fj_ok(); }
  }
  else if (!strcmp(cmd, "hid")) fj_cmd_hid(s);
  else if (!strcmp(cmd, "joy")) fj_cmd_joy(s);
  else if (!strcmp(cmd, "ls")) { char* p = fj_next(&s); fj_cmd_ls(p ? p : "/"); }
  else if (!strcmp(cmd, "upload")) fj_cmd_upload(s);
#if FJ_WIFI
  else if (!strcmp(cmd, "wifi")) fj_cmd_wifi(s);
  else if (!strcmp(cmd, "dl")) fj_cmd_dl(s);
  else if (!strcmp(cmd, "remote")) fj_cmd_remote(s);
#endif
  else if (!strcmp(cmd, "download")) { char* p = fj_next(&s); if (p) fj_cmd_download(p); else fj_err("download <path>"); }
  else if (!strcmp(cmd, "mkdir")) {
    char* p = fj_next(&s);
    if (!p || !fj_writable(p)) fj_err("only inside /zxspectrum");
    else { fj_make_folders(p); FRESULT r = f_mkdir(p); if (r == FR_OK || r == FR_EXIST) fj_ok(); else fj_err("cannot"); }
  }
  else if (!strcmp(cmd, "rm")) {
    char* p = fj_next(&s);
    if (!p || !fj_writable(p)) fj_err("only inside /zxspectrum");
#if FJ_WIFI
    else if (fj_private_file(p)) {
      if (FJ_FAR) { fj_err(fj_not_far); return; }
      ++fj_private_ok;
      const FRESULT r = f_unlink(p);
      --fj_private_ok;
      if (r != FR_OK) fj_err("cannot"); else fj_ok();
    }
#endif
    else if (f_unlink(p) != FR_OK) fj_err("cannot");
    else fj_ok();
  }
  else if (!strcmp(cmd, "peek")) fj_cmd_peek(s);
  else if (!strcmp(cmd, "poke")) fj_cmd_poke(s);
  else if (!strcmp(cmd, "nextreg")) fj_cmd_nextreg(s);
  else if (!strcmp(cmd, "dump")) fj_cmd_dump();
  else if (!strcmp(cmd, "speed")) fj_cmd_speed(s);
  else if (!strcmp(cmd, "volume")) fj_cmd_volume(s);
  else if (!strcmp(cmd, "speaker") || !strcmp(cmd, "phones")) {
    char* w = fj_next(&s);
    const bool on = w && !strcmp(w, "on");
    if (!strcmp(cmd, "speaker")) fruitJamAudioOutputs(on, fruitJamAudioHeadphones());
    else fruitJamAudioOutputs(fruitJamAudioSpeaker(), on);
    fj_ok();
  }
  else if (!strcmp(cmd, "sound")) {
    // The choice that is kept in /zxspectrum/fruitjam.cfg (speaker and phones are for this run only)
    char* w = fj_next(&s);
    uint32_t m = 4;
    for (uint32_t i = 0; w && i < 4; ++i) if (!strcmp(w, fj_sound_names[i])) m = i;
    if (w && m == 4) { fj_err("sound off|speaker|phones|both"); return; }
    if (w) fj_control_sound_out(m, true);
    fj_printf("sound %s headset %d\n", fj_sound_names[fj_cfg_sound], fruitJamAudioHeadset());
    fj_ok();
  }
  else if (!strcmp(cmd, "stereo")) {
    char* w = fj_next(&s);
    fruitJamAudioStereo(w && !strcmp(w, "on"));
    fj_ok();
  }
  else if (!strcmp(cmd, "codec")) fj_cmd_codec(s);
  else if (!strcmp(cmd, "codecdump")) fj_cmd_codecdump();
  else if (!strcmp(cmd, "video")) fj_cmd_video(s);
#if FJ_HDMI_AUDIO
  else if (!strcmp(cmd, "hdmiaudio")) fj_cmd_hdmiaudio(s);
#endif
  else if (!strcmp(cmd, "psram")) fj_cmd_psram();
  else if (!strcmp(cmd, "psramfull")) fj_cmd_psramfull(s);
  else if (!strcmp(cmd, "flashsum")) fj_cmd_flashsum();
  else if (!strcmp(cmd, "qmirx")) fj_cmd_qmirx(s);
#ifdef ZX_NEXT_PROF_Z80
  else if (!strcmp(cmd, "z80prof")) {
    // Since the last call: the calls of ZxSpectrum::step and their cycles, the steps of 32
    // T-states in them (several in one call with the fused steps), the z80_run calls and their
    // cycles, the captures of lines and the waits for core 1 (both inside the steps)
    extern volatile uint32_t zx_prof_run_cycles, zx_prof_run_calls, zx_prof_steps;
    static uint32_t last[7];
    const uint32_t now[7] = { fj_prof_steps, fj_prof_step_cycles, zx_prof_run_calls, zx_prof_run_cycles,
      fj_prof[FJ_PROF_CAPTURE], fj_prof[FJ_PROF_CAPTURE_WAIT], zx_prof_steps };
    fj_printf("z80prof calls %lu step_cycles %lu run_calls %lu run_cycles %lu capture_cycles %lu capture_wait_cycles %lu steps %lu\n",
      (unsigned long)(now[0] - last[0]), (unsigned long)(now[1] - last[1]), (unsigned long)(now[2] - last[2]),
      (unsigned long)(now[3] - last[3]), (unsigned long)(now[4] - last[4]), (unsigned long)(now[5] - last[5]),
      (unsigned long)(now[6] - last[6]));
    for (uint32_t i = 0; i < 7; ++i) last[i] = now[i];
    fj_ok();
  }
#endif
#if ZX_SPECTRUM_NEXT
  else if (!strcmp(cmd, "nexfast")) {
    // The fused steps of the core (several steps of 32 T-states in one call of step()): on or off
    char* w = fj_next(&s);
    uint32_t most = 16;
    char* m = fj_next(&s);
    if (m) fj_num(m, &most);
    if (w && (!strcmp(w, "on") || !strcmp(w, "off"))) { c->zx->nextFastSteps(!strcmp(w, "on"), most); fj_ok(); }
    else fj_err("nexfast on|off [most steps]");
  }
#endif
  else if (!strcmp(cmd, "faulttest")) {
    // For the test of the safe clock after a fault: a hang of the main loop (the watchdog
    // restarts after 8 s) or a hard fault (a call to an address that is not code)
    char* w = fj_next(&s);
    if (w && !strcmp(w, "hang")) { fj_ok_now(); sleep_ms(50); while (true) tight_loop_contents(); }
    else if (w && !strcmp(w, "fault")) { fj_ok_now(); sleep_ms(50); ((void (*)(void))0xfffffff0u)(); }
    else fj_err("faulttest hang|fault");
  }
#if ZX_SPECTRUM_NEXT
  else if (!strcmp(cmd, "nextime")) {
    // The timing routine of the core over the lines of the picture as it is now (core 0, cycles)
    uint32_t y0 = 0, n = 256;
    fj_num(fj_next(&s), &y0);
    fj_num(fj_next(&s), &n);
    if (y0 > 255) y0 = 255;
    if (y0 + n > 256) n = 256 - y0;
    ZxNext::Timing t;
    fj_next_time_lines(y0, n, t);
    fj_printf("nextime lines %lu capture_avg %lu capture_max %lu render_avg %lu render_max %lu at_line %lu (cycles)\n",
      (unsigned long)t.lines, (unsigned long)(t.lines ? t.captureTotal / t.lines : 0), (unsigned long)t.captureMax,
      (unsigned long)(t.lines ? t.renderTotal / t.lines : 0), (unsigned long)t.renderMax, (unsigned long)t.renderMaxY);
    fj_ok();
  }
#endif
  else if (!strcmp(cmd, "lineprof")) {
    // Times of the lines of the area since the last call: in bands of 16 lines the average and the
    // longest time of the line source, then the average of the source and of the rest
    extern uint32_t zx_hstx_lp_src[], zx_hstx_lp_cnt[], zx_hstx_lp_rest;
    extern uint16_t zx_hstx_lp_max[];
    extern volatile bool zx_hstx_lp_reset;
    uint64_t all = 0; uint32_t cnt = 0;
    for (uint32_t b = 0; b < ZX_HSTX_AREA_LINES; b += 16) {
      const uint64_t s = zx_hstx_lp_src[b >> 4];
      const uint32_t c = zx_hstx_lp_cnt[b >> 4], m = zx_hstx_lp_max[b >> 4];
      all += s; cnt += c;
      fj_printf("lines %3lu-%3lu source_avg %6lu max %6lu\n", (unsigned long)b, (unsigned long)(b + 15), (unsigned long)(c ? s / c : 0), (unsigned long)m);
    }
    fj_printf("lineprof lines %lu source_avg %lu rest_avg %lu\n", (unsigned long)cnt, (unsigned long)(cnt ? all / cnt : 0),
      (unsigned long)(cnt ? zx_hstx_lp_rest / cnt : 0));
    zx_hstx_lp_reset = true;
    fj_ok();
  }
  else if (!strcmp(cmd, "linedelay")) {
    // A test: each line takes at least this many cycles to make (0 for off)
    extern volatile uint32_t zx_hstx_test_delay;
    uint32_t n = 0;
    fj_num(fj_next(&s), &n);
    zx_hstx_test_delay = n;
    fj_ok();
  }
#if ZX_SPECTRUM_NEXT
  else if (!strcmp(cmd, "pause")) { c->runFrames = 0; fj_ok(); }
  else if (!strcmp(cmd, "run")) { c->runFrames = -1; fj_ok(); }
  else if (!strcmp(cmd, "frames")) {
    uint32_t n;
    if (!fj_num(fj_next(&s), &n) || n == 0) fj_err("frames <n>");
    else { c->runFrames = n; fj_ok(); }
  }
  else if (!strcmp(cmd, "nexstate")) { fj_cmd_nexstate(); fj_ok(); }
  else if (!strcmp(cmd, "core0")) fj_cmd_core0(s);
  else if (!strcmp(cmd, "nexspeed")) {
    // Frames of the Z80 at 3.5, 7, 14 and 28 MHz, the speed cap and the MHz the game used, since
    // the last "nexspeed reset"
    char* w = fj_next(&s);
    const bool reset = w && !strcmp(w, "reset");
    uint32_t f[4], cap, capMin, capMean, undone, bn, bm, bp;
    bool capAuto;
    fj_next_speed_frames(f, reset);
    fj_next_cap_get(&cap, &capMin, &capAuto, reset, &capMean, &undone);
    fj_next_busy(&bn, &bm, &bp, reset);
    uint32_t db, dn, dp, du, dc;
    fj_next_dma_get(&db, &dn, &dp, &du, &dc, reset);
    fj_printf("nexspeed frames_3.5 %lu frames_7 %lu frames_14 %lu frames_28 %lu cap_khz %lu cap_min_khz %lu cap_mean_khz %lu cap_undone %lu cap %s busy_frames %lu busy_mhz_mean %lu.%02lu busy_mhz_p95 %lu.%02lu\n",
      (unsigned long)f[0], (unsigned long)f[1], (unsigned long)f[2], (unsigned long)f[3], (unsigned long)cap, (unsigned long)capMin,
      (unsigned long)capMean, (unsigned long)undone, capAuto ? "auto" : "fixed", (unsigned long)bn, (unsigned long)(bm / 100), (unsigned long)(bm % 100), (unsigned long)(bp / 100), (unsigned long)(bp % 100));
    {
      uint32_t ft, fk, l[6];
      fj_next_cap_free_get(&ft, &fk, l);
      fj_printf("nexcapfree tries %lu kept %lu last early_before %lu early_in %lu frames_in %lu frame_us_before %lu frame_us_in %lu cap_before %lu\n",
        (unsigned long)ft, (unsigned long)fk, (unsigned long)l[0], (unsigned long)l[1], (unsigned long)l[2], (unsigned long)l[3], (unsigned long)l[4], (unsigned long)l[5]);
    }
    fj_printf("nexdma blocks %lu bytes %lu psram_bytes %lu host_us %lu charged_cycles %lu\n",
      (unsigned long)db, (unsigned long)dn, (unsigned long)dp, (unsigned long)du, (unsigned long)dc);
    extern uint32_t fj_next_cap_board_khz();
    fj_printf("board_z80_khz %lu\n", (unsigned long)fj_next_cap_board_khz());
    fj_ok();
  }
  else if (!strcmp(cmd, "nexcap")) {
    // The speed cap: auto, or a fixed value in kHz (28000: none)
    char* w = fj_next(&s);
    uint32_t v = 0;
#if defined(FJ_CAP_CONTROLLER) && !FJ_CAP_CONTROLLER
    if (!w || !fj_num(w, &v) || !v) fj_err("nexcap <kHz> (this image has no automatic cap)");
#else
    if (!w || (strcmp(w, "auto") && !fj_num(w, &v))) fj_err("nexcap auto|<kHz>");
#endif
    else { fj_next_cap_set(v); fj_ok(); }
  }
#ifdef FJ_CAP_LOG
  else if (!strcmp(cmd, "nexcaplog")) {
    // ("nexcaplog skip <frames>": start again, the first burst counts after that many frames)
    extern void fj_next_cap_log_print(void (*out)(const char*));
    extern void fj_next_cap_log_skip(uint32_t frames);
    char* w = fj_next(&s);
    uint32_t n;
    extern void fj_next_cap_log_poll_print(void (*out)(const char*));
    if (w && !strcmp(w, "skip") && fj_num(fj_next(&s), &n)) fj_next_cap_log_skip(n);
    else if (w && !strcmp(w, "poll")) fj_next_cap_log_poll_print([](const char* t) { fj_out(t, strlen(t)); });
    else fj_next_cap_log_print([](const char* t) { fj_out(t, strlen(t)); });
    fj_ok();
  }
#endif
  else if (!strcmp(cmd, "nexcapfit")) {
    // The cap keeps below the speed the board runs the game at (on by default; off to compare)
    // ("nexcapfit <percent>": the share of the board's speed the cap goes to, 30 to 120)
    extern void fj_next_cap_fit(bool on);
    extern void fj_next_cap_fit_percent(uint32_t pc);
    extern uint32_t fj_next_cap_fit_percent_get();
    char* w = fj_next(&s);
    uint32_t pc;
    if (w && fj_num(w, &pc)) fj_next_cap_fit_percent(pc);
    else fj_next_cap_fit(!(w && !strcmp(w, "off")));
    fj_printf("nexcapfit percent %lu\n", (unsigned long)fj_next_cap_fit_percent_get());
    fj_ok();
  }
  else if (!strcmp(cmd, "nexskip")) {
    // The skip of wait loops of the core (on by default)
    char* w = fj_next(&s);
    c->zx->nextWaitSkip(!(w && !strcmp(w, "off")));
    fj_ok();
  }
  else if (!strcmp(cmd, "nexdraw")) {
    // How core 1 draws: auto (from the lines captured, nextLine while the Z80 is slow), live
    // (always nextLine), capture (always from the captured lines)
    char* w = fj_next(&s);
    const int m = !w ? -1 : !strcmp(w, "auto") ? 0 : !strcmp(w, "live") ? 1 : !strcmp(w, "capture") ? 2 : -1;
    if (m < 0) fj_err("nexdraw auto|live|capture");
    else { fj_next_draw_mode(m); fj_ok(); }
  }
  else if (!strcmp(cmd, "nexmem")) fj_cmd_nexmem(s);
#endif
  else if (!strcmp(cmd, "quicksave") || !strcmp(cmd, "quickload")) {
    uint32_t n;
    if (!fj_num(fj_next(&s), &n) || n < 1 || n > 12) fj_err("slot 1 to 12");
    else {
      if (cmd[5] == 's') c->quickSave->save(c->zx, n - 1);
      else c->quickSave->load(c->zx, n - 1);
      fj_ok();
    }
  }
  else if (!strcmp(cmd, "bootsel")) { fj_ok_now(); sleep_ms(50); rom_reset_usb_boot_extra(-1, 0, false); }
#ifdef ZX_MENU_MACHINE
  else if (!strcmp(cmd, "machine")) fj_cmd_machine(s);
#endif
  else if (!strcmp(cmd, "reboot")) { fj_ok_now(); sleep_ms(50); fj_clock_restart(); }
  else if (!strcmp(cmd, "clock")) {
    // The system clock (one clock, FruitJamClock.h)
    if (fj_next(&s)) { fj_err("clock: there is one clock (336 MHz in the Next image), it cannot be set"); return; }
    fj_printf("clock now %lu mv %lu temp_c %ld.%ld\n", (unsigned long)fj_clock_mhz(),
      (unsigned long)fj_clock_mv(), (long)(fj_clock_temp_dc() / 10), (long)(fj_clock_temp_dc() % 10));
    // Measured by the frequency counter (against the crystal), kHz
    fj_printf("clock_measured sys_khz %lu hstx_khz %lu usb_khz %lu peri_khz %lu\n",
      (unsigned long)frequency_count_khz(CLOCKS_FC0_SRC_VALUE_CLK_SYS), (unsigned long)frequency_count_khz(CLOCKS_FC0_SRC_VALUE_CLK_HSTX),
      (unsigned long)frequency_count_khz(CLOCKS_FC0_SRC_VALUE_CLK_USB), (unsigned long)frequency_count_khz(CLOCKS_FC0_SRC_VALUE_CLK_PERI));
    fj_ok();
  }
  else fj_err("unknown command, try help");
}

// ---- The transfers, a piece at a time

#if FJ_WIFI
static void fj_upload_write() {
  UINT w;
  if (f_write(&fj_file, fj_buf, fj_buf_n, &w) != FR_OK || w != fj_buf_n) fj_upload_bad = true;
  fj_buf_n = 0;
}

// A file that did not come whole is left empty, so nobody takes a part of it for the file
static void fj_upload_empty() {
  f_lseek(&fj_file, 0);
  f_truncate(&fj_file);
}

static void fj_upload_poll() {
  while (fj_left) {
    const uint32_t room = sizeof(fj_buf) - fj_buf_n;
    const uint32_t want = fj_left < room ? fj_left : room;
    uint8_t* to = fj_buf + fj_buf_n;
    const uint32_t n = FJ_FAR ? fj_remote_read(to, want, room, fj_buf_n >= 2) : fj_usb_read(to, want);
    if (!n) break;
    fj_xcrc = fj_crc(fj_xcrc, to, n);
    fj_buf_n += n;
    fj_left -= n;
    fj_deadline = make_timeout_time_ms(5000);
    if (fj_buf_n == sizeof(fj_buf) || !fj_left) fj_upload_write();
  }
  if (!fj_left) {
    if (fj_buf_n) fj_upload_write();
    const bool crc = fj_xcrc == fj_crc_want;
    if (!crc || fj_upload_bad) fj_upload_empty();
    if (f_close(&fj_file) != FR_OK) fj_upload_bad = true;
    fj_mode = FJ_LINE;
    if (!crc) fj_printf("ERR crc %08lx\n", (unsigned long)fj_xcrc);
    else if (fj_upload_bad) fj_err("cannot write the file");
    else { fj_printf("uploaded %lu %08lx\n", (unsigned long)fj_total, (unsigned long)fj_xcrc); fj_ok(); }
  }
  else if (time_reached(fj_deadline) || (FJ_FAR && !fj_link_connected())) {
    fj_upload_empty();
    f_close(&fj_file);
    fj_mode = FJ_LINE;
    fj_err("upload timed out");
    // What still comes of it over WiFi would be taken for command lines: the session ends
    if (FJ_FAR && fj_link_connected()) fj_remote_end();
  }
}

// ---- A request of a browser (FruitJamWeb.h): its head into fj_buf, then the file

static FjWeb fj_web;
static bool fj_web_file;      // the head was read: the file comes
static bool fj_web_rest;      // more of the request may come than was read

static void fj_web_say(uint32_t code, const char* text) {
  char t[256];
  const uint32_t n = fj_web_answer(t, sizeof(t), code, text);
  fj_out(t, n < sizeof(t) ? n : sizeof(t) - 1);
  if (fj_web_rest) fj_remote_end_rest(); else fj_remote_end();
  fj_mode = FJ_LINE;
}

// The file while it comes: the name is that of the file with FJ_WEB_PART
static void __attribute__((noinline)) fj_web_part(char* t) {
  strcpy(t, fj_remote_web_buf());
  strcat(t, FJ_WEB_PART);
}

// The file has not come whole: nothing of it stays
static void __attribute__((noinline)) fj_web_drop() {
  char t[FJ_WEB_PATH + 8];
  fj_web_part(t);
  f_close(&fj_file);
  f_unlink(t);
}

static void __attribute__((noinline)) fj_web_done() {
  char t[FJ_WEB_PATH + 8];
  char* path = fj_remote_web_buf();
  if (fj_buf_n && !fj_upload_bad) fj_upload_write();
  if (fj_xcrc != fj_web.crc || fj_upload_bad) {
    fj_web_drop();
    if (fj_upload_bad) fj_web_say(507, "cannot write the file (is the card full?)");
    else {
      snprintf(t, sizeof(t), "a piece was lost, crc %08lx", (unsigned long)fj_xcrc);
      fj_web_say(422, t);
    }
    return;
  }
  fj_web_part(t);
  bool ok = f_close(&fj_file) == FR_OK;
  if (ok && fj_web.replace) f_unlink(path);
  ok = ok && f_rename(t, path) == FR_OK;
  if (!ok) { f_unlink(t); fj_web_say(507, "cannot write the file"); return; }
  snprintf(t, sizeof(t), "done, %lu bytes, crc %08lx", (unsigned long)fj_web.size, (unsigned long)fj_xcrc);
  fj_web_say(200, t);
}

// Is there something of that name? 1: a file, 2: a folder
static int __attribute__((noinline)) fj_web_there(const char* path) {
  FILINFO i;
  if (f_stat(path, &i) != FR_OK) return 0;
  return i.fattrib & AM_DIR ? 2 : 1;
}

// The head is there, with rest bytes of the file after it
static void __attribute__((noinline)) fj_web_head(char* head, uint32_t headLen, uint32_t rest) {
  char host[16];
  const uint32_t port = fj_remote_web_host(host);
  char* path = fj_remote_web_buf();
  fj_web_rest = *head == 'P';   // (PUT, or a POST that is not taken: the file is on its way)
  fj_web_request(head, host, port, path, &fj_web);
  if (fj_web.what == FJ_WEB_NO) { fj_web_say(fj_web.code, fj_web.why); return; }
  if (fj_web.what == FJ_WEB_PAGE) {
    uint32_t n;
    const char* p = fj_web_page(&n);
    fj_remote_send((const uint8_t*)p, n);   // (from the flash, in the rounds to come)
    fj_remote_end();
    fj_mode = FJ_LINE;
    return;
  }
  FIL* const f = &fj_file;
  const int there = fj_web_there(path);
  if (there == 2) { fj_web_say(403, "there is a folder of that name"); return; }
  if (there && !fj_web.replace) { fj_web_say(409, "there is a file of that name"); return; }
  if (fj_web.what == FJ_WEB_ASK) { fj_web_say(200, "ready"); return; }
  fj_make_folders(path);
  char t[FJ_WEB_PATH + 8];
  fj_web_part(t);
  if (f_open(f, t, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) { fj_web_say(507, "cannot write there"); return; }
  fj_web_rest = false;
  if (rest > fj_web.size) rest = fj_web.size;
  memmove(fj_buf, fj_buf + headLen, rest);
  fj_buf_n = rest;
  fj_xcrc = fj_crc(0, fj_buf, rest);
  fj_left = fj_total = fj_web.size - rest;
  fj_upload_bad = false;
  fj_web_file = true;
  if (fj_web.expect && fj_left) {
    static const char go[] = "HTTP/1.1 100 Continue\r\n\r\n";
    fj_out(go, sizeof(go) - 1);
  }
  if (!fj_left) fj_web_done();
}

static void fj_web_poll() {
  const uint32_t room = sizeof(fj_buf) - fj_buf_n - (fj_web_file ? 0 : 1);
  const uint32_t want = fj_web_file && fj_left < room ? fj_left : room;
  uint8_t* to = fj_buf + fj_buf_n;
  const uint32_t n = fj_link == FJ_REMOTE ? fj_remote_read(to, want, sizeof(fj_buf) - fj_buf_n, fj_buf_n >= 2) : 0;
  if (!n) {
    const bool gone = !fj_link_connected();
    if (!gone && !time_reached(fj_deadline)) return;
    if (fj_web_file) fj_web_drop();
    if (gone) fj_mode = FJ_LINE;
    else fj_web_say(408, "nothing came for 5 s");
    return;
  }
  fj_deadline = make_timeout_time_ms(5000);
  fj_buf_n += n;
  if (fj_web_file) {
    fj_xcrc = fj_crc(fj_xcrc, to, n);
    fj_left -= n;
    // (a card that is full: the rest is read and thrown away, so that the browser gets the answer)
    if (fj_buf_n == sizeof(fj_buf)) { if (fj_upload_bad) fj_buf_n = 0; else fj_upload_write(); }
    if (!fj_left) fj_web_done();
    return;
  }
  fj_buf[fj_buf_n] = 0;
  char* head = (char*)fj_buf;
  char* e = strstr(head, "\r\n\r\n");
  if (e) {
    e[2] = 0;
    const uint32_t h = (uint32_t)(e + 4 - head);
    fj_web_head(head, h, fj_buf_n - h);
  }
  else if (fj_buf_n == sizeof(fj_buf) - 1) { fj_web_rest = true; fj_web_say(431, "the request is too long"); }
}
#else
static void fj_upload_poll() {
  while (fj_left) {
    const uint32_t want = fj_left < sizeof(fj_buf) - fj_buf_n ? fj_left : sizeof(fj_buf) - fj_buf_n;
    const uint32_t n = fj_usb_read(fj_buf + fj_buf_n, want);
    if (!n) break;
    fj_xcrc = fj_crc(fj_xcrc, fj_buf + fj_buf_n, n);
    fj_buf_n += n;
    fj_left -= n;
    fj_deadline = make_timeout_time_ms(5000);
    if (fj_buf_n == sizeof(fj_buf) || !fj_left) {
      UINT w;
      f_write(&fj_file, fj_buf, fj_buf_n, &w);
      fj_buf_n = 0;
    }
  }
  if (!fj_left) {
    if (fj_buf_n) {
      UINT w;
      f_write(&fj_file, fj_buf, fj_buf_n, &w);
      fj_buf_n = 0;
    }
    f_close(&fj_file);
    fj_mode = FJ_LINE;
    if (fj_xcrc != fj_crc_want) fj_printf("ERR crc %08lx\n", (unsigned long)fj_xcrc);
    else { fj_printf("uploaded %lu %08lx\n", (unsigned long)fj_total, (unsigned long)fj_xcrc); fj_ok(); }
  }
  else if (time_reached(fj_deadline)) {
    f_close(&fj_file);
    fj_mode = FJ_LINE;
    fj_err("upload timed out");
  }
}
#endif

// A download or a dump that the PC does not want any more, see FruitJamSend.h
static FjSend fj_send_check(uint32_t space) {
  return fj_watch.check(fj_link_drops(), fj_link_connected(), fj_link_peek(), space, to_ms_since_boot(get_absolute_time()));
}

// Back to the command line. What still waits to be sent is thrown away; a PC that is there gets
// a line for it, after an unknown part of the data
static void fj_send_end(FjSend why) {
  fj_mode = FJ_LINE;
  fj_link_clear();
#if FJ_WIFI
  if (FJ_FAR) {
    // A PC that does not read any more: the session is closed
    if (why == FJ_SEND_STUCK) { fj_remote_close(); return; }
    if (why == FJ_SEND_STOP) fj_remote_take();
  }
  else
#endif
  if (why == FJ_SEND_STOP) {
    uint8_t c;
    fj_usb_read(&c, 1);
  }
  if (why != FJ_SEND_GONE) { fj_puts("\n"); fj_err("transfer stopped"); }
}

static void fj_download_poll() {
  while (fj_left) {
    uint32_t space = fj_link_space();
    const FjSend st = fj_send_check(space);
    if (st == FJ_SEND_WAIT) return;
    if (st != FJ_SEND_GO) { f_close(&fj_file); fj_send_end(st); return; }
    UINT r;
    const uint32_t want = space < sizeof(fj_buf) ? space : sizeof(fj_buf);
    if (f_read(&fj_file, fj_buf, want < fj_left ? want : fj_left, &r) != FR_OK || !r) { fj_left = 0; break; }
    fj_xcrc = fj_crc(fj_xcrc, fj_buf, r);
#if FJ_WIFI
    // (sent from fj_buf by itself; there is room again when all of it is with the ESP)
    if (FJ_FAR) { fj_left -= r; fj_remote_send(fj_buf, r); return; }
#endif
    fj_out((const char*)fj_buf, r);
    fj_left -= r;
  }
#if FJ_WIFI
  if (FJ_FAR) {
    const FjSend st = fj_send_check(fj_link_space());
    if (st == FJ_SEND_WAIT) return;
    if (st != FJ_SEND_GO) { f_close(&fj_file); fj_send_end(st); return; }
  }
#endif
  f_close(&fj_file);
  fj_mode = FJ_LINE;
  fj_printf("\nCRC %08lx\n", (unsigned long)fj_xcrc);
  fj_ok();
}

static void fj_dump_poll() {
  if (!fj_dump_asked) {
    // With room or without: fj_out below waits for room
    const FjSend st = fj_send_check(1);
    if (st != FJ_SEND_GO) { fj_send_end(st); return; }
    const uint32_t n = fj_dump_lines - fj_dump_line < ZX_HSTX_DUMP_LINES ? fj_dump_lines - fj_dump_line : ZX_HSTX_DUMP_LINES;
    ZxHstxDumpRequest(fj_dump_line, n);
    fj_dump_asked = true;
    return;
  }
  if (!ZxHstxDumpReady()) {
    if (time_reached(fj_deadline)) { fj_mode = FJ_LINE; fj_puts("\n"); fj_err("dump timed out"); }
    return;
  }
  const uint32_t n = fj_dump_lines - fj_dump_line < ZX_HSTX_DUMP_LINES ? fj_dump_lines - fj_dump_line : ZX_HSTX_DUMP_LINES;
  for (uint32_t i = 0; i < n; ++i) {
    const uint8_t* l = (const uint8_t*)ZxHstxDumpLine(i);
    fj_xcrc = fj_crc(fj_xcrc, l, 720 * 2);
    if (!fj_out((const char*)l, 720 * 2)) { fj_send_end(fj_link_connected() ? FJ_SEND_STUCK : FJ_SEND_GONE); return; }
  }
  fj_dump_line += n;
  fj_dump_asked = false;
  fj_deadline = make_timeout_time_ms(5000);
  if (fj_dump_line >= fj_dump_lines) {
    fj_mode = FJ_LINE;
    fj_printf("\nCRC %08lx\n", (unsigned long)fj_xcrc);
    fj_ok();
  }
}

void fj_control_init(FruitJamControlContext* ctx) {
  fj_ctx = ctx;
  fj_crc_init();
}

#if FJ_WIFI
// The menu's item "Control over WiFi": the state, or the address and port; on and off for this run
void zx_menu_remote_text(char* out, uint32_t max) {
  char t[32];
  fj_remote_text(t, sizeof(t));
  snprintf(out, max, "%s%s", fj_remote_is_on() ? "On: " : "", t);
}
void zx_menu_net_text(char* out, uint32_t max) { fj_remote_net_text(out, max); }
void zx_menu_remote_next() { fj_remote_switch(!fj_remote_is_on(), 0); }
// Settings, Save
void zx_menu_remote_save() { if (fj_remote_unsaved()) fj_remote_save(); }

// A command line of one of the two links; a transfer or job it starts belongs to that link
static void fj_from(FjLink link, char* line) {
  fj_link = link;
  const FjMode before = fj_mode;
  fj_command(line);
  if (before == FJ_LINE && fj_mode != FJ_LINE) {
    fj_mode_link = link;
    fj_mode_session = fj_remote_session();
  }
}
#endif

bool fj_control_poll() {
#if FJ_WIFI
  // The transfer or job that runs belongs to the link it was started from
  const bool far = fj_mode != FJ_LINE && fj_mode_link != FJ_USB;
  fj_remote_busy(far, far && (fj_mode == FJ_UPLOAD || fj_mode == FJ_WEB), fj_mode != FJ_LINE || fj_net_busy());
  fj_net_poll();
  // (one that came while a command was worked on waits for the end of what that one started)
  if (fj_mode == FJ_LINE && fj_remote_web()) {
    fj_mode = FJ_WEB;
    fj_mode_link = FJ_REMOTE;
    fj_mode_session = fj_remote_session();
    fj_web_file = fj_web_rest = false;
    fj_buf_n = 0;
    fj_deadline = make_timeout_time_ms(5000);
    return true;
  }
  fj_link = fj_mode != FJ_LINE ? fj_mode_link : FJ_USB;
  if (far && (!fj_remote_connected() || fj_remote_session() != fj_mode_session)) fj_link = FJ_NOBODY;
  if (fj_mode == FJ_NET) {
    if (!fj_net_busy()) {
      fj_net_ended();
      fj_mode = FJ_LINE;
      fj_net_report();
    }
    // A job whose session is over, or whose PC asks to stop (it may not use "wifi abort")
    else if (fj_link == FJ_NOBODY) fj_net_abort();
    else if (fj_link == FJ_REMOTE && fj_remote_peek() == FJ_SEND_STOP_BYTE) { fj_remote_take(); fj_net_abort(); }
  }
#endif
#if FJ_HDMI_AUDIO
  fj_hdmi_trial_poll();
  fj_hdmi_save_poll();
#endif
  // Keys to let go of
  if (fj_tap_usage && time_reached(fj_tap_until)) {
    fj_input_sim_key(fj_tap_usage, false);
    fj_tap_usage = 0;
  }
  if (fj_zxtap && time_reached(fj_zxtap_until)) {
    fj_input_zx_key(fj_tap_line, fj_tap_mask, false);
    fj_zxtap = false;
  }
  switch (fj_mode) {
    case FJ_UPLOAD: fj_upload_poll(); return true;
    case FJ_DOWNLOAD: fj_download_poll(); return true;
    case FJ_DUMP: fj_dump_poll(); return true;
#if FJ_WIFI
    case FJ_WEB: fj_web_poll(); return true;
#endif
    default: break;
  }
#if FJ_WIFI
  fj_link = FJ_USB;
#endif
  uint8_t b[64];
  uint32_t n;
  while (FJ_READS_LINES(fj_mode) && (n = fj_usb_read(b, sizeof(b)))) {
    for (uint32_t i = 0; i < n; ++i) {
      const char ch = b[i];
      if (ch == '\r') continue;
      // A stop for a transfer that had ended by itself
      if (ch == FJ_SEND_STOP_BYTE) { fj_line_n = 0; continue; }
      if (ch == '\n') {
        fj_line[fj_line_n] = 0;
        fj_line_n = 0;
#if FJ_WIFI
        fj_from(FJ_USB, fj_line);
#else
        fj_command(fj_line);
#endif
        if (!FJ_READS_LINES(fj_mode)) {
          // Bytes after the command line belong to the upload
          if (fj_mode == FJ_UPLOAD && i + 1 < n) {
            const uint32_t m = n - i - 1 < fj_left ? n - i - 1 : fj_left;
            memcpy(fj_buf, b + i + 1, m);
            fj_xcrc = fj_crc(fj_xcrc, fj_buf, m);
            fj_buf_n = m;
            fj_left -= m;
          }
          break;
        }
      }
      else if (fj_line_n < sizeof(fj_line) - 1) {
        fj_line[fj_line_n++] = ch;
      }
    }
  }
#if FJ_WIFI
  if (FJ_READS_LINES(fj_mode)) {
    if (char* l = fj_remote_line()) {
      fj_from(FJ_REMOTE, l);
      fj_remote_line_done();
      fj_link = FJ_USB;
    }
  }
  if (fj_net_holds()) return true;
#endif
  return fj_mode != FJ_LINE;
}
