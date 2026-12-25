// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// Minimal host stand-in for TinyUSB: what the HID parser and the joystick code of pico-hid-host use
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#define TU_ATTR_PACKED __attribute__((packed))
#define TU_ATTR_UNUSED __attribute__((unused))
#define TU_LOG1(...) ((void)0)
#define TU_LOG2(...) ((void)0)
#define tu_memclr(p, n) memset((p), 0, (n))
// The numbers of the HID usage tables (USB-IF)
enum {
  HID_USAGE_PAGE_DESKTOP = 0x01, HID_USAGE_PAGE_BUTTON = 0x09,
  HID_USAGE_DESKTOP_JOYSTICK = 0x04, HID_USAGE_DESKTOP_GAMEPAD = 0x05,
  HID_USAGE_DESKTOP_X = 0x30, HID_USAGE_DESKTOP_Y = 0x31, HID_USAGE_DESKTOP_Z = 0x32,
  HID_USAGE_DESKTOP_RZ = 0x35, HID_USAGE_DESKTOP_HAT_SWITCH = 0x39
};
// The items of a report descriptor (HID 1.11, section 6.2.2)
enum {
  RI_TYPE_MAIN = 0, RI_TYPE_GLOBAL = 1, RI_TYPE_LOCAL = 2,
  RI_MAIN_INPUT = 8, RI_MAIN_OUTPUT = 9, RI_MAIN_COLLECTION = 10, RI_MAIN_COLLECTION_END = 12,
  RI_GLOBAL_USAGE_PAGE = 0, RI_GLOBAL_LOGICAL_MIN = 1, RI_GLOBAL_LOGICAL_MAX = 2, RI_GLOBAL_REPORT_SIZE = 7,
  RI_GLOBAL_REPORT_ID = 8, RI_GLOBAL_REPORT_COUNT = 9, RI_GLOBAL_PUSH = 10, RI_GLOBAL_POP = 11,
  RI_LOCAL_USAGE = 0, RI_LOCAL_USAGE_MIN = 1, RI_LOCAL_USAGE_MAX = 2
};
