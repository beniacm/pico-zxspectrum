// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors

/* FruitJamFsGuard.c: the card is shared with other files (the user's card has folders of other
   machines in its root). In the Next image every write to the card goes through here (the link
   wraps f_open, f_unlink, f_rename and f_mkdir, see CMakeLists.txt):

   - writing, creating, deleting and renaming are only done inside /zxspectrum, and never with ".."
     in the path (FatFs is built with relative paths): anything else gets FR_DENIED, whoever asks
     (the menu's file lists, the esxDOS calls of a game, the control port);
   - the lists of the menu keep the entries of a folder in a file .dcache and trust it until "5"
     (refresh) is pressed: when a .dcache is opened to be read and the number of entries in it is
     not the number of entries in the folder (files copied there from a PC), it is deleted, so the
     list is made again;
   - while a list makes its .dcache again (a big folder takes a few seconds), the watchdog is fed
     for a bounded time, and a folder too big for the heap is listed unsorted (see below). */

#include <string.h>
#include <strings.h>
#include "ff.h"

FRESULT __real_f_open(FIL* fp, const TCHAR* path, BYTE mode);
FRESULT __real_f_unlink(const TCHAR* path);
FRESULT __real_f_rename(const TCHAR* path_old, const TCHAR* path_new);
FRESULT __real_f_mkdir(const TCHAR* path);

// True for a path in /zxspectrum (folder = true: /zxspectrum itself too)
static int fj_fs_inside(const TCHAR* path, int folder) {
  if (!path || strstr(path, "..")) return 0;
  const char* p = path;
  if (p[0] >= '0' && p[0] <= '9' && p[1] == ':') p += 2;   // a drive number
  while (*p == '/') ++p;
  if (strncasecmp(p, "zxspectrum", 10) != 0) return 0;
  if (p[10] == 0) return folder;
  return p[10] == '/' && p[11] != 0;
}

// (Static, not on the stack: the lists open their .dcache deep in the stack of core 0; only core 0
// uses the card)
static DIR fj_fs_dir;
static FILINFO fj_fs_info;
static char fj_fs_folder[160];

// The number of entries in a folder that the lists show (not those that start with '.')
static int32_t __attribute__((noinline)) fj_fs_count(const char* folder) {
  DIR* const d = &fj_fs_dir;
  FILINFO* const f = &fj_fs_info;
  if (f_opendir(d, folder) != FR_OK) return -1;
  int32_t n = 0;
  while (f_readdir(d, f) == FR_OK && f->fname[0]) {
    if (f->fname[0] != '.') ++n;
  }
  f_closedir(d);
  return n;
}

// A .dcache whose size is not the entries of its folder is deleted (it is made again)
static void __attribute__((noinline)) fj_fs_dcache_check(const TCHAR* path) {
  const size_t l = strlen(path);
  if (l < 8 || strcmp(path + l - 8, "/.dcache") != 0 || l - 8 >= sizeof(fj_fs_folder)) return;
  if (!fj_fs_inside(path, 0)) return;
  char* const folder = fj_fs_folder;
  memcpy(folder, path, l - 8);
  folder[l - 8] = 0;
  if (f_stat(path, &fj_fs_info) != FR_OK) return;
  const uint32_t size = (uint32_t)fj_fs_info.fsize;
  const int32_t n = fj_fs_count(folder);
  if (n < 0) return;
  if (size != (uint32_t)n * (uint32_t)sizeof(FILINFO)) __real_f_unlink(path);
}

// wifi.cfg holds the WiFi password: only the code that reads or writes it for its use opens it
// (it says so with fj_private_ok), not a program's esxDOS calls nor a list of the menu
#if FJ_WIFI
#include "FruitJamRemote.h"
static int fj_fs_private(const TCHAR* path) { return path && fj_private_ok <= 0 && fj_private_file(path); }
#else
#define fj_fs_private(path) 0
#endif

FRESULT __wrap_f_open(FIL* fp, const TCHAR* path, BYTE mode) {
  if (fj_fs_private(path)) return FR_DENIED;
  if ((mode & (FA_WRITE | FA_CREATE_NEW | FA_CREATE_ALWAYS | FA_OPEN_ALWAYS | FA_OPEN_APPEND)) && !fj_fs_inside(path, 0)) {
    return FR_DENIED;
  }
  if (!(mode & FA_WRITE) && path) fj_fs_dcache_check(path);
  return __real_f_open(fp, path, mode);
}

FRESULT __wrap_f_unlink(const TCHAR* path) {
  if (!fj_fs_inside(path, 0) || fj_fs_private(path)) return FR_DENIED;
  return __real_f_unlink(path);
}

FRESULT __wrap_f_rename(const TCHAR* path_old, const TCHAR* path_new) {
  if (!fj_fs_inside(path_old, 0) || !fj_fs_inside(path_new, 0)) return FR_DENIED;
  if (fj_fs_private(path_old) || fj_fs_private(path_new)) return FR_DENIED;
  return __real_f_rename(path_old, path_new);
}

FRESULT __wrap_f_mkdir(const TCHAR* path) {
  if (!fj_fs_inside(path, 1)) return FR_DENIED;
  return __real_f_mkdir(path);
}

/* The lists of the menu make their .dcache again (FatFsDirCache::reload in pico-emu-utils, which
   calls these in the Next image only): the folder is read, then sorted on the card. A folder of a
   few hundred entries takes a few seconds, all in the main loop, so each entry read tells the
   watchdog and the hang note that the work goes on, but only for FJ_DCACHE_FEED_MS from the
   start: a list that never ends still gets the board restarted. The sort keeps an index of 2
   bytes for each entry and two entries (576 bytes) in the heap: when that does not fit with room
   to spare, the folder is not sorted and the list is kept in the order of the card. */

#include "hardware/watchdog.h"
#include "pico/time.h"
#include <malloc.h>
#include <unistd.h>
#include <stdbool.h>
#include <stdint.h>

#define FJ_DCACHE_FEED_MS 60000u
#define FJ_DCACHE_SPARE 3072u     // heap left over for the rest of the board after the index

void fj_main_progress(void);      // main.cpp: counts as a turn of the main loop for the hang note

static uint32_t fj_dc_start_us, fj_dc_steps, fj_dc_entries, fj_dc_ms, fj_dc_limit;
static bool fj_dc_big, fj_dc_ok, fj_dc_fed_out;
static uint32_t fj_dc_runs;

void fj_dcache_begin(void) {
  fj_dc_start_us = time_us_32();
  fj_dc_steps = 0;
  fj_dc_entries = 0;
  fj_dc_big = false;
  fj_dc_fed_out = false;
  ++fj_dc_runs;
}

void fj_dcache_step(void) {
  ++fj_dc_steps;
  if ((uint32_t)(time_us_32() - fj_dc_start_us) < FJ_DCACHE_FEED_MS * 1000u) {
    watchdog_update();
    fj_main_progress();
  }
  else {
    fj_dc_fed_out = true;
  }
}

static uint32_t fj_dc_free(void) {
  extern char __StackLimit;
  const struct mallinfo m = mallinfo();
  return (uint32_t)(&__StackLimit - (char*)sbrk(0)) + (uint32_t)m.fordblks;
}

#if ZX_SPECTRUM_NEXT
// In one piece, and FJ_DCACHE_SPARE after it: tried, with the malloc that says no (the one of the SDK stops the firmware)
extern void* __real_malloc(size_t);
extern void __real_free(void*);
bool pulse_proc_room(uint32_t bytes) {
  void* const a = __real_malloc(bytes);
  void* const b = a ? __real_malloc(FJ_DCACHE_SPARE) : 0;
  __real_free(b);
  __real_free(a);
  return b != 0;
}
// (a tape of the most blocks is read three times at most, so this ends)
void pulse_proc_busy(void) {
  watchdog_update();
  fj_main_progress();
}
// More files than this are not sorted: 2,000 take 23,000 to 39,000 reads of the card (test/menu/sortreads.py), up to 35 s at the 0.9 ms a read of the
// board; 3,000 in reverse order take 63,000, and after FJ_DCACHE_FEED_MS the watchdog starts the board again
#define FJ_DCACHE_SORTED 2000u
#endif

bool fj_dcache_room(uint32_t entries) {
  fj_dc_entries = entries;
  // the index (2 bytes an entry), the stack of spans, the two entries the sort holds
  const uint32_t need = entries * 2u + 128u + 2u * (uint32_t)sizeof(FILINFO) + FJ_DCACHE_SPARE;
  fj_dc_big = (fj_dc_limit && entries > fj_dc_limit) || fj_dc_free() < need;
#if ZX_SPECTRUM_NEXT
  if (!fj_dc_big) fj_dc_big = entries > FJ_DCACHE_SORTED || !pulse_proc_room(entries * 2u);
#endif
  return !fj_dc_big;
}

bool fj_dcache_too_big(void) {
  return fj_dc_big;
}

void fj_dcache_end(bool ok) {
  fj_dc_ok = ok;
  fj_dc_ms = (time_us_32() - fj_dc_start_us) / 1000u;
}

// For the control port: "dcache" (the last list made) and "dcache limit <n>" (tests: folders of
// more than n entries are not sorted; 0: by the heap)
void fj_dcache_set_limit(uint32_t n) { fj_dc_limit = n; }
void fj_dcache_stats(uint32_t* v) {
  v[0] = fj_dc_runs; v[1] = fj_dc_entries; v[2] = fj_dc_steps; v[3] = fj_dc_ms;
  v[4] = fj_dc_ok; v[5] = fj_dc_big; v[6] = fj_dc_fed_out; v[7] = fj_dc_limit; v[8] = fj_dc_free();
}
