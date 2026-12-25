// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// Test of the saved choice (FruitJamBootCfg.h) on a simulated flash, with a power cut in the middle
// of any erase or program: gcc -O2 -Wall -I ../../src/fruitjam/chooser cfgtest.c
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include "FruitJamBootCfg.h"

static uint32_t flash32[2 * FJ_CFG_SECTOR / 4];
static uint8_t* const flash = (uint8_t*)flash32;
static jmp_buf cut;
static int cutIn = -1;      // The operation that is cut, counted down
static uint32_t erases, programs;

static void erase(uint32_t s) {
  ++erases;
  uint8_t* p = flash + s * FJ_CFG_SECTOR;
  if (cutIn-- == 0) {
    for (uint32_t i = 0; i < FJ_CFG_SECTOR; ++i) p[i] |= rand();
    longjmp(cut, 1);
  }
  memset(p, 0xff, FJ_CFG_SECTOR);
}

static void program(uint32_t o, const uint8_t* d) {
  ++programs;
  if (cutIn-- == 0) {
    const int n = rand() % 257;
    for (int i = 0; i < 256; ++i) flash[o + i] &= i < n ? d[i] : d[i] | (rand() & rand());
    longjmp(cut, 1);
  }
  for (int i = 0; i < 256; ++i) flash[o + i] &= d[i];
}

int main(void) {
  const FjCfgRec* r = (const FjCfgRec*)flash;
  int bad = 0;
  for (int run = 0; run < 200; ++run) {
    srand(run);
    if (run & 1) memset(flash, 0xff, 2 * FJ_CFG_SECTOR);
    else for (uint32_t i = 0; i < 2 * FJ_CFG_SECTOR; ++i) flash[i] = rand();
    int now = -1;
    for (int k = 0; k < 3000; ++k) {
      const uint32_t v = rand() % 4;
      cutIn = rand() % 4 ? -1 : rand() % 2;
      if (!setjmp(cut)) {
        fj_cfg_write(r, v, erase, program);
        now = (int)v;
      }
      const int f = fj_cfg_find(r);
      const int got = f < 0 ? -1 : (int)r[f].value;
      if (got == (int)v) now = got;          // Cut, but the new record is whole
      if (got != now) { ++bad; now = got; }
    }
  }
  printf("cfgtest: 600000 writes, %u erases, %u programs, %d wrong\n", erases, programs, bad);
  return bad != 0;
}
