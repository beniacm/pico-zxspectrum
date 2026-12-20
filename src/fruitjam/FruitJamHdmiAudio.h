// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// Sound in the HDMI signal of the Fruit Jam (HSTX, 720x576 at 50 Hz, 864 x 625 at 27 MHz): the
// block of HSTX words for the blanking of one line, with a data island of one packet, and the
// packets (audio samples at 48,000 Hz, clock regeneration, the AVI and Audio InfoFrames).
// See NOTES-hdmi-audio.md (core-ws) for the design, the DMA list and the bring-up.
//
// The packet coding (BCH parity, TERC4, the sample packets with the IEC 60958 bits, the clock
// regeneration, the InfoFrames) follows the HDMI audio written for the Neo6502 firmware by the
// same author (hires-lab/audio, hda.c), made again here for the HSTX: one word for each pixel
// with the three lanes in it, and 48 kHz at 27 MHz.
//
// The words of a block (one HSTX word for each pixel, lane 0 in bits 0-9, lane 1 in 10-19, lane 2
// in 20-29; HSTX_CMD_RAW and RAW_REPEAT commands, the expander as FruitJamHstx.c sets it):
//   pixels 0-7     control (hsync idle; 16 pixels of control before the island, as on the Neo)
//   pixels 8-15    the preamble of the data island (the hsync pulse starts at pixel 12)
//   pixels 16-51   the island: guard band (2), packet (32), guard band (2); inside the hsync pulse
//   pixels 52-75   control, hsync pulse
//   pixels 76-133  control (hsync idle)
//   an active line: pixels 134-141 the video preamble, 142-143 the video guard band, then the
//   command for the 720 pixels (TMDS): the next DMA entry gives the pixels
//   a blank line: control to its end (pixels 76-863)

#ifndef FRUITJAM_HDMI_AUDIO_H
#define FRUITJAM_HDMI_AUDIO_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// The code of each line can go to RAM (the line interrupt); the tables stay in flash
#ifndef FJ_HDMI_AUDIO_RAM
#if defined(PICO_BUILD) || defined(PICO_ON_DEVICE)
#define FJ_HDMI_AUDIO_RAM __attribute__((section(".time_critical.fj_hdmi_audio")))
#else
#define FJ_HDMI_AUDIO_RAM
#endif
#endif

// Where the samples come from (fj_hdmi_audio_t.source)
#define FJ_HDMI_FROM_RING 0
#define FJ_HDMI_SILENCE   1
#define FJ_HDMI_TONE      2     // 1 kHz on both channels, a quarter of full scale (bring-up)
#define FJ_HDMI_AVI_ONLY  3     // bring-up: the AVI InfoFrame every 125 lines, null packets on the others

// The kinds of line
#define FJ_HDMI_LINE_ACTIVE 0   // a line with pixels: the block ends with the TMDS command
#define FJ_HDMI_LINE_BLANK  1   // a line of the vertical blank
#define FJ_HDMI_LINE_VSYNC  2   // a line of the vsync pulse

// Words of a block: 53 for an active line, 47 for a blank one
#define FJ_HDMI_BLOCK_WORDS 53
#define FJ_HDMI_ACTIVE_WORDS 53
#define FJ_HDMI_BLANK_WORDS 47

// The cycle of the packets: 125 lines (4 ms) carry 192 samples (48,000 a second at 31,250 lines a
// second), 4 clock regeneration packets (1,000 a second) and one InfoFrame (AVI and Audio in turn)
#define FJ_HDMI_CYCLE 125
#define FJ_HDMI_SAMPLES 192
#define FJ_HDMI_N 6144u         // 128 x 48,000 = 27,000,000 x N / CTS
#define FJ_HDMI_CTS 27000u

typedef struct {
  // The samples: a ring of words, left in the high half, right in the low half (as the ring of
  // FruitJamAudio.cpp), its size in words (a power of two), and where the next one is read
  const uint32_t *ring;
  uint32_t mask;
  uint32_t rd;
  // The state of the packets
  uint16_t cycle;         // the line in the cycle of FJ_HDMI_CYCLE
  uint16_t owed;          // samples due, in 1/FJ_HDMI_CYCLE of a sample
  uint8_t frame;          // the IEC 60958 frame of the next sample, 0 to 191
  uint8_t info;           // the InfoFrame sent last (0 Audio, 1 AVI)
  uint8_t source;         // FJ_HDMI_FROM_RING, _SILENCE (zeros, the packets go on), _TONE or _AVI_ONLY
  uint8_t tone;           // the place in the period of the tone
  uint32_t resets;        // times fj_hdmi_audio_follow set the reader again
  // Ready packets: header with its parity, subpackets 0 and 1 (low word, high word with parity)
  uint32_t fixed[3][5];   // clock regeneration, Audio InfoFrame, AVI InfoFrame
  // The gain of the samples (65536 = as they are) and its step a sample (fj_hdmi_audio_fade)
  int32_t gain;
  int32_t fade;
  uint8_t toneKhz;        // The tone's frequency in kHz (FJ_HDMI_TONE: 0 or 1 is 1 kHz; 1 to 23)
} fj_hdmi_audio_t;

typedef struct {
  uint8_t vic;            // the AVI InfoFrame's video code: 17 (720x576p50 4:3, the default) or 18 (16:9)
  uint8_t quant;          // RGB range: 0 the default of the format (limited for VIC 17), 1 limited, 2 full (the default: the picture is 0-255)
  uint8_t underscan;      // 1: ask the sink not to overscan (the default)
} fj_hdmi_audio_config_t;

// Once (flash): the ready packets. config 0: VIC 17, full range, underscan
void fj_hdmi_audio_init(fj_hdmi_audio_t *s, const fj_hdmi_audio_config_t *config, const uint32_t *ring, uint32_t ringWords);

// For each line on the screen, in time for it (RAM): writes its block, gives its words
uint32_t fj_hdmi_audio_line(fj_hdmi_audio_t *s, uint32_t *block, uint32_t kind);

// The same with a null packet and no sample taken (the steps of the bring-up, a block made ahead)
uint32_t fj_hdmi_audio_null(fj_hdmi_audio_t *s, uint32_t *block, uint32_t kind);

// Once a frame: the reader against where the I2S DMA reads (dma: the index of the word it reads
// now). The reader keeps ahead of it by lead words (filled samples that the codec has not had
// yet); if it is outside min to max ahead, it is set to lead again (counted in resets)
// A fade of the samples over about 10 ms (480 samples): in (from silence to the sound; for a
// start, so the sink does not get a step) or out (to silence; before the sound is turned off, so
// the sink is not left holding the last sample). The gain is 65536 after init.
void fj_hdmi_audio_fade(fj_hdmi_audio_t *s, int in);
// The gain now, 0 to 65536 (0 after a fade out is done)
static inline int32_t fj_hdmi_audio_gain(const fj_hdmi_audio_t *s) { return s->gain; }

void fj_hdmi_audio_follow(fj_hdmi_audio_t *s, uint32_t dma, uint32_t lead, uint32_t min, uint32_t max);

#ifdef __cplusplus
}
#endif
#endif
