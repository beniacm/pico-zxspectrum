// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// Host tests of the Jam tier (ZX Spectrum Next): Z80N, speed, timing, raster, interrupts, memory,
// alternate ROM, .nex loading, sprites, Layer 2, the ULA modes, the mixer, DMA, copper, tilemap.
// The expected values come from the Next documentation (nextreg.txt, the zxnDMA and Z80N
// notes), not from the code under test.
#include "unity.h"
#include <string.h>
#include <vector>
#include <string>
#define private public
#include "ZxSpectrum.h"
#undef private
#include "MemInputStream.h"
#include "PulseProcRoom.h"

// ---- Stand-ins for the platform
extern "C" uint32_t time_us_32(void) { static uint32_t t = 0; return t += 7; }
extern "C" void sleep_ms(uint32_t) {}
extern "C" bool set_sys_clock_khz(uint32_t, bool) { return true; }
static void audioInit() {}
static uint32_t audioFreq() { return 44100; }
static bool audioReady() { return true; }
static void audioHandler(uint32_t, uint32_t, uint32_t, int32_t, uint32_t, bool) {}
zx_spectrum_audio_driver_t _zx_spectrum_audio_drivers[] = { { audioInit, audioFreq, audioReady, audioHandler, "Null" } };

class Keyboard : public ZxSpectrumKeyboard { public: Keyboard() : ZxSpectrumKeyboard(0, 0) {} };
class Mouse : public ZxSpectrumMouse {
public:
  uint8_t kempston() { return 0; } uint8_t sinclairL() { return 0xff; } uint8_t sinclairR() { return 0xff; }
  bool isConnectedL() { return false; } bool isConnectedR() { return false; } uint8_t joy1() { return 0; }
  uint8_t buttons() { return 0xff; } uint8_t xAxis() { return 0; } uint8_t yAxis() { return 0; }
  bool isMounted() { return false; } void reset() {} uint8_t getKempston() { return 0; }
};
static Keyboard keyboard;
static Mouse mouse;
static ZxSpectrum zx(&keyboard, 0, 0, &mouse);
static uint8_t* big;
static uint8_t* pages[ZX_SPECTRUM_MMU_PAGES];

void setUp(void) {
  if (!big) big = (uint8_t*)calloc(ZX_SPECTRUM_MMU_PAGES - 16, 0x2000);
  for (uint32_t i = 0; i < ZX_SPECTRUM_MMU_PAGES; ++i) pages[i] = i < 16 ? 0 : big + (i - 16) * 0x2000;
  memset(big, 0, (ZX_SPECTRUM_MMU_PAGES - 16) * 0x2000);
  zx.nextPages(pages);
  static uint8_t altRom[0x8000];
  zx.nextAltRom(altRom);
  zx.lineHandler(0, 0);
  zx.nextLogHandler(0);
  zx.reset(ZxSpectrum128k);
}
void tearDown(void) {}

static void nr(uint32_t r, uint8_t v) { zx.nextWrite(r, v, 0); }
// As a program reads a register: select it on port 0x243B, read port 0x253B
static uint8_t nrRead(uint32_t r) { zx.writeIO(0x243B, r); return zx.readIO(0x253B); }
static void poke(uint16_t a, const std::vector<uint8_t>& b) { for (size_t i = 0; i < b.size(); ++i) zx.writeByte(a + i, b[i]); }
// Runs the instruction at PC
static void step1() { z80_run(&zx._Z80, 1); }
static void at(uint16_t pc, const std::vector<uint8_t>& code) { poke(pc, code); Z80_PC(zx._Z80) = pc; }

// ---------------------------------------------------------------- Z80N
static void test_z80n_simple(void) {
  Z80& z = zx._Z80;
  at(0x8000, { 0xED, 0x23 }); Z80_A(z) = 0x12; step1(); TEST_ASSERT_EQUAL_HEX8(0x21, Z80_A(z)); TEST_ASSERT_EQUAL_HEX16(0x8002, Z80_PC(z));
  at(0x8000, { 0xED, 0x24 }); Z80_A(z) = 0x01; step1(); TEST_ASSERT_EQUAL_HEX8(0x80, Z80_A(z));
  at(0x8000, { 0xED, 0x24 }); Z80_A(z) = 0xC2; step1(); TEST_ASSERT_EQUAL_HEX8(0x43, Z80_A(z));
  at(0x8000, { 0xED, 0x27, 0x0F }); Z80_A(z) = 0xF0; step1(); TEST_ASSERT_TRUE(Z80_F(z) & 0x40); TEST_ASSERT_EQUAL_HEX8(0xF0, Z80_A(z)); TEST_ASSERT_EQUAL_HEX16(0x8003, Z80_PC(z));
  at(0x8000, { 0xED, 0x30 }); Z80_DE(z) = 0x0C0D; step1(); TEST_ASSERT_EQUAL_HEX16(156, Z80_DE(z));
  at(0x8000, { 0xED, 0x31 }); Z80_HL(z) = 0x1234; Z80_A(z) = 0xFF; Z80_F(z) = 0x01; step1(); TEST_ASSERT_EQUAL_HEX16(0x1333, Z80_HL(z)); TEST_ASSERT_FALSE(Z80_F(z) & 1);
  at(0x8000, { 0xED, 0x32 }); Z80_DE(z) = 0xFFFF; Z80_A(z) = 2; step1(); TEST_ASSERT_EQUAL_HEX16(0x0001, Z80_DE(z));
  at(0x8000, { 0xED, 0x36, 0x34, 0x12 }); Z80_BC(z) = 0x1000; step1(); TEST_ASSERT_EQUAL_HEX16(0x2234, Z80_BC(z)); TEST_ASSERT_EQUAL_HEX16(0x8004, Z80_PC(z));
  at(0x8000, { 0xED, 0x95 }); Z80_E(z) = 3; step1(); TEST_ASSERT_EQUAL_HEX8(0x10, Z80_A(z));
  // PUSH nn: the operand is big-endian
  at(0x8000, { 0xED, 0x8A, 0x12, 0x34 }); Z80_SP(z) = 0x9000; step1();
  TEST_ASSERT_EQUAL_HEX16(0x8FFE, Z80_SP(z)); TEST_ASSERT_EQUAL_HEX8(0x34, zx.readByte(0x8FFE)); TEST_ASSERT_EQUAL_HEX8(0x12, zx.readByte(0x8FFF));
}

static void test_z80n_barrel(void) {
  Z80& z = zx._Z80;
  at(0x8000, { 0xED, 0x28 }); Z80_DE(z) = 0x0001; Z80_B(z) = 4; step1(); TEST_ASSERT_EQUAL_HEX16(0x0010, Z80_DE(z));
  at(0x8000, { 0xED, 0x29 }); Z80_DE(z) = 0x8000; Z80_B(z) = 1; step1(); TEST_ASSERT_EQUAL_HEX16(0xC000, Z80_DE(z));
  at(0x8000, { 0xED, 0x2A }); Z80_DE(z) = 0x8000; Z80_B(z) = 1; step1(); TEST_ASSERT_EQUAL_HEX16(0x4000, Z80_DE(z));
  at(0x8000, { 0xED, 0x2B }); Z80_DE(z) = 0x0000; Z80_B(z) = 2; step1(); TEST_ASSERT_EQUAL_HEX16(0xC000, Z80_DE(z));
  at(0x8000, { 0xED, 0x2C }); Z80_DE(z) = 0x8001; Z80_B(z) = 1; step1(); TEST_ASSERT_EQUAL_HEX16(0x0003, Z80_DE(z));
  // Only bits 4-0 of B count
  at(0x8000, { 0xED, 0x28 }); Z80_DE(z) = 0x0001; Z80_B(z) = 0x21; step1(); TEST_ASSERT_EQUAL_HEX16(0x0002, Z80_DE(z));
}

static void test_z80n_pixel(void) {
  Z80& z = zx._Z80;
  at(0x8000, { 0xED, 0x94 }); Z80_DE(z) = 0xBFFF; step1(); TEST_ASSERT_EQUAL_HEX16(0x57FF, Z80_HL(z));
  at(0x8000, { 0xED, 0x94 }); Z80_DE(z) = 0x0908; step1(); TEST_ASSERT_EQUAL_HEX16(0x4121, Z80_HL(z));
  at(0x8000, { 0xED, 0x93 }); Z80_HL(z) = 0x4000; step1(); TEST_ASSERT_EQUAL_HEX16(0x4100, Z80_HL(z));
  at(0x8000, { 0xED, 0x93 }); Z80_HL(z) = 0x4705; step1(); TEST_ASSERT_EQUAL_HEX16(0x4025, Z80_HL(z));
  at(0x8000, { 0xED, 0x93 }); Z80_HL(z) = 0x47E5; step1(); TEST_ASSERT_EQUAL_HEX16(0x4805, Z80_HL(z));
}

static void test_z80n_block(void) {
  Z80& z = zx._Z80;
  // LDIRX: copies BC bytes, but not those equal to A
  poke(0x9000, { 1, 2, 3, 2, 5 });
  poke(0xA000, { 9, 9, 9, 9, 9 });
  at(0x8000, { 0xED, 0xB4 }); Z80_HL(z) = 0x9000; Z80_DE(z) = 0xA000; Z80_BC(z) = 5; Z80_A(z) = 2;
  for (int i = 0; i < 5; ++i) step1();
  TEST_ASSERT_EQUAL_HEX16(0x8002, Z80_PC(z)); TEST_ASSERT_EQUAL_HEX16(0, Z80_BC(z));
  const uint8_t want[5] = { 1, 9, 3, 9, 5 };
  for (int i = 0; i < 5; ++i) TEST_ASSERT_EQUAL_HEX8(want[i], zx.readByte(0xA000 + i));
  // LDDX: HL down, DE up
  poke(0x9010, { 7, 8 });
  at(0x8000, { 0xED, 0xAC }); Z80_HL(z) = 0x9011; Z80_DE(z) = 0xA010; Z80_BC(z) = 2; Z80_A(z) = 0; step1();
  TEST_ASSERT_EQUAL_HEX8(8, zx.readByte(0xA010)); TEST_ASSERT_EQUAL_HEX16(0x9010, Z80_HL(z)); TEST_ASSERT_EQUAL_HEX16(0xA011, Z80_DE(z));
  // LDPIRX: from an 8-byte pattern at HL & 0xFFF8, by DE & 7
  poke(0x9100, { 10, 11, 12, 13, 14, 15, 16, 17 });
  at(0x8000, { 0xED, 0xB7 }); Z80_HL(z) = 0x9103; Z80_DE(z) = 0xA106; Z80_BC(z) = 4; Z80_A(z) = 0xFF;
  for (int i = 0; i < 4; ++i) step1();
  TEST_ASSERT_EQUAL_HEX8(16, zx.readByte(0xA106)); TEST_ASSERT_EQUAL_HEX8(17, zx.readByte(0xA107));
  TEST_ASSERT_EQUAL_HEX8(10, zx.readByte(0xA108)); TEST_ASSERT_EQUAL_HEX8(11, zx.readByte(0xA109));
  TEST_ASSERT_EQUAL_HEX16(0x9103, Z80_HL(z));
  // LDWS: (DE) = (HL), L + 1, D + 1
  poke(0x90FF, { 0x5A });
  at(0x8000, { 0xED, 0xA5 }); Z80_HL(z) = 0x90FF; Z80_DE(z) = 0xA020; step1();
  TEST_ASSERT_EQUAL_HEX8(0x5A, zx.readByte(0xA020)); TEST_ASSERT_EQUAL_HEX16(0x9000, Z80_HL(z)); TEST_ASSERT_EQUAL_HEX16(0xA120, Z80_DE(z));
}

static void test_z80n_nextreg(void) {
  Z80& z = zx._Z80;
  at(0x8000, { 0xED, 0x91, 0x56, 0x30 }); step1();
  TEST_ASSERT_EQUAL_HEX8(0x30, zx._mmu.readReg(6));
  at(0x8000, { 0xED, 0x92, 0x4A }); Z80_A(z) = 0x1C; step1();
  TEST_ASSERT_EQUAL_HEX8(0x1C, nrRead(0x4A));
  // The register port is not changed
  zx.writeIO(0x243B, 0x15);
  at(0x8000, { 0xED, 0x91, 0x14, 0x00 }); step1();
  TEST_ASSERT_EQUAL_HEX8(0x15, zx.readIO(0x243B));
  // OUTINB: out (C),(HL), HL + 1, B unchanged
  poke(0x9000, { 0x07 });
  at(0x8000, { 0xED, 0x90 }); Z80_HL(z) = 0x9000; Z80_BC(z) = 0x00FE; step1();
  TEST_ASSERT_EQUAL_HEX8(7, zx.borderColour()); TEST_ASSERT_EQUAL_HEX16(0x9001, Z80_HL(z)); TEST_ASSERT_EQUAL_HEX16(0x00FE, Z80_BC(z));
}

// ---------------------------------------------------------------- Speed, timing, raster
// T-states of the Z80 in one frame running "inc hl; jr -3" (18 T-states a loop)
static uint32_t loopsInFrame(uint32_t speed) {
  at(0x8000, { 0x23, 0x18, 0xFD });
  Z80_HL(zx._Z80) = 0;
  zx._Z80.iff1 = zx._Z80.iff2 = 0;
  nr(0x07, speed);
  const uint32_t f = zx.frames();
  while (zx.frames() == f) zx.step();
  Z80_HL(zx._Z80) = 0;
  const uint32_t g = zx.frames();
  while (zx.frames() == g) zx.step();
  return Z80_HL(zx._Z80);
}
static void test_speed(void) {
  nr(0x03, 0x93);
  const uint32_t a = loopsInFrame(0), b = loopsInFrame(1), c = loopsInFrame(3);
  TEST_ASSERT_UINT32_WITHIN(3, 69888 / 18, a);
  TEST_ASSERT_UINT32_WITHIN(6, 2 * 69888 / 18, b);
  TEST_ASSERT_UINT32_WITHIN(12, 8 * 69888 / 18, c);
  TEST_ASSERT_EQUAL_HEX8(0x33, nrRead(0x07));
}
static void test_timing(void) {
  nr(0x03, 0x93); TEST_ASSERT_EQUAL_UINT32(224 * 312, zx.frameTStates());
  nr(0x03, 0xA3); TEST_ASSERT_EQUAL_UINT32(228 * 311, zx.frameTStates());
  nr(0x03, 0xC3); TEST_ASSERT_EQUAL_UINT32(224 * 320, zx.frameTStates());
  // Locked (bit 3), then a change of the timing does nothing
  nr(0x03, 0x08); nr(0x03, 0x93); TEST_ASSERT_EQUAL_UINT32(224 * 320, zx.frameTStates());
}
static void test_raster(void) {
  nr(0x03, 0x93);
  at(0x8000, { 0x18, 0xFE });
  zx._Z80.iff1 = 0;
  const uint32_t f = zx.frames();
  while (zx.frames() == f) zx.step();
  // At the ULA interrupt the active line is 248 with the 48K timing (the paper starts at line 0)
  TEST_ASSERT_UINT32_WITHIN(1, 248, zx.rasterLine());
  TEST_ASSERT_EQUAL_HEX8(0, nrRead(0x1E));
  // and 191 lines after the start of the paper the last line of it
  while (zx.rasterLine() != 191) zx.step();
  TEST_ASSERT_EQUAL_HEX8(191, nrRead(0x1F));
}
static void test_line_interrupt(void) {
  nr(0x03, 0x93);
  at(0x8000, { 0x18, 0xFE });
  zx._Z80.iff1 = 0;
  nr(0x23, 100);
  nr(0x22, 0x02);
  TEST_ASSERT_EQUAL_HEX8(0x02, nrRead(0x22));
  nr(0xC8, 0x03);
  uint32_t guard = 0;
  while (!(nrRead(0xC8) & 2) && ++guard < 100000) zx.step();
  TEST_ASSERT_TRUE(nrRead(0xC8) & 2);
  // In the line before, at pixel 255
  TEST_ASSERT_EQUAL_UINT32(99, zx.rasterLine());
  nr(0xC8, 0x02);
  TEST_ASSERT_FALSE(nrRead(0xC8) & 2);
  // The ULA interrupt status
  guard = 0;
  while (!(nrRead(0xC8) & 1) && ++guard < 100000) zx.step();
  TEST_ASSERT_UINT32_WITHIN(1, 248, zx.rasterLine());
}

// ---------------------------------------------------------------- Memory
static void test_mmu_pages(void) {
  nr(0x50 + 2, 100);
  zx.writeByte(0x4001, 0xA5);
  TEST_ASSERT_EQUAL_HEX8(0xA5, pages[100][1]);
  // The highest page there is
  nr(0x57, 223);
  zx.writeByte(0xFFFF, 0x3C);
  TEST_ASSERT_EQUAL_HEX8(0x3C, pages[223][0x1FFF]);
  // A page with no RAM reads 0xFF and cannot be written
  zx._mmu.pages(0);
  nr(0x57, 200);
  zx.writeByte(0xE000, 1);
  TEST_ASSERT_EQUAL_HEX8(0xFF, zx.readByte(0xE000));
  zx._mmu.pages(pages);
  // Port 0xDFFD: bits 3-6 of the bank at 0xC000
  zx.writeIO(0x7FFD, 0x03);
  zx.writeIO(0xDFFD, 0x02);
  TEST_ASSERT_EQUAL_HEX8(2 * (16 + 3), zx._mmu.readReg(6));
}
static void test_alt_rom(void) {
  // Reads from the ROM, writes to the alternate ROM
  const uint8_t r = zx.readByte(0x0010);
  nr(0x8C, 0xC0);
  zx.writeByte(0x0010, r ^ 0xFF);
  TEST_ASSERT_EQUAL_HEX8(r, zx.readByte(0x0010));
  // Reads from the alternate ROM
  nr(0x8C, 0x80);
  TEST_ASSERT_EQUAL_HEX8(r ^ 0xFF, zx.readByte(0x0010));
  zx.writeByte(0x0010, 0);
  TEST_ASSERT_EQUAL_HEX8(r ^ 0xFF, zx.readByte(0x0010));
  // The other half with the other ROM (port 0x7FFD bit 4)
  zx.writeIO(0x7FFD, 0x10);
  TEST_ASSERT_NOT_EQUAL(r ^ 0xFF, zx.readByte(0x0010));
  zx.writeIO(0x7FFD, 0x00);
  TEST_ASSERT_EQUAL_HEX8(r ^ 0xFF, zx.readByte(0x0010));
  // Off: the ROM again
  nr(0x8C, 0x00);
  TEST_ASSERT_EQUAL_HEX8(r, zx.readByte(0x0010));
  // Lock bit 5: the 48K ROM half and the 48K ROM, even with port 0x7FFD bit 4 = 0
  nr(0x8C, 0x20);
  TEST_ASSERT_EQUAL_HEX8(zx_128k_rom_2[0x10], zx.readByte(0x0010));
}

// A .nex in memory: banks 5, 0 and 20, entry bank 20
static void test_nex_load(void) {
  std::vector<uint8_t> f(512, 0);
  memcpy(f.data(), "NextV1.1", 8);
  f[10] = 0x02; f[11] = 3;
  f[12] = 0xFE; f[13] = 0xBF; f[14] = 0x00; f[15] = 0xC0;
  f[18 + 5] = f[18 + 0] = f[18 + 20] = 1;
  f[139] = 20;
  std::vector<uint8_t> scr(6912, 0x11); f.insert(f.end(), scr.begin(), scr.end());
  for (uint32_t b : { 5, 0, 20 }) { std::vector<uint8_t> d(16384, (uint8_t)b); d[0] = 0xEE; f.insert(f.end(), d.begin(), d.end()); }
  MemInputStream is(f.data(), f.size());
  TEST_ASSERT_TRUE(zx.loadNex(&is));
  TEST_ASSERT_EQUAL_HEX16(0xC000, Z80_PC(zx._Z80));
  TEST_ASSERT_EQUAL_HEX16(0xBFFE, Z80_SP(zx._Z80));
  TEST_ASSERT_EQUAL(3, zx.borderColour());
  TEST_ASSERT_EQUAL_HEX8(0xFF, zx._mmu.readReg(0));
  TEST_ASSERT_EQUAL_HEX8(10, zx._mmu.readReg(2));
  TEST_ASSERT_EQUAL_HEX8(40, zx._mmu.readReg(6));
  TEST_ASSERT_EQUAL_HEX8(41, zx._mmu.readReg(7));
  TEST_ASSERT_EQUAL_HEX8(0xEE, zx.readByte(0xC000));
  TEST_ASSERT_EQUAL_HEX8(20, zx.readByte(0xC001));
  TEST_ASSERT_EQUAL_HEX8(0xEE, zx.readByte(0x4000)); // bank 5 after the screen
  TEST_ASSERT_EQUAL_HEX8(0, zx._Z80.iff1);
  // Not a .nex
  f[0] = 'X';
  MemInputStream is2(f.data(), f.size());
  TEST_ASSERT_FALSE(zx.loadNex(&is2));
}

// ---------------------------------------------------------------- esxDOS calls (RST 8)
// The files of the calls, in memory: one file "C:/nxc/g/g.nxb" of 600 bytes (byte i is i & 0xFF)
struct MemFiles : ZxNextFiles {
  std::string lastName;
  uint8_t lastMode = 0;
  bool isOpen = false;
  uint32_t pos = 0, calls = 0;
  static const uint32_t size = 600;
  int32_t nexHandle(uint32_t) override { return -1; }
  int32_t open(const char* name, uint8_t mode) override {
    ++calls; lastName = name; lastMode = mode;
    if (lastName != "C:/nxc/g/g.nxb") return -ZX_NEXT_FILE_ENOENT;
    isOpen = true; pos = 0;
    return 3;
  }
  int32_t read(uint8_t h, uint8_t* buf, uint32_t n) override {
    ++calls;
    if (h != 3 || !isOpen) return -ZX_NEXT_FILE_EBADF;
    uint32_t k = 0;
    for (; k < n && pos < size; ++k) buf[k] = (uint8_t)pos++;
    return k;
  }
  int32_t write(uint8_t, const uint8_t*, uint32_t) override { ++calls; return -ZX_NEXT_FILE_EIO; }
  int32_t seek(uint8_t h, uint32_t offset, uint8_t whence) override {
    ++calls;
    if (h != 3 || !isOpen) return -ZX_NEXT_FILE_EBADF;
    int64_t p = whence == 0 ? (int64_t)offset : whence == 1 ? (int64_t)pos + offset : (int64_t)pos - offset;
    pos = p < 0 ? 0 : p > size ? size : (uint32_t)p;
    return pos;
  }
  int32_t position(uint8_t h) override { ++calls; return h == 3 && isOpen ? (int32_t)pos : -ZX_NEXT_FILE_EBADF; }
  int32_t close(uint8_t h) override { ++calls; if (h != 3 || !isOpen) return -ZX_NEXT_FILE_EBADF; isOpen = false; return 0; }
};
static MemFiles memFiles;

// RST 8 with the code at 0x8000, from a program in RAM, then a NOP: two steps (the RST; the call
// caught at 0x0008, which goes on after the code byte, and the NOP there in the same step)
static void esx(uint8_t code) {
  at(0x8000, { 0xCF, code, 0x00 });
  Z80_SP(zx._Z80) = 0xFF00;
  step1(); step1();
}
static bool carry() { return Z80_F(zx._Z80) & 1; }
static void esxSetUp() {
  memFiles = MemFiles();
  zx.nextFiles(&memFiles);
  zx.nextEsxDot(false);
  nr(0x0A, 0x10);   // the divMMC automap: the calls are caught
  const char* name = "C:/nxc/g/g.nxb";
  poke(0xE400, std::vector<uint8_t>(name, name + strlen(name) + 1));
  poke(0xE500, { 'x', 0 });
}
static void esxTearDown() { zx.nextFiles(0); nr(0x0A, 0x01); }

// A program gives the name and the address in IX and the seek mode in IXL (HL and L are not looked at)
static void test_esx_program_form(void) {
  esxSetUp();
  Z80& z = zx._Z80;
  Z80_A(z) = '*'; Z80_B(z) = 0x01; Z80_IX(z) = 0xE400; Z80_HL(z) = 0xE500;
  esx(0x9A);
  TEST_ASSERT_EQUAL_STRING("C:/nxc/g/g.nxb", memFiles.lastName.c_str());
  TEST_ASSERT_EQUAL_HEX8(0x01, memFiles.lastMode);
  TEST_ASSERT_FALSE(carry()); TEST_ASSERT_EQUAL_HEX8(3, Z80_A(z));
  TEST_ASSERT_EQUAL_HEX16(0x8003, Z80_PC(z)); TEST_ASSERT_EQUAL_HEX16(0xFF00, Z80_SP(z));
  // F_SEEK 0x100 from the start: the mode 0 in IXL, L 0x5B (back) not looked at
  Z80_A(z) = 3; Z80_BC(z) = 0; Z80_DE(z) = 0x0100; Z80_IX(z) = 0x0000; Z80_HL(z) = 0x425B;
  esx(0x9F);
  TEST_ASSERT_FALSE(carry()); TEST_ASSERT_EQUAL_HEX16(0, Z80_BC(z)); TEST_ASSERT_EQUAL_HEX16(0x0100, Z80_DE(z));
  // F_READ 0x200 bytes to IX 0xC000 (HL 0x4000 not looked at): 600 - 256 = 344 there; BC and DE the bytes, HL after them
  Z80_A(z) = 3; Z80_BC(z) = 0x0200; Z80_IX(z) = 0xC000; Z80_HL(z) = 0x4000;
  zx.writeByte(0x4000, 0x55);
  esx(0x9D);
  TEST_ASSERT_FALSE(carry());
  TEST_ASSERT_EQUAL_HEX16(344, Z80_BC(z)); TEST_ASSERT_EQUAL_HEX16(344, Z80_DE(z)); TEST_ASSERT_EQUAL_HEX16(0xC000 + 344, Z80_HL(z));
  TEST_ASSERT_EQUAL_HEX8(0x00, zx.readByte(0xC000)); TEST_ASSERT_EQUAL_HEX8(0x01, zx.readByte(0xC001));
  TEST_ASSERT_EQUAL_HEX8((uint8_t)(256 + 343), zx.readByte(0xC000 + 343));
  TEST_ASSERT_EQUAL_HEX8(0x55, zx.readByte(0x4000));
  TEST_ASSERT_EQUAL_HEX16(0xC000, Z80_IX(z));   // (IX as it was: the call does not change it)
  // F_SEEK back 100 from the end (mode 2 in IXL), F_FGETPOS
  Z80_A(z) = 3; Z80_BC(z) = 0; Z80_DE(z) = 100; Z80_IX(z) = 0x0002; Z80_HL(z) = 0;
  esx(0x9F);
  TEST_ASSERT_EQUAL_HEX16(500, Z80_DE(z));
  Z80_A(z) = 3; Z80_BC(z) = 0xFFFF; Z80_DE(z) = 0xFFFF;
  esx(0xA0);
  TEST_ASSERT_FALSE(carry()); TEST_ASSERT_EQUAL_HEX16(0, Z80_BC(z)); TEST_ASSERT_EQUAL_HEX16(500, Z80_DE(z));
  // F_CLOSE: A 0
  Z80_A(z) = 3;
  esx(0x9B);
  TEST_ASSERT_FALSE(carry()); TEST_ASSERT_EQUAL_HEX8(0, Z80_A(z));
  esxTearDown();
}

// A dot command gives them in HL and L
static void test_esx_dot_form(void) {
  esxSetUp();
  zx.nextEsxDot(true);
  Z80& z = zx._Z80;
  Z80_A(z) = '*'; Z80_B(z) = 0x01; Z80_HL(z) = 0xE400; Z80_IX(z) = 0xE500;
  esx(0x9A);
  TEST_ASSERT_EQUAL_STRING("C:/nxc/g/g.nxb", memFiles.lastName.c_str());
  TEST_ASSERT_FALSE(carry());
  Z80_A(z) = 3; Z80_BC(z) = 0; Z80_DE(z) = 10; Z80_HL(z) = 0x0001; Z80_IX(z) = 0x0002;
  esx(0x9F);
  TEST_ASSERT_EQUAL_HEX16(10, Z80_DE(z));   // forward from 0: mode 1 from L
  Z80_A(z) = 3; Z80_BC(z) = 4; Z80_HL(z) = 0xC100; Z80_IX(z) = 0xC000;
  zx.writeByte(0xC000, 0x77);
  esx(0x9D);
  TEST_ASSERT_EQUAL_HEX16(4, Z80_BC(z)); TEST_ASSERT_EQUAL_HEX8(10, zx.readByte(0xC100)); TEST_ASSERT_EQUAL_HEX8(0x77, zx.readByte(0xC000));
  TEST_ASSERT_EQUAL_HEX16(0xC104, Z80_HL(z));
  esxTearDown();
}

// Errors as esxDOS gives them: the carry and the error number in A
static void test_esx_errors(void) {
  esxSetUp();
  Z80& z = zx._Z80;
  // Not there: 5 (No such file or dir); the mode's bit 6 (+3DOS header) is not passed on
  Z80_A(z) = '*'; Z80_B(z) = 0x41; Z80_IX(z) = 0xE500;
  esx(0x9A);
  TEST_ASSERT_TRUE(carry()); TEST_ASSERT_EQUAL_HEX8(5, Z80_A(z)); TEST_ASSERT_EQUAL_HEX8(0x01, memFiles.lastMode);
  // A file that is not open: 13 (Bad file number), BC 0 bytes read
  Z80_A(z) = 7; Z80_BC(z) = 16; Z80_IX(z) = 0xC000;
  esx(0x9D);
  TEST_ASSERT_TRUE(carry()); TEST_ASSERT_EQUAL_HEX8(13, Z80_A(z)); TEST_ASSERT_EQUAL_HEX16(0, Z80_BC(z));
  // A name with no end within 255 characters: 21 (Path too long), the platform not asked
  std::vector<uint8_t> longName(300, 'a');
  poke(0xD000, longName);
  const uint32_t calls = memFiles.calls;
  Z80_A(z) = '*'; Z80_B(z) = 0x01; Z80_IX(z) = 0xD000;
  esx(0x9A);
  TEST_ASSERT_TRUE(carry()); TEST_ASSERT_EQUAL_HEX8(21, Z80_A(z)); TEST_ASSERT_EQUAL_UINT32(calls, memFiles.calls);
  esxTearDown();
}

// Without the divMMC automap (register 0x0A bit 4) RST 8 is the ROM's: no call
static void test_esx_automap_off(void) {
  esxSetUp();
  nr(0x0A, 0x01);
  Z80& z = zx._Z80;
  Z80_A(z) = '*'; Z80_B(z) = 0x01; Z80_IX(z) = 0xE400;
  at(0x8000, { 0xCF, 0x9A });
  Z80_SP(z) = 0xFF00;
  step1();
  TEST_ASSERT_EQUAL_HEX16(0x0008, Z80_PC(z));
  step1();
  TEST_ASSERT_EQUAL_UINT32(0, memFiles.calls);
  TEST_ASSERT_TRUE(Z80_PC(z) < 0x4000);   // in the ROM
  esxTearDown();
}

// ---------------------------------------------------------------- Register 0x02: the resets
// A soft reset (bit 0) by port 0x253B, as the BREAK of an nxc menu .nex does it: nothing during
// the OUT; the next step() gives the plain 128K start, and register 0x02 then reads 1
static void test_nr02_soft_reset(void) {
  zx.reset(ZxSpectrum48k);
  TEST_ASSERT_EQUAL_HEX8(0x02, nrRead(0x02));   // after a reset of the platform: a hard one
  Z80& z = zx._Z80;
  // LD BC,0x243B; LD A,2; OUT (C),A; INC B; LD A,1; OUT (C),A; JR $
  at(0x8000, { 0x01, 0x3B, 0x24, 0x3E, 0x02, 0xED, 0x79, 0x04, 0x3E, 0x01, 0xED, 0x79, 0x18, 0xFE });
  for (int i = 0; i < 6; ++i) step1();
  TEST_ASSERT_EQUAL_HEX16(0x800C, Z80_PC(z));
  TEST_ASSERT_EQUAL(ZxSpectrum48k, zx.type());
  TEST_ASSERT_EQUAL_HEX8(0x01, zx.readByte(0x8000));
  zx.step();
  TEST_ASSERT_EQUAL(ZxSpectrum128k, zx.type());
  TEST_ASSERT_TRUE(Z80_PC(z) < 0x4000);         // in the ROM
  TEST_ASSERT_EQUAL_HEX8(0x00, zx.readByte(0x8000));
  TEST_ASSERT_EQUAL_HEX8(0x01, nrRead(0x02));
}

// A hard reset (bit 1, with bit 0 too) by NEXTREG: the same start, register 0x02 reads 2; a
// write without bits 0 and 1 does nothing
static void test_nr02_hard_reset(void) {
  Z80& z = zx._Z80;
  // NEXTREG 0x02,0x00; NEXTREG 0x02,0x03; JR $
  at(0x8000, { 0xED, 0x91, 0x02, 0x00, 0xED, 0x91, 0x02, 0x03, 0x18, 0xFE });
  step1();
  zx.step();
  TEST_ASSERT_TRUE(Z80_PC(z) >= 0x8000);        // not reset
  step1();
  zx.step();
  TEST_ASSERT_TRUE(Z80_PC(z) < 0x4000);
  TEST_ASSERT_EQUAL_HEX8(0x00, zx.readByte(0x8000));
  TEST_ASSERT_EQUAL_HEX8(0x02, nrRead(0x02));
}

// ---------------------------------------------------------------- The picture
static uint16_t line[640];
static uint32_t ulaColour(uint32_t i) { return zx.nextReg()->ulaShown()[i] & 0x1ff; }
static uint32_t rgb9(uint8_t c) { return ZxSpectrumNextReg::rgb9of(c); }
// Paper (x, y) of the 256x192 screen of the ULA
static void paperAttr(uint32_t col, uint32_t row, uint8_t a) { zx.writeByte(0x5800 + row * 32 + col, a); }

static void test_ula_standard(void) {
  zx.writeIO(0xFE, 2);
  zx._next.border(0, 2);
  zx._next.border(40, 2);
  paperAttr(1, 1, 0x0E);   // ink 6, paper 1
  zx.writeByte(0x4000 + 0x100 * 0 + 0x20 + 1, 0x80); // line 8, char 1, leftmost pixel ink
  TEST_ASSERT_EQUAL(320, zx.nextLine(40, line));
  TEST_ASSERT_EQUAL_HEX16(ulaColour(16 + 2), line[0]);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(16 + 2), line[31]);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(6), line[32 + 8]);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(16 + 1), line[32 + 9]);
  zx.nextLine(0, line);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(16 + 2), line[100]);
  // Bright and FLASH
  paperAttr(1, 1, 0xCE);
  zx.nextLine(40, line);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(8 + 6), line[32 + 8]);
  for (int i = 0; i < 16; ++i) zx._next.frame();
  zx.nextLine(40, line);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(16 + 8 + 1), line[32 + 8]);
}
static void test_ula_scroll_clip(void) {
  paperAttr(0, 0, 0x38);
  paperAttr(1, 0, 0x38);
  zx.writeByte(0x4000, 0xFF);   // line 0, x 0-7 ink
  nr(0x26, 4);                  // 4 pixels left
  zx.nextLine(32, line);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(0), line[32]);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(0), line[32 + 3]);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(16 + 7), line[32 + 4]);
  nr(0x26, 0);
  nr(0x27, 1);                  // line 1 at the top: paper
  zx.nextLine(32, line);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(16 + 7), line[32]);
  zx.nextLine(32 + 191, line);  // line 0 at the bottom
  TEST_ASSERT_EQUAL_HEX16(ulaColour(0), line[32]);
  nr(0x27, 0);
  // Clip: X1 = 2, the rest is the fallback colour; the border stays
  nr(0x1C, 0x04); nr(0x1A, 2); nr(0x1A, 255); nr(0x1A, 0); nr(0x1A, 191);
  nr(0x4A, 0x1C);
  zx.nextLine(32, line);
  TEST_ASSERT_EQUAL_HEX16(rgb9(0x1C), line[32]);
  TEST_ASSERT_EQUAL_HEX16(rgb9(0x1C), line[33]);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(0), line[34]);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(16 + 7), line[0]);
}
static void test_ula_next_plus(void) {
  paperAttr(0, 0, 0x5A);
  zx.writeByte(0x4000, 0x80);
  // ULANext, format 15: ink = attr & 15, paper = 128 + attr >> 4
  nr(0x42, 0x0F); nr(0x43, 0x01);
  zx.nextLine(32, line);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(0x0A), line[32]);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(128 + 5), line[33]);
  // A format that is not 2^n - 1: the paper is the fallback colour
  nr(0x42, 0x05); nr(0x4A, 0x03);
  zx.nextLine(32, line);
  TEST_ASSERT_EQUAL_HEX16(rgb9(0x03), line[33]);
  nr(0x43, 0x00);
  // ULAplus: 192 + 16 * attr(7:6) + ink, + 8 + paper
  nr(0x68, 0x08);
  zx.nextLine(32, line);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(192 + 16 + 2), line[32]);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(192 + 16 + 8 + 3), line[33]);
}
static void test_timex_hires_and_lores(void) {
  // Hi-res, ink 2: 640 pixels a line
  zx.writeIO(0xFF, 0x06 | (2 << 3));
  zx.writeByte(0x4000, 0x80);
  zx.writeByte(0x6000, 0x01);
  TEST_ASSERT_EQUAL(640, zx.nextLine(32, line));
  TEST_ASSERT_EQUAL_HEX16(ulaColour(8 + 2), line[64]);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(24 + 5), line[65]);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(8 + 2), line[64 + 15]);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(24 + 5), line[0]);
  zx.writeIO(0xFF, 0);
  // LoRes: a byte a pixel of 2x2, the palette offset on the high nibble
  nr(0x15, 0x80);
  zx.writeByte(0x4000, 0x23);
  zx.writeByte(0x4001, 0x45);
  zx.writeByte(0x6000, 0x67);  // row 48
  nr(0x6A, 0x01);
  TEST_ASSERT_EQUAL(320, zx.nextLine(32, line));
  TEST_ASSERT_EQUAL_HEX16(ulaColour(0x33), line[32]);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(0x33), line[33]);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(0x55), line[34]);
  zx.nextLine(32 + 96, line);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(0x77), line[32]);
  // Radastan: a nibble a pixel, the offset as the high nibble
  nr(0x6A, 0x22);
  zx.nextLine(32, line);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(0x22), line[32]);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(0x23), line[34]);
}

// captureUla: the line drawn later from the copy is the line as the memory was at the capture, in
// every mode of the ULA with 64 bytes a line; without the copy it shows the memory of the drawing
static void test_capture_ula(void) {
  static ZxNextScratch w;
  static ZxNextLineState s;
  static uint16_t now[640], late[640];
  uint32_t copy[16], seed = 1, live = 0, n = 0;
  auto fill = [&seed]() {
    for (uint32_t b : { 5u, 7u }) for (uint32_t i = 0; i < 0x4000; ++i) { seed = seed * 1103515245u + 12345u; zx._RAM[b][i] = seed >> 16; }
  };
  for (uint32_t mode = 0; mode < 15; ++mode) {
    // 0-7: port 0xFF 0, 1 (second screen), 2 (hi-colour), 6 (hi-res), with bank 5 and bank 7;
    // 8-14: the mode groups of ULAplus with their own bank
    static const uint8_t ff[4] = { 0, 1, 2, 6 | (3 << 3) };
    zx.reset(ZxSpectrum128k);
    if (mode < 8) { zx.writeIO(0xFF, ff[mode & 3]); zx.writeIO(0x7FFD, mode & 4 ? 0x18 : 0x10); }
    else zx.writeIO(0xBF3B, 0x40 | (mode - 7));
    for (uint32_t scroll = 0; scroll < 2; ++scroll) {
      nr(0x26, scroll ? 37 : 0); nr(0x27, scroll ? 101 : 0);
      for (uint32_t y : { 0u, 31u, 32u, 33u, 40u, 95u, 96u, 150u, 223u, 224u, 255u }) {
        fill();
        zx.nextCapture(y, s);
        TEST_ASSERT_NULL(s.ulaCopy);
        zx.nextCaptureUla(s, copy);
        TEST_ASSERT_EQUAL(y >= 32 && y < 224, s.ulaCopy != 0);
        const uint32_t n0 = zx.nextRender(s, w, now);
        const uint32_t nl = zx.nextLine(y, line);
        TEST_ASSERT_EQUAL(nl, n0);
        TEST_ASSERT_EQUAL_HEX16_ARRAY(line, now, n0);
        fill();
        TEST_ASSERT_EQUAL(n0, zx.nextRender(s, w, late));
        TEST_ASSERT_EQUAL_HEX16_ARRAY(now, late, n0);
        s.ulaCopy = 0;
        zx.nextRender(s, w, late);
        if (y >= 32 && y < 224) { ++n; live += memcmp(now, late, n0 * 2) != 0; }
        zx.nextDone(s);
      }
    }
  }
  TEST_ASSERT_EQUAL(n, live);
  TEST_ASSERT_EQUAL(15 * 2 * 7, n);
  // Not for LoRes and with the ULA off
  zx.reset(ZxSpectrum128k);
  nr(0x15, 0x80);
  zx.nextCapture(40, s); zx.nextCaptureUla(s, copy); TEST_ASSERT_NULL(s.ulaCopy); zx.nextDone(s);
  nr(0x15, 0x00); nr(0x68, 0x80);
  zx.nextCapture(40, s); zx.nextCaptureUla(s, copy); TEST_ASSERT_NULL(s.ulaCopy); zx.nextDone(s);
}

// Layer 2 in bank 8 (pages 16 on), 256x192
static void test_layer2(void) {
  nr(0x12, 8);
  zx.writeIO(0x123B, 0x02);
  nr(0x43, 0x10); nr(0x40, 0x40); nr(0x41, 0x1C);  // Layer 2 colour 0x40 is green
  pages[16][5 * 256 + 3] = 0x40;
  zx.nextLine(32 + 5, line);
  TEST_ASSERT_EQUAL_HEX16(rgb9(0x1C), line[32 + 3]);
  // Scroll X 3 and Y 5
  nr(0x16, 3); nr(0x17, 5);
  zx.nextLine(32, line);
  TEST_ASSERT_EQUAL_HEX16(rgb9(0x1C), line[32]);
  nr(0x16, 0); nr(0x17, 0);
  // The line of 64 in the second bank
  pages[18][256 * 0 + 0] = 0x40;
  zx.nextLine(32 + 64, line);
  TEST_ASSERT_EQUAL_HEX16(rgb9(0x1C), line[32]);
  // Transparent: pixel 0xE3 is colour 0xE3 (the reset palette), as register 0x14: the ULA shows
  paperAttr(1, 0, 0x38);
  pages[16][1 * 256 + 8] = 0xE3;
  zx.nextLine(32 + 1, line);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(16 + 7), line[40]);
  // Pixel 0 is black, not transparent
  TEST_ASSERT_EQUAL_HEX16(rgb9(0x00), line[41]);
  // Palette offset 4 added to the high nibble: pixel 0x00 becomes 0x40
  nr(0x70, 0x04);
  zx.nextLine(32 + 1, line);
  TEST_ASSERT_EQUAL_HEX16(rgb9(0x1C), line[41]);
  nr(0x70, 0x00);
  // 320x256: column after column
  nr(0x70, 0x10);
  pages[16][7 * 256 + 9] = 0x40;   // x 7, y 9
  zx.nextLine(9, line);
  TEST_ASSERT_EQUAL_HEX16(rgb9(0x1C), line[7]);
  TEST_ASSERT_NOT_EQUAL(rgb9(0x1C), line[8]);
  // 640x256: the high nibble on the left, palette entries 0-15
  nr(0x70, 0x20);
  nr(0x40, 0x04); nr(0x41, 0xE0);
  pages[16][7 * 256 + 9] = 0x40;
  TEST_ASSERT_EQUAL(640, zx.nextLine(9, line));
  TEST_ASSERT_EQUAL_HEX16(rgb9(0xE0), line[14]);
}

// The mixer with Layer 2 (L), sprite 0 (S) and the ULA (U) all at window pixel (40, 40)
static void mixSetup(void) {
  paperAttr(1, 1, 0x08);                  // paper blue
  nr(0x12, 8);
  zx.writeIO(0x123B, 0x02);
  nr(0x43, 0x10); nr(0x40, 0x40); nr(0x41, 0x1C);
  pages[16][8 * 256 + 8] = 0x40;          // Layer 2 (8, 8) green
  // Sprite 0: an 8-bit pattern of colour 0x60 at (40, 40)
  nr(0x43, 0x20); nr(0x40, 0x60); nr(0x41, 0xE0);
  zx.writeIO(0x303B, 0);
  for (int i = 0; i < 256; ++i) zx.writeIO(0x5B, 0x60);
  nr(0x34, 0); nr(0x35, 40); nr(0x36, 40); nr(0x37, 0); nr(0x38, 0x80);
  nr(0x43, 0x00);
}
static uint16_t mixAt(uint8_t nr15) { nr(0x15, nr15); zx.nextLine(40, line); return line[40]; }
static void test_mixer_orders(void) {
  mixSetup();
  const uint16_t U = ulaColour(16 + 1), L = rgb9(0x1C), S = rgb9(0xE0);
  TEST_ASSERT_EQUAL_HEX16(S, mixAt(0x01 | (0 << 2)));  // SLU
  TEST_ASSERT_EQUAL_HEX16(L, mixAt(0x01 | (1 << 2)));  // LSU
  TEST_ASSERT_EQUAL_HEX16(S, mixAt(0x01 | (2 << 2)));  // SUL
  TEST_ASSERT_EQUAL_HEX16(L, mixAt(0x01 | (3 << 2)));  // LUS
  TEST_ASSERT_EQUAL_HEX16(U, mixAt(0x01 | (4 << 2)));  // USL
  TEST_ASSERT_EQUAL_HEX16(U, mixAt(0x01 | (5 << 2)));  // ULS
  // Without the sprite
  TEST_ASSERT_EQUAL_HEX16(L, mixAt(0x00));
  TEST_ASSERT_EQUAL_HEX16(U, mixAt(0x00 | (2 << 2)));
  // Blend: U + L per channel, at most 7
  const uint16_t sum = (uint16_t)((std::min(7, ((U >> 6) & 7) + ((L >> 6) & 7)) << 6) | (std::min(7, ((U >> 3) & 7) + ((L >> 3) & 7)) << 3) | std::min(7, (U & 7) + (L & 7)));
  TEST_ASSERT_EQUAL_HEX16(sum, mixAt(0x00 | (6 << 2)));
  // Blend U + L - 5: 4 or less is 0, 12 or more is 7
  auto m5 = [](uint32_t v) -> uint32_t { return v <= 4 ? 0 : v >= 12 ? 7 : v - 5; };
  const uint16_t sum5 = (uint16_t)((m5(((U >> 6) & 7) + ((L >> 6) & 7)) << 6) | (m5(((U >> 3) & 7) + ((L >> 3) & 7)) << 3) | m5((U & 7) + (L & 7)));
  TEST_ASSERT_EQUAL_HEX16(sum5, mixAt(0x00 | (7 << 2)));
  // All layers on but all transparent there: the fallback colour (register 0x4A)
  nr(0x14, 0x00); nr(0x4A, 0x03); nr(0x15, 0x01);
  zx.nextLine(40, line);
  TEST_ASSERT_EQUAL_HEX16(rgb9(0x03), line[200]);
  nr(0x14, 0xE3); nr(0x4A, 0x00);
  // The clip window of the sprites cuts the sprite at the right: X2 = 10, so to pixel 42
  nr(0x1C, 0x02); nr(0x19, 0); nr(0x19, 10); nr(0x19, 0); nr(0x19, 191);
  TEST_ASSERT_EQUAL_HEX16(S, mixAt(0x01));
  TEST_ASSERT_EQUAL_HEX16(S, line[42]);
  TEST_ASSERT_NOT_EQUAL(S, line[43]);
  nr(0x1C, 0x02); nr(0x19, 0); nr(0x19, 255); nr(0x19, 0); nr(0x19, 191);
  // A Layer 2 colour with priority is in front of the sprite and the ULA
  nr(0x43, 0x10); nr(0x40, 0x40); nr(0x44, 0x1C); nr(0x44, 0x80);
  TEST_ASSERT_EQUAL_HEX16(L, mixAt(0x01 | (4 << 2)));
  TEST_ASSERT_EQUAL_HEX16(L, mixAt(0x01 | (0 << 2)));
}
static void test_mixer_transparency(void) {
  // All transparent: the fallback colour
  nr(0x14, 0x00); // the transparent colour is black: the paper there (attribute 0) is
  nr(0x4A, 0x03);
  zx.nextLine(40, line);
  TEST_ASSERT_EQUAL_HEX16(rgb9(0x03), line[40]);
  // The ULA turned off (register 0x68 bit 7)
  nr(0x14, 0xE3);
  nr(0x68, 0x80);
  zx.nextLine(40, line);
  TEST_ASSERT_EQUAL_HEX16(rgb9(0x03), line[40]);
  TEST_ASSERT_EQUAL_HEX16(rgb9(0x03), line[0]);
}
static void test_sprite_over_border_u_first(void) {
  // USL: a sprite over the border is in front of the border, as the Next has it
  zx.writeIO(0xFE, 2); zx._next.border(10, 2);
  nr(0x43, 0x20); nr(0x40, 0x60); nr(0x41, 0xE0); nr(0x43, 0);
  zx.writeIO(0x303B, 0);
  for (int i = 0; i < 256; ++i) zx.writeIO(0x5B, 0x60);
  nr(0x34, 0); nr(0x35, 4); nr(0x36, 4); nr(0x37, 0); nr(0x38, 0x80);
  nr(0x15, 0x03 | (4 << 2)); // over the border, USL
  zx.nextLine(10, line);
  TEST_ASSERT_EQUAL_HEX16(rgb9(0xE0), line[5]);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(16 + 2), line[30]);
  // LUS: the same, the border is behind the sprite
  nr(0x15, 0x03 | (3 << 2));
  zx.nextLine(10, line);
  TEST_ASSERT_EQUAL_HEX16(rgb9(0xE0), line[5]);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(16 + 2), line[30]);
  // Not over the border: clipped to the paper
  nr(0x15, 0x01);
  zx.nextLine(10, line);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(16 + 2), line[5]);
}

// ---------------------------------------------------------------- Sprites alone
static ZxNextSprites sp;
static uint16_t sbuf[320];
static void sline(uint32_t y, uint32_t clocks = 1792) { memset(sbuf, 0, sizeof(sbuf)); sp.line(y, sbuf, clocks); }
static void spriteAttr(uint32_t n, uint8_t a0, uint8_t a1, uint8_t a2, uint8_t a3, uint8_t a4) {
  sp.writeNumber(n); sp.writeAttr(0, a0, false); sp.writeAttr(1, a1, false); sp.writeAttr(2, a2, false); sp.writeAttr(3, a3, false); sp.writeAttr(4, a4, false);
}
// The lists of the sprites when lines are out (captured, not done): a reset keeps their users,
// a release never goes below 0, and a capture that finds the next list still used waits only so
// long (a platform that never calls done must not stop the Z80)
static void test_sprite_lists_users(void) {
  sp.reset();
  sp.writeControl(0x03);
  spriteAttr(0, 50, 60, 0x00, 0x80, 0);
  const uint32_t a = sp.prepare(), b = sp.prepare();
  TEST_ASSERT_EQUAL_UINT32(a, b);
  TEST_ASSERT_EQUAL_UINT32(2, sp._users[a]);
  sp.reset();                                    // a reset or a load with two lines out
  TEST_ASSERT_EQUAL_UINT32(2, sp._users[a]);
  sp.release(a); sp.release(b);
  TEST_ASSERT_EQUAL_UINT32(0, sp._users[a]);
  sp.release(a);                                 // one done too many
  TEST_ASSERT_EQUAL_UINT32(0, sp._users[a]);
  // A line out that is never done: the capture that needs its list goes on after a while
  sp.writeControl(0x03);
  spriteAttr(0, 50, 60, 0x00, 0x80, 0);
  const uint32_t held = sp.prepare();
  for (uint32_t i = 1; i < ZxNextSprites::LISTS; ++i) {
    spriteAttr(0, 50 + i, 60, 0x00, 0x80, 0);
    sp.release(sp.prepare());
  }
  spriteAttr(0, 40, 60, 0x00, 0x80, 0);
  const uint32_t n = sp.prepare();               // the list of held again: waits, then takes it
  TEST_ASSERT_EQUAL_UINT32(held, n);
  TEST_ASSERT_EQUAL_UINT32(1, sp._users[n]);
  sp.release(n);
  sp.release(held);                              // the lost line, late: no harm
  TEST_ASSERT_EQUAL_UINT32(0, sp._users[n]);
}

static void test_sprites_basic(void) {
  sp.reset();
  sp.writeControl(0x03);
  // Pattern 0: pixel (x, y) = 16 * y + x, 0xE3 transparent
  sp.writePort303b(0);
  for (int i = 0; i < 256; ++i) sp.writePort5b((uint8_t)i);
  sp.writeTransparent(0x05);
  spriteAttr(0, 50, 60, 0x00, 0x80, 0);
  sline(60);
  TEST_ASSERT_EQUAL_HEX16(0x100 | 0, sbuf[50]);
  TEST_ASSERT_EQUAL_HEX16(0x100 | 15, sbuf[65]);
  TEST_ASSERT_EQUAL_HEX16(0, sbuf[55]);             // index 5 is transparent
  TEST_ASSERT_EQUAL_HEX16(0, sbuf[66]);
  sline(61);
  TEST_ASSERT_EQUAL_HEX16(0x100 | 16, sbuf[50]);
  // X mirror, Y mirror, rotate
  spriteAttr(0, 50, 60, 0x08, 0x80, 0); sline(60); TEST_ASSERT_EQUAL_HEX16(0x100 | 15, sbuf[50]);
  spriteAttr(0, 50, 60, 0x04, 0x80, 0); sline(60); TEST_ASSERT_EQUAL_HEX16(0x100 | 240, sbuf[50]);
  spriteAttr(0, 50, 60, 0x02, 0x80, 0); sline(61); TEST_ASSERT_EQUAL_HEX16(0x100 | 0xF1, sbuf[50]);
  // Palette offset on the high nibble
  spriteAttr(0, 50, 60, 0x30, 0x80, 0); sline(60); TEST_ASSERT_EQUAL_HEX16(0x100 | 0x31, sbuf[51]);
  // X scale 2: each pixel twice
  spriteAttr(0, 50, 60, 0x00, 0xC0, 0x08); sline(60);
  TEST_ASSERT_EQUAL_HEX16(0x100 | 1, sbuf[52]); TEST_ASSERT_EQUAL_HEX16(0x100 | 1, sbuf[53]); TEST_ASSERT_EQUAL_HEX16(0x100 | 15, sbuf[81]);
  // Y scale 4: line 63 is still row 0
  spriteAttr(0, 50, 60, 0x00, 0xC0, 0x04); sline(63); TEST_ASSERT_EQUAL_HEX16(0x100 | 0, sbuf[50]); sline(64); TEST_ASSERT_EQUAL_HEX16(0x100 | 16, sbuf[50]);
  // X 9 bits: 300 shows its left 16 pixels to 315; 510 comes in at the left
  spriteAttr(0, 300 & 255, 60, 0x01, 0x80, 0); sline(60); TEST_ASSERT_EQUAL_HEX16(0x100 | 0, sbuf[300]);
  spriteAttr(0, 510 & 255, 60, 0x01, 0x80, 0); sline(60); TEST_ASSERT_EQUAL_HEX16(0x100 | 2, sbuf[0]);
  // Invisible
  spriteAttr(0, 50, 60, 0x00, 0x00, 0); sline(60); TEST_ASSERT_EQUAL_HEX16(0, sbuf[50]);
}
static void test_sprites_4bit_relative(void) {
  sp.reset();
  sp.writeControl(0x03);
  sp.writePort303b(0);
  for (int i = 0; i < 128; ++i) sp.writePort5b(0x12);   // 4-bit pattern 0: pixels 1, 2
  for (int i = 0; i < 128; ++i) sp.writePort5b(0x45);   // pattern 1 (N6)
  sp.writeTransparent(0xE3);
  // Anchor, 4-bit, pattern 0, palette offset 2
  spriteAttr(0, 100, 50, 0x20, 0xC0, 0x80);
  sline(50);
  TEST_ASSERT_EQUAL_HEX16(0x100 | 0x21, sbuf[100]);
  TEST_ASSERT_EQUAL_HEX16(0x100 | 0x22, sbuf[101]);
  // Relative sprite 1: offset (16, 0), N6 = 1 (pattern 1), palette offset added (attr2 bit 0)
  spriteAttr(1, 16, 0, 0x11, 0xC0, 0x60);
  sline(50);
  TEST_ASSERT_EQUAL_HEX16(0x100 | 0x34, sbuf[116]);
  TEST_ASSERT_EQUAL_HEX16(0x100 | 0x35, sbuf[117]);
  // Nibble 3 is transparent: the low nibble of register 0x4B (0xE3)
  for (int i = 0; i < 128; ++i) sp.writePort5b(0x31);
  spriteAttr(2, 100, 20, 0x00, 0xC1, 0x80);              // block 2 of 128 bytes: N = 1, N6 = 0
  sline(20);
  TEST_ASSERT_EQUAL_HEX16(0, sbuf[100]);
  TEST_ASSERT_EQUAL_HEX16(0x101, sbuf[101]);
  spriteAttr(2, 0, 0, 0, 0, 0);
  // The pattern of a relative sprite added to the anchor's (byte 4 bit 0): anchor pattern 2
  // (4-bit), relative pattern 1, so pattern 3
  for (int i = 0; i < 128; ++i) sp.writePort5b(0x67);
  spriteAttr(0, 100, 50, 0x20, 0xC1, 0x80);
  spriteAttr(1, 16, 0, 0x11, 0xC0, 0x61);
  sline(50);
  TEST_ASSERT_EQUAL_HEX16(0x100 | 0x36, sbuf[116]);
  TEST_ASSERT_EQUAL_HEX16(0x100 | 0x37, sbuf[117]);
  spriteAttr(1, 16, 0, 0x11, 0xC0, 0x60);
  // Invisible anchor: the relative sprite goes too
  spriteAttr(0, 100, 50, 0x20, 0x40, 0x80);
  sline(50);
  TEST_ASSERT_EQUAL_HEX16(0, sbuf[116]);
  // Unified anchor with X mirror: the offset is mirrored
  spriteAttr(0, 100, 50, 0x28, 0xC0, 0xA0);
  sline(50);
  TEST_ASSERT_EQUAL_HEX16(0x100 | 0x21, sbuf[100 + 15]);
  TEST_ASSERT_EQUAL_HEX16(0x100 | 0x34, sbuf[100 - 16 + 15]);
}
static void test_sprites_collision_order_clip(void) {
  sp.reset();
  sp.writeControl(0x03);
  sp.writePort303b(0);
  for (int i = 0; i < 256; ++i) sp.writePort5b(0x10);
  for (int i = 0; i < 256; ++i) sp.writePort5b(0x20);
  spriteAttr(0, 50, 60, 0x00, 0x80, 0);
  spriteAttr(1, 58, 60, 0x00, 0x81, 0);
  sline(60);
  TEST_ASSERT_EQUAL_HEX16(0x120, sbuf[60]);      // the later sprite on top
  TEST_ASSERT_EQUAL_HEX8(0x01, sp.readPort303b() & 0x01);
  TEST_ASSERT_EQUAL_HEX8(0x00, sp.readPort303b()); // reading clears it
  sp.writeControl(0x43);                         // sprite 0 on top
  sline(60);
  TEST_ASSERT_EQUAL_HEX16(0x110, sbuf[60]);
  // The time of a line: 1 + 2 sprites + their pixels; 20 clocks draw only a part
  sp.writeControl(0x03);
  sline(60, 20);
  TEST_ASSERT_EQUAL_HEX8(0x02, sp.readPort303b() & 0x02);
  // Clip window (the mixer applies it): not over the border, X1..X2 and Y1..Y2 of the paper + 32
  uint32_t x1, x2;
  sp.writeControl(0x01);
  sp.resetClipIndex(); sp.writeClip(20); sp.writeClip(255); sp.writeClip(10); sp.writeClip(191);
  TEST_ASSERT_TRUE(sp.window(60, x1, x2)); TEST_ASSERT_EQUAL(52, x1); TEST_ASSERT_EQUAL(287, x2);
  TEST_ASSERT_FALSE(sp.window(41, x1, x2));
  TEST_ASSERT_TRUE(sp.window(42, x1, x2));
  TEST_ASSERT_FALSE(sp.window(224, x1, x2));
  // Not over the border, the paper ends at line 223 whatever the clip says
  sp.resetClipIndex(); sp.writeClip(0); sp.writeClip(255); sp.writeClip(0); sp.writeClip(255);
  TEST_ASSERT_TRUE(sp.window(223, x1, x2));
  TEST_ASSERT_FALSE(sp.window(224, x1, x2));
  sp.resetClipIndex(); sp.writeClip(20); sp.writeClip(255); sp.writeClip(10); sp.writeClip(191);
  // Over the border: all of the 320x256
  sp.writeControl(0x03);
  TEST_ASSERT_TRUE(sp.window(0, x1, x2)); TEST_ASSERT_EQUAL(0, x1); TEST_ASSERT_EQUAL(319, x2);
  // Over the border and clipped (bit 5): X doubled, Y as it is
  sp.writeControl(0x23);
  TEST_ASSERT_TRUE(sp.window(10, x1, x2)); TEST_ASSERT_EQUAL(40, x1); TEST_ASSERT_EQUAL(319, x2);
  TEST_ASSERT_FALSE(sp.window(9, x1, x2));
}
static void test_sprite_port57(void) {
  sp.reset();
  sp.writePort303b(3);
  // Sprite 3 with 4 bytes (bit 6 of byte 3 clear), then sprite 4 with 5
  for (uint8_t b : { 1, 2, 3, 0x80, 5, 6, 7, 0xC0, 0x80 }) sp.writePort57(b);
  TEST_ASSERT_EQUAL_HEX8(0x80, sp.attr[3][3]);
  TEST_ASSERT_EQUAL_HEX8(0x00, sp.attr[3][4]);
  TEST_ASSERT_EQUAL_HEX8(5, sp.attr[4][0]);
  TEST_ASSERT_EQUAL_HEX8(0x80, sp.attr[4][4]);
  // Register 0x75 to 0x79 then the next sprite
  sp.writeNumber(10);
  sp.writeAttr(0, 9, true);
  TEST_ASSERT_EQUAL_HEX8(9, sp.attr[10][0]);
  TEST_ASSERT_EQUAL_HEX8(11, sp.readNumber());
}

// ---------------------------------------------------------------- DMA, copper, tilemap
static void test_dma_memory(void) {
  for (int i = 0; i < 16; ++i) zx.writeByte(0x8000 + i, (uint8_t)(i + 1));
  const uint8_t prog[] = {
    0x83,                    // off
    0x7D, 0x00, 0x80, 0x10, 0x00, // R0: A -> B, port A 0x8000, length 16
    0x54, 0x02,              // R1: memory, up, timing 2 cycles
    0x50, 0x02,              // R2: memory, up, timing 2 cycles
    0xAD, 0x00, 0x90,        // R4: continuous, port B 0x9000
    0xCF,                    // load
    0x87                     // on
  };
  for (uint8_t b : prog) zx.writeIO(0x6B, b);
  for (int i = 0; i < 16; ++i) TEST_ASSERT_EQUAL_HEX8(i + 1, zx.readByte(0x9000 + i));
  TEST_ASSERT_EQUAL_HEX8(0, zx.readByte(0x9010));
  // Status: the block is done, a byte went
  zx.writeIO(0x6B, 0xBF);
  TEST_ASSERT_EQUAL_HEX8(0x1B, zx.readIO(0x6B));
  // Port B fixed: all to one address
  const uint8_t prog2[] = { 0x83, 0x7D, 0x00, 0x80, 0x04, 0x00, 0x54, 0x02, 0x60, 0x02, 0xAD, 0x00, 0xA0, 0xCF, 0x87 };
  for (uint8_t b : prog2) zx.writeIO(0x6B, b);
  TEST_ASSERT_EQUAL_HEX8(4, zx.readByte(0xA000));
  TEST_ASSERT_EQUAL_HEX8(0, zx.readByte(0xA001));
}
static void test_copper(void) {
  nr(0x03, 0x93);
  at(0x8000, { 0x18, 0xFE });
  zx._Z80.iff1 = 0;
  // WAIT line 100, MOVE 0x4A = 0x1C, WAIT line 200 (stays there)
  nr(0x61, 0); nr(0x62, 0);
  for (uint8_t b : { 0x80, 100, 0x4A, 0x1C, 0x80 | 0, 200 }) nr(0x60, b);
  nr(0x4A, 0x00);
  nr(0x62, 0xC0);
  uint32_t guard = 0;
  while (zx.rasterLine() != 99 && ++guard < 100000) zx.step();
  TEST_ASSERT_EQUAL_HEX8(0x00, nrRead(0x4A));
  while (zx.rasterLine() != 101 && ++guard < 200000) zx.step();
  TEST_ASSERT_EQUAL_HEX8(0x1C, nrRead(0x4A));
}
static void test_tilemap(void) {
  // 40x32 with attributes, map at 0x6C00, tiles at 0x4C00 (bank 5)
  zx._next.border(0, 7);
  nr(0x6B, 0x80);
  nr(0x43, 0x30); nr(0x40, 0x13); nr(0x41, 0xE0); nr(0x43, 0x00);
  zx.writeByte(0x6C00 + 2 * 1, 2);       // column 1 of row 0: tile 2
  zx.writeByte(0x6C00 + 2 * 1 + 1, 0x10); // palette offset 1
  for (int i = 0; i < 32; ++i) zx.writeByte(0x4C00 + 2 * 32 + i, 0x3F);  // tile 2: pixels 3 and 15 (transparent)
  zx.nextLine(0, line);
  TEST_ASSERT_EQUAL_HEX16(rgb9(0xE0), line[8]);
  TEST_ASSERT_EQUAL_HEX16(ulaColour(16 + 7), line[9]);   // 15 is transparent: the border shows
}

// ---------------------------------------------------------------- CTC
static void test_ctc_timer(void) {
  ZxNextCtc c;
  c.reset(0);
  // Channel 0: timer, prescaler 16, time constant 10 follows, reset
  c.run(0); c.write(0, 0x07); c.write(0, 10);
  TEST_ASSERT_EQUAL_HEX8(10, c.read(0));
  c.run(16 * 3);
  TEST_ASSERT_EQUAL_HEX8(7, c.read(0));
  // At 10 ticks the count would be 0: a pulse, and the time constant again
  TEST_ASSERT_EQUAL_HEX8(0, c.status());
  c.run(16 * 10);
  TEST_ASSERT_EQUAL_HEX8(10, c.read(0));
  TEST_ASSERT_EQUAL_HEX8(0x01, c.status());
  c.clearStatus(1);
  TEST_ASSERT_EQUAL_HEX8(0, c.status());
  // Prescaler 256, time constant 0 (256)
  c.write(1, 0x27); c.write(1, 0);
  const uint64_t t = 16 * 10;
  c.run(t + 256 * 5);
  TEST_ASSERT_EQUAL_HEX8(256 - 5, c.read(1));
  // A new time constant while it runs is taken at the next pulse
  c.write(0, 0x05); c.write(0, 3);
  const uint8_t k = c.read(0);
  TEST_ASSERT_TRUE(k > 3);
  c.run(t + 256 * 5 + 16 * (k - 1));
  TEST_ASSERT_EQUAL_HEX8(1, c.read(0));
  c.run(t + 256 * 5 + 16 * k);
  TEST_ASSERT_EQUAL_HEX8(3, c.read(0));
  c.run(t + 256 * 5 + 16 * (k + 3));
  TEST_ASSERT_EQUAL_HEX8(3, c.read(0));
  // A channel that is not there
  c.write(5, 0x07); c.write(5, 9);
  TEST_ASSERT_EQUAL_HEX8(0, c.read(5));
  // Reset without a time constant: it stops, reads the time constant
  c.write(1, 0x03);
  c.run(t + 256 * 50);
  TEST_ASSERT_EQUAL_HEX8(0, c.read(1));
}
static void test_ctc_counter_cascade(void) {
  ZxNextCtc c;
  c.reset(0);
  // Channel 1 counts the pulses of channel 0: 16 bits of time, as Firelord does
  c.write(1, 0x47); c.write(1, 0);
  c.write(0, 0x07); c.write(0, 4);  // a pulse every 4 * 16 clocks
  c.run(64 * 5);
  TEST_ASSERT_EQUAL_HEX8(0, c.read(1) + 5 - 0);  // 256 - 5 as a byte, + 5 = 0
  TEST_ASSERT_EQUAL_HEX8(0x01, c.status() & 0x01);
  // A timer that waits for a trigger starts at the first pulse of the channel before
  c.write(2, 0x0F); c.write(2, 2);
  c.run(64 * 5 + 10);
  TEST_ASSERT_EQUAL_HEX8(2, c.read(2));
}
static void test_ctc_ports_and_interrupt(void) {
  nr(0x03, 0x93);
  at(0x8000, { 0x18, 0xFE });
  zx._Z80.iff1 = zx._Z80.iff2 = 0;
  // Channel 3: timer, prescaler 256, time constant 0, as Exolon does
  zx.writeIO(0x1B3B, 0x27);
  zx.writeIO(0x1B3B, 0x00);
  const uint8_t a = zx.readIO(0x1B3B);
  // 32 T-states at 3.5 MHz are 256 clocks of 28 MHz: one tick
  for (int i = 0; i < 40; ++i) zx.step();
  const uint8_t b = zx.readIO(0x1B3B);
  const uint32_t ticks = (uint8_t)(a - b);
  TEST_ASSERT_TRUE(ticks > 0);
  // Ports 0x1C3B to 0x1F3B read 0
  TEST_ASSERT_EQUAL_HEX8(0, zx.readIO(0x1C3B));
  // Register 0xC5 turns on the interrupt of channel 0; the status is in register 0xC9
  zx.writeIO(0x183B, 0x07);
  zx.writeIO(0x183B, 0x01);  // every 16 clocks
  nr(0xC5, 0x01);
  TEST_ASSERT_EQUAL_HEX8(0x01, nrRead(0xC5));
  for (int i = 0; i < 4; ++i) zx.step();
  TEST_ASSERT_EQUAL_HEX8(0x01, nrRead(0xC9) & 0x01);
  TEST_ASSERT_TRUE(zx._lane.intHold > 0 || zx._Z80.int_line);
  nr(0xC5, 0x00);
  nr(0xC9, 0xFF);
  zx.writeIO(0x183B, 0x03);
  TEST_ASSERT_EQUAL_HEX8(0x00, nrRead(0xC9) & 0x01);
}

// ---- A tape that wants more memory than there is (PulseProcRoom.h). heapLeft: what malloc has, the table of the blocks takes of it. (With the malloc
// of the board, and the memory that the smaller tables leave in pieces: test/tape)
static uint32_t heapLeft = 1 << 20, heapAsked = 0;
static PulseProcChain* heapTape = 0;
bool pulse_proc_room(uint32_t n) {
  heapAsked = n;
  return n + 3072 + (heapTape ? heapTape->_ppTzx._bi.capacity() * 4 : 0) <= heapLeft;
}
void pulse_proc_busy(void) {}
static std::vector<uint8_t> tzxOf(const std::vector<uint8_t>& blocks) {
  std::vector<uint8_t> d = { 'Z', 'X', 'T', 'a', 'p', 'e', '!', 0x1a, 1, 20 };
  d.insert(d.end(), blocks.begin(), blocks.end());
  return d;
}
static void tapeOf(PulseProcChain& c, const std::vector<uint8_t>& d, uint32_t left) {
  static MemInputStream* is = 0;
  heapTape = &c;
  c.reset(); delete is; is = new MemInputStream(d.data(), d.size());
  heapLeft = left;
  c.loadTzx(is, 3500, true);
  TEST_ASSERT_FALSE(pulseProcFull);
  bool ear = false;
  for (uint32_t n = 0; c.playing() && n < 20000; ++n) c.advance(1000, &ear);
}
void test_tape_too_long(void) {
  static PulseProcChain c;
  // 5,000 blocks with nothing in them (22, the end of a group): refused, with much memory by the limit of the code, with less of it before a table
  // is asked for that is not there
  const std::vector<uint8_t> many = tzxOf(std::vector<uint8_t>(5000, 0x22));
  tapeOf(c, many, 1 << 20);
  TEST_ASSERT_TRUE(pulseProcFull); TEST_ASSERT_TRUE(c.end()); TEST_ASSERT_EQUAL(4096 * 4, heapAsked);
  tapeOf(c, many, 9176);        // (9,800 free, the file open)
  TEST_ASSERT_TRUE(pulseProcFull); TEST_ASSERT_TRUE(c.end()); TEST_ASSERT_EQUAL(1024 * 4, heapAsked);
  tapeOf(c, many, 1000);
  TEST_ASSERT_TRUE(pulseProcFull); TEST_ASSERT_TRUE(c.end()); TEST_ASSERT_EQUAL(16 * 4, heapAsked);
  // The table does not fit while the one half as long is there, but alone: the blocks are counted, and the table is just as long. The tape after a
  // refused one plays
  for (uint32_t k : { 1024u, 1526u, 1527u }) {
    tapeOf(c, tzxOf(std::vector<uint8_t>(k, 0x22)), 9176);
    TEST_ASSERT_EQUAL(k == 1527, pulseProcFull); TEST_ASSERT_TRUE(c.end()); TEST_ASSERT_EQUAL(k * 4, heapAsked);
    TEST_ASSERT_EQUAL(k == 1527 ? 0 : k, c._ppTzx._bi.size());
    TEST_ASSERT_EQUAL(k == 1527 ? 0 : k, c._ppTzx._bi.capacity());
    for (uint32_t i = 0; i < c._ppTzx._bi.size(); ++i) TEST_ASSERT_EQUAL(10 + i, c._ppTzx._bi[i]);
  }
  // Cut off while it is counted: a broken tape, not one too long
  std::vector<uint8_t> cut(600, 0x22);
  cut.push_back(0x10); cut.push_back(0);
  tapeOf(c, tzxOf(cut), 6000);
  TEST_ASSERT_FALSE(pulseProcFull); TEST_ASSERT_TRUE(c.end());
  // A generalized data block (19) with 256 symbols of 8 pulses: 4,608 bytes
  std::vector<uint8_t> gen = { 0x19, 0, 0x20, 0, 0, 0, 0, 1, 0, 0, 0, 8, 0, 0, 0, 0, 0, 0, 0 };
  gen.resize(gen.size() + 0x2000 - 14, 1);
  const std::vector<uint8_t> genTape = tzxOf(gen);
  tapeOf(c, genTape, 6000);
  TEST_ASSERT_TRUE(pulseProcFull); TEST_ASSERT_TRUE(c.end()); TEST_ASSERT_EQUAL(256 * 9 * 2, heapAsked);
  // A select block (28) with 255 choices, each asks: shown (the tape waits), and refused without memory
  for (uint32_t left : { 12000u, 3300u }) {
    const uint32_t k = 255;
    std::vector<uint8_t> sel = { 0x28, (uint8_t)(1 + 4 * k), (uint8_t)((1 + 4 * k) >> 8), (uint8_t)k };
    for (uint32_t i = 0; i < k; ++i) { sel.push_back(1); sel.push_back(0); sel.push_back(1); sel.push_back('A'); }
    const std::vector<uint8_t> selTape = tzxOf(sel);
    tapeOf(c, selTape, left);
    TEST_ASSERT_EQUAL(left == 3300, pulseProcFull); TEST_ASSERT_EQUAL(left == 12000, c.paused());
  }
  // What was said of a refused tape does not hold for the next one, a .tap too, nor with no tape in
  static const uint8_t tap[] = { 2, 0, 0xff, 0xff };
  static MemInputStream tapStream(tap, sizeof(tap));
  tapeOf(c, many, 1000);
  TEST_ASSERT_TRUE(pulseProcFull);
  c.loadTap(&tapStream, 3500);
  TEST_ASSERT_FALSE(pulseProcFull); TEST_ASSERT_TRUE(c.playing());
  tapeOf(c, many, 1000);
  TEST_ASSERT_TRUE(pulseProcFull);
  c.reset();
  TEST_ASSERT_FALSE(pulseProcFull);
  heapLeft = 1 << 20;
}

// A .tap that is started while LD-BYTES of the ROM waits for a tape is loaded at once, also when
// the esxDOS calls are caught (the opcode fetch is then another one)
static void test_tape_while_rom_waits(void) {
  for (int calls = 0; calls < 2; ++calls) {
    zx.reset(ZxSpectrum48k);
    if (calls) esxSetUp();
    TEST_ASSERT_TRUE(zx._tapeTrapOn);
    poke(0x8000, { 0, 0, 0, 0 });
    poke(0x9000, { 0x18, 0xFE });
    poke(0xFF00, { 0x00, 0x90 });
    Z80_SP(zx._Z80) = 0xFF00;
    Z80_A(zx._Z80) = 0xFF; Z80_F(zx._Z80) = 1;
    Z80_IX(zx._Z80) = 0x8000; Z80_DE(zx._Z80) = 3;
    zx._Z80.iff1 = zx._Z80.iff2 = 0;
    Z80_PC(zx._Z80) = 0x0556;
    for (int i = 0; i < 200; ++i) zx.step();
    TEST_ASSERT_TRUE(Z80_PC(zx._Z80) < 0x0605);
    static const uint8_t tap[] = { 5, 0, 0xFF, 0x12, 0x34, 0x56, 0xFF ^ 0x12 ^ 0x34 ^ 0x56 };
    MemInputStream is(tap, sizeof(tap));
    zx.loadTap(&is);
    TEST_ASSERT_EQUAL(0x12, zx.readByte(0x8000));
    TEST_ASSERT_EQUAL(0x34, zx.readByte(0x8001));
    TEST_ASSERT_EQUAL(0x56, zx.readByte(0x8002));
    TEST_ASSERT_TRUE(carry());
    zx.ejectTape();
    if (calls) esxTearDown();
  }
}

// Loaders that enter LD-BYTES at 0x0562, with the flag byte in A', the carry and the zero flag in F'
// and the address for its end on the stack (SA/LD-RET, or for own one of theirs, with the interrupts still off): at once too, with the tape in before or put in while the ROM waits, with the esxDOS
// calls or not. (noFlag: a zero flag that the loader made, the first byte is data then)
static void test_tape_late_entry(void) {
  static const uint8_t tap[] = { 5, 0, 0xFF, 0x12, 0x34, 0x56, 0xFF ^ 0x12 ^ 0x34 ^ 0x56 };
  for (int k = 0; k < 24; ++k) {
    const bool calls = k & 1, noFlag = k & 2, wrong = k & 4, waits = k & 8, own = k & 16;
    zx.reset(ZxSpectrum48k);
    if (calls) esxSetUp();
    TEST_ASSERT_TRUE(zx._tapeTrapOn);
    poke(0x8000, { 0, 0, 0, 0, 0 });
    poke(0x9000, { 0x18, 0xFE });
    poke(0xFEFE, { 0x3F, 0x05, 0x00, 0x90 });
    Z80_SP(zx._Z80) = own ? 0xFF00 : 0xFEFE;
    Z80_A_(zx._Z80) = wrong ? 0x00 : 0xFF; Z80_F_(zx._Z80) = noFlag ? 0x41 : 1;
    Z80_IX(zx._Z80) = 0x8000; Z80_DE(zx._Z80) = noFlag ? 4 : 3;
    zx._Z80.iff1 = zx._Z80.iff2 = 0;
    Z80_PC(zx._Z80) = 0x0562;
    MemInputStream is(tap, sizeof(tap));
    if (!waits) zx.loadTap(&is);
    for (int i = 0; i < (waits ? 200 : 2); ++i) zx.step();
    if (waits) {
      TEST_ASSERT_TRUE(Z80_PC(zx._Z80) >= 0x0562 && Z80_PC(zx._Z80) < 0x0605);
      zx.loadTap(&is);
    }
    const uint8_t want[2][4] = { { 0x12, 0x34, 0x56, 0 }, { 0xFF, 0x12, 0x34, 0x56 } };
    for (int i = 0; i < 4; ++i) TEST_ASSERT_EQUAL(wrong && !noFlag ? 0 : want[noFlag][i], zx.readByte(0x8000 + i));
    for (int i = 0; i < 40; ++i) zx.step();
    TEST_ASSERT_EQUAL_HEX16(0x9000, Z80_PC(zx._Z80));
    TEST_ASSERT_EQUAL_HEX16(0xFF02, Z80_SP(zx._Z80));
    TEST_ASSERT_EQUAL(!wrong || noFlag, carry());
    TEST_ASSERT_EQUAL(!own, zx._Z80.iff1);
    zx.ejectTape();
    if (calls) esxTearDown();
  }
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_z80n_simple);
  RUN_TEST(test_z80n_barrel);
  RUN_TEST(test_z80n_pixel);
  RUN_TEST(test_z80n_block);
  RUN_TEST(test_z80n_nextreg);
  RUN_TEST(test_speed);
  RUN_TEST(test_timing);
  RUN_TEST(test_raster);
  RUN_TEST(test_line_interrupt);
  RUN_TEST(test_mmu_pages);
  RUN_TEST(test_alt_rom);
  RUN_TEST(test_nex_load);
  RUN_TEST(test_ula_standard);
  RUN_TEST(test_ula_scroll_clip);
  RUN_TEST(test_ula_next_plus);
  RUN_TEST(test_timex_hires_and_lores);
  RUN_TEST(test_capture_ula);
  RUN_TEST(test_layer2);
  RUN_TEST(test_mixer_orders);
  RUN_TEST(test_mixer_transparency);
  RUN_TEST(test_sprite_over_border_u_first);
  RUN_TEST(test_sprite_lists_users);
  RUN_TEST(test_sprites_basic);
  RUN_TEST(test_sprites_4bit_relative);
  RUN_TEST(test_sprites_collision_order_clip);
  RUN_TEST(test_sprite_port57);
  RUN_TEST(test_dma_memory);
  RUN_TEST(test_copper);
  RUN_TEST(test_tilemap);
  RUN_TEST(test_ctc_timer);
  RUN_TEST(test_ctc_counter_cascade);
  RUN_TEST(test_ctc_ports_and_interrupt);
  RUN_TEST(test_esx_program_form);
  RUN_TEST(test_esx_dot_form);
  RUN_TEST(test_esx_errors);
  RUN_TEST(test_esx_automap_off);
  RUN_TEST(test_nr02_soft_reset);
  RUN_TEST(test_nr02_hard_reset);
  RUN_TEST(test_tape_too_long);
  RUN_TEST(test_tape_while_rom_waits);
  RUN_TEST(test_tape_late_entry);
  return UNITY_END();
}
