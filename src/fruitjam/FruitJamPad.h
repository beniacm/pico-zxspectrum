// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

// The reports of the DragonRise pad 0079:0006 (sold as "USB gamepad" under many names), the one
// that the Neo6502 uses too. A report has 8 bytes:
//   byte 0  X: below 0x40 left, above 0xC0 right
//   byte 1  Y: below 0x40 up, above 0xC0 down
//   byte 5  bits 0 to 3: the hat, 0 up, 1 up-right, 2 right ... 7 up-left, 8 or more nothing;
//           bit 4 X (top), bit 5 A (right), bit 6 B (bottom), bit 7 Y (left)
//   byte 6  bit 0 L, bit 1 R, bit 4 Select, bit 5 Start
// The pad is turned into the bits of the joystick of ZxSpectrumHidJoystick (and of the menu):

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FJ_JOY_RIGHT 0x01
#define FJ_JOY_LEFT  0x02
#define FJ_JOY_DOWN  0x04
#define FJ_JOY_UP    0x08
#define FJ_JOY_FIRE  0x10   // Kempston fire: A and B
#define FJ_JOY_FIRE2 0x20   // Kempston bit 5: X
#define FJ_JOY_FIRE3 0x40   // Kempston bit 6: Y
#define FJ_JOY_BT0   0x80   // not used by this pad

#define FJ_PAD_START  0x01
#define FJ_PAD_SELECT 0x02
#define FJ_PAD_L      0x04
#define FJ_PAD_R      0x08

// Buttons A and B as they are in byte 5 of the report
#define FJ_PAD_A      0x20
#define FJ_PAD_B      0x40

#define FJ_DRAGONRISE_VID 0x0079
#define FJ_DRAGONRISE_PID 0x0006

// The setting "Pad B" (Next image only): B can be up instead of fire, for games that jump with up
#if !defined(FJ_PAD_B_SETTING) && ZX_SPECTRUM_NEXT
#define FJ_PAD_B_SETTING 1
#endif

typedef struct {
  uint8_t joy;    // FJ_JOY_...
  uint8_t extra;  // FJ_PAD_...
#if FJ_PAD_B_SETTING
  uint8_t ab;     // A and B of the report (FJ_PAD_A, FJ_PAD_B), for the setting "Pad B"
#endif
} fj_pad_state_t;

static inline bool fj_is_dragonrise(uint16_t vid, uint16_t pid) {
  return vid == FJ_DRAGONRISE_VID && pid == FJ_DRAGONRISE_PID;
}

// A report of the pad to its state; false if the report is too short to be one
static inline bool fj_dragonrise_decode(const uint8_t* r, uint32_t len, fj_pad_state_t* s) {
  if (len < 7) return false;
  uint8_t joy = 0;
  if (r[0] < 0x40) joy |= FJ_JOY_LEFT;
  else if (r[0] > 0xc0) joy |= FJ_JOY_RIGHT;
  if (r[1] < 0x40) joy |= FJ_JOY_UP;
  else if (r[1] > 0xc0) joy |= FJ_JOY_DOWN;
  // The hat, as the stick: up, up-right, right, down-right, down, down-left, left, up-left
  static const uint8_t hat[8] = {
    FJ_JOY_UP, FJ_JOY_UP | FJ_JOY_RIGHT, FJ_JOY_RIGHT, FJ_JOY_DOWN | FJ_JOY_RIGHT,
    FJ_JOY_DOWN, FJ_JOY_DOWN | FJ_JOY_LEFT, FJ_JOY_LEFT, FJ_JOY_UP | FJ_JOY_LEFT
  };
  const uint32_t h = r[5] & 0x0f;
  if (h < 8) joy |= hat[h];
  // Not both ways at once
  if ((joy & (FJ_JOY_LEFT | FJ_JOY_RIGHT)) == (FJ_JOY_LEFT | FJ_JOY_RIGHT)) joy &= ~FJ_JOY_RIGHT;
  if ((joy & (FJ_JOY_UP | FJ_JOY_DOWN)) == (FJ_JOY_UP | FJ_JOY_DOWN)) joy &= ~FJ_JOY_DOWN;
  if (r[5] & 0x60) joy |= FJ_JOY_FIRE;   // A or B
#if FJ_PAD_B_SETTING
  s->ab = r[5] & (FJ_PAD_A | FJ_PAD_B);
#endif
  if (r[5] & 0x10) joy |= FJ_JOY_FIRE2;  // X
  if (r[5] & 0x80) joy |= FJ_JOY_FIRE3;  // Y
  uint8_t extra = 0;
  if (r[6] & 0x01) extra |= FJ_PAD_L;
  if (r[6] & 0x02) extra |= FJ_PAD_R;
  if (r[6] & 0x10) extra |= FJ_PAD_SELECT;
  if (r[6] & 0x20) extra |= FJ_PAD_START;
  s->joy = joy;
  s->extra = extra;
  return true;
}

#if FJ_PAD_B_SETTING
// The setting "Pad B: Up": the bits for a game from the bits as decoded (A or B is fire) and the
// A and B of the report. B is up and not fire (A is still fire). B with the stick down is up: B is
// the jump, so it wins over the "not both ways at once" rule. B with left or right is a jump to that
// side. The menu does not use this: there B is fire as before.
static inline uint8_t fj_pad_b_up(uint8_t joy, uint8_t ab) {
  if (!(ab & FJ_PAD_B)) return joy;
  if (!(ab & FJ_PAD_A)) joy &= (uint8_t)~FJ_JOY_FIRE;
  return (uint8_t)((joy | FJ_JOY_UP) & ~FJ_JOY_DOWN);
}

// The setting "Pad B: Up, stick up off": as fj_pad_b_up, and the up of the pad's own stick, D-pad
// and hat is left out, so B is the only up (a thumb on the D-pad often gives up-left or up-right
// for a second or more, which a game that jumps with up takes as a jump). Down, left and right
// are kept. Not in the menu either: there the stick's up moves the cursor as before.
static inline uint8_t fj_pad_b_only(uint8_t joy, uint8_t ab) {
  return fj_pad_b_up((uint8_t)(joy & ~FJ_JOY_UP), ab);
}
#endif

// The Sinclair joystick port (the keys 1 to 5 or 6 to 0, as they read: 0 is pressed) for these bits.
// left is true for the left one (keys 1 to 5: left, right, down, up, fire), false for the right one
// (keys 6 to 0: left, right, down, up, fire).
static inline uint8_t fj_joy_sinclair(uint8_t joy, bool left) {
  uint8_t k = 0xff;
  const bool fire = (joy & 0xf0) != 0;
  if (left) {
    if (joy & FJ_JOY_LEFT) k &= ~0x01;
    if (joy & FJ_JOY_RIGHT) k &= ~0x02;
    if (joy & FJ_JOY_DOWN) k &= ~0x04;
    if (joy & FJ_JOY_UP) k &= ~0x08;
    if (fire) k &= ~0x10;
  }
  else {
    if (fire) k &= ~0x01;
    if (joy & FJ_JOY_UP) k &= ~0x02;
    if (joy & FJ_JOY_DOWN) k &= ~0x04;
    if (joy & FJ_JOY_RIGHT) k &= ~0x08;
    if (joy & FJ_JOY_LEFT) k &= ~0x10;
  }
  return k;
}

#ifdef __cplusplus
}
#endif
