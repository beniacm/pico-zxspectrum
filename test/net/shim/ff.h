// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* ff.h for test_jobs.c: the few FatFs calls FruitJamNet.c makes, on one file in the RAM. */
#pragma once
#include <stdint.h>
typedef unsigned int UINT;
typedef unsigned char BYTE;
typedef uint32_t FSIZE_t;
typedef enum { FR_OK = 0, FR_DISK_ERR = 1, FR_NO_FILE = 4, FR_EXIST = 8, FR_LOCKED = 16 } FRESULT;
typedef struct { int open; FSIZE_t pos; } FIL;
#define FA_READ 0x01
#define FA_WRITE 0x02
#define FA_CREATE_NEW 0x04
#define FA_CREATE_ALWAYS 0x08
#ifdef __cplusplus
extern "C" {
#endif
FRESULT f_open(FIL* fp, const char* path, BYTE mode);
FRESULT f_close(FIL* fp);
FRESULT f_read(FIL* fp, void* buff, UINT btr, UINT* br);
FRESULT f_write(FIL* fp, const void* buff, UINT btw, UINT* bw);
FRESULT f_lseek(FIL* fp, FSIZE_t ofs);
FRESULT f_truncate(FIL* fp);
FRESULT f_unlink(const char* path);
FRESULT f_mkdir(const char* path);
#ifdef __cplusplus
}
#endif
