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
#define FJ_PAD_RETRO  0x01   // the Retro Games joystick: X and Y are fire too
#define FJ_PAD_X      0x10   // (this and Y: of the Retro Games joystick only)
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
// Its buttons 1 to 7 are A, B, X, Y, L, R, Select in the pad test, for the type Keys and for "Button for up".
// Which letters are printed on them is not known

// The settings "Button B" ("Pad B" before next22; Next image only) and "Button for up" (next22): one button
// can be up instead of what it is else, for games that jump with up
#if !defined(FJ_PAD_B_SETTING) && ZX_SPECTRUM_NEXT
#define FJ_PAD_B_SETTING 1
#endif

typedef struct {
  uint8_t joy;    // FJ_JOY_...
  uint8_t extra;  // FJ_PAD_...
#if FJ_PAD_B_SETTING
  uint8_t ab;     // A and B of the report (FJ_PAD_A, FJ_PAD_B), for these settings
                  // (the Retro Games joystick: FJ_PAD_RETRO, and its buttons as FJ_PAD_A, B, X, Y)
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
  s->ab = FJ_PAD_RETRO;
  if (r[5] & 0x10) s->ab |= FJ_PAD_A;
  if (r[5] & 0x20) s->ab |= FJ_PAD_B;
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

// The controls of a pad of the generic HID code, from its buttons (bit 0: button 1): the names go by the
// number, as those of the Retro Games joystick (buttons 1 to 7: A, B, X, Y, L, R, Select)
static inline uint16_t fj_generic_controls(uint32_t buttons) { return (uint16_t)((buttons & 0x7f) * FJ_CTL_A); }

// ---- "Button for up": the button that the setting "Button B" is about, 0 to 6: A, B, X, Y, L, R, Select
#define FJ_PAD_JUMPS  7
#define FJ_PAD_JUMP_B 1        // the default, and for any other value
#define FJ_PAD_JUMP_CTL(j) ((uint16_t)(FJ_CTL_A << (j)))
static inline uint8_t fj_pad_jump_valid(uint8_t j) { return j < FJ_PAD_JUMPS ? j : FJ_PAD_JUMP_B; }
static inline const char* fj_pad_jump_name(uint8_t j) {
  static const char* const names[FJ_PAD_JUMPS] = { "A", "B", "X", "Y", "L", "R", "Select" };
  return names[fj_pad_jump_valid(j)];
}

// What the setting makes of the button: FJ_PAD_B_FIRE nothing (it is what it always is), FJ_PAD_B_UP up,
// FJ_PAD_B_ONLY ("Up, stick up off") the only up
#define FJ_PAD_B_FIRE 0
#define FJ_PAD_B_UP   1
#define FJ_PAD_B_ONLY 2
// The words of the menu; L and Select press keys and R nothing when they are not up
static inline const char* fj_pad_jump_mode_name(uint8_t mode, uint8_t j) {
  if (mode == FJ_PAD_B_UP) return "Up";
  if (mode == FJ_PAD_B_ONLY) return "Up, stick up off";
  j = fj_pad_jump_valid(j);
  return j < 4 ? "Fire" : j == 4 ? "Space" : j == 5 ? "Not used" : "Enter";
}

#define FJ_DEV_PAD     0       // the DragonRise pad: A and B fire, X and Y Kempston bits 5 and 6
#define FJ_DEV_RETRO   1       // the Retro Games joystick: these four fire
#define FJ_DEV_GENERIC 2       // fj_generic_joy: 1 fire and bit 7, 2 fire, 3 and 4 bits 5 and 6

// The bits for a game from the bits as decoded (joy) and the controls. The button is up and nothing else;
// another button that is fire stays fire. With the stick down it is up: it is the jump, so it wins over the
// "not both ways at once" rule. With left or right it is a jump to that side. FJ_PAD_B_ONLY leaves the up of
// the stick, the D-pad and the hat out (a thumb on the D-pad often gives up-left or up-right for a second or
// more, which a game that jumps with up takes as a jump); down, left and right are kept. The menu does not use
// this: there everything is as decoded.
static inline uint8_t fj_pad_jump(uint8_t joy, uint16_t c, uint8_t dev, uint8_t mode, uint8_t j) {
  if (mode == FJ_PAD_B_FIRE) return joy;
  if (mode == FJ_PAD_B_ONLY) joy &= (uint8_t)~FJ_JOY_UP;
  const uint16_t button = FJ_PAD_JUMP_CTL(fj_pad_jump_valid(j));
  if (!(c & button)) return joy;
  c &= (uint16_t)~button;
  uint8_t b = (uint8_t)((joy & (FJ_JOY_RIGHT | FJ_JOY_LEFT)) | FJ_JOY_UP);
  if (c & (FJ_CTL_A | FJ_CTL_B)) b |= FJ_JOY_FIRE;
  if (dev == FJ_DEV_GENERIC && (c & FJ_CTL_A)) b |= FJ_JOY_BT0;
  if (c & FJ_CTL_X) b |= dev == FJ_DEV_RETRO ? FJ_JOY_FIRE : FJ_JOY_FIRE2;
  if (c & FJ_CTL_Y) b |= dev == FJ_DEV_RETRO ? FJ_JOY_FIRE : FJ_JOY_FIRE3;
  return b;
}

// The same for the state of a pad with a decoder here
static inline uint8_t fj_pad_state_game(const fj_pad_state_t* s, uint8_t mode, uint8_t j) {
  return fj_pad_jump(s->joy, fj_pad_controls(s), s->ab & FJ_PAD_RETRO ? FJ_DEV_RETRO : FJ_DEV_PAD, mode, j);
}

// ---- "Fire button": Hold, or Tap (next23). With Tap each press of a fire button is fire for FJ_TAP_FRAMES
// frames of the machine, however long the button is held, for games that take a held fire as many presses.
// A tap is on from the start of the frame after the press. One more press is kept while a tap is on, and
// comes after FJ_TAP_GAP frames without fire, so that the game sees two.
#define FJ_TAP_FRAMES 3
#define FJ_TAP_GAP    2

// One tap: bits 0 to 2 count down to 0 (more than FJ_TAP_FRAMES + FJ_TAP_GAP: waits for the frame), bit 7: another press waits
static inline void fj_tap_press(uint8_t* t) {
  if (*t & 7) *t |= 0x80;
  else *t = FJ_TAP_FRAMES + FJ_TAP_GAP + 1;
}
static inline void fj_tap_frame(uint8_t* t) {
  if (!(*t & 7) || (--*t & 7)) return;
  *t = *t ? FJ_TAP_FRAMES + FJ_TAP_GAP : 0;
}
static inline bool fj_tap_on(uint8_t t) { return (t & 7) > FJ_TAP_GAP && (t & 7) <= FJ_TAP_GAP + FJ_TAP_FRAMES; }

// The buttons of one device, up to 8: which are pressed anew. held has them in bits 0 to 7, and in bits 8 to
// 15 those seen down since the frame began. A button has to be up for a whole frame before it counts
// again: a contact that opens for a moment is no new press. newFrame: the first look in a frame.
static inline uint8_t fj_tap_new(uint16_t* held, uint8_t now, bool newFrame) {
  uint8_t h = (uint8_t)*held, seen = (uint8_t)(*held >> 8);
  if (newFrame) { h &= seen; seen = 0; }
  const uint8_t n = (uint8_t)(now & ~h);
  h |= now;
  seen |= now;
  *held = (uint16_t)(seen << 8 | h);
  return n;
}

// The fire bits of the buttons A, B, X, Y (bits 0 to 3), as they are when held; FJ_DEV_BITS: an Xbox type pad,
// the bits 4 to 7 of its state
#define FJ_DEV_BITS 3
static inline uint8_t fj_fire_bits(uint8_t dev, uint8_t b) {
  if (dev == FJ_DEV_BITS) return (uint8_t)(b << 4);
  if (dev == FJ_DEV_RETRO) return b & 0x0f ? FJ_JOY_FIRE : 0;
  uint8_t j = b & 0x03 ? FJ_JOY_FIRE : 0;
  if (dev == FJ_DEV_GENERIC && (b & 0x01)) j |= FJ_JOY_BT0;
  if (b & 0x04) j |= FJ_JOY_FIRE2;
  if (b & 0x08) j |= FJ_JOY_FIRE3;
  return j;
}

// The type Keys: the buttons (FJ_CTL_A to FJ_CTL_SELECT) that are fire, those with the key of A
static inline uint16_t fj_fire_keys(const uint8_t* table) {
  uint16_t m = 0;
  for (uint32_t c = 4; c < FJ_PAD_KEYS; ++c) if (table[4] != 0 && table[c] == table[4]) m |= (uint16_t)(1u << c);
  return m;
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
