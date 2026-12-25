// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// The saved choice of the boot chooser: records of 16 bytes, one after the other in two flash
// sectors. The valid record with the highest number counts. A sector is erased only when the
// other one is full and holds the newest record, so a power cut at any moment leaves the old or
// the new choice. No access to the hardware here: test/chooser/cfgtest.c tests it on the PC.
#ifndef FRUITJAM_BOOTCFG_H
#define FRUITJAM_BOOTCFG_H

#include <stdint.h>
#include <string.h>

#define FJ_CFG_SECTOR 4096u
#define FJ_CFG_RECS (FJ_CFG_SECTOR / 16)
#define FJ_CFG_MAGIC 0x43424a46u

typedef struct { uint32_t magic, seq, value, check; } FjCfgRec;

static inline uint32_t fj_cfg_check(const FjCfgRec* r) {
  return (r->magic ^ (r->seq * 0x9e3779b1u) ^ (r->value * 0x85ebca6bu)) + 0x5bd1e995u;
}

// The newest valid record (its index in both sectors), or -1
static inline int fj_cfg_find(const FjCfgRec* r) {
  int best = -1;
  for (int i = 0; i < (int)(2 * FJ_CFG_RECS); ++i) {
    if (r[i].magic == FJ_CFG_MAGIC && r[i].check == fj_cfg_check(&r[i]) &&
        (best < 0 || (int32_t)(r[i].seq - r[best].seq) > 0)) best = i;
  }
  return best;
}

static inline int fj_cfg_blank(const FjCfgRec* r) {
  return (r->magic & r->seq & r->value & r->check) == 0xffffffffu;
}

// Adds a record. erase(sector 0 or 1) and program(offset, 256 bytes) are given by the caller
static inline void fj_cfg_write(const FjCfgRec* r, uint32_t value, void (*erase)(uint32_t),
                                void (*program)(uint32_t, const uint8_t*)) {
  const int last = fj_cfg_find(r);
  if (last >= 0 && r[last].value == value) return;
  int at = -1;
  if (last >= 0) {
    // After the last used place of the sector (a torn record is never written again)
    const int first = last / (int)FJ_CFG_RECS * (int)FJ_CFG_RECS;
    int i = first + (int)FJ_CFG_RECS;
    while (i > first && fj_cfg_blank(&r[i - 1])) --i;
    if (i < first + (int)FJ_CFG_RECS) at = i;
  }
  FjCfgRec n = { FJ_CFG_MAGIC, last >= 0 ? r[last].seq + 1 : 1, value, 0 };
  n.check = fj_cfg_check(&n);
  if (at < 0) {
    const uint32_t s = last >= 0 && last < (int)FJ_CFG_RECS ? 1 : 0;
    erase(s);
    at = (int)(s * FJ_CFG_RECS);
  }
  uint8_t page[256];
  memset(page, 0xff, sizeof page);
  memcpy(page + (at % 16) * 16, &n, 16);
  program((uint32_t)(at / 16) * 256, page);
}

#endif
