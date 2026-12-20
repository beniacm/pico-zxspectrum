// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// Host test of FruitJamHdmiAudio.c: makes the blocks of FRAMES frames of 625 lines (the lines as
// the DMA list sends them: 5 of vsync, 39 blank, 576 active, 5 blank) from a ring of samples
// that an I2S DMA model reads at exactly 48,000 a second (1.536 a line), and writes them to a
// file for check.py, which decodes them. Also checks the parity table against the shift register.
// hdmitest OUT [FRAMES] [null|avi|mute|tone]: null islands only, the AVI InfoFrame and nulls, the samples
// muted (zeros), or the 1 kHz tone
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "FruitJamHdmiAudio.h"

#define RING 2048
static uint32_t ring[RING];

int main(int argc, char **argv) {
  if (argc < 2) return 2;
  const unsigned frames = argc > 2 ? atoi(argv[2]) : 4;
  FILE *f = fopen(argv[1], "wb");
  uint32_t x = 12345;
  for (unsigned i = 0; i < RING; ++i) { x = x * 1103515245u + 12345u; ring[i] = x ^ (x >> 15) * 7u; }
  static fj_hdmi_audio_t s;
  fj_hdmi_audio_init(&s, 0, ring, RING);
  const char *mode = argc > 3 ? argv[3] : "";
  s.source = !strcmp(mode, "mute") ? FJ_HDMI_SILENCE : !strcmp(mode, "tone") ? FJ_HDMI_TONE : !strcmp(mode, "avi") ? FJ_HDMI_AVI_ONLY : FJ_HDMI_FROM_RING;
  // The I2S DMA model: word floor(line * 192 / 125); the reader 128 ahead
  s.rd = 128;
  fwrite(&s.rd, 4, 1, f);
  fwrite(ring, 4, RING, f);
  uint32_t block[FJ_HDMI_BLOCK_WORDS];
  uint64_t line = 0;
  for (unsigned fr = 0; fr < frames; ++fr) {
    for (unsigned v = 0; v < 625; ++v, ++line) {
      const uint32_t kind = v < 5 ? FJ_HDMI_LINE_VSYNC : v >= 44 && v < 620 ? FJ_HDMI_LINE_ACTIVE : FJ_HDMI_LINE_BLANK;
      const uint32_t n = !strcmp(mode, "null") ? fj_hdmi_audio_null(&s, block, kind) : fj_hdmi_audio_line(&s, block, kind);
      fwrite(&kind, 4, 1, f); fwrite(&n, 4, 1, f); fwrite(block, 4, n, f);
    }
    if (strcmp(mode, "null") && strcmp(mode, "avi")) fj_hdmi_audio_follow(&s, (uint32_t)(line * 192 / 125) & (RING - 1), 128, 64, 256);
  }
  fclose(f);
  printf("lines %llu, resets %u, rd %u, dma %u\n", (unsigned long long)line, s.resets, s.rd, (uint32_t)(line * 192 / 125));
  return s.resets != 0;
}
