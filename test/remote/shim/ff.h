// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* ff.h for test/remote: the FatFs calls of the control port, on a folder of the PC (board.cpp). */
#pragma once
#include <stdint.h>
#include <stdio.h>
typedef unsigned int UINT;
typedef unsigned char BYTE;
typedef char TCHAR;
typedef uint32_t FSIZE_t;
typedef enum { FR_OK = 0, FR_DISK_ERR = 1, FR_NO_FILE = 4, FR_DENIED = 7, FR_EXIST = 8, FR_LOCKED = 16 } FRESULT;
typedef struct { FILE* f; FSIZE_t size; } FIL;
typedef struct { void* d; char path[300]; } DIR;
typedef struct { FSIZE_t fsize; BYTE fattrib; char fname[256]; } FILINFO;
#define FA_READ 0x01
#define FA_WRITE 0x02
#define FA_CREATE_NEW 0x04
#define FA_CREATE_ALWAYS 0x08
#define FA_OPEN_ALWAYS 0x10
#define FA_OPEN_APPEND 0x30
#define AM_DIR 0x10
#ifdef __cplusplus
extern "C" {
#endif
FRESULT f_open(FIL* fp, const TCHAR* path, BYTE mode);
FRESULT f_close(FIL* fp);
FRESULT f_read(FIL* fp, void* buff, UINT btr, UINT* br);
FRESULT f_write(FIL* fp, const void* buff, UINT btw, UINT* bw);
FRESULT f_lseek(FIL* fp, FSIZE_t ofs);
FRESULT f_truncate(FIL* fp);
FRESULT f_unlink(const TCHAR* path);
FRESULT f_rename(const TCHAR* a, const TCHAR* b);
FRESULT f_mkdir(const TCHAR* path);
FRESULT f_stat(const TCHAR* path, FILINFO* fi);
FRESULT f_opendir(DIR* d, const TCHAR* path);
FRESULT f_readdir(DIR* d, FILINFO* fi);
FRESULT f_closedir(DIR* d);
#ifdef __cplusplus
}
#endif
#define f_size(fp) ((fp)->size)
