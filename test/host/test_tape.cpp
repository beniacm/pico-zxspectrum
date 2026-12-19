#include "unity.h"
#include <string.h>
#include <string>
#include "ZxSpectrumTape.h"
#include "tape_vectors.h"

void setUp(void) {}
void tearDown(void) {}

static uint8_t mem[0x10000];

static ZxSpectrumTapeRegs load(const TapeVector& v) {
  memset(mem, 0, sizeof(mem));
  memcpy(mem + 0x9100, v.pre, v.preLength);
  ZxSpectrumTapeRegs r = {};
  r.a = v.flag;
  r.f = v.load ? ZX_SPECTRUM_TAPE_FC : 0;
  r.d = v.de >> 8;
  r.e = v.de & 0xff;
  r.ix = 0x9100;
  r.a_ = 0x5a;
  // What the other registers are does not matter
  r.b = 0x12; r.c = 0x34; r.h = 0x56; r.l = 0x78; r.f_ = 0xff;
  ZxSpectrumTapeLoad ld;
  ld.begin(r);
  auto rd = [](uint16_t a) { return mem[a]; };
  auto wr = [](uint16_t a, uint8_t b) { mem[a] = b; };
  bool more = true;
  for (uint32_t i = 0; more && i < v.blockLength; ++i) more = ld.byte(v.block[i], rd, wr);
  ld.end();
  TEST_ASSERT_TRUE(ld.done());
  return ld.registers();
}

// The trap leaves the registers and the memory as the ROM does after a load from the tape
void test_load_is_the_rom(void) {
  for (const TapeVector& v : tapeVectors) {
    const ZxSpectrumTapeRegs r = load(v);
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(v.a, r.a, v.name);
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(v.f, r.f, v.name);
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(v.b, r.b, v.name);
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(v.c, r.c, v.name);
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(v.d, r.d, v.name);
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(v.e, r.e, v.name);
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(v.h, r.h, v.name);
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(v.l, r.l, v.name);
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(v.a_, r.a_, v.name);
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(v.f_, r.f_, v.name);
    TEST_ASSERT_EQUAL_HEX16_MESSAGE(v.ix, r.ix, v.name);
    TEST_ASSERT_EQUAL_HEX8_ARRAY_MESSAGE(v.mem, mem + 0x9100, v.memLength, v.name);
  }
}

// The cases that the ROM tells apart by the carry: loaded, or an error
void test_load_carry(void) {
  for (const TapeVector& v : tapeVectors) {
    const ZxSpectrumTapeRegs r = load(v);
    const bool ok = (r.f & ZX_SPECTRUM_TAPE_FC) != 0;
    const std::string name(v.name);
    if (name == "load" || name == "header" || name == "verify ok") TEST_ASSERT_TRUE_MESSAGE(ok, v.name);
    if (name.find("error") != std::string::npos || name == "wrong flag" || name == "parity error" ||
        name == "shorter block" || name == "one byte short" || name == "only the flag" || name == "verify first byte") {
      TEST_ASSERT_FALSE_MESSAGE(ok, v.name);
    }
  }
}

// No more bytes are taken once the routine has returned, and end() does nothing then
void test_load_stops(void) {
  ZxSpectrumTapeRegs r = {};
  r.a = 0xff;
  r.f = ZX_SPECTRUM_TAPE_FC;
  r.e = 2;
  r.ix = 0x9100;
  memset(mem, 0, sizeof(mem));
  ZxSpectrumTapeLoad ld;
  TEST_ASSERT_TRUE(ld.done());
  ld.begin(r);
  TEST_ASSERT_FALSE(ld.done());
  auto rd = [](uint16_t a) { return mem[a]; };
  auto wr = [](uint16_t a, uint8_t b) { mem[a] = b; };
  TEST_ASSERT_TRUE(ld.byte(0xff, rd, wr));
  TEST_ASSERT_TRUE(ld.byte(0x11, rd, wr));
  TEST_ASSERT_TRUE(ld.byte(0x22, rd, wr));
  // The parity byte
  TEST_ASSERT_FALSE(ld.byte(0xff ^ 0x11 ^ 0x22, rd, wr));
  TEST_ASSERT_TRUE(ld.done());
  const ZxSpectrumTapeRegs a = ld.registers();
  TEST_ASSERT_FALSE(ld.byte(0x33, rd, wr));
  ld.end();
  TEST_ASSERT_EQUAL_MEMORY(&a, &ld.registers(), sizeof(a));
  TEST_ASSERT_EQUAL_HEX8(0x11, mem[0x9100]);
  TEST_ASSERT_EQUAL_HEX8(0x22, mem[0x9101]);
  TEST_ASSERT_EQUAL_HEX8(0x00, mem[0x9102]);
  TEST_ASSERT_TRUE(a.f & ZX_SPECTRUM_TAPE_FC);
}

void test_save_length(void) {
  TEST_ASSERT_EQUAL(2, zx_spectrum_tape_save_length(0));
  TEST_ASSERT_EQUAL(19, zx_spectrum_tape_save_length(17));
  TEST_ASSERT_EQUAL(6914, zx_spectrum_tape_save_length(6912));
  TEST_ASSERT_EQUAL(65535, zx_spectrum_tape_save_length(65533));
  TEST_ASSERT_EQUAL(65536, zx_spectrum_tape_save_length(65534));
  // The flag byte only
  TEST_ASSERT_EQUAL(1, zx_spectrum_tape_save_length(65535));
}

// The registers after SA-BYTES, as the ROM leaves them (seen in the host harness)
void test_save_registers(void) {
  ZxSpectrumTapeRegs r = {};
  r.a = 0xff; r.f = 0x12; r.b = 1; r.c = 2; r.d = 0; r.e = 100; r.h = 3; r.l = 4; r.a_ = 0x5a; r.f_ = 0x34;
  r.ix = 0x9100;
  ZxSpectrumTapeRegs o = zx_spectrum_tape_save_registers(r);
  TEST_ASSERT_EQUAL_HEX8(0x00, o.a);
  TEST_ASSERT_EQUAL_HEX8(0x51, o.f);
  TEST_ASSERT_EQUAL_HEX8(0x00, o.b);
  TEST_ASSERT_EQUAL_HEX8(0x0e, o.c);
  TEST_ASSERT_EQUAL_HEX8(0xff, o.d);
  TEST_ASSERT_EQUAL_HEX8(0xff, o.e);
  TEST_ASSERT_EQUAL_HEX8(0x00, o.h);
  TEST_ASSERT_EQUAL_HEX8(0x00, o.l);
  TEST_ASSERT_EQUAL_HEX8(0x0d, o.a_);
  TEST_ASSERT_EQUAL_HEX8(0xba, o.f_);
  // IX is one past the last byte of the data, as the ROM counts the parity byte too
  TEST_ASSERT_EQUAL_HEX16(0x9100 + 101, o.ix);
  r.e = 17;
  TEST_ASSERT_EQUAL_HEX16(0x9100 + 18, zx_spectrum_tape_save_registers(r).ix);
  r.e = 1;
  TEST_ASSERT_EQUAL_HEX16(0x9102, zx_spectrum_tape_save_registers(r).ix);
  r.e = 0;
  TEST_ASSERT_EQUAL_HEX16(0x9101, zx_spectrum_tape_save_registers(r).ix);
  // The flag byte only
  r.d = 0xff; r.e = 0xff;
  o = zx_spectrum_tape_save_registers(r);
  TEST_ASSERT_EQUAL_HEX16(0x9100, o.ix);
}

static std::string fileName(const char* name) {
  uint8_t n[10];
  memset(n, ' ', 10);
  memcpy(n, name, strlen(name) < 10 ? strlen(name) : 10);
  char f[ZX_SPECTRUM_TAPE_FILE_NAME];
  memset(f, 0x5a, sizeof(f));
  zx_spectrum_tape_file_name(n, f);
  TEST_ASSERT_LESS_THAN(ZX_SPECTRUM_TAPE_FILE_NAME, strlen(f) + 0);
  return f;
}

void test_file_names(void) {
  TEST_ASSERT_EQUAL_STRING("prog.tap", fileName("prog").c_str());
  TEST_ASSERT_EQUAL_STRING("PROG 2.tap", fileName("PROG 2").c_str());
  TEST_ASSERT_EQUAL_STRING("1234567890.tap", fileName("1234567890").c_str());
  // Spaces at the ends are left out, the ones inside stay
  TEST_ASSERT_EQUAL_STRING("a b.tap", fileName("   a b").c_str());
  TEST_ASSERT_EQUAL_STRING("unnamed.tap", fileName("").c_str());
  TEST_ASSERT_EQUAL_STRING("unnamed.tap", fileName("          ").c_str());
  // What a file name can not have
  TEST_ASSERT_EQUAL_STRING("a_b_c_d_e.tap", fileName("a.b/c\\d:e").c_str());
  TEST_ASSERT_EQUAL_STRING("_____.tap", fileName("*?\"<>").c_str());
  TEST_ASSERT_EQUAL_STRING("x_y.tap", fileName("x|y").c_str());
  TEST_ASSERT_EQUAL_STRING("!#$%&'()+,.tap", fileName("!#$%&'()+,").c_str());
  TEST_ASSERT_EQUAL_STRING("-;=@[]^_{}.tap", fileName("-;=@[]^_{}").c_str());
  TEST_ASSERT_EQUAL_STRING("~.tap", fileName("~").c_str());
  // Codes, the pound sign (0x60), the copyright sign (0x7F) and keywords
  uint8_t n[10] = { 'a', 0x60, 0x7f, 0x80, 0xa5, 0xff, 0x06, 0x0d, 'b', ' ' };
  char f[ZX_SPECTRUM_TAPE_FILE_NAME];
  zx_spectrum_tape_file_name(n, f);
  TEST_ASSERT_EQUAL_STRING("a_______b.tap", f);
}

static uint8_t header[19];

static void makeHeader(uint8_t type, const char* name) {
  header[0] = 0;
  header[1] = type;
  memset(header + 2, ' ', 10);
  memcpy(header + 2, name, strlen(name));
  for (int i = 12; i < 18; ++i) header[i] = i * 3;
  header[18] = 0;
  for (int i = 0; i < 18; ++i) header[18] ^= header[i];
}

void test_header_wanted(void) {
  uint8_t want[11];
  want[0] = 0;
  memset(want + 1, ' ', 10);
  memcpy(want + 1, "prog", 4);
  makeHeader(0, "prog");
  TEST_ASSERT_TRUE(zx_spectrum_tape_header_wanted(want, header, 19));
  // Not the same type, name, or not a header
  makeHeader(3, "prog");
  TEST_ASSERT_FALSE(zx_spectrum_tape_header_wanted(want, header, 19));
  makeHeader(0, "Prog");
  TEST_ASSERT_FALSE(zx_spectrum_tape_header_wanted(want, header, 19));
  makeHeader(0, "prog1");
  TEST_ASSERT_FALSE(zx_spectrum_tape_header_wanted(want, header, 19));
  makeHeader(0, "prog");
  TEST_ASSERT_FALSE(zx_spectrum_tape_header_wanted(want, header, 18));
  TEST_ASSERT_FALSE(zx_spectrum_tape_header_wanted(want, header, 20));
  // A data block of 19 bytes with the right parity
  header[0] = 0xff;
  header[18] ^= 0xff;
  TEST_ASSERT_FALSE(zx_spectrum_tape_header_wanted(want, header, 19));
  // A parity error
  makeHeader(0, "prog");
  header[18] ^= 1;
  TEST_ASSERT_FALSE(zx_spectrum_tape_header_wanted(want, header, 19));
  // CODE, and a type that the ROM does not load
  want[0] = 3;
  makeHeader(3, "prog");
  TEST_ASSERT_TRUE(zx_spectrum_tape_header_wanted(want, header, 19));
  want[0] = 4;
  makeHeader(4, "prog");
  TEST_ASSERT_FALSE(zx_spectrum_tape_header_wanted(want, header, 19));
  // The last character of the name counts too
  want[0] = 0;
  memcpy(want + 1, "123456789A", 10);
  makeHeader(0, "123456789A");
  TEST_ASSERT_TRUE(zx_spectrum_tape_header_wanted(want, header, 19));
  makeHeader(0, "123456789B");
  TEST_ASSERT_FALSE(zx_spectrum_tape_header_wanted(want, header, 19));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_load_is_the_rom);
  RUN_TEST(test_load_carry);
  RUN_TEST(test_load_stops);
  RUN_TEST(test_save_length);
  RUN_TEST(test_save_registers);
  RUN_TEST(test_file_names);
  RUN_TEST(test_header_wanted);
  return UNITY_END();
}
