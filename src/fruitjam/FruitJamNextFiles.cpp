// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// The files of the esxDOS calls on the SD card, see FruitJamNextFiles.h

#include "FruitJamNextFiles.h"
#include "ff.h"
#include <string.h>

#define FJ_ROOT "/zxspectrum"

static char fj_nex_path[256];      // The .nex loaded last
static char fj_nex_dir[256] = FJ_ROOT "/nex";

void fj_next_files_nex(const char* path) {
  strncpy(fj_nex_path, path, sizeof(fj_nex_path) - 1);
  fj_nex_path[sizeof(fj_nex_path) - 1] = 0;
  strcpy(fj_nex_dir, fj_nex_path);
  char* s = strrchr(fj_nex_dir, '/');
  if (s && s != fj_nex_dir) *s = 0;
  else strcpy(fj_nex_dir, FJ_ROOT);
}

class FruitJamNextFiles : public ZxNextFiles {
  FIL _fil[FJ_NEXT_FILES];
  bool _open[FJ_NEXT_FILES];

  static int32_t error(FRESULT r) {
    switch (r) {
      case FR_NO_FILE: case FR_NO_PATH: case FR_INVALID_NAME: return -ZX_NEXT_FILE_ENOENT;
      default: return -ZX_NEXT_FILE_EIO;
    }
  }

  // The name of the program as a path on the card, under /zxspectrum (see FruitJamNextFiles.h)
  static bool path(const char* name, char* out, uint32_t size) {
    if (name[0] && name[1] == ':') name += 2;
    char n[256];
    uint32_t k = 0;
    for (; name[k] && k < sizeof(n) - 1; ++k) n[k] = name[k] == '\\' ? '/' : name[k];
    n[k] = 0;
    if (!n[0]) return false;
    // No way up out of /zxspectrum
    if (strstr(n, "..")) return false;
    const char* base = n[0] == '/' ? FJ_ROOT : fj_nex_dir;
    const uint32_t need = strlen(base) + 1 + strlen(n) + 1;
    if (need > size) return false;
    strcpy(out, base);
    if (n[0] != '/') strcat(out, "/");
    strcat(out, n);
    return true;
  }

  int32_t freeHandle() {
    for (uint32_t i = 0; i < FJ_NEXT_FILES; ++i) if (!_open[i]) return i;
    return -1;
  }

  bool valid(uint8_t h) { return h < FJ_NEXT_FILES && _open[h]; }

public:
  FruitJamNextFiles() { for (uint32_t i = 0; i < FJ_NEXT_FILES; ++i) _open[i] = false; }

  // Before a new program: the files of the last one are closed
  void closeAll() { for (uint32_t i = 0; i < FJ_NEXT_FILES; ++i) close(i); }

  virtual int32_t nexHandle(uint32_t position) {
    closeAll();
    if (!fj_nex_path[0]) return -1;
    const int32_t h = freeHandle();
    if (h < 0) return -1;
    if (f_open(&_fil[h], fj_nex_path, FA_READ) != FR_OK) return -1;
    if (f_lseek(&_fil[h], position) != FR_OK) { f_close(&_fil[h]); return -1; }
    _open[h] = true;
    return h;
  }

  virtual int32_t open(const char* name, uint8_t mode) {
    char p[300];
    if (!path(name, p, sizeof(p))) return -ZX_NEXT_FILE_ENOENT;
    const int32_t h = freeHandle();
    if (h < 0) return -ZX_NEXT_FILE_EIO;
    BYTE m = 0;
    if (mode & 0x01) m |= FA_READ;
    if (mode & 0x02) m |= FA_WRITE;
    if ((mode & 0x0C) == 0x0C) m |= FA_CREATE_ALWAYS;
    else if (mode & 0x08) m |= FA_OPEN_ALWAYS;
    else if (mode & 0x04) m |= FA_CREATE_NEW;
    if (!m) m = FA_READ;
    const FRESULT r = f_open(&_fil[h], p, m);
    if (r != FR_OK) return error(r);
    _open[h] = true;
    return h;
  }

  virtual int32_t read(uint8_t handle, uint8_t* buf, uint32_t n) {
    if (!valid(handle)) return -ZX_NEXT_FILE_EBADF;
    UINT k = 0;
    const FRESULT r = f_read(&_fil[handle], buf, n, &k);
    return r == FR_OK ? (int32_t)k : error(r);
  }

  virtual int32_t write(uint8_t handle, const uint8_t* buf, uint32_t n) {
    if (!valid(handle)) return -ZX_NEXT_FILE_EBADF;
    UINT k = 0;
    const FRESULT r = f_write(&_fil[handle], buf, n, &k);
    return r == FR_OK ? (int32_t)k : error(r);
  }

  virtual int32_t seek(uint8_t handle, uint32_t offset, uint8_t whence) {
    if (!valid(handle)) return -ZX_NEXT_FILE_EBADF;
    FIL& f = _fil[handle];
    FSIZE_t p = f_tell(&f);
    if (whence == 0) p = offset;
    else if (whence == 1) p += offset;
    else p = offset > p ? 0 : p - offset;
    const FRESULT r = f_lseek(&f, p);
    return r == FR_OK ? (int32_t)f_tell(&f) : error(r);
  }

  virtual int32_t position(uint8_t handle) {
    if (!valid(handle)) return -ZX_NEXT_FILE_EBADF;
    return (int32_t)f_tell(&_fil[handle]);
  }

  virtual int32_t close(uint8_t handle) {
    if (!valid(handle)) return -ZX_NEXT_FILE_EBADF;
    _open[handle] = false;
    return f_close(&_fil[handle]) == FR_OK ? 0 : -ZX_NEXT_FILE_EIO;
  }
};

static FruitJamNextFiles fj_files;

// The hook of ZxSpectrumMenu::loadFile
void zx_next_nex_path(const char* path) { fj_next_files_nex(path); }

ZxNextFiles* fj_next_files() { return &fj_files; }
