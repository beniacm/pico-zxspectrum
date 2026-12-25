// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

// The statistics, two lines of text (F7, System in the menu, "stats" on the control port): off at the start and
// after each power-off. They are in the border below the picture (at 720x480, which shows no line
// below the area, in the border below the paper). See ZxStatsLine.h for what is on it.
//
// Off, it costs a test at the end of each frame of the machine, one a second, and a few instructions for each
// line in the renderer. On, the end of a frame adds two times that the speed cap has worked out anyway.

#include <stdint.h>
#include "class/hid/hid.h"

extern volatile bool fj_stats_on;
extern bool fj_stats_skip;

void fj_stats_set(bool on);

// The end of a frame of the machine: its time, and the part of it the emulator worked
void fj_stats_frame(uint32_t frameUs, uint32_t workUs);

// Once a second, from the main loop (khz: the CPU speed the program has set): the text of the past second and its picture
void fj_stats_second(uint32_t displayFrames, uint32_t khz, uint32_t freeRam);

// The menu is shown, or the machine is paused: the time of that is not a long frame
static inline void fj_stats_pause() { fj_stats_skip = true; }

// The key F7 (alone), pressed now: on or off
void fj_stats_key(const hid_keyboard_report_t* report, const hid_keyboard_report_t* prev);

// Line 0 or 1 of the text shown last (empty when off, or in the first second)
const char* fj_stats_text(uint32_t line);
