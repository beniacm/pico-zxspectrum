// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// The rows of the keyboard as a program reads them at port FE (ZxSpectrumKeyboard.h), with the
// Sinclair joysticks in them: 1 to 5 in the row of A11, 6 to 0 in the row of A12, in any read that
// has the row, also with others.
#include "unity.h"
#include "ZxSpectrumKeyboard.h"

void setUp(void) {}
void tearDown(void) {}

template <class T> class Stick : public T {
public:
  uint8_t l = 0xff, r = 0xff;
  uint8_t kempston() { return 0x1f; }
  uint8_t sinclairL() { return l; }
  uint8_t sinclairR() { return r; }
  bool isConnectedL() { return true; }
  bool isConnectedR() { return true; }
  uint8_t joy1() { return 0; }
};
class Joystick : public Stick<ZxSpectrumJoystick> {};
class Mouse : public Stick<ZxSpectrumMouse> {
public:
  uint8_t buttons() { return 0xff; }
  uint8_t xAxis() { return 0; }
  uint8_t yAxis() { return 0; }
  bool isMounted() { return true; }
  void reset() {}
};

static const ZxSpectrumJoystickMode sinclair[2] = { ZxSpectrumJoystickModeSinclairLR, ZxSpectrumJoystickModeSinclairRL };

// The reads by name, for both types: fire of the left one is key 5 (bit 4), of the right one key 0 (bit 0)
void test_named_reads(void) {
  Joystick j;
  ZxSpectrumKeyboard k(&j, 0);
  for (int m = 0; m < 2; ++m) {
    j.mode(sinclair[m]);
    j.l = j.r = 0xff;
    static const int all[] = { 0xf7fe, 0xeffe, 0x00fe, 0xe7fe, 0xfefe, 0x7ffe, 0xfffe };
    for (int a : all) TEST_ASSERT_EQUAL_HEX8(0xff, k.read(a));
    j.l = 0xef;
    TEST_ASSERT_EQUAL_HEX8(0xef, k.read(0xf7fe));
    TEST_ASSERT_EQUAL_HEX8(0xff, k.read(0xeffe));
    TEST_ASSERT_EQUAL_HEX8(0xef, k.read(0x00fe));
    TEST_ASSERT_EQUAL_HEX8(0xef, k.read(0xe7fe));
    j.r = 0xfe;
    TEST_ASSERT_EQUAL_HEX8(0xef, k.read(0xf7fe));
    TEST_ASSERT_EQUAL_HEX8(0xfe, k.read(0xeffe));
    TEST_ASSERT_EQUAL_HEX8(0xee, k.read(0x00fe));
    TEST_ASSERT_EQUAL_HEX8(0xee, k.read(0xe7fe));
    // Rows without a joystick, and no row at all
    TEST_ASSERT_EQUAL_HEX8(0xff, k.read(0xfefe));
    TEST_ASSERT_EQUAL_HEX8(0xff, k.read(0x7ffe));
    TEST_ASSERT_EQUAL_HEX8(0xff, k.read(0xfffe));
    j.l = 0xff;
    TEST_ASSERT_EQUAL_HEX8(0xfe, k.read(0x00fe));
  }
}

// Every choice of rows, with a key held in each: what is read is all that the rows have; the
// joystick (or the mouse as one) adds to its row what the keys 1 to 0 would, in no type but Sinclair
void test_all_rows(void) {
  Joystick j;
  Mouse m;
  j.l = 0xfd; j.r = 0xf7; m.l = 0xfb; m.r = 0xef;
  for (int type = 0; type < 3; ++type) for (int held = 0; held < 9; ++held) {
    ZxSpectrumKeyboard k(&j, &m);
    const ZxSpectrumJoystickMode mode = type ? sinclair[type - 1] : ZxSpectrumJoystickModeKempston;
    j.mode(mode);
    m.mode(mode);
    if (held < 8) k.press(held, 0x01);
    for (int rows = 0; rows < 256; ++rows) {
      uint8_t want = 0xff;
      if (held < 8 && (rows & (1 << held))) want &= 0xfe;
      if (type && (rows & 0x08)) want &= 0xfd & 0xfb;
      if (type && (rows & 0x10)) want &= 0xf7 & 0xef;
      TEST_ASSERT_EQUAL_HEX8(want, k.read((~rows & 0xff) << 8 | 0xfe));
    }
  }
}

void test_no_joystick(void) {
  ZxSpectrumKeyboard k(0, 0);
  k.press(4, 0x01);
  TEST_ASSERT_EQUAL_HEX8(0xfe, k.read(0x00fe));
  TEST_ASSERT_EQUAL_HEX8(0xff, k.read(0xf7fe));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_named_reads);
  RUN_TEST(test_all_rows);
  RUN_TEST(test_no_joystick);
  return UNITY_END();
}
