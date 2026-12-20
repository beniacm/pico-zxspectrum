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
     list is made again. */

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

FRESULT __wrap_f_open(FIL* fp, const TCHAR* path, BYTE mode) {
  if ((mode & (FA_WRITE | FA_CREATE_NEW | FA_CREATE_ALWAYS | FA_OPEN_ALWAYS | FA_OPEN_APPEND)) && !fj_fs_inside(path, 0)) {
    return FR_DENIED;
  }
  if (!(mode & FA_WRITE) && path) fj_fs_dcache_check(path);
  return __real_f_open(fp, path, mode);
}

FRESULT __wrap_f_unlink(const TCHAR* path) {
  if (!fj_fs_inside(path, 0)) return FR_DENIED;
  return __real_f_unlink(path);
}

FRESULT __wrap_f_rename(const TCHAR* path_old, const TCHAR* path_new) {
  if (!fj_fs_inside(path_old, 0) || !fj_fs_inside(path_new, 0)) return FR_DENIED;
  return __real_f_rename(path_old, path_new);
}

FRESULT __wrap_f_mkdir(const TCHAR* path) {
  if (!fj_fs_inside(path, 1)) return FR_DENIED;
  return __real_f_mkdir(path);
}
