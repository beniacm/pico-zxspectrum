#include "unity.h"
#include <string.h>
#include "ZxSpectrumMmu.h"

// A fake 128K of RAM: every byte tells its page and its offset, so a read shows where it came from
static uint8_t ram[16][0x2000];

// The RAM of the emulator comes from this function (ZxSpectrumRam.h): here the array above
uint8_t* zx_spectrum_ram_bank(uint32_t bank) { return &ram[(bank & 7) * 2][0]; }
// Two fake ROMs of 16K
static uint8_t rom1[0x4000];
static uint8_t rom2[0x4000];

static uint8_t ramByte(uint32_t page, uint32_t offset) { return (uint8_t)(page * 16 + (offset % 13)); }
static uint8_t romByte(uint32_t r, uint32_t offset) { return (uint8_t)(0x80 + r * 0x20 + (offset >> 13) * 0x10 + (offset % 11)); }

void setUp(void) {
  for (uint32_t p = 0; p < 16; ++p) for (uint32_t i = 0; i < 0x2000; ++i) ram[p][i] = ramByte(p, i);
  for (uint32_t i = 0; i < 0x4000; ++i) {
    rom1[i] = romByte(1, i);
    rom2[i] = romByte(2, i);
  }
}
void tearDown(void) {}

// As ZxSpectrum reads and writes a byte
static uint8_t rd(ZxSpectrumMmu &m, uint32_t a) { return *m.memaddr(a); }
static void wr(ZxSpectrumMmu &m, uint32_t a, uint8_t v) {
  uint8_t* p = m.writeaddr(a);
  if (p) {
    // A write goes where a read comes from, without port 0x123B
    if (!(m.port123b() & 0x05)) TEST_ASSERT_EQUAL_PTR(m.memaddr(a), p + a);
    p[a] = v;
  }
}

static const uint32_t offsets[] = { 0, 1, 12, 0x100, 0x1ffe, 0x1fff };

static void ramUnchanged(void) {
  for (uint32_t q = 0; q < 16; ++q) for (uint32_t i = 0; i < 0x2000; ++i) TEST_ASSERT_EQUAL_HEX8(ramByte(q, i), ram[q][i]);
}

// What a slot shows
static void slotIsRam(ZxSpectrumMmu &m, uint32_t slot, uint32_t page) {
  for (uint32_t o : offsets) TEST_ASSERT_EQUAL_HEX8(ram[page][o], rd(m, (slot << 13) + o));
  TEST_ASSERT_EQUAL_PTR(&ram[page][0], m.memaddr(slot << 13));
  TEST_ASSERT_EQUAL_PTR(&ram[page][0x1fff], m.memaddr((slot << 13) + 0x1fff));
  TEST_ASSERT_FALSE(m.readOnly(slot << 13));
  TEST_ASSERT_FALSE(m.readOnly((slot << 13) + 0x1fff));
}

static void slotIsRom(ZxSpectrumMmu &m, uint32_t slot, const uint8_t* rom) {
  for (uint32_t o : offsets) TEST_ASSERT_EQUAL_HEX8(rom[(slot << 13) + o], rd(m, (slot << 13) + o));
  TEST_ASSERT_EQUAL_PTR(rom + (slot << 13), m.memaddr(slot << 13));
  TEST_ASSERT_TRUE(m.readOnly(slot << 13));
  TEST_ASSERT_TRUE(m.readOnly((slot << 13) + 0x1fff));
}

static void slotIsNoRam(ZxSpectrumMmu &m, uint32_t slot) {
  for (uint32_t o : offsets) TEST_ASSERT_EQUAL_HEX8(0xff, rd(m, (slot << 13) + o));
  TEST_ASSERT_EQUAL_PTR(zx_spectrum_no_ram.b, m.memaddr(slot << 13));
  TEST_ASSERT_TRUE(m.readOnly(slot << 13));
  TEST_ASSERT_TRUE(m.readOnly((slot << 13) + 0x1fff));
}

static void regsAre(ZxSpectrumMmu &m, const uint8_t (&r)[8]) {
  for (uint32_t i = 0; i < 8; ++i) TEST_ASSERT_EQUAL_UINT8_MESSAGE(r[i], m.readReg(i), "MMU register");
}

// Slots 2 to 7 show the RAM pages of the registers, the slots 0 and 1 the ROM
static void standardMap(ZxSpectrumMmu &m, const uint8_t* rom, uint32_t bank7ffd) {
  const uint8_t r[8] = { 255, 255, 10, 11, 4, 5, (uint8_t)(bank7ffd * 2), (uint8_t)(bank7ffd * 2 + 1) };
  regsAre(m, r);
  slotIsRom(m, 0, rom);
  slotIsRom(m, 1, rom);
  for (uint32_t s = 2; s < 8; ++s) slotIsRam(m, s, r[s]);
}

static void test_before_reset_no_ram(void) {
  ZxSpectrumMmu m;
  for (uint32_t s = 0; s < 8; ++s) slotIsNoRam(m, s);
}

static void test_reset_values(void) {
  ZxSpectrumMmu m;
  m.reset(&ram[0][0], rom1, 0);
  standardMap(m, rom1, 0);
  TEST_ASSERT_EQUAL_UINT8(0, m.port1ffd());
  // With port 0x7FFD as given
  m.reset(&ram[0][0], rom2, 0x13);
  standardMap(m, rom2, 3);
  // A reset leaves the special mode and puts back MMU2 to MMU5
  m.write1ffd(1, 0);
  m.writeReg(3, 200);
  m.reset(&ram[0][0], rom1, 0);
  standardMap(m, rom1, 0);
  TEST_ASSERT_EQUAL_UINT8(0, m.port1ffd());
}

static void test_registers_read_write(void) {
  ZxSpectrumMmu m;
  m.reset(&ram[0][0], rom1, 0);
  for (uint32_t s = 0; s < 8; ++s) {
    for (uint32_t v = 0; v < 256; ++v) {
      m.writeReg(s, v);
      TEST_ASSERT_EQUAL_UINT8(v, m.readReg(s));
    }
  }
  // Only the slot that is written changes, and the slot number is taken modulo 8
  m.reset(&ram[0][0], rom1, 0);
  m.writeReg(8 + 3, 7);
  const uint8_t r[8] = { 255, 255, 10, 7, 4, 5, 0, 1 };
  regsAre(m, r);
  TEST_ASSERT_EQUAL_UINT8(7, m.readReg(8 + 3));
  slotIsRam(m, 3, 7);
}

static void test_ram_pages_in_every_slot(void) {
  for (uint32_t s = 0; s < 8; ++s) {
    for (uint32_t p = 0; p < 16; ++p) {
      setUp();
      ZxSpectrumMmu m;
      m.reset(&ram[0][0], rom1, 0);
      m.writeReg(s, p);
      slotIsRam(m, s, p);
      wr(m, (s << 13) + 5, 0xA5);
      wr(m, (s << 13) + 0x1fff, 0x5A);
      TEST_ASSERT_EQUAL_HEX8(0xA5, ram[p][5]);
      TEST_ASSERT_EQUAL_HEX8(0x5A, ram[p][0x1fff]);
      TEST_ASSERT_EQUAL_HEX8(0xA5, rd(m, (s << 13) + 5));
      // Nothing else was written
      ram[p][5] = ramByte(p, 5);
      ram[p][0x1fff] = ramByte(p, 0x1fff);
      ramUnchanged();
    }
  }
}

static void test_pages_without_ram(void) {
  ZxSpectrumMmu m;
  m.reset(&ram[0][0], rom1, 0);
  for (uint32_t s = 0; s < 8; ++s) {
    for (uint32_t p = 16; p < 224; ++p) {
      m.writeReg(s, p);
      slotIsNoRam(m, s);
      wr(m, (s << 13) + 5, 0x12);
      TEST_ASSERT_EQUAL_HEX8(0xff, rd(m, (s << 13) + 5));
    }
    // A page of RAM is RAM again
    m.writeReg(s, s);
    slotIsRam(m, s, s);
  }
  ramUnchanged();
  for (uint32_t i = 0; i < 0x2000; ++i) TEST_ASSERT_EQUAL_HEX8(0xff, zx_spectrum_no_ram.b[i]);
}

static void test_rom_pages(void) {
  ZxSpectrumMmu m;
  m.reset(&ram[0][0], rom1, 0);
  for (uint32_t p = 224; p < 256; ++p) {
    for (uint32_t s = 0; s < 8; ++s) m.writeReg(s, p);
    slotIsRom(m, 0, rom1);
    slotIsRom(m, 1, rom1);
    for (uint32_t s = 2; s < 8; ++s) slotIsNoRam(m, s);
    // Writes to the ROM do nothing
    wr(m, 0x0005, 0x12);
    wr(m, 0x2005, 0x12);
    TEST_ASSERT_EQUAL_HEX8(romByte(1, 5), rom1[5]);
    TEST_ASSERT_EQUAL_HEX8(romByte(1, 0x2005), rom1[0x2005]);
  }
  // RAM in slot 0 and the ROM in slot 1 is the second half of the ROM there
  m.writeReg(0, 0);
  m.writeReg(1, 255);
  slotIsRam(m, 0, 0);
  slotIsRom(m, 1, rom1);
  m.writeReg(0, 224);
  m.writeReg(1, 1);
  slotIsRom(m, 0, rom1);
  slotIsRam(m, 1, 1);
}

static void test_7ffd(void) {
  for (uint32_t v = 0; v < 256; ++v) {
    ZxSpectrumMmu m;
    m.reset(&ram[0][0], rom1, 0);
    // MMU2 to MMU5 are kept, MMU0 and MMU1 are the ROM again
    m.writeReg(0, 3);
    m.writeReg(1, 100);
    m.writeReg(2, 12);
    m.writeReg(3, 13);
    m.writeReg(4, 99);
    m.writeReg(5, 250);
    m.write7ffd(v, v & 0x10 ? rom2 : rom1);
    const uint8_t r[8] = { 255, 255, 12, 13, 99, 250, (uint8_t)((v & 7) * 2), (uint8_t)((v & 7) * 2 + 1) };
    regsAre(m, r);
    slotIsRom(m, 0, v & 0x10 ? rom2 : rom1);
    slotIsRom(m, 1, v & 0x10 ? rom2 : rom1);
    slotIsRam(m, 2, 12);
    slotIsRam(m, 3, 13);
    slotIsNoRam(m, 4);
    slotIsNoRam(m, 5);
    slotIsRam(m, 6, (v & 7) * 2);
    slotIsRam(m, 7, (v & 7) * 2 + 1);
  }
}

static void test_7ffd_rom(void) {
  ZxSpectrumMmu m;
  m.reset(&ram[0][0], rom1, 0);
  m.write7ffd(0x10, rom2);
  standardMap(m, rom2, 0);
  m.write7ffd(0x00, rom1);
  standardMap(m, rom1, 0);
  // The ROM of MMU0 and MMU1 from 224 on is the one that was selected last
  m.write7ffd(0x10, rom2);
  m.writeReg(0, 0);
  m.writeReg(1, 0);
  m.writeReg(0, 224);
  m.writeReg(1, 230);
  slotIsRom(m, 0, rom2);
  slotIsRom(m, 1, rom2);
}

static const uint8_t specialBanks[4][4] = {
  { 0, 1, 2, 3 },
  { 4, 5, 6, 7 },
  { 4, 5, 6, 3 },
  { 4, 7, 6, 3 }
};

static void isSpecial(ZxSpectrumMmu &m, uint32_t c) {
  for (uint32_t i = 0; i < 4; ++i) {
    TEST_ASSERT_EQUAL_UINT8(specialBanks[c][i] * 2, m.readReg(i * 2));
    TEST_ASSERT_EQUAL_UINT8(specialBanks[c][i] * 2 + 1, m.readReg(i * 2 + 1));
    slotIsRam(m, i * 2, specialBanks[c][i] * 2);
    slotIsRam(m, i * 2 + 1, specialBanks[c][i] * 2 + 1);
  }
}

static void test_1ffd_special_modes(void) {
  for (uint32_t c = 0; c < 4; ++c) {
    for (uint32_t high = 0; high < 0x100; high += 8) {
      setUp();
      ZxSpectrumMmu m;
      m.reset(&ram[0][0], rom1, 0);
      m.writeReg(2, 99);
      m.write1ffd(high | (c << 1) | 1, 0);
      TEST_ASSERT_EQUAL_UINT8((c << 1) | 1, m.port1ffd());
      isSpecial(m, c);
      // RAM can be written in all of the 64K
      for (uint32_t s = 0; s < 8; ++s) {
        wr(m, (s << 13) + 7, 0xC3);
        TEST_ASSERT_EQUAL_HEX8(0xC3, ram[specialBanks[c][s >> 1] * 2 + (s & 1)][7]);
      }
    }
  }
  // From one special mode to the other
  ZxSpectrumMmu m;
  m.reset(&ram[0][0], rom1, 0);
  for (uint32_t c = 0; c < 4; ++c) {
    m.write1ffd((c << 1) | 1, 0);
    isSpecial(m, c);
  }
  for (uint32_t c = 4; c-- > 0;) {
    m.write1ffd((c << 1) | 1, 0);
    isSpecial(m, c);
  }
}

static void test_1ffd_leave_special(void) {
  for (uint32_t c = 0; c < 4; ++c) {
    for (uint32_t b = 0; b < 8; ++b) {
      ZxSpectrumMmu m;
      m.reset(&ram[0][0], rom1, 0);
      m.write7ffd(b | 0x10, rom2);
      m.write1ffd((c << 1) | 1, b | 0x10);
      m.writeReg(3, 200);
      // Bit 2 on its own is not the special mode
      m.write1ffd(c & 2 ? 4 : 0, b | 0x10);
      TEST_ASSERT_EQUAL_UINT8(c & 2 ? 4 : 0, m.port1ffd());
      standardMap(m, rom2, b);
    }
  }
}

static void test_1ffd_without_special(void) {
  // Not in the special mode: MMU2 to MMU5 stay, MMU0, MMU1, MMU6 and MMU7 are set as by port 0x7FFD
  ZxSpectrumMmu m;
  m.reset(&ram[0][0], rom1, 0);
  m.writeReg(0, 3);
  m.writeReg(2, 12);
  m.writeReg(5, 100);
  m.writeReg(6, 9);
  m.writeReg(7, 9);
  m.write1ffd(4, 2);
  const uint8_t r[8] = { 255, 255, 12, 11, 4, 100, 4, 5 };
  regsAre(m, r);
  slotIsRom(m, 0, rom1);
  slotIsRam(m, 2, 12);
  slotIsNoRam(m, 5);
  slotIsRam(m, 6, 4);
  slotIsRam(m, 7, 5);
}

static void test_7ffd_in_special(void) {
  ZxSpectrumMmu m;
  m.reset(&ram[0][0], rom1, 0);
  m.write1ffd(3, 0);
  m.writeReg(0, 200);
  // A write to port 0x7FFD sets all eight registers to the special mode again
  m.write7ffd(0x15, rom2);
  isSpecial(m, 1);
  // and its bank and ROM are there when the special mode is left
  m.write1ffd(0, 0x15);
  standardMap(m, rom2, 5);
}

static void test_read_only_everywhere(void) {
  ZxSpectrumMmu m;
  m.reset(&ram[0][0], rom1, 0);
  const uint8_t r[8] = { 255, 3, 20, 11, 230, 5, 0, 15 };
  for (uint32_t s = 0; s < 8; ++s) m.writeReg(s, r[s]);
  const bool ro[8] = { true, false, true, false, true, false, false, false };
  for (uint32_t a = 0; a < 0x10000; ++a) TEST_ASSERT_EQUAL(ro[a >> 13], m.readOnly(a));
  // In the special mode nothing
  m.write1ffd(1, 0);
  for (uint32_t a = 0; a < 0x10000; ++a) TEST_ASSERT_FALSE(m.readOnly(a));
  // Back to the ROM in the slots 0 and 1
  m.write1ffd(0, 0);
  for (uint32_t a = 0; a < 0x10000; ++a) TEST_ASSERT_EQUAL(a < 0x4000, m.readOnly(a));
}

// ---- Port 0x123B, Layer 2 over the bottom 16K or 48K

// What a slot shows for reads, as the registers have it without Layer 2
static void slotIsReg(ZxSpectrumMmu &m, uint32_t slot, const uint8_t* rom) {
  const uint32_t r = m.readReg(slot);
  if (r < 16) slotIsRam(m, slot, r);
  else if (slot < 2 && r >= 224) slotIsRom(m, slot, rom);
  else slotIsNoRam(m, slot);
}

// All 8 slots for the port: Layer 2 from page l2 (16 and more no RAM) for reads and writes as it says
static void layer2Map(ZxSpectrumMmu &m, uint32_t port, uint32_t l2, const uint8_t* rom) {
  const uint32_t slots = (port >> 6) == 3 ? 6 : 2;
  for (uint32_t s = 0; s < 8; ++s) {
    const bool over = s < slots;
    const uint32_t page = l2 + s;
    // Reads
    if (over && (port & 0x04)) {
      if (page < 16) {
        for (uint32_t o : offsets) TEST_ASSERT_EQUAL_HEX8(ram[page][o], rd(m, (s << 13) + o));
        TEST_ASSERT_EQUAL_PTR(&ram[page][0], m.memaddr(s << 13));
      }
      else {
        for (uint32_t o : offsets) TEST_ASSERT_EQUAL_HEX8(0xff, rd(m, (s << 13) + o));
      }
    }
    else if (m.readReg(s) < 16) {
      TEST_ASSERT_EQUAL_PTR(&ram[m.readReg(s)][0], m.memaddr(s << 13));
    }
    else if (s < 2 && m.readReg(s) >= 224) {
      TEST_ASSERT_EQUAL_PTR(rom + (s << 13), m.memaddr(s << 13));
    }
    else {
      TEST_ASSERT_EQUAL_PTR(zx_spectrum_no_ram.b, m.memaddr(s << 13));
    }
    // Writes
    if (over && (port & 0x01)) {
      if (page < 16) TEST_ASSERT_EQUAL_PTR(&ram[page][0], m.writeaddr(s << 13) + (s << 13));
      else TEST_ASSERT_NULL(m.writeaddr(s << 13));
    }
    else if (m.readReg(s) < 16) {
      TEST_ASSERT_EQUAL_PTR(&ram[m.readReg(s)][0], m.writeaddr(s << 13) + (s << 13));
    }
    else {
      TEST_ASSERT_NULL(m.writeaddr(s << 13));
    }
  }
  // The tape traps see the ROM only when it is read
  TEST_ASSERT_EQUAL_PTR(m.readReg(0) >= 224 && !(port & 0x04) ? rom : 0, m.slot0Rom());
}

static void test_123b_after_reset(void) {
  ZxSpectrumMmu m;
  m.reset(&ram[0][0], rom1, 0);
  TEST_ASSERT_EQUAL_HEX8(0, m.port123b());
  TEST_ASSERT_FALSE(m.layer2Shadow());
  m.write123b(0x07, 8);
  m.write123b(0x13, 8);
  m.reset(&ram[0][0], rom1, 0);
  TEST_ASSERT_EQUAL_HEX8(0, m.port123b());
  standardMap(m, rom1, 0);
  // The offset is 0 again too
  m.write123b(0x05, 2);
  layer2Map(m, 0x05, 4, rom1);
}

static void test_123b_all_values(void) {
  // The banks of RAM and some without, up to 127 and 7 more, which is more than 255 pages
  static const uint32_t banks[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 120, 125, 126, 127 };
  for (uint32_t bank : banks) {
    for (uint32_t offset = 0; offset < 8; ++offset) {
      for (uint32_t v = 0; v < 256; ++v) {
        if (v & 0x10) continue;
        ZxSpectrumMmu m;
        m.reset(&ram[0][0], rom1, 0);
        m.write123b(0x10 | offset | (v & 0xe8), bank);
        // The offset is not read back
        TEST_ASSERT_EQUAL_HEX8(0, m.port123b());
        m.write123b(v, bank);
        // Bit 1 is the picture, bits 4 and 5 read as 0
        TEST_ASSERT_EQUAL_HEX8(v & 0xcd, m.port123b());
        TEST_ASSERT_EQUAL(v & 0x08 ? true : false, m.layer2Shadow());
        const uint32_t part = v >> 6;
        const uint32_t page = (bank + (part == 3 ? 0 : part) + offset) * 2;
        layer2Map(m, v, page, rom1);
        // The registers are as they were
        const uint8_t r[8] = { 255, 255, 10, 11, 4, 5, 0, 1 };
        regsAre(m, r);
      }
    }
  }
}

static void test_123b_reads_and_writes(void) {
  ZxSpectrumMmu m;
  m.reset(&ram[0][0], rom1, 0);
  // Writes only: a write to 0x0005 goes to bank 3 of Layer 2, a read is the ROM
  m.write123b(0x01, 3);
  wr(m, 0x0005, 0xA5);
  wr(m, 0x3fff, 0x5A);
  TEST_ASSERT_EQUAL_HEX8(0xA5, ram[6][5]);
  TEST_ASSERT_EQUAL_HEX8(0x5A, ram[7][0x1fff]);
  TEST_ASSERT_EQUAL_HEX8(rom1[5], rd(m, 0x0005));
  // Reads too
  m.write123b(0x05, 3);
  TEST_ASSERT_EQUAL_HEX8(0xA5, rd(m, 0x0005));
  TEST_ASSERT_EQUAL_HEX8(0x5A, rd(m, 0x3fff));
  // The second third, from 0x0000
  m.write123b(0x45, 3);
  wr(m, 0x0005, 0x11);
  TEST_ASSERT_EQUAL_HEX8(0x11, ram[8][5]);
  // The 48K: a write at 0x8000 goes to the third bank
  m.write123b(0xc1, 3);
  wr(m, 0x8005, 0x22);
  TEST_ASSERT_EQUAL_HEX8(0x22, ram[10][5]);
  TEST_ASSERT_EQUAL_HEX8(ramByte(4, 5), rd(m, 0x8005));
  // and 0xC000 on is not Layer 2
  wr(m, 0xc005, 0x33);
  TEST_ASSERT_EQUAL_HEX8(0x33, ram[0][5]);
  // Off: all as it was
  m.write123b(0x00, 3);
  standardMap(m, rom1, 0);
  // A bank without RAM: writes are lost, reads are 0xFF
  setUp();
  m.write123b(0xc5, 6);
  layer2Map(m, 0xc5, 12, rom1);
  wr(m, 0x8000, 0x44);
  TEST_ASSERT_EQUAL_HEX8(0xff, rd(m, 0x8000));
  ramUnchanged();
}

static void test_123b_with_the_other_ports(void) {
  ZxSpectrumMmu m;
  m.reset(&ram[0][0], rom1, 0);
  m.write123b(0xc5, 0);
  // Port 0x7FFD and the registers change what is under Layer 2, and it stays over it
  m.write7ffd(0x13, rom2);
  m.writeReg(2, 9);
  m.writeReg(6, 12);
  layer2Map(m, 0xc5, 0, rom2);
  slotIsRam(m, 6, 12);
  m.write1ffd(1, 0x13);
  layer2Map(m, 0xc5, 0, rom2);
  m.write1ffd(0, 0x13);
  // A new bank of the register, as after a write to register 0x12
  m.layer2Bank(2);
  layer2Map(m, 0xc5, 4, rom2);
  // and with the 16K from the third on
  m.write123b(0x10 | 1, 2);
  layer2Map(m, 0xc5, 6, rom2);
  m.write123b(0x85, 2);
  layer2Map(m, 0x85, 10, rom2);
  // When it is not mapped in a new bank does nothing, the next write to the port takes it
  m.write123b(0x80, 2);
  m.layer2Bank(5);
  standardMap(m, rom2, 3);
  m.write123b(0x81, 5);
  layer2Map(m, 0x81, 16, rom2);
  m.write123b(0x10, 5);
  m.write123b(0x81, 5);
  layer2Map(m, 0x81, 14, rom2);
  // Turned off, the slots are as the registers set them
  m.write123b(0x00, 5);
  for (uint32_t s = 0; s < 8; ++s) slotIsReg(m, s, rom2);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_before_reset_no_ram);
  RUN_TEST(test_reset_values);
  RUN_TEST(test_registers_read_write);
  RUN_TEST(test_ram_pages_in_every_slot);
  RUN_TEST(test_pages_without_ram);
  RUN_TEST(test_rom_pages);
  RUN_TEST(test_7ffd);
  RUN_TEST(test_7ffd_rom);
  RUN_TEST(test_1ffd_special_modes);
  RUN_TEST(test_1ffd_leave_special);
  RUN_TEST(test_1ffd_without_special);
  RUN_TEST(test_7ffd_in_special);
  RUN_TEST(test_read_only_everywhere);
  RUN_TEST(test_123b_after_reset);
  RUN_TEST(test_123b_all_values);
  RUN_TEST(test_123b_reads_and_writes);
  RUN_TEST(test_123b_with_the_other_ports);
  return UNITY_END();
}
