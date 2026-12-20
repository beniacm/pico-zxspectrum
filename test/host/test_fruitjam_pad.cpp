// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// The decoding of the reports of the DragonRise pad of the Fruit Jam build (FruitJamPad.h),
// with made-up reports, and the Sinclair joystick ports.
#include "unity.h"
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
  return UNITY_END();
}
