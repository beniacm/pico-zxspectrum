// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// The settings file of the Next image (ZxSpectrumSettings.cpp, ZxSpectrumFileSettings.cpp as they are): files of
// all the sizes that earlier images saved, the button for up (padJump) and the fire button (padFire)
#include "unity.h"
#include "ZxSpectrumFileSettings.h"
#include "FruitJamPad.h"
#include <string.h>
#include <stdio.h>

static const char* const NAME = "./settings_test.config";
static SdCardFatFsSpi card;
void setUp(void) { remove(NAME); }
void tearDown(void) { remove(NAME); }

static void put(const void* b, uint32_t n) { FILE* f = fopen(NAME, "wb"); TEST_ASSERT_NOT_NULL(f); fwrite(b, 1, n, f); fclose(f); }
static uint32_t get(uint8_t* b, uint32_t n) { FILE* f = fopen(NAME, "rb"); TEST_ASSERT_NOT_NULL(f); n = (uint32_t)fread(b, 1, n, f); fclose(f); return n; }
// (mouseJoystickMode is not one of the defaults: it has to be a value of its type before)
static bool load(ZxSpectrumSettingValues* v) {
  memset(v, 0xee, sizeof(*v));
  v->mouseJoystickMode = ZxSpectrumJoystickModeKempston;
  ZxSpectrumFileSettings s(&card, ".", "settings_test.config");
  return s.load(v);
}
static bool save(ZxSpectrumSettingValues* v) { ZxSpectrumFileSettings s(&card, ".", "settings_test.config"); return s.save(v); }

// What an image saved: Sinclair, "Up, stick up off", Keys on, B of the table on M
static void old_values(ZxSpectrumSettingValues* v) {
  ZxSpectrumSettings().defaults(v);
  v->volume = 0x80;
  v->joystickMode = ZxSpectrumJoystickModeSinclairLR;
  v->mouseJoystickMode = ZxSpectrumJoystickModeSinclairRL;
  v->padB = 1;
  v->padBOnly[0] = ZX_SPECTRUM_PAD_B_ONLY_1;
  v->padBOnly[1] = ZX_SPECTRUM_PAD_B_ONLY_2;
  v->padKeys = 1;
  v->padKeyTable[5] = FJ_KEY(7, 2);
}

void test_no_file(void) {
  ZxSpectrumSettingValues v;
  TEST_ASSERT_FALSE(load(&v));
  TEST_ASSERT_EQUAL_UINT8(0, v.padB);
  TEST_ASSERT_EQUAL_UINT8(FJ_PAD_JUMP_B, v.padJump);
  TEST_ASSERT_EQUAL_UINT8(0, v.padFire);
}

// The files of next9 to next21 (28 bytes), next7 and next8 (16), next6 (12): all that they hold, and B
void test_old_files(void) {
  static const uint32_t sizes[3] = { 28, 16, 12 };
  for (uint32_t i = 0; i < 3; ++i) {
    ZxSpectrumSettingValues o, v;
    old_values(&o);
    o.padJump = 5;   // (not in the file)
    o.padFire = 1;
    put(&o, sizes[i]);
    TEST_ASSERT_TRUE(load(&v));
    TEST_ASSERT_EQUAL_UINT32(0x80, v.volume);
    TEST_ASSERT_EQUAL_INT(ZxSpectrumJoystickModeSinclairLR, v.joystickMode);
    TEST_ASSERT_EQUAL_UINT8(sizes[i] >= 16 ? 1 : 0, v.padB);
    TEST_ASSERT_EQUAL_HEX8(sizes[i] >= 16 ? ZX_SPECTRUM_PAD_B_ONLY_1 : 0, v.padBOnly[0]);
    TEST_ASSERT_EQUAL_UINT8(sizes[i] >= 28 ? 1 : 0, v.padKeys);
    TEST_ASSERT_EQUAL_UINT8(sizes[i] >= 28 ? FJ_KEY(7, 2) : FJ_KEY_NONE, v.padKeyTable[5]);
    TEST_ASSERT_EQUAL_UINT8(FJ_PAD_JUMP_B, v.padJump);
    TEST_ASSERT_EQUAL_UINT8(0, v.padFire);
  }
}

// Byte 29: 1 is Tap, anything else Hold (next22 saves 0); the other bytes stay as next22 has them
void test_fire_button(void) {
  for (uint32_t f = 0; f < 256; ++f) {
    ZxSpectrumSettingValues o, v;
    old_values(&o);
    o.padJump = 3;
    uint8_t b[64];
    memcpy(b, &o, sizeof(o));
    b[29] = (uint8_t)f;
    put(b, sizeof(o));
    TEST_ASSERT_TRUE(load(&v));
    TEST_ASSERT_EQUAL_UINT8(f == 1 ? 1 : 0, v.padFire);
    TEST_ASSERT_EQUAL_UINT8(3, v.padJump);
    TEST_ASSERT_TRUE(save(&v));
    TEST_ASSERT_EQUAL_UINT32(32, get(b, sizeof(b)));
    TEST_ASSERT_EQUAL_UINT8(f == 1 ? 1 : 0, b[29]);
    o.padFire = b[29];
    TEST_ASSERT_EQUAL_MEMORY(&o, b, 32);
  }
}

// Each button is saved and read again, and the first 28 bytes are those of next9 to next21
void test_each_button(void) {
  for (uint8_t j = 0; j < FJ_PAD_JUMPS; ++j) {
    ZxSpectrumSettingValues o, v;
    old_values(&o);
    o.padJump = j;
    TEST_ASSERT_TRUE(save(&o));
    uint8_t f[64];
    TEST_ASSERT_EQUAL_UINT32(32, get(f, sizeof(f)));
    TEST_ASSERT_EQUAL_UINT8(j, f[28]);
    ZxSpectrumSettingValues w;
    old_values(&w);
    TEST_ASSERT_EQUAL_MEMORY(&w, f, 28);
    TEST_ASSERT_TRUE(load(&v));
    TEST_ASSERT_EQUAL_UINT8(j, v.padJump);
  }
}

void test_out_of_range(void) {
  for (uint32_t j = FJ_PAD_JUMPS; j < 256; ++j) {
    ZxSpectrumSettingValues o, v;
    old_values(&o);
    o.padJump = (uint8_t)j;
    put(&o, sizeof(o));
    TEST_ASSERT_TRUE(load(&v));
    TEST_ASSERT_EQUAL_UINT8(FJ_PAD_JUMP_B, v.padJump);
    TEST_ASSERT_EQUAL_UINT8(1, v.padB);
  }
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_no_file);
  RUN_TEST(test_old_files);
  RUN_TEST(test_each_button);
  RUN_TEST(test_out_of_range);
  RUN_TEST(test_fire_button);
  return UNITY_END();
}
