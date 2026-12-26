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
// Only in ab
#define FJ_PAD_NO_B   0x01   // "Button B" is not for this one (an Xbox type pad)
#define FJ_PAD_X      0x10   // (this and Y: the Retro Games joystick, where they are fire)
#define FJ_PAD_Y      0x80

#define FJ_DRAGONRISE_VID 0x0079
#define FJ_DRAGONRISE_PID 0x0006

// The Retro Games joystick 1c59:0024 (next16). Its report has the 8 bytes of the DragonRise pad, with
// eight other buttons. As read from one stick, at rest 7f 7f 7f 7f 7f 0f 00 40:
//   byte 0  X: 00, 7f or ff;  byte 1  Y: the same (bytes 2 to 4 repeat it); a diagonal moves both
//   byte 5  bits 4 to 7: buttons 1 to 4;  byte 6  bits 0 to 3: buttons 5 to 8
// The buttons are counted in the order they were pressed there; which one is where on the stick is not
// known. What they do is this firmware's choice: 1 to 4 fire, 5 L, 6 R, 7 Select, 8 Start.
// Assumed: 00 is left and up. Never seen: a hat (byte 5 bits 0 to 3, taken as the DragonRise's), and
// byte 6 bits 4 to 7 (not used).
#define FJ_RETRO_VID 0x1c59
#define FJ_RETRO_PID 0x0024
// Its button for the setting "Button B" (next22), a bit of byte 5: button 2, which is B in the pad test and
// in the table of the type Keys too. Whether the letter B is printed on that one is not known
#define FJ_RETRO_B 0x20

// The setting "Button B" ("Pad B" before next22; Next image only): B can be up instead of fire, for
// games that jump with up
#if !defined(FJ_PAD_B_SETTING) && ZX_SPECTRUM_NEXT
#define FJ_PAD_B_SETTING 1
#endif

typedef struct {
  uint8_t joy;    // FJ_JOY_...
  uint8_t extra;  // FJ_PAD_...
#if FJ_PAD_B_SETTING
  uint8_t ab;     // A and B of the report (FJ_PAD_A, FJ_PAD_B), for the setting "Button B"
                  // (the Retro Games joystick: its buttons as FJ_PAD_A, B, X, Y)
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

static inline bool fj_is_retro(uint16_t vid, uint16_t pid) {
  return vid == FJ_RETRO_VID && pid == FJ_RETRO_PID;
}

// A pad or stick with a decoder here; the others go through the generic HID code
static inline bool fj_is_own_pad(uint16_t vid, uint16_t pid) {
  return fj_is_dragonrise(vid, pid) || fj_is_retro(vid, pid);
}

// A report of the Retro Games joystick to its state: the directions as the DragonRise pad, the buttons
// as above
static inline bool fj_retro_decode(const uint8_t* r, uint32_t len, fj_pad_state_t* s) {
  if (!fj_dragonrise_decode(r, len, s)) return false;
  s->joy &= FJ_JOY_RIGHT | FJ_JOY_LEFT | FJ_JOY_DOWN | FJ_JOY_UP;
  if (r[5] & 0xf0) s->joy |= FJ_JOY_FIRE;
  s->extra &= FJ_PAD_L | FJ_PAD_R;         // buttons 5 and 6: byte 6 bits 0 and 1 there too
  if (r[6] & 0x04) s->extra |= FJ_PAD_SELECT;
  if (r[6] & 0x08) s->extra |= FJ_PAD_START;
#if FJ_PAD_B_SETTING
  s->ab = 0;
  if (r[5] & 0x10) s->ab |= FJ_PAD_A;
  if (r[5] & FJ_RETRO_B) s->ab |= FJ_PAD_B;
  if (r[5] & 0x40) s->ab |= FJ_PAD_X;
  if (r[5] & 0x80) s->ab |= FJ_PAD_Y;
#endif
  return true;
}

// The bits of another pad from the generic HID code (ZxSpectrumHidJoystick::getjoystate: button 2 is
// Kempston fire, buttons 3 and 4 bits 5 and 6, button 1 bit 7). Most games know only fire, and most
// sticks have it on button 1: so button 1 is fire too. hid is false for an Xbox type pad (no buttons
// in a HID descriptor), which stays as it was.
static inline uint8_t fj_generic_joy(uint8_t joy, bool hid) {
  return hid && (joy & FJ_JOY_BT0) ? (uint8_t)(joy | FJ_JOY_FIRE) : joy;
}

#if FJ_PAD_B_SETTING
// A and B of such a pad for the setting "Button B", from the bits of the generic HID code: button 2 is B
// (an Xbox type pad stays as it was)
static inline uint8_t fj_generic_ab(uint8_t joy, bool hid) {
  if (!hid) return FJ_PAD_NO_B;
  return (uint8_t)((joy & FJ_JOY_BT0 ? FJ_PAD_A : 0) | (joy & FJ_JOY_FIRE ? FJ_PAD_B : 0));
}

// The setting "Button B: Up": the bits for a game from the bits as decoded (A or B is fire) and the
// buttons of the report. B is up and not fire (A is still fire, and X and Y where they are fire). B with the stick down is up: B is
// the jump, so it wins over the "not both ways at once" rule. B with left or right is a jump to that
// side. The menu does not use this: there B is fire as before.
static inline uint8_t fj_pad_b_up(uint8_t joy, uint8_t ab) {
  if (!(ab & FJ_PAD_B) || (ab & FJ_PAD_NO_B)) return joy;
  if (!(ab & (FJ_PAD_A | FJ_PAD_X | FJ_PAD_Y))) joy &= (uint8_t)~FJ_JOY_FIRE;
  return (uint8_t)((joy | FJ_JOY_UP) & ~FJ_JOY_DOWN);
}

// The setting "Button B: Up, stick up off": as fj_pad_b_up, and the up of the pad's own stick, D-pad
// and hat is left out, so B is the only up (a thumb on the D-pad often gives up-left or up-right
// for a second or more, which a game that jumps with up takes as a jump). Down, left and right
// are kept. Not in the menu either: there the stick's up moves the cursor as before.
static inline uint8_t fj_pad_b_only(uint8_t joy, uint8_t ab) {
  if (ab & FJ_PAD_NO_B) return joy;
  return fj_pad_b_up((uint8_t)(joy & ~FJ_JOY_UP), ab);
}

// ---- The joystick type "Keys" (next9): each control of the pad presses one Spectrum key

// The controls (bits of a uint16_t), in the order of the table of keys
#define FJ_CTL_UP     0x0001
#define FJ_CTL_DOWN   0x0002
#define FJ_CTL_LEFT   0x0004
#define FJ_CTL_RIGHT  0x0008
#define FJ_CTL_A      0x0010
#define FJ_CTL_B      0x0020
#define FJ_CTL_X      0x0040
#define FJ_CTL_Y      0x0080
#define FJ_CTL_L      0x0100
#define FJ_CTL_R      0x0200
#define FJ_CTL_SELECT 0x0400
#define FJ_CTL_START  0x0800   // the menu: never a key
#define FJ_PAD_KEYS   11       // the controls that have a key (all but Start)

// The controls of one decoded report (the stick and the hat as one: FJ_JOY_ bits of the decode)
static inline uint16_t fj_pad_controls(const fj_pad_state_t* s) {
  uint16_t c = 0;
  if (s->joy & FJ_JOY_UP) c |= FJ_CTL_UP;
  if (s->joy & FJ_JOY_DOWN) c |= FJ_CTL_DOWN;
  if (s->joy & FJ_JOY_LEFT) c |= FJ_CTL_LEFT;
  if (s->joy & FJ_JOY_RIGHT) c |= FJ_CTL_RIGHT;
  if (s->ab & FJ_PAD_A) c |= FJ_CTL_A;
  if (s->ab & FJ_PAD_B) c |= FJ_CTL_B;
  if ((s->joy & FJ_JOY_FIRE2) || (s->ab & FJ_PAD_X)) c |= FJ_CTL_X;
  if ((s->joy & FJ_JOY_FIRE3) || (s->ab & FJ_PAD_Y)) c |= FJ_CTL_Y;
  if (s->extra & FJ_PAD_L) c |= FJ_CTL_L;
  if (s->extra & FJ_PAD_R) c |= FJ_CTL_R;
  if (s->extra & FJ_PAD_SELECT) c |= FJ_CTL_SELECT;
  if (s->extra & FJ_PAD_START) c |= FJ_CTL_START;
  return c;
}

// A key of the table: 0 none, else 1 + (line << 3 | bit) of the keyboard matrix
// (line 0: Caps Shift Z X C V ... line 7: Space Symbol Shift M N B, as FruitJamInput.cpp)
#define FJ_KEY(line, bit) ((uint8_t)(1 + (((line) << 3) | (bit))))
#define FJ_KEY_NONE 0

static inline bool fj_pad_key_valid(uint8_t k) {
  return k == FJ_KEY_NONE || (k <= 64 && ((k - 1) & 7) < 5);
}

// The rows of the keyboard matrix for the controls held (0 bits: pressed). Two controls on one
// key press it once; the rows are ANDed with the keyboard's own, so a key held on both is down.
static inline void fj_pad_keys_rows(uint16_t controls, const uint8_t* table, uint8_t* rows) {
  for (uint32_t l = 0; l < 8; ++l) rows[l] = 0xff;
  for (uint32_t c = 0; c < FJ_PAD_KEYS; ++c) {
    const uint8_t k = table[c];
    if (!(controls & (1u << c)) || k == FJ_KEY_NONE || !fj_pad_key_valid(k)) continue;
    rows[(k - 1) >> 3] &= (uint8_t)~(1u << ((k - 1) & 7));
  }
}

// The names of the keys, as on the Spectrum
static inline const char* fj_pad_key_name(uint8_t k) {
  static const char* const names[8][5] = {
    {"Caps Shift", "Z", "X", "C", "V"}, {"A", "S", "D", "F", "G"}, {"Q", "W", "E", "R", "T"},
    {"1", "2", "3", "4", "5"}, {"0", "9", "8", "7", "6"}, {"P", "O", "I", "U", "Y"},
    {"Enter", "L", "K", "J", "H"}, {"Space", "Symbol Shift", "M", "N", "B"}
  };
  if (k == FJ_KEY_NONE || !fj_pad_key_valid(k)) return "-";
  return names[(k - 1) >> 3][(k - 1) & 7];
}

// The next key (dir 1) or the one before (dir -1) in the order none, A-Z, 0-9, Space, Enter,
// Caps Shift, Symbol Shift (round)
static inline uint8_t fj_pad_key_step(uint8_t k, int32_t dir) {
  static const uint8_t order[41] = {
    FJ_KEY_NONE,
    FJ_KEY(1,0), FJ_KEY(7,4), FJ_KEY(0,3), FJ_KEY(1,2), FJ_KEY(2,2), FJ_KEY(1,3), FJ_KEY(1,4),  // A B C D E F G
    FJ_KEY(6,4), FJ_KEY(5,2), FJ_KEY(6,3), FJ_KEY(6,2), FJ_KEY(6,1), FJ_KEY(7,2), FJ_KEY(7,3),  // H I J K L M N
    FJ_KEY(5,1), FJ_KEY(5,0), FJ_KEY(2,0), FJ_KEY(2,3), FJ_KEY(1,1), FJ_KEY(2,4), FJ_KEY(5,3),  // O P Q R S T U
    FJ_KEY(0,4), FJ_KEY(2,1), FJ_KEY(0,2), FJ_KEY(5,4), FJ_KEY(0,1),                           // V W X Y Z
    FJ_KEY(4,0), FJ_KEY(3,0), FJ_KEY(3,1), FJ_KEY(3,2), FJ_KEY(3,3), FJ_KEY(3,4),              // 0 1 2 3 4 5
    FJ_KEY(4,4), FJ_KEY(4,3), FJ_KEY(4,2), FJ_KEY(4,1),                                        // 6 7 8 9
    FJ_KEY(7,0), FJ_KEY(6,0), FJ_KEY(0,0), FJ_KEY(7,1)                                         // Space Enter CS SS
  };
  int32_t i = 0;
  for (int32_t j = 0; j < 41; ++j) if (order[j] == k) i = j;
  i = (i + (dir < 0 ? 40 : 1)) % 41;
  return order[i];
}

// The presets: the whole table at once (up, down, left, right, A, B, X, Y, L, R, Select)
#define FJ_PAD_PRESETS 2
static inline const char* fj_pad_preset_name(uint32_t p) {
  return p == 0 ? "QAOP + Space" : "Cursor (5 6 7 8, 0)";
}
static inline void fj_pad_preset(uint32_t p, uint8_t* table) {
  static const uint8_t t[FJ_PAD_PRESETS][FJ_PAD_KEYS] = {
    // Q, A, O, P, Space; B X Y none; L Space; R none; Select Enter (as before the type Keys)
    { FJ_KEY(2,0), FJ_KEY(1,0), FJ_KEY(5,1), FJ_KEY(5,0), FJ_KEY(7,0), 0, 0, 0, FJ_KEY(7,0), 0, FJ_KEY(6,0) },
    // The cursor keys of the Spectrum: 7 up, 6 down, 5 left, 8 right, 0 fire
    { FJ_KEY(4,3), FJ_KEY(4,4), FJ_KEY(3,4), FJ_KEY(4,2), FJ_KEY(4,0), 0, 0, 0, FJ_KEY(7,0), 0, FJ_KEY(6,0) },
  };
  for (uint32_t c = 0; c < FJ_PAD_KEYS; ++c) table[c] = t[p < FJ_PAD_PRESETS ? p : 0][c];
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
