// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// The decoding of the reports of the DragonRise pad of the Fruit Jam build (FruitJamPad.h),
// with made-up reports, and the Sinclair joystick ports.
#include "unity.h"
// The setting "Pad B" of the Next image (FJ_PAD_B_SETTING is on with ZX_SPECTRUM_NEXT); the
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

// The setting "Pad B: Up": B is up and not fire, A stays fire, B wins over the stick's down
static uint8_t b_up(const uint8_t r[8]) {
  const fj_pad_state_t s = decode(r);
  return fj_pad_b_up(s.joy, s.ab);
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

// The setting "Pad B: Up, stick up off": B is the only up; the menu (the bits as decoded) unchanged
static uint8_t b_only(const uint8_t r[8]) {
  const fj_pad_state_t s = decode(r);
  return fj_pad_b_only(s.joy, s.ab);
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
  return UNITY_END();
}
