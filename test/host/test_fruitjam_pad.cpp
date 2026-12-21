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
  return UNITY_END();
}
