// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// The tapes built into the firmware: the table, the lookup by name, the stream that reads them
// and the search for the header that LOAD looks for, which the tape traps use.
#include "unity.h"
#include <string.h>
#include "ZxSpectrumBuiltinTapes.h"
#include "ZxSpectrumTape.h"

void setUp(void) {}
void tearDown(void) {}

// What LOAD "name" CODE (type 3) or LOAD "name" (type 0) looks for
static void wanted(uint8_t* want, uint8_t type, const char* name) {
  want[0] = type;
  memset(want + 1, ' ', 10);
  memcpy(want + 1, name, strlen(name));
}

static bool has(const ZxSpectrumBuiltinTape* t, uint8_t type, const char* name) {
  uint8_t want[11];
  wanted(want, type, name);
  ZxSpectrumMemInputStream is(t->data, t->length);
  return zx_spectrum_tape_has_header(&is, want);
}

void test_table(void) {
  TEST_ASSERT_EQUAL_UINT32(2, zx_spectrum_builtin_tapes());
  TEST_ASSERT_EQUAL_STRING("nextlib.tap", zx_spectrum_builtin_tape(0u)->name);
  TEST_ASSERT_EQUAL_STRING("nextdemo.tap", zx_spectrum_builtin_tape(1u)->name);
  TEST_ASSERT_NULL(zx_spectrum_builtin_tape(2u));
  for (uint32_t i = 0; i < zx_spectrum_builtin_tapes(); ++i) TEST_ASSERT_TRUE(zx_spectrum_builtin_tape(i)->length > 100);
}

void test_lookup_by_name(void) {
  TEST_ASSERT_EQUAL_PTR(zx_spectrum_builtin_tape(0u), zx_spectrum_builtin_tape("nextlib.tap"));
  TEST_ASSERT_EQUAL_PTR(zx_spectrum_builtin_tape(0u), zx_spectrum_builtin_tape("NextLib.TAP"));
  TEST_ASSERT_EQUAL_PTR(zx_spectrum_builtin_tape(1u), zx_spectrum_builtin_tape("nextdemo.tap"));
  TEST_ASSERT_NULL(zx_spectrum_builtin_tape("nextli.tap"));
  TEST_ASSERT_NULL(zx_spectrum_builtin_tape("nextlib.ta"));
  TEST_ASSERT_NULL(zx_spectrum_builtin_tape("nextlib.tapx"));
  TEST_ASSERT_NULL(zx_spectrum_builtin_tape("nextlib"));
  TEST_ASSERT_NULL(zx_spectrum_builtin_tape(""));
}

// LOAD "nextlib" becomes the file name nextlib.tap, as for the SD card
void test_file_name(void) {
  uint8_t want[11];
  char name[ZX_SPECTRUM_TAPE_FILE_NAME];
  wanted(want, 3, "nextlib");
  zx_spectrum_tape_file_name(want + 1, name);
  TEST_ASSERT_EQUAL_PTR(zx_spectrum_builtin_tape(0u), zx_spectrum_builtin_tape(name));
  wanted(want, 0, "NEXTDEMO");
  zx_spectrum_tape_file_name(want + 1, name);
  TEST_ASSERT_EQUAL_PTR(zx_spectrum_builtin_tape(1u), zx_spectrum_builtin_tape(name));
}

void test_headers(void) {
  const ZxSpectrumBuiltinTape* lib = zx_spectrum_builtin_tape("nextlib.tap");
  const ZxSpectrumBuiltinTape* demo = zx_spectrum_builtin_tape("nextdemo.tap");
  TEST_ASSERT_TRUE(has(lib, 0, "nextlib"));     // the loader
  TEST_ASSERT_TRUE(has(lib, 3, "nextlib"));     // the code
  TEST_ASSERT_FALSE(has(lib, 0, "nextdemo"));
  TEST_ASSERT_FALSE(has(lib, 1, "nextlib"));    // no number array
  TEST_ASSERT_FALSE(has(lib, 3, "nextli"));
  TEST_ASSERT_TRUE(has(demo, 0, "nextdemo"));
  TEST_ASSERT_TRUE(has(demo, 3, "nextlib"));    // the demo has the library after it
}

// The blocks: header, data, header, data, with good parity, and the code loads at 61440
void test_blocks(void) {
  for (uint32_t t = 0; t < zx_spectrum_builtin_tapes(); ++t) {
    const ZxSpectrumBuiltinTape* tape = zx_spectrum_builtin_tape(t);
    uint32_t pos = 0, n = 0;
    uint32_t dataLength = 0;
    while (pos < tape->length) {
      TEST_ASSERT_TRUE(pos + 2 <= tape->length);
      const uint32_t len = tape->data[pos] | (tape->data[pos + 1] << 8);
      const uint8_t* b = tape->data + pos + 2;
      TEST_ASSERT_TRUE(pos + 2 + len <= tape->length);
      uint8_t parity = 0;
      for (uint32_t i = 0; i < len; ++i) parity ^= b[i];
      TEST_ASSERT_EQUAL_HEX8(0, parity);
      if ((n & 1) == 0) {
        TEST_ASSERT_EQUAL_UINT32(19, len);
        TEST_ASSERT_EQUAL_HEX8(0, b[0]);
        TEST_ASSERT_EQUAL_HEX8(n == 0 ? 0 : 3, b[1]);
        dataLength = b[12] | (b[13] << 8);
        if (n == 2) TEST_ASSERT_EQUAL_UINT32(61440, b[14] | (b[15] << 8));
      }
      else {
        TEST_ASSERT_EQUAL_HEX8(0xFF, b[0]);
        TEST_ASSERT_EQUAL_UINT32(dataLength + 2, len);
      }
      pos += 2 + len;
      ++n;
    }
    TEST_ASSERT_EQUAL_UINT32(tape->length, pos);
    TEST_ASSERT_EQUAL_UINT32(4, n);
  }
}

void test_stream(void) {
  const uint8_t d[5] = { 1, 2, 3, 4, 5 };
  ZxSpectrumMemInputStream is(d, 5);
  uint8_t b[8];
  TEST_ASSERT_EQUAL_INT32(1, is.readByte());
  TEST_ASSERT_EQUAL_INT32(3, is.read(b, 3));
  TEST_ASSERT_EQUAL_UINT8(4, b[2]);
  TEST_ASSERT_EQUAL_UINT32(4, is.pos());
  TEST_ASSERT_FALSE(is.end());
  TEST_ASSERT_EQUAL_INT32(1, is.read(b, 8));
  TEST_ASSERT_TRUE(is.end());
  TEST_ASSERT_EQUAL_INT32(-1, is.readByte());
  TEST_ASSERT_EQUAL_INT32(-1, is.read(b, 1));
  TEST_ASSERT_EQUAL_INT32(-1, is.seek(6));
  TEST_ASSERT_EQUAL_INT32(0, is.seek(1));
  TEST_ASSERT_EQUAL_INT32(2, is.readByte());
  TEST_ASSERT_EQUAL_INT32(-1, is.rseek(-3));
  TEST_ASSERT_EQUAL_INT32(0, is.rseek(-2));
  TEST_ASSERT_EQUAL_INT32(1, is.readByte());
  TEST_ASSERT_EQUAL_INT32(-1, is.rseek(5));
  uint32_t v = 0;
  is.seek(0);
  TEST_ASSERT_EQUAL_INT32(2, is.decodeLsbf(&v, 2));
  TEST_ASSERT_EQUAL_UINT32(0x0201, v);
}

// A cut or broken .tap: no header is found and nothing is read outside of it
void test_broken_tapes(void) {
  const ZxSpectrumBuiltinTape* lib = zx_spectrum_builtin_tape("nextlib.tap");
  uint8_t want[11];
  wanted(want, 3, "nextlib");
  for (uint32_t cut = 0; cut < 64; ++cut) {
    ZxSpectrumMemInputStream is(lib->data, cut);
    TEST_ASSERT_FALSE(zx_spectrum_tape_has_header(&is, want));
  }
  const uint8_t empty[4] = { 0, 0, 0xFF, 0xFF };
  ZxSpectrumMemInputStream is(empty, 4);
  TEST_ASSERT_FALSE(zx_spectrum_tape_has_header(&is, want));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_table);
  RUN_TEST(test_lookup_by_name);
  RUN_TEST(test_file_name);
  RUN_TEST(test_headers);
  RUN_TEST(test_blocks);
  RUN_TEST(test_stream);
  RUN_TEST(test_broken_tapes);
  return UNITY_END();
}
