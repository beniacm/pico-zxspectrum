// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

// DVI out of the HSTX of the RP2350, as on the Adafruit Fruit Jam (GPIO 12 to 19).
//
// The picture is 720 pixels across, 16 bit pixels RGB565 (red in bits 15 to 11); the 3 bits of
// each colour of the ZX Spectrum Next fit without loss. There is no frame buffer: the DMA reads
// each line from where the renderer has put it (its queue of finished lines), and every line is
// sent twice (two lines on the screen). The lines are counted in these pairs: 288 of them at
// 720x576, 240 at 720x480.
//
// A line is one of three kinds (hstx_line_set):
//   HSTX_LINE_NARROW  360 pixels, each sent twice: the DMA reads halfwords, the bus repeats each
//                     in both halves of the word and the HSTX sends the two halves
//   HSTX_LINE_WIDE    720 pixels: the DMA reads words, two different pixels in each
//   HSTX_LINE_SOLID   one pixel for the whole line: the DMA reads the same halfword 360 times
//
// The DMA list runs by itself, frame after frame, so the syncs never wait for the CPU. Each line
// on the screen has two entries: its syncs (the same for all lines) and its pixels. The interrupt
// of the DMA runs on the core that called hstx_init(): it counts the lines and calls the fill
// function of the renderer for each line, a line before it is sent; the fill function gives the
// pixels with hstx_line_set (or hstx_line_repeat), which only writes the two pixel entries of the
// list.

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HSTX_PIXELS 720       // Pixels across
#define HSTX_LINES_MAX 288    // The most lines (pairs of lines on the screen)
#define HSTX_FILL_AHEAD 1     // A line is filled when the line this many above it starts to go out

#define HSTX_LINE_NARROW 0
#define HSTX_LINE_WIDE 1
#define HSTX_LINE_SOLID 2

typedef enum {
  HSTX_MODE_720x576x50 = 0,   // CEA-861 mode 17: 27 MHz, 864 x 625, 50.000 Hz
  HSTX_MODE_720x480x60 = 1    // CEA-861 mode 2: 27 MHz, 858 x 525, 59.94 Hz
} hstx_mode_t;

typedef struct {
  uint32_t frames;         // Frames sent since the start
  uint32_t lateLines;      // Lines whose buffer was filled too late (an interrupt held up)
  uint32_t lineCycles;     // System clock cycles for a line (two lines on the screen)
  uint32_t skippedLines;   // Not used (0)
  uint32_t badFrames;      // Frames whose time was not the nominal one of the mode (to 2 us)
  uint32_t frameUs;        // The time of the last frame in us
  uint32_t restarts;       // Times the output was started again after it ran out of data
  uint32_t lateFrames;     // Frame interrupts that came late (the picture was in time)
} hstx_stats_t;

// Set up the HSTX, its pins and two DMA channels. The system clock must be 270 MHz.
// The interrupt will run on the core that calls this.
bool hstx_init();

// Start a mode (the output stops for a moment). The first frame starts with the blanking.
void hstx_start(hstx_mode_t mode);

hstx_mode_t hstx_mode();

// The number of lines of a frame in the mode
uint32_t hstx_lines();

// The renderer gives a function that gives the pixels of a line: it is called in the interrupt of
// the DMA, for the lines in order, one line before each is sent. n counts the lines over all
// frames since the start (n % hstx_lines() is the line in the frame). It calls hstx_line_set or
// hstx_line_repeat for line n. The pixels must stay where they are until the line has been sent
// (hstx_sent_lines() has gone past n).
typedef void (*hstx_fill_t)(uint32_t n);
void hstx_set_fill(hstx_fill_t fill);
// Line n: kind HSTX_LINE_NARROW, _WIDE or _SOLID, px aligned to 4 bytes for _WIDE
void hstx_line_set(uint32_t n, const uint16_t *px, uint32_t kind);
// Line n as line n - 1
void hstx_line_repeat(uint32_t n);
uint32_t hstx_fill_next();               // The next line that will be filled
uint32_t hstx_sent_lines();              // The lines that have gone out (counted as n)
// True while line n (not filled yet) is filled only in this many line times or later. For the lines of the next
// frame the blanking counts too, in which hstx_fill_next() stands still (only in the Next image)
bool hstx_line_far(uint32_t n, uint32_t lines);
// True when the output ran dry (the monitor lost the picture); hstx_restart() starts it again
bool hstx_restart_needed();
void hstx_restart();

hstx_stats_t hstx_stats();

#if FJ_HDMI_AUDIO
// The sound in the HDMI signal (576p50 only): 0 off (plain DVI), 1 on; 2 silence, 3 a 1 kHz tone,
// 4 the AVI InfoFrame only, 5 null packets only (the steps of the bring-up). Taken at the end of
// the frame (the output is started again).
void hstx_hdmi_audio_set(uint32_t mode);
uint32_t hstx_hdmi_audio_get(void);
// The test tone's frequency, 1 to 23 kHz (1 by default), taken at the next start
void hstx_hdmi_audio_tone(uint32_t khz);
// What runs, blocks made, lines not made in time, resets of the sample reader
void hstx_hdmi_audio_stats(uint32_t *running, uint32_t *lines, uint32_t *late, uint32_t *resets);
#endif

#ifdef __cplusplus
}
#endif
