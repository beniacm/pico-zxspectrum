// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// What the boot chooser (FruitJamChooser.c) and the personalities (the firmware images it starts,
// each in its own flash partition) tell each other. All of it is in registers that a reset keeps
// and power-off clears: the scratch registers of the POWMAN (the ones of the watchdog are in use
// by the boot ROM, the SDK and the crash records of main.cpp).
//
// The rules for a personality:
//  - It is an ordinary image for flash offset 0 (the boot ROM maps its partition there).
//  - It feeds the watchdog, or sets it again with watchdog_enable, within 8 seconds of its start,
//    and never switches it off: the chooser starts it with the watchdog running.
//  - It has the control port (or another way into BOOTSEL).
//  - A wanted restart is watchdog_reboot(0, 0, ms). A restart that comes after watchdog_enable is a
//    failed start when it comes within 30 seconds; three of them, and another personality runs.
#ifndef FRUITJAM_BOOT_H
#define FRUITJAM_BOOT_H

#include <stdint.h>
#include "hardware/structs/powman.h"

// Partition 0 next, 1 element, 2 classic, 3 sam (the first ones of pt.json, in its order). Four is the most:
// scratch 1 and 2 have four bits for the slots given up
#define FJ_BOOT_SLOTS 4
enum { FJ_SLOT_NEXT, FJ_SLOT_ELEMENT, FJ_SLOT_CLASSIC, FJ_SLOT_SAM };
#define FJ_BOOT_NAMES { "next", "element", "classic", "sam" }
#define FJ_BOOT_NONE 15u

// Scratch 0, written by a personality before its restart: the personality for the next start.
// With FJ_BOOT_SAVE the chooser also writes it to the flash, as the choice for every later start
#define FJ_BOOT_REQ_MAGIC 0x4d500000u
#define FJ_BOOT_SAVE 0x80u
static inline void fj_boot_request(uint32_t slot, bool save) {
  const uint32_t v = slot | (save ? FJ_BOOT_SAVE : 0);
  powman_hw->scratch[0] = FJ_BOOT_REQ_MAGIC | ((~v & 0xff) << 8) | v;
}

// Scratch 1: the chooser's own count of failed starts

// Scratch 2, for the personality that runs: magic, why, the saved choice (15 none), the slot, and
// a bit for each slot given up after failed starts
#define FJ_BOOT_INFO_MAGIC 0x4d430000u
enum { FJ_WHY_DEFAULT, FJ_WHY_SAVED, FJ_WHY_REQUEST, FJ_WHY_BUTTON, FJ_WHY_FALLBACK };
#define FJ_WHY_NAMES { "default", "saved", "request", "button", "fallback" }
static inline uint32_t fj_boot_info(void) {
  const uint32_t v = powman_hw->scratch[2];
  return (v & 0xffff0000u) == FJ_BOOT_INFO_MAGIC ? v : 0;   // 0: started without the chooser
}
#define FJ_BOOT_INFO_WHY(v) (((v) >> 12) & 15)
#define FJ_BOOT_INFO_SAVED(v) (((v) >> 8) & 15)
#define FJ_BOOT_INFO_SLOT(v) (((v) >> 4) & 15)
#define FJ_BOOT_INFO_BAD(v) ((v) & 15)

// Scratch 3, for the personality that runs: a bit for each partition that is not empty
#define FJ_BOOT_PRESENT_MAGIC 0x50520000u
static inline uint32_t fj_boot_present(void) {
  const uint32_t v = powman_hw->scratch[3];
  return (v & 0xffff0000u) == FJ_BOOT_PRESENT_MAGIC ? v & 0xffff : 0;
}

// Scratch 4: the microseconds the chooser took (from its main), for the measurements

#endif
