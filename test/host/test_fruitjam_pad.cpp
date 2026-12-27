// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// The decoding of the reports of the DragonRise pad of the Fruit Jam build (FruitJamPad.h),
// with made-up reports, and the Sinclair joystick ports; of the Retro Games joystick, with reports
// of the stick; and of any other HID stick through pico-hid-host (with its patch) and
// ZxSpectrumHidJoystick, as the Fruit Jam images use them.
#include "unity.h"
#include "tusb.h"
#include <string.h>
#include "hid_host_joy.h"
#include "ZxSpectrumHidJoystick.h"
// The setting "Button B" of the Next image (FJ_PAD_B_SETTING is on with ZX_SPECTRUM_NEXT); the
// decoding of the bits is the same with it off
#define FJ_PAD_B_SETTING 1
#include "fruitjam/FruitJamPad.h"

void setUp(void) {}
void tearDown(void) {}

// The pad at rest: sticks in the middle, hat 0x0F (nothing), no buttons
static void rest(uint8_t r[8]) {
  const uint8_t z[8] = { 0x7f, 0x7f, 0x00, 0x80, 0x80, 0x0f, 0x00, 0x00 };
  for (int i = 0; i < 8; ++i) r[i] = z[i];
}

static fj_pad_state_t decode(const uint8_t r[8]) {
  fj_pad_state_t s = { 0xaa, 0xaa };
  TEST_ASSERT_TRUE(fj_dragonrise_decode(r, 8, &s));
  return s;
}

void test_rest(void) {
  uint8_t r[8];
  rest(r);
  fj_pad_state_t s = decode(r);
  TEST_ASSERT_EQUAL_HEX8(0, s.joy);
  TEST_ASSERT_EQUAL_HEX8(0, s.extra);
}

void test_short_report(void) {
  uint8_t r[8];
  rest(r);
  fj_pad_state_t s;
  TEST_ASSERT_FALSE(fj_dragonrise_decode(r, 6, &s));
  TEST_ASSERT_TRUE(fj_dragonrise_decode(r, 7, &s));
}

void test_stick(void) {
  uint8_t r[8];
  rest(r);
  r[0] = 0x00;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_LEFT, decode(r).joy);
  r[0] = 0xff;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_RIGHT, decode(r).joy);
  r[0] = 0x40;  // the edges are not pressed
  TEST_ASSERT_EQUAL_HEX8(0, decode(r).joy);
  r[0] = 0xc0;
  TEST_ASSERT_EQUAL_HEX8(0, decode(r).joy);
  r[0] = 0x3f;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_LEFT, decode(r).joy);
  r[0] = 0xc1;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_RIGHT, decode(r).joy);
  rest(r);
  r[1] = 0x00;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_UP, decode(r).joy);
  r[1] = 0xff;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_DOWN, decode(r).joy);
  r[0] = 0x00;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_DOWN | FJ_JOY_LEFT, decode(r).joy);
}

void test_hat(void) {
  const uint8_t want[9] = {
    FJ_JOY_UP, FJ_JOY_UP | FJ_JOY_RIGHT, FJ_JOY_RIGHT, FJ_JOY_DOWN | FJ_JOY_RIGHT,
    FJ_JOY_DOWN, FJ_JOY_DOWN | FJ_JOY_LEFT, FJ_JOY_LEFT, FJ_JOY_UP | FJ_JOY_LEFT, 0
  };
  uint8_t r[8];
  rest(r);
  for (int h = 0; h < 9; ++h) {
    r[5] = h;
    TEST_ASSERT_EQUAL_HEX8(want[h], decode(r).joy);
  }
  // The buttons in the high half do not change the hat
  r[5] = 0xf2;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_RIGHT | FJ_JOY_FIRE | FJ_JOY_FIRE2 | FJ_JOY_FIRE3, decode(r).joy);
}

void test_hat_and_stick_never_both_ways(void) {
  uint8_t r[8];
  rest(r);
  r[0] = 0x00;  // stick left
  r[5] = 2;     // hat right
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_LEFT, decode(r).joy);
  rest(r);
  r[1] = 0x00;  // stick up
  r[5] = 4;     // hat down
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_UP, decode(r).joy);
}

void test_buttons(void) {
  uint8_t r[8];
  rest(r);
  r[5] = 0x2f;  // A (right)
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_FIRE, decode(r).joy);
  r[5] = 0x4f;  // B (bottom)
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_FIRE, decode(r).joy);
  r[5] = 0x1f;  // X (top)
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_FIRE2, decode(r).joy);
  r[5] = 0x8f;  // Y (left)
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_FIRE3, decode(r).joy);
  r[5] = 0x0f;
  r[6] = 0x01;
  TEST_ASSERT_EQUAL_HEX8(FJ_PAD_L, decode(r).extra);
  r[6] = 0x02;
  TEST_ASSERT_EQUAL_HEX8(FJ_PAD_R, decode(r).extra);
  r[6] = 0x10;
  TEST_ASSERT_EQUAL_HEX8(FJ_PAD_SELECT, decode(r).extra);
  r[6] = 0x20;
  TEST_ASSERT_EQUAL_HEX8(FJ_PAD_START, decode(r).extra);
  r[6] = 0x33;
  TEST_ASSERT_EQUAL_HEX8(FJ_PAD_L | FJ_PAD_R | FJ_PAD_SELECT | FJ_PAD_START, decode(r).extra);
  TEST_ASSERT_EQUAL_HEX8(0, decode(r).joy);
  // Bits that mean nothing
  r[6] = 0xcc;
  TEST_ASSERT_EQUAL_HEX8(0, decode(r).extra);
}

void test_is_dragonrise(void) {
  TEST_ASSERT_TRUE(fj_is_dragonrise(0x0079, 0x0006));
  TEST_ASSERT_FALSE(fj_is_dragonrise(0x0079, 0x0011));
  TEST_ASSERT_FALSE(fj_is_dragonrise(0x045e, 0x0006));
}

void test_sinclair(void) {
  // Left port, keys 1 to 5: left 1, right 2, down 3, up 4, fire 5 (bits 0 to 4 of row 0xF7FE)
  TEST_ASSERT_EQUAL_HEX8(0xff, fj_joy_sinclair(0, true));
  TEST_ASSERT_EQUAL_HEX8(0xfe, fj_joy_sinclair(FJ_JOY_LEFT, true));
  TEST_ASSERT_EQUAL_HEX8(0xfd, fj_joy_sinclair(FJ_JOY_RIGHT, true));
  TEST_ASSERT_EQUAL_HEX8(0xfb, fj_joy_sinclair(FJ_JOY_DOWN, true));
  TEST_ASSERT_EQUAL_HEX8(0xf7, fj_joy_sinclair(FJ_JOY_UP, true));
  TEST_ASSERT_EQUAL_HEX8(0xef, fj_joy_sinclair(FJ_JOY_FIRE, true));
  TEST_ASSERT_EQUAL_HEX8(0xef, fj_joy_sinclair(FJ_JOY_FIRE2, true));
  // Right port, keys 6 to 0: left 6 (bit 4), right 7 (bit 3), down 8 (bit 2), up 9 (bit 1), fire 0 (bit 0)
  TEST_ASSERT_EQUAL_HEX8(0xff, fj_joy_sinclair(0, false));
  TEST_ASSERT_EQUAL_HEX8(0xef, fj_joy_sinclair(FJ_JOY_LEFT, false));
  TEST_ASSERT_EQUAL_HEX8(0xf7, fj_joy_sinclair(FJ_JOY_RIGHT, false));
  TEST_ASSERT_EQUAL_HEX8(0xfb, fj_joy_sinclair(FJ_JOY_DOWN, false));
  TEST_ASSERT_EQUAL_HEX8(0xfd, fj_joy_sinclair(FJ_JOY_UP, false));
  TEST_ASSERT_EQUAL_HEX8(0xfe, fj_joy_sinclair(FJ_JOY_FIRE, false));
  TEST_ASSERT_EQUAL_HEX8(0xe6, fj_joy_sinclair(FJ_JOY_LEFT | FJ_JOY_RIGHT | FJ_JOY_FIRE, false));
}

// The setting "Button B: Up": B is up and not fire, A stays fire, B wins over the stick's down
static uint8_t b_up(const uint8_t r[8]) {
  const fj_pad_state_t s = decode(r);
  return fj_pad_state_game(&s, FJ_PAD_B_UP, FJ_PAD_JUMP_B);
}

void test_pad_b_up(void) {
  uint8_t r[8];
  rest(r);
  // Fire (the setting off): A and B are both fire, as before
  r[5] = 0x4f;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_FIRE, decode(r).joy);
  TEST_ASSERT_EQUAL_HEX8(FJ_PAD_B, decode(r).ab);
  // Up: B alone is up
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_UP, b_up(r));
  // A alone is fire
  r[5] = 0x2f;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_FIRE, b_up(r));
  // A and B: fire and up
  r[5] = 0x6f;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_FIRE | FJ_JOY_UP, b_up(r));
  // B and right on the stick: up and right (a jump to the right)
  r[5] = 0x4f;
  r[0] = 0xff;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_UP | FJ_JOY_RIGHT, b_up(r));
  // B and left on the hat
  rest(r);
  r[5] = 0x46;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_UP | FJ_JOY_LEFT, b_up(r));
  // B and down: up (B is the jump)
  rest(r);
  r[1] = 0xff;
  r[5] = 0x4f;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_UP, b_up(r));
  // B and down-right on the hat: up and right
  rest(r);
  r[5] = 0x43;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_UP | FJ_JOY_RIGHT, b_up(r));
  // X and Y are not changed
  rest(r);
  r[5] = 0xdf;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_UP | FJ_JOY_FIRE2 | FJ_JOY_FIRE3, b_up(r));
  // Nothing pressed: nothing
  rest(r);
  TEST_ASSERT_EQUAL_HEX8(0, b_up(r));
  // The Sinclair ports: B is up there too, not fire
  r[5] = 0x4f;
  TEST_ASSERT_EQUAL_HEX8((uint8_t)~0x08, fj_joy_sinclair(b_up(r), true));
  TEST_ASSERT_EQUAL_HEX8((uint8_t)~0x02, fj_joy_sinclair(b_up(r), false));
}

// The setting "Button B: Up, stick up off": B is the only up; the menu (the bits as decoded) unchanged
static uint8_t b_only(const uint8_t r[8]) {
  const fj_pad_state_t s = decode(r);
  return fj_pad_state_game(&s, FJ_PAD_B_ONLY, FJ_PAD_JUMP_B);
}

void test_pad_b_only(void) {
  uint8_t r[8];
  // The stick up alone: nothing for the game, up for the menu
  rest(r);
  r[1] = 0x00;
  TEST_ASSERT_EQUAL_HEX8(0, b_only(r));
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_UP, decode(r).joy);
  // The stick up-right: right (the menu: up and right)
  r[0] = 0xff;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_RIGHT, b_only(r));
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_UP | FJ_JOY_RIGHT, decode(r).joy);
  // The hat up and up-left: nothing and left
  rest(r);
  r[5] = 0x00;
  TEST_ASSERT_EQUAL_HEX8(0, b_only(r));
  r[5] = 0x07;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_LEFT, b_only(r));
  // B: up
  rest(r);
  r[5] = 0x4f;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_UP, b_only(r));
  // B and the stick up-right: up and right
  r[0] = 0xff;
  r[1] = 0x00;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_UP | FJ_JOY_RIGHT, b_only(r));
  // B and down: up
  rest(r);
  r[5] = 0x4f;
  r[1] = 0xff;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_UP, b_only(r));
  // Down, left, right alone: kept
  rest(r);
  r[1] = 0xff;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_DOWN, b_only(r));
  rest(r);
  r[5] = 0x05;  // the hat down-left
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_DOWN | FJ_JOY_LEFT, b_only(r));
  // A: fire; A with the stick up: fire only
  rest(r);
  r[5] = 0x2f;
  r[1] = 0x00;
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_FIRE, b_only(r));
  // The Sinclair ports: the stick up gives nothing, B gives up
  rest(r);
  r[1] = 0x00;
  TEST_ASSERT_EQUAL_HEX8(0xff, fj_joy_sinclair(b_only(r), true));
  TEST_ASSERT_EQUAL_HEX8(0xff, fj_joy_sinclair(b_only(r), false));
  rest(r);
  r[5] = 0x4f;
  TEST_ASSERT_EQUAL_HEX8((uint8_t)~0x08, fj_joy_sinclair(b_only(r), true));
}

// The joystick type Keys (next9): the controls of a report, and the keys of the table
void test_pad_controls(void) {
  uint8_t r[8];
  rest(r);
  fj_pad_state_t s0 = decode(r);
  TEST_ASSERT_EQUAL_HEX16(0, fj_pad_controls(&s0));
  r[0] = 0xff; r[1] = 0x00;                       // the stick up-right
  fj_pad_state_t s = decode(r);
  TEST_ASSERT_EQUAL_HEX16(FJ_CTL_UP | FJ_CTL_RIGHT, fj_pad_controls(&s));
  rest(r);
  r[5] = 0x05;                                     // the hat down-left
  s = decode(r);
  TEST_ASSERT_EQUAL_HEX16(FJ_CTL_DOWN | FJ_CTL_LEFT, fj_pad_controls(&s));
  rest(r);
  r[5] = 0xff;                                     // X A B Y, no hat
  r[6] = 0x33;                                     // L R Select Start
  s = decode(r);
  TEST_ASSERT_EQUAL_HEX16(FJ_CTL_A | FJ_CTL_B | FJ_CTL_X | FJ_CTL_Y | FJ_CTL_L | FJ_CTL_R | FJ_CTL_SELECT | FJ_CTL_START,
                          fj_pad_controls(&s));
  rest(r);
  r[5] = 0x2f; s = decode(r);
  TEST_ASSERT_EQUAL_HEX16(FJ_CTL_A, fj_pad_controls(&s));
  r[5] = 0x4f; s = decode(r);
  TEST_ASSERT_EQUAL_HEX16(FJ_CTL_B, fj_pad_controls(&s));
}

static uint32_t pressed_count(const uint8_t rows[8]) {
  uint32_t n = 0;
  for (uint32_t l = 0; l < 8; ++l) for (uint32_t b = 0; b < 5; ++b) n += !(rows[l] & (1 << b));
  return n;
}

void test_pad_keys_table(void) {
  uint8_t t[FJ_PAD_KEYS], rows[8];
  fj_pad_preset(0, t);   // Q A O P, Space; L Space; Select Enter
  fj_pad_keys_rows(0, t, rows);
  TEST_ASSERT_EQUAL_UINT32(0, pressed_count(rows));
  fj_pad_keys_rows(FJ_CTL_UP, t, rows);            // Q: line 2 bit 0
  TEST_ASSERT_EQUAL_HEX8(0xfe, rows[2]);
  TEST_ASSERT_EQUAL_UINT32(1, pressed_count(rows));
  fj_pad_keys_rows(FJ_CTL_DOWN, t, rows);          // A: line 1 bit 0
  TEST_ASSERT_EQUAL_HEX8(0xfe, rows[1]);
  fj_pad_keys_rows(FJ_CTL_LEFT, t, rows);          // O: line 5 bit 1
  TEST_ASSERT_EQUAL_HEX8(0xfd, rows[5]);
  fj_pad_keys_rows(FJ_CTL_RIGHT, t, rows);         // P: line 5 bit 0
  TEST_ASSERT_EQUAL_HEX8(0xfe, rows[5]);
  fj_pad_keys_rows(FJ_CTL_UP | FJ_CTL_RIGHT, t, rows);   // a diagonal: Q and P
  TEST_ASSERT_EQUAL_HEX8(0xfe, rows[2]);
  TEST_ASSERT_EQUAL_HEX8(0xfe, rows[5]);
  TEST_ASSERT_EQUAL_UINT32(2, pressed_count(rows));
  fj_pad_keys_rows(FJ_CTL_A | FJ_CTL_L, t, rows);  // two controls on Space: pressed once
  TEST_ASSERT_EQUAL_HEX8(0xfe, rows[7]);
  TEST_ASSERT_EQUAL_UINT32(1, pressed_count(rows));
  fj_pad_keys_rows(FJ_CTL_SELECT, t, rows);        // Enter: line 6 bit 0
  TEST_ASSERT_EQUAL_HEX8(0xfe, rows[6]);
  fj_pad_keys_rows(FJ_CTL_B | FJ_CTL_X | FJ_CTL_Y | FJ_CTL_R, t, rows);   // none
  TEST_ASSERT_EQUAL_UINT32(0, pressed_count(rows));
  fj_pad_keys_rows(FJ_CTL_START, t, rows);         // Start is never a key
  TEST_ASSERT_EQUAL_UINT32(0, pressed_count(rows));
  t[5] = FJ_KEY(0, 7);                             // not a key of the Spectrum: nothing
  fj_pad_keys_rows(FJ_CTL_B, t, rows);
  TEST_ASSERT_EQUAL_UINT32(0, pressed_count(rows));
  t[5] = FJ_KEY(7, 1);                             // Symbol Shift
  fj_pad_keys_rows(FJ_CTL_B, t, rows);
  TEST_ASSERT_EQUAL_HEX8(0xfd, rows[7]);
  // Cursor: 7 up, 6 down, 5 left, 8 right, 0 fire
  fj_pad_preset(1, t);
  fj_pad_keys_rows(FJ_CTL_UP, t, rows);   TEST_ASSERT_EQUAL_HEX8((uint8_t)~0x08, rows[4]);
  fj_pad_keys_rows(FJ_CTL_DOWN, t, rows); TEST_ASSERT_EQUAL_HEX8((uint8_t)~0x10, rows[4]);
  fj_pad_keys_rows(FJ_CTL_LEFT, t, rows); TEST_ASSERT_EQUAL_HEX8((uint8_t)~0x10, rows[3]);
  fj_pad_keys_rows(FJ_CTL_RIGHT, t, rows); TEST_ASSERT_EQUAL_HEX8((uint8_t)~0x04, rows[4]);
  fj_pad_keys_rows(FJ_CTL_A, t, rows);    TEST_ASSERT_EQUAL_HEX8((uint8_t)~0x01, rows[4]);
  TEST_ASSERT_EQUAL_STRING("7", fj_pad_key_name(t[0]));
  TEST_ASSERT_EQUAL_STRING("0", fj_pad_key_name(t[4]));
}

void test_pad_keys_names_and_steps(void) {
  // Stepping from none goes through all 40 keys once and back to none, each one a valid key with
  // its own name; stepping back is the other way round
  uint8_t seen[65] = {0};
  uint8_t k = FJ_KEY_NONE;
  for (uint32_t i = 0; i < 40; ++i) {
    const uint8_t n = fj_pad_key_step(k, 1);
    TEST_ASSERT_TRUE(fj_pad_key_valid(n));
    TEST_ASSERT_NOT_EQUAL(FJ_KEY_NONE, n);
    TEST_ASSERT_EQUAL_UINT8(k, fj_pad_key_step(n, -1));
    TEST_ASSERT_EQUAL_UINT8(0, seen[n]);
    seen[n] = 1;
    k = n;
  }
  TEST_ASSERT_EQUAL_UINT8(FJ_KEY_NONE, fj_pad_key_step(k, 1));
  TEST_ASSERT_EQUAL_STRING("A", fj_pad_key_name(fj_pad_key_step(FJ_KEY_NONE, 1)));
  TEST_ASSERT_EQUAL_STRING("Symbol Shift", fj_pad_key_name(fj_pad_key_step(FJ_KEY_NONE, -1)));
  TEST_ASSERT_EQUAL_STRING("Caps Shift", fj_pad_key_name(FJ_KEY(0, 0)));
  TEST_ASSERT_EQUAL_STRING("Enter", fj_pad_key_name(FJ_KEY(6, 0)));
  TEST_ASSERT_EQUAL_STRING("Space", fj_pad_key_name(FJ_KEY(7, 0)));
  TEST_ASSERT_EQUAL_STRING("-", fj_pad_key_name(FJ_KEY_NONE));
  // Valid: none and the 40 keys only
  uint32_t valid = 0;
  for (uint32_t v = 0; v < 256; ++v) valid += fj_pad_key_valid((uint8_t)v) ? 1 : 0;
  TEST_ASSERT_EQUAL_UINT32(41, valid);
  // The presets hold valid keys only
  uint8_t t[FJ_PAD_KEYS];
  for (uint32_t p = 0; p < FJ_PAD_PRESETS; ++p) {
    fj_pad_preset(p, t);
    for (uint32_t c = 0; c < FJ_PAD_KEYS; ++c) TEST_ASSERT_TRUE(fj_pad_key_valid(t[c]));
  }
}

// ---- The Retro Games joystick 1c59:0024

static fj_pad_state_t retro(uint8_t x, uint8_t y, uint8_t b5, uint8_t b6) {
  const uint8_t r[8] = { x, y, y, y, y, b5, b6, 0x40 };
  fj_pad_state_t s = { 0xaa, 0xaa, 0xaa };
  TEST_ASSERT_TRUE(fj_retro_decode(r, 8, &s));
  return s;
}

void test_retro_ids(void) {
  TEST_ASSERT_TRUE(fj_is_retro(0x1c59, 0x0024));
  TEST_ASSERT_FALSE(fj_is_retro(0x1c59, 0x0026));
  TEST_ASSERT_FALSE(fj_is_dragonrise(0x1c59, 0x0024));
  TEST_ASSERT_TRUE(fj_is_own_pad(0x1c59, 0x0024));
  TEST_ASSERT_TRUE(fj_is_own_pad(0x0079, 0x0006));
  TEST_ASSERT_FALSE(fj_is_own_pad(0x0079, 0x0024));
}

// Every report that was seen: rest, the directions, the diagonals, the eight buttons
void test_retro_seen(void) {
  static const struct { uint8_t r[8]; uint8_t joy, extra; uint16_t controls; } t[] = {
    {{0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x0f, 0x00, 0x40}, 0, 0, 0},
    {{0x7f, 0x00, 0x00, 0x00, 0x00, 0x0f, 0x00, 0x40}, FJ_JOY_UP, 0, FJ_CTL_UP},
    {{0x7f, 0xff, 0xff, 0xff, 0xff, 0x0f, 0x00, 0x40}, FJ_JOY_DOWN, 0, FJ_CTL_DOWN},
    {{0x00, 0x7f, 0x7f, 0x7f, 0x7f, 0x0f, 0x00, 0x40}, FJ_JOY_LEFT, 0, FJ_CTL_LEFT},
    {{0xff, 0x7f, 0x7f, 0x7f, 0x7f, 0x0f, 0x00, 0x40}, FJ_JOY_RIGHT, 0, FJ_CTL_RIGHT},
    {{0x00, 0x00, 0x00, 0x00, 0x00, 0x0f, 0x00, 0x40}, FJ_JOY_UP | FJ_JOY_LEFT, 0, FJ_CTL_UP | FJ_CTL_LEFT},
    {{0xff, 0x00, 0x00, 0x00, 0x00, 0x0f, 0x00, 0x40}, FJ_JOY_UP | FJ_JOY_RIGHT, 0, FJ_CTL_UP | FJ_CTL_RIGHT},
    {{0xff, 0xff, 0xff, 0xff, 0xff, 0x0f, 0x00, 0x40}, FJ_JOY_DOWN | FJ_JOY_RIGHT, 0, FJ_CTL_DOWN | FJ_CTL_RIGHT},
    {{0x00, 0xff, 0xff, 0xff, 0xff, 0x0f, 0x00, 0x40}, FJ_JOY_DOWN | FJ_JOY_LEFT, 0, FJ_CTL_DOWN | FJ_CTL_LEFT},
    {{0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x1f, 0x00, 0x40}, FJ_JOY_FIRE, 0, FJ_CTL_A},
    {{0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x2f, 0x00, 0x40}, FJ_JOY_FIRE, 0, FJ_CTL_B},
    {{0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x4f, 0x00, 0x40}, FJ_JOY_FIRE, 0, FJ_CTL_X},
    {{0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x8f, 0x00, 0x40}, FJ_JOY_FIRE, 0, FJ_CTL_Y},
    {{0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x0f, 0x01, 0x40}, 0, FJ_PAD_L, FJ_CTL_L},
    {{0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x0f, 0x02, 0x40}, 0, FJ_PAD_R, FJ_CTL_R},
    {{0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x0f, 0x04, 0x40}, 0, FJ_PAD_SELECT, FJ_CTL_SELECT},
    {{0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x0f, 0x08, 0x40}, 0, FJ_PAD_START, FJ_CTL_START},
  };
  for (uint32_t i = 0; i < sizeof(t) / sizeof(t[0]); ++i) {
    fj_pad_state_t s = { 0xaa, 0xaa, 0xaa };
    TEST_ASSERT_TRUE(fj_retro_decode(t[i].r, 8, &s));
    TEST_ASSERT_EQUAL_HEX8(t[i].joy, s.joy);
    TEST_ASSERT_EQUAL_HEX8(t[i].extra, s.extra);
    TEST_ASSERT_EQUAL_HEX16(t[i].controls, fj_pad_controls(&s));
    // The Sinclair ports: any of buttons 1 to 4 is fire
    if (t[i].joy == FJ_JOY_FIRE) TEST_ASSERT_EQUAL_HEX8(0xef, fj_joy_sinclair(s.joy, true));
    TEST_ASSERT_FALSE(fj_retro_decode(t[i].r, 6, &s));
  }
}

// Made up, not seen on the stick: a button with a direction, two buttons, the dead zone, a hat, the
// other bits of byte 6
void test_retro_made_up(void) {
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_DOWN | FJ_JOY_LEFT | FJ_JOY_FIRE, retro(0x00, 0xff, 0x1f, 0).joy);
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_FIRE, retro(0x7f, 0x7f, 0xff, 0).joy);
  TEST_ASSERT_EQUAL_HEX8(FJ_PAD_L | FJ_PAD_START, retro(0x7f, 0x7f, 0x0f, 0x09).extra);
  TEST_ASSERT_EQUAL_HEX8(0, retro(0x40, 0xc0, 0x0f, 0).joy);
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_LEFT | FJ_JOY_DOWN, retro(0x3f, 0xc1, 0x0f, 0).joy);
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_UP | FJ_JOY_LEFT, retro(0x7f, 0x7f, 0x07, 0).joy);
  TEST_ASSERT_EQUAL_HEX8(0, retro(0x7f, 0x7f, 0x0f, 0xf0).extra);
  TEST_ASSERT_EQUAL_HEX8(0, retro(0x7f, 0x7f, 0x0f, 0xf0).joy);
}

// "Button B": the joystick's button 2 is up and not fire, 1, 3 and 4 stay fire. Every place of the stick
// with every set of the four buttons, against the rule written out again
void test_retro_button_b(void) {
  const uint8_t axis[3] = { 0x00, 0x7f, 0xff };
  for (uint32_t x = 0; x < 3; ++x) for (uint32_t y = 0; y < 3; ++y) for (uint32_t b = 0; b < 16; ++b) {
    const fj_pad_state_t s = retro(axis[x], axis[y], (uint8_t)((b << 4) | 0x0f), 0);
    const uint8_t side = x == 0 ? FJ_JOY_LEFT : x == 2 ? FJ_JOY_RIGHT : 0;
    const uint8_t stick = y == 0 ? FJ_JOY_UP : y == 2 ? FJ_JOY_DOWN : 0;
    // Fire: as before
    TEST_ASSERT_EQUAL_HEX8(side | stick | (b ? FJ_JOY_FIRE : 0), s.joy);
    const bool jump = b & 2;
    const uint8_t fire = b & 0x0d ? FJ_JOY_FIRE : 0;
    TEST_ASSERT_EQUAL_HEX8(side | fire | (jump ? FJ_JOY_UP : stick), fj_pad_state_game(&s, FJ_PAD_B_UP, FJ_PAD_JUMP_B));
    TEST_ASSERT_EQUAL_HEX8(side | fire | (jump ? FJ_JOY_UP : stick & FJ_JOY_DOWN), fj_pad_state_game(&s, FJ_PAD_B_ONLY, FJ_PAD_JUMP_B));
  }
  // B alone on the Sinclair ports: up (keys 4 and 9), not fire
  const fj_pad_state_t s = retro(0x7f, 0x7f, 0x2f, 0);
  TEST_ASSERT_EQUAL_HEX8(0xf7, fj_joy_sinclair(fj_pad_state_game(&s, FJ_PAD_B_UP, FJ_PAD_JUMP_B), true));
  TEST_ASSERT_EQUAL_HEX8(0xfd, fj_joy_sinclair(fj_pad_state_game(&s, FJ_PAD_B_UP, FJ_PAD_JUMP_B), false));
  // The same moves of the DragonRise pad (its A and B) and of the joystick (1 and 2) give the game the same
  for (uint32_t x = 0; x < 3; ++x) for (uint32_t y = 0; y < 3; ++y) for (uint32_t b = 0; b < 4; ++b) {
    const uint8_t d[8] = { axis[x], axis[y], 0x7f, 0x7f, 0x7f, (uint8_t)((b << 5) | 0x0f), 0, 0 };
    fj_pad_state_t p;
    TEST_ASSERT_TRUE(fj_dragonrise_decode(d, 8, &p));
    const fj_pad_state_t q = retro(axis[x], axis[y], (uint8_t)((b << 4) | 0x0f), 0);
    TEST_ASSERT_EQUAL_HEX8(p.joy, q.joy);
    TEST_ASSERT_EQUAL_HEX8(fj_pad_state_game(&p, FJ_PAD_B_UP, FJ_PAD_JUMP_B), fj_pad_state_game(&q, FJ_PAD_B_UP, FJ_PAD_JUMP_B));
    TEST_ASSERT_EQUAL_HEX8(fj_pad_state_game(&p, FJ_PAD_B_ONLY, FJ_PAD_JUMP_B), fj_pad_state_game(&q, FJ_PAD_B_ONLY, FJ_PAD_JUMP_B));
  }
}

// "Button for up": each button of both devices, with every set of the seven others and every place of the
// stick: the button is up and nothing else, the others do what they do without the setting
static void jump_all(bool retro_stick) {
  const uint8_t axis[3] = { 0x00, 0x7f, 0xff };
  // Byte and bit of A, B, X, Y, L, R, Select, Start in the report
  static const uint8_t pad[8][2] = { {5, 0x20}, {5, 0x40}, {5, 0x10}, {5, 0x80}, {6, 0x01}, {6, 0x02}, {6, 0x10}, {6, 0x20} };
  static const uint8_t ret[8][2] = { {5, 0x10}, {5, 0x20}, {5, 0x40}, {5, 0x80}, {6, 0x01}, {6, 0x02}, {6, 0x04}, {6, 0x08} };
  static const uint8_t padFire[4] = { FJ_JOY_FIRE, FJ_JOY_FIRE, FJ_JOY_FIRE2, FJ_JOY_FIRE3 };
  for (uint8_t k = 0; k < FJ_PAD_JUMPS; ++k)
  for (uint32_t x = 0; x < 3; ++x) for (uint32_t y = 0; y < 3; ++y) for (uint32_t b = 0; b < 256; ++b) {
    uint8_t r[8] = { axis[x], axis[y], 0x7f, 0x7f, 0x7f, 0x0f, 0, 0 };
    uint8_t fire = 0;
    for (uint32_t i = 0; i < 8; ++i) if (b & (1u << i)) {
      const uint8_t* const at = retro_stick ? ret[i] : pad[i];
      r[at[0]] |= at[1];
      if (i < 4 && i != k) fire |= retro_stick ? FJ_JOY_FIRE : padFire[i];
    }
    fj_pad_state_t s;
    TEST_ASSERT_TRUE(retro_stick ? fj_retro_decode(r, 8, &s) : fj_dragonrise_decode(r, 8, &s));
    const uint16_t c = fj_pad_controls(&s);
    TEST_ASSERT_EQUAL_HEX16(b, c >> 4);   // (the names)
    const uint8_t side = x == 0 ? FJ_JOY_LEFT : x == 2 ? FJ_JOY_RIGHT : 0;
    const uint8_t ud = y == 0 ? FJ_JOY_UP : y == 2 ? FJ_JOY_DOWN : 0;
    const bool jump = b & (1u << k);
    TEST_ASSERT_EQUAL_HEX8(s.joy, fj_pad_state_game(&s, FJ_PAD_B_FIRE, k));
    TEST_ASSERT_EQUAL_HEX8(side | fire | (jump ? FJ_JOY_UP : ud), fj_pad_state_game(&s, FJ_PAD_B_UP, k));
    TEST_ASSERT_EQUAL_HEX8(side | fire | (jump ? FJ_JOY_UP : ud & FJ_JOY_DOWN), fj_pad_state_game(&s, FJ_PAD_B_ONLY, k));
    // Out of range: B
    if (k == FJ_PAD_JUMP_B) for (uint32_t v = FJ_PAD_JUMPS; v < 256; ++v) {
      TEST_ASSERT_EQUAL_HEX8(fj_pad_state_game(&s, FJ_PAD_B_UP, k), fj_pad_state_game(&s, FJ_PAD_B_UP, (uint8_t)v));
    }
  }
}
void test_jump_pad(void) { jump_all(false); }
void test_jump_retro(void) { jump_all(true); }

void test_jump_names(void) {
  static const char* const n[FJ_PAD_JUMPS] = { "A", "B", "X", "Y", "L", "R", "Select" };
  for (uint8_t k = 0; k < FJ_PAD_JUMPS; ++k) {
    TEST_ASSERT_EQUAL_STRING(n[k], fj_pad_jump_name(k));
    TEST_ASSERT_EQUAL_UINT8(k, fj_pad_jump_valid(k));
    TEST_ASSERT_EQUAL_STRING("Up", fj_pad_jump_mode_name(FJ_PAD_B_UP, k));
  }
  for (uint32_t v = FJ_PAD_JUMPS; v < 256; ++v) TEST_ASSERT_EQUAL_STRING("B", fj_pad_jump_name((uint8_t)v));
  TEST_ASSERT_EQUAL_STRING("Fire", fj_pad_jump_mode_name(FJ_PAD_B_FIRE, 1));
  TEST_ASSERT_EQUAL_STRING("Space", fj_pad_jump_mode_name(FJ_PAD_B_FIRE, 4));
  TEST_ASSERT_EQUAL_STRING("Enter", fj_pad_jump_mode_name(FJ_PAD_B_FIRE, 6));
}

// ---- Any other HID stick: pico-hid-host reads its descriptor and its reports

extern "C" uint32_t tuh_hid_millis(void) { return 1; }

// Five bytes of axes, a hat of 4 bits, 12 buttons: the usual cheap stick, with these usages
static tusb_hid_simple_joystick_t* stick(uint8_t a0, uint8_t a1, uint8_t a2, uint8_t a3, uint8_t a4) {
  const uint8_t d[] = {
    0x05, 0x01, 0x09, 0x04, 0xa1, 0x01, 0xa1, 0x02,
    0x75, 0x08, 0x95, 0x05, 0x15, 0x00, 0x26, 0xff, 0x00,
    0x09, a0, 0x09, a1, 0x09, a2, 0x09, a3, 0x09, a4, 0x81, 0x02,
    0x75, 0x04, 0x95, 0x01, 0x25, 0x07, 0x09, 0x39, 0x81, 0x42,
    0x75, 0x01, 0x95, 0x0c, 0x25, 0x01, 0x05, 0x09, 0x19, 0x01, 0x29, 0x0c, 0x81, 0x02,
    0xc0, 0xc0
  };
  tuh_hid_free_simple_joysticks();
  tuh_hid_joystick_parse_report_descriptor(d, sizeof(d), 1, 0);
  tusb_hid_simple_joystick_t* j = tuh_hid_get_simple_joystick(1, 0, 0);
  TEST_ASSERT_NOT_NULL(j);
  return j;
}

// As FruitJamInput.cpp fj_generic
static uint8_t generic(tusb_hid_simple_joystick_t* j, uint8_t x, uint8_t y, uint8_t b5) {
  const uint8_t r[8] = { x, y, y, y, y, b5, 0x00, 0x40 };
  tusb_hid_simple_joystick_process_report(j, r, 8);
  ZxSpectrumHidJoystick hid;
  return fj_generic_joy(hid.getjoystate(j), j->buttons.length != 0);
}

void test_generic_fire(void) {
  tusb_hid_simple_joystick_t* j = stick(0x30, 0x31, 0x32, 0x32, 0x35);   // X Y Z Z Rz
  TEST_ASSERT_EQUAL_HEX8(0, generic(j, 0x7f, 0x7f, 0x0f));
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_BT0 | FJ_JOY_FIRE, generic(j, 0x7f, 0x7f, 0x1f));   // button 1
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_FIRE, generic(j, 0x7f, 0x7f, 0x2f));                // button 2
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_FIRE2, generic(j, 0x7f, 0x7f, 0x4f));
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_FIRE3, generic(j, 0x7f, 0x7f, 0x8f));
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_LEFT | FJ_JOY_UP | FJ_JOY_FIRE, generic(j, 0x00, 0x00, 0x2f));
  // An Xbox type pad (no buttons in a descriptor) is as before
  TEST_ASSERT_EQUAL_HEX8(FJ_JOY_BT0, fj_generic_joy(FJ_JOY_BT0, false));
}

// "Button for up" on such a stick: its button by the number is up and nothing else, the others as they were
void test_generic_jump(void) {
  tusb_hid_simple_joystick_t* j = stick(0x30, 0x31, 0x32, 0x32, 0x35);
  const uint8_t axis[3] = { 0x00, 0x7f, 0xff };
  for (uint8_t k = 0; k < FJ_PAD_JUMPS; ++k)
  for (uint32_t x = 0; x < 3; ++x) for (uint32_t y = 0; y < 3; ++y) for (uint32_t b = 0; b < 256; ++b) {
    const uint8_t r[8] = { axis[x], axis[y], 0x7f, 0x7f, 0x7f, (uint8_t)((b << 4) | 0x0f), (uint8_t)(b >> 4), 0 };
    tusb_hid_simple_joystick_process_report(j, r, 8);
    ZxSpectrumHidJoystick hid;
    const uint8_t g = fj_generic_joy(hid.getjoystate(j), true);
    const uint16_t c = fj_generic_controls(j->values.buttons);
    const bool jump = b & (1u << k);
    // As if the button were not there, and then up
    const uint32_t n = b & ~(1u << k);
    uint8_t want = (uint8_t)(g & 0x0f);
    if (n & 1) want |= FJ_JOY_BT0 | FJ_JOY_FIRE;
    if (n & 2) want |= FJ_JOY_FIRE;
    if (n & 4) want |= FJ_JOY_FIRE2;
    if (n & 8) want |= FJ_JOY_FIRE3;
    const uint8_t up = (uint8_t)((want | FJ_JOY_UP) & ~FJ_JOY_DOWN);
    TEST_ASSERT_EQUAL_HEX8(g, fj_pad_jump(g, c, FJ_DEV_GENERIC, FJ_PAD_B_FIRE, k));
    TEST_ASSERT_EQUAL_HEX8(jump ? up : want, fj_pad_jump(g, c, FJ_DEV_GENERIC, FJ_PAD_B_UP, k));
    TEST_ASSERT_EQUAL_HEX8(jump ? up : want & ~FJ_JOY_UP, fj_pad_jump(g, c, FJ_DEV_GENERIC, FJ_PAD_B_ONLY, k));
  }
}

// X named four times, then Y: the first X counts (with the last one, left and right gave nothing and
// up gave up and left)
void test_generic_first_x_and_y(void) {
  for (uint32_t k = 0; k < 2; ++k) {
    tusb_hid_simple_joystick_t* j = k ? stick(0x30, 0x31, 0x31, 0x31, 0x31) : stick(0x30, 0x30, 0x30, 0x30, 0x31);
    TEST_ASSERT_EQUAL_UINT16(0, j->axis_x1.start);
    TEST_ASSERT_EQUAL_UINT16(k ? 8 : 32, j->axis_y1.start);
    TEST_ASSERT_EQUAL_HEX8(0, generic(j, 0x7f, 0x7f, 0x0f));
    TEST_ASSERT_EQUAL_HEX8(FJ_JOY_LEFT, generic(j, 0x00, 0x7f, 0x0f));
    TEST_ASSERT_EQUAL_HEX8(FJ_JOY_RIGHT, generic(j, 0xff, 0x7f, 0x0f));
    TEST_ASSERT_EQUAL_HEX8(FJ_JOY_UP, generic(j, 0x7f, 0x00, 0x0f));
    TEST_ASSERT_EQUAL_HEX8(FJ_JOY_DOWN, generic(j, 0x7f, 0xff, 0x0f));
  }
}

// "Fire button: Tap". Four looks at the buttons in each frame; what is held is a string of the looks, one
// character each: the buttons A, B, X, Y as the bits of a digit. Gives the frames with fire (bit j) of 40 as
// '1', and checks that a tap is on for whole frames.
static void taps(const char* looks, uint8_t dev, uint32_t j, char* out) {
  uint8_t tap[4] = { 0, 0, 0, 0 };
  uint16_t held = 0;
  const uint32_t n = (uint32_t)strlen(looks);
  for (uint32_t f = 0; f < 40; ++f) {
    for (uint32_t i = 0; f && i < 4; ++i) fj_tap_frame(&tap[i]);
    out[f] = fj_tap_on(tap[j]) ? '1' : '0';
    for (uint32_t q = 0; q < 4; ++q) {
      const uint32_t l = f * 4 + q;
      const uint8_t c = l < n ? looks[l] : '0';
      const uint8_t bits = fj_fire_bits(dev, fj_tap_new(&held, (uint8_t)(c <= '9' ? c - '0' : c - 'a' + 10), q == 0));
      for (uint32_t i = 0; i < 4; ++i) if (bits & (0x10 << i)) fj_tap_press(&tap[i]);
      TEST_ASSERT_EQUAL_INT(out[f] == '1', fj_tap_on(tap[j]));
    }
  }
  out[40] = 0;
}

static uint32_t count(const char* s) { uint32_t n = 0; while (*s) n += *s++ == '1'; return n; }

// Any length of a press, from one look to 25 frames, at any place in a frame: three frames, from the next one on
void test_tap_length(void) {
  for (uint32_t at = 0; at < 8; ++at) for (uint32_t len = 1; len <= 100; ++len) {
    char l[161], o[41], w[41];
    memset(l, '0', 160);
    l[160] = 0;
    memset(l + at, '1', len);
    memset(w, '0', 40);
    w[40] = 0;
    memset(w + at / 4 + 1, '1', FJ_TAP_FRAMES);
    taps(l, FJ_DEV_RETRO, 0, o);
    TEST_ASSERT_EQUAL_STRING(w, o);
  }
}

void test_tap_twice(void) {
  char o[41];
  // Pressed, let go for a whole frame, pressed again: two taps, two frames between
  taps("1111" "0000" "1111", FJ_DEV_RETRO, 0, o);
  TEST_ASSERT_EQUAL_STRING_LEN("0111001110000000", o, 16);
  // After the first tap: from the next frame
  taps("1100" "0000" "0000" "0000" "0000" "0000" "0100", FJ_DEV_RETRO, 0, o);
  TEST_ASSERT_EQUAL_STRING_LEN("0111000111000000", o, 16);
  // In the gap: the gap is kept
  taps("1100" "0000" "0000" "0000" "0100", FJ_DEV_RETRO, 0, o);
  TEST_ASSERT_EQUAL_STRING_LEN("0111001110000000", o, 16);
  // Many while a tap is on: one is kept
  taps("1000" "0000" "1000" "0000" "1000", FJ_DEV_RETRO, 0, o);
  TEST_ASSERT_EQUAL_UINT32(2 * FJ_TAP_FRAMES, count(o));
}

// A contact that opens for less than a frame is no second press
void test_tap_bounce(void) {
  char o[41];
  taps("1011" "1111" "1101" "1110" "0111" "1111", FJ_DEV_RETRO, 0, o);
  TEST_ASSERT_EQUAL_STRING_LEN("0111000000000000", o, 16);
}

// Another button that is the same fire, pressed while the first is held: a tap of its own, after the first one
// or beside it as the bits are
void test_tap_other_button(void) {
  char o[41];
  taps("1111" "3333" "3333" "1111" "1111", FJ_DEV_RETRO, 0, o);
  TEST_ASSERT_EQUAL_STRING_LEN("0111001110000000", o, 16);
  taps("1111" "5555" "5555" "5555" "5555", FJ_DEV_PAD, 0, o);   // A, then X
  TEST_ASSERT_EQUAL_STRING_LEN("0111000000000000", o, 16);
  taps("1111" "5555" "5555" "5555" "5555", FJ_DEV_PAD, 1, o);
  TEST_ASSERT_EQUAL_STRING_LEN("0011100000000000", o, 16);
}

// Which bits a button has are those of the button held
void test_fire_bits(void) {
  for (uint32_t b = 0; b < 16; ++b) {
    uint8_t r[8];
    rest(r);
    r[5] = (uint8_t)(0x0f | (b & 1 ? 0x20 : 0) | (b & 2 ? 0x40 : 0) | (b & 4 ? 0x10 : 0) | (b & 8 ? 0x80 : 0));
    fj_pad_state_t s = decode(r);
    TEST_ASSERT_EQUAL_HEX8(b, fj_pad_controls(&s) >> 4);
    TEST_ASSERT_EQUAL_HEX8(s.joy & 0xf0, fj_fire_bits(FJ_DEV_PAD, (uint8_t)b));
    r[5] = (uint8_t)(0x0f | b << 4);
    TEST_ASSERT_TRUE(fj_retro_decode(r, 8, &s));
    TEST_ASSERT_EQUAL_HEX8(b, fj_pad_controls(&s) >> 4);
    TEST_ASSERT_EQUAL_HEX8(s.joy & 0xf0, fj_fire_bits(FJ_DEV_RETRO, (uint8_t)b));
    TEST_ASSERT_EQUAL_HEX8(b << 4, fj_fire_bits(FJ_DEV_BITS, (uint8_t)b));
  }
}

// The type Keys: the buttons with the key of A
void test_fire_keys(void) {
  uint8_t t[FJ_PAD_KEYS];
  fj_pad_preset(0, t);
  TEST_ASSERT_EQUAL_HEX16(FJ_CTL_A | FJ_CTL_L, fj_fire_keys(t));   // Space
  fj_pad_preset(1, t);
  TEST_ASSERT_EQUAL_HEX16(FJ_CTL_A, fj_fire_keys(t));
  t[0] = t[4];   // (a direction is none, also with that key)
  t[6] = t[4];
  TEST_ASSERT_EQUAL_HEX16(FJ_CTL_A | FJ_CTL_X, fj_fire_keys(t));
  t[4] = FJ_KEY_NONE;
  TEST_ASSERT_EQUAL_HEX16(0, fj_fire_keys(t));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_rest);
  RUN_TEST(test_short_report);
  RUN_TEST(test_stick);
  RUN_TEST(test_hat);
  RUN_TEST(test_hat_and_stick_never_both_ways);
  RUN_TEST(test_buttons);
  RUN_TEST(test_is_dragonrise);
  RUN_TEST(test_sinclair);
  RUN_TEST(test_pad_b_up);
  RUN_TEST(test_pad_b_only);
  RUN_TEST(test_pad_controls);
  RUN_TEST(test_pad_keys_table);
  RUN_TEST(test_pad_keys_names_and_steps);
  RUN_TEST(test_retro_ids);
  RUN_TEST(test_retro_seen);
  RUN_TEST(test_retro_made_up);
  RUN_TEST(test_retro_button_b);
  RUN_TEST(test_generic_fire);
  RUN_TEST(test_jump_pad);
  RUN_TEST(test_jump_retro);
  RUN_TEST(test_jump_names);
  RUN_TEST(test_generic_jump);
  RUN_TEST(test_generic_first_x_and_y);
  RUN_TEST(test_tap_length);
  RUN_TEST(test_tap_twice);
  RUN_TEST(test_tap_bounce);
  RUN_TEST(test_tap_other_button);
  RUN_TEST(test_fire_bits);
  RUN_TEST(test_fire_keys);
  return UNITY_END();
}
