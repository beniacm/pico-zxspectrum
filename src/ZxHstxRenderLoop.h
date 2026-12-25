// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

// The renderer for DVI through the HSTX of the RP2350 (Adafruit Fruit Jam), see fruitjam/FruitJamHstx.h.
//
// The picture is 720 pixels by 288 lines (each shown twice: 720x576), or 720 x 240 (720x480).
// In it is the 320 x 256 area of the ZX Spectrum Next, with each of its pixels two pixels across
// (and its half pixels, of hi-res, one), so it is 640 x 256, with 40 pixels at the left and the
// right and 16 lines at the top and the bottom that have the colour of the border. At 720x480 the
// lines 8 to 247 of the area are shown (the paper is the lines 32 to 223).
//
// The lines come from a line source: a function that makes a line of the 320 x 256 area, as
// 320 pixels, or 640 for a line with half pixels, each the 9 bits RRRGGGBBB of the Next in a
// uint16_t. The renderer turns them into the colours of the HSTX with a table of 512 words.
// The source of this stage is the Spectrum as the VGA renderer makes it (ZxSpectrumScanvideoLine.h),
// whose tokens are turned into pixels, so the modes are the same code.

#include "ZxSpectrum.h"
#include "ZxSpectrumDisplay.h"
#include "ZxRenderLoopCallbacks.h"
#include "ZxSpectrumMenu.h"

#define ZX_HSTX_AREA_LINES 256   // The lines of the area of the Next
#define ZX_HSTX_AREA_PIXELS 640  // and its pixels (half pixels of the Next) across
#define ZX_HSTX_DUMP_LINES 1     // The most lines a screen dump copies in a frame

// A source of lines, see above: line 0 to 255 of the area, the frame (it counts up by 1 for each
// frame of 50 or 60 Hz), and where the pixels go (room for 640). It gives back 320 or 640.
typedef uint32_t (*zx_hstx_line_source_t)(uint32_t line, uint32_t frame, uint16_t* px);

// Take the lines from this source, 0 for the Spectrum. It runs on the core of the renderer and
// has about 15000 cycles of 270 MHz for a line (the renderer itself needs about 2000 of the 17280).
void ZxHstxRenderLoopSource(zx_hstx_line_source_t source);

void ZxHstxRenderLoopInit();

void ZxHstxRenderLoop(
    ZxSpectrum &zxSpectrum,
    volatile uint &frames,
    bool &showMenu,
    volatile bool &toggleMenu,
    ZxSpectrumMenu& picoRootWin);

zx_spectrum_audio_driver_enum_t ZxHstxRenderLoopAudioDefault();

// What the renderer has measured
struct ZxHstxRenderStats {
  uint32_t frames;           // Frames sent
  uint32_t lateLines;        // Lines that were not made in time
  uint32_t lineCycles;       // The time of a line (two lines on the screen) in cycles of the system clock
  uint32_t maxCycles;        // The longest time a line took to make, since the last call with reset
  uint32_t maxCyclesAll;     // and since the start
  uint32_t lines;            // Lines of the mode, 288 or 240
  uint32_t maxSource;        // The time the line source took in the longest line
  uint32_t frameCycles;      // The time of all lines of the last frame
  uint32_t mode;             // 0 720x576 50 Hz, 1 720x480 60 Hz
  uint32_t skippedLines;     // Lines not made because they were needed before the renderer got to them
  uint32_t missedLines;      // Lines that were not there when they were needed: the line before was shown again
  uint32_t leadMin;          // The least lead of the renderer (lines made ahead) since the last reset
  uint32_t leadFrameMin;     // The same in the last frame
  uint32_t halfFrames;       // Frames made with half the lines of the area (Next image, when it could not keep up)
  bool half;                 // Making half the lines now
  uint32_t badFrames;        // Frames sent with a time other than the nominal one (should be 0)
  uint32_t frameUs;          // The time of the last frame sent, in us
  uint32_t lateFrames;       // Frame interrupts that only came late: the picture was not touched
  uint32_t restarts;         // Times the output had run dry and was started again (should be 0)
};
ZxHstxRenderStats ZxHstxRenderLoopStats(bool reset);

// Change the mode at the end of a frame: 0 720x576 50 Hz, 1 720x480 60 Hz
void ZxHstxRenderLoopMode(uint32_t mode);

// ZX_HSTX_OVERLAY: two lines of text on the picture, 16 lines of 90 bytes (see ZxStatsLine.h), or 0. It is
// in the border below the area, at 720x480 in the border below the paper; not while the menu is shown
void ZxHstxRenderLoopOverlay(const uint8_t* bits);

// The mode to start with, before ZxHstxRenderLoop runs
void ZxHstxRenderLoopStartMode(uint32_t mode);

// A copy of lines of the picture as they are sent: lines first to first + count - 1 (count up to
// ZX_HSTX_DUMP_LINES, lines of the mode) of the next frame. ZxHstxDumpReady() is true when they are there.
// A line is HSTX_PIXELS pixels RRRGGGBBB, which ZxHstxRgb() turns into the 0x00RRGGBB that is sent.
bool ZxHstxDumpRequest(uint32_t first, uint32_t count);
bool ZxHstxDumpReady();
const uint16_t* ZxHstxDumpLine(uint32_t i);
uint32_t ZxHstxRgb(uint32_t rgb9);
