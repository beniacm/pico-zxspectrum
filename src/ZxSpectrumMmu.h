// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

#include <stdint.h>
#include "ZxSpectrumRam.h"

// Which memory the Z80 sees in its eight slots of 8K, as the ZX Spectrum Next has it:
// the slots are set by port 0x7FFD of the 128K, by port 0x1FFD of the +3 and by the
// registers 0x50 to 0x57 of the Next (MMU0 to MMU7).
//
// The RAM is 16 pages of 8K, the eight banks of 16K of a 128K: bank n is the pages 2n and 2n+1.
// The Next has 96 or 224 pages. Here a page from 16 on has no RAM: it reads as 0xFF and
// writing to it does nothing, so a program that looks for its memory finds 16 pages.
//
// A register, MMU n for the slot at n * 0x2000:
//   0 to 15     that page of the RAM, which can be written to in the slots 0 and 1 too
//   16 to 223   no RAM
//   224 to 255  in the slots 0 and 1 the ROM (the Next sets 255 for it), elsewhere no RAM
// After a reset they are 255, 255, 10, 11, 4, 5, 0, 1: the ROM and the banks 5, 2 and 0.
//
// A write to port 0x7FFD, when it is not locked by its bit 5, sets MMU0 and MMU1 to 255
// and MMU6 and MMU7 to the bank of its bits 0 to 2. It leaves MMU2 to MMU5 as they are.
//
// Port 0x1FFD is off after a reset, as on a 128K: its addresses are port 0x7FFD then. Bit 3 of
// Next register 0x82 switches it on, as on the Next (see ZX_SPECTRUM_PORT_ENABLE_RESET in
// ZxSpectrum.h). When it is on it is locked by bit 5 of port 0x7FFD too:
//   Bit 0:        the special mode, RAM in all of the 64K
//   Bits 1 and 2: in the special mode the banks from 0x0000 on:
//                 0  0, 1, 2, 3      1  4, 5, 6, 7      2  4, 5, 6, 3      3  4, 7, 6, 3
//   Bit 2 is otherwise for the two more ROMs of the +3, which are not here, as it is with the
//   Next as a 128K. Bit 3, the motor of the disk drive, and bit 4, the printer, are not here.
// A write to either port in the special mode sets all eight registers. When the special mode
// is left MMU2 to MMU5 are set to the banks 5 and 2, and the others as port 0x7FFD sets them.
//
// Port 0x123B of the Next puts Layer 2 over the bottom 16K or 48K, for reads, for writes or for
// both, as the Next has it. It is over what the registers set and does not change them:
//   Bits 6 and 7: 0, 1 or 2: that 16K of Layer 2 from 0x0000, 3: the 48K of Layer 2 from 0x0000
//   Bit 3:        the banks of register 0x13 of the Next, otherwise the ones of register 0x12
//   Bit 2:        reads are from Layer 2
//   Bit 0:        writes are to Layer 2
//   Bit 1 is Layer 2 on, which the picture has (see ZxSpectrumNextReg.h).
// A write with bit 4 set only sets its bits 0 to 2: the number of 16K banks to go on from the
// bank of the register (0 after a reset). It is not read back. A read gives the bits 0 to 3, 6
// and 7 of the last write without bit 4, bit 4 and 5 read as 0.
// Layer 2 is in the 16K banks from the one of the register on, as the RAM is: bank n is the pages
// 2n and 2n+1. A bank from 8 on has no RAM here, as with the registers.
//
// With ZX_SPECTRUM_NEXT (the Jam tier, see ZxNextConfig.h) the memory is as on a Next with 2 MB:
//   - 224 pages of 8K. The pages 0 to 15 are the 128K of ZxSpectrum (or, with ZX_NEXT_RAM_PAGES,
//     pages of the platform too), the others come from the platform (ZxSpectrum::nextPages, see
//     README-core.txt) and a page it does not give reads as 0xFF as above.
//   - Port 0xDFFD: its bits 0 to 3 are bits 3 to 6 of the bank that port 0x7FFD puts at 0xC000.
//   - The alternate ROM of Next register 0x8C (see altRom): 16K of RAM that is read in place of
//     the ROM, or that the writes to the ROM go to.
// Without it (the Pico 1 tier) all of this is compiled out and the code is as it was.
//
// A .z80 snapshot keeps port 0x7FFD and port 0x1FFD, so what they set comes back when it is
// loaded. Port 0x1FFD is kept only when it is on, and it is on again after loading when its
// bits 0 to 2 are not 0. What was written to the registers 0x50 to 0x57 and 0x82 is not in the
// file: after loading the registers are as the two ports set them, and port 0x123B is 0.

// What is read where there is no RAM
struct ZxSpectrumNoRam {
  uint8_t b[0x2000];
  constexpr ZxSpectrumNoRam() : b() { for (uint32_t i = 0; i < sizeof(b); ++i) b[i] = 0xff; }
};

inline constexpr ZxSpectrumNoRam zx_spectrum_no_ram;

#include "ZxNextConfig.h"

#if ZX_SPECTRUM_NEXT
#define ZX_SPECTRUM_MMU_PAGES 224     // The pages of RAM of a Next with 2 MB
#else
#define ZX_SPECTRUM_MMU_PAGES 16      // The pages of RAM
#endif
#define ZX_SPECTRUM_MMU_ROM 224       // From this on a register is the ROM in the slots 0 and 1

// A function that the ports use is in RAM on the Pico, as the function that handles the ports is
#ifdef __not_in_flash_func
#define ZX_SPECTRUM_MMU_IN_RAM(f) __not_in_flash_func(f)
#else
#define ZX_SPECTRUM_MMU_IN_RAM(f) f
#endif

class ZxSpectrumMmu {

  // The address of a byte is its address for the Z80 plus this, for a read and for a write.
  // For a write it is 0 when the slot cannot be written to.
  uint8_t* _pageaddr[8];
  uint8_t* _writeaddr[8];
#if ZX_SPECTRUM_NEXT
  // For the Z80 of ZxNextZ80.c, right after the tables: the opcode fetch at an address is a plain
  // read when (address ^ _fetchWin[0]) & _fetchWin[1] is not 0, else it is the callback (set by
  // ZxSpectrum::nextPaceWatch for the callback the Z80 has; 0 and 0: always the callback)
  uint32_t _fetchWin[2];
#endif
  uint8_t _reg[8];         // MMU0 to MMU7
  uint8_t _port1ffd;       // Bits 0 to 2 of port 0x1FFD
  uint8_t _l2Port;         // Port 0x123B as it reads, without bit 1
  uint8_t _l2Offset;       // Port 0x123B written with bit 4 set: the banks to go on
  uint8_t _l2Page;         // The page of Layer 2 for slot 0, 16 for no RAM
  uint8_t* _ram;           // 16 pages of 8K, one after the other
  const uint8_t* _rom;     // The 16K of ROM that are selected
#if ZX_SPECTRUM_NEXT
  uint8_t* _pages[ZX_SPECTRUM_MMU_PAGES]; // The start of every page, 0 for a page with no RAM
  uint8_t* _alt;           // The 16K of the alternate ROM that are selected, 0 for none
  uint8_t _altCtl;         // Next register 0x8C bits 7 and 6: on, and for writes only
  uint8_t _portDffd;       // Bits 0 to 3 of port 0xDFFD
#endif

  // A slot as its register has it
  inline __attribute__((always_inline)) void mapReg(uint32_t slot) {
    const uint32_t page = _reg[slot];
    uint8_t* p;
#if ZX_SPECTRUM_NEXT
    if (page < ZX_SPECTRUM_MMU_PAGES && _pages[page]) {
      p = _pages[page] - (slot << 13);
      _writeaddr[slot] = p;
    }
    else if (slot < 2 && page >= ZX_SPECTRUM_MMU_ROM) {
      // The ROM, or the alternate ROM for reads or for writes
      const bool alt = _alt && (_altCtl & 0x80);
      const bool altWrites = alt && (_altCtl & 0x40);
      p = (uint8_t*)((alt && !altWrites) ? _alt : _rom) + (slot << 13) - (slot << 13);
      _writeaddr[slot] = altWrites ? _alt : 0;
    }
    else {
      p = (uint8_t*)zx_spectrum_no_ram.b - (slot << 13);
      _writeaddr[slot] = 0;
    }
#else
    if (page < ZX_SPECTRUM_MMU_PAGES) {
      p = _ram + (page << 13) - (slot << 13);
      _writeaddr[slot] = p;
    }
    else {
      p = (uint8_t*)(slot < 2 && page >= ZX_SPECTRUM_MMU_ROM ? _rom + (slot << 13) : zx_spectrum_no_ram.b) - (slot << 13);
      _writeaddr[slot] = 0;
    }
#endif
    _pageaddr[slot] = p;
  }

  // Layer 2 over it, in the slots 0 and 1, or 0 to 5
  inline __attribute__((always_inline)) void overlay(uint32_t slot) {
    const uint32_t l2 = _l2Port;
    if ((l2 & 0x05) && slot < ((l2 >> 6) == 3 ? 6u : 2u)) {
      const uint32_t page = _l2Page + slot;
#if ZX_SPECTRUM_NEXT
      uint8_t* q = page < ZX_SPECTRUM_MMU_PAGES && _pages[page] ? _pages[page] - (slot << 13) : 0;
#else
      uint8_t* q = page < ZX_SPECTRUM_MMU_PAGES ? _ram + (page << 13) - (slot << 13) : 0;
#endif
      if (l2 & 0x01) _writeaddr[slot] = q;
      if (l2 & 0x04) _pageaddr[slot] = q ? q : (uint8_t*)zx_spectrum_no_ram.b - (slot << 13);
    }
  }

  inline __attribute__((always_inline)) void map(uint32_t slot) {
    mapReg(slot);
    overlay(slot);
  }

  inline __attribute__((always_inline)) void bank(uint32_t slot, uint32_t bank) {
    _reg[slot] = bank << 1;
    _reg[slot + 1] = (bank << 1) + 1;
    mapReg(slot);
    mapReg(slot + 1);
  }

  // After a write to one of the two ports
  void __attribute__((noinline)) ZX_SPECTRUM_MMU_IN_RAM(ports)(uint32_t port7ffd, bool wasSpecial) {
    if (_port1ffd & 1) {
      static const uint8_t banks[4][4] = {
        { 0, 1, 2, 3 },
        { 4, 5, 6, 7 },
        { 4, 5, 6, 3 },
        { 4, 7, 6, 3 }
      };
      const uint8_t* b = banks[(_port1ffd >> 1) & 3];
      for (uint32_t i = 0; i < 4; ++i) bank(i << 1, b[i]);
    }
    else {
      _reg[0] = _reg[1] = 0xff;
      mapReg(0);
      mapReg(1);
      if (wasSpecial) {
        bank(2, 5);
        bank(4, 2);
      }
#if ZX_SPECTRUM_NEXT
      bank(6, (port7ffd & 7) | ((_portDffd & 0x0f) << 3));
#else
      bank(6, port7ffd & 7);
#endif
    }
    // and Layer 2 over the slots again
    if (_l2Port & 0x05) {
      for (uint32_t i = 0; i < 6; ++i) overlay(i);
    }
  }
  // After a write to port 0x123B or to the register of its bank
  void __attribute__((noinline)) ZX_SPECTRUM_MMU_IN_RAM(layer2)(uint32_t bank) {
    const uint32_t part = _l2Port >> 6;
    const uint32_t page = (bank + (part == 3 ? 0 : part) + _l2Offset) << 1;
    _l2Page = page < ZX_SPECTRUM_MMU_PAGES ? page : ZX_SPECTRUM_MMU_PAGES;
    for (uint32_t i = 0; i < 6; ++i) map(i);
  }
public:

  ZxSpectrumMmu() : _port1ffd(0), _l2Port(0), _l2Offset(0), _l2Page(0), _ram(0), _rom(0) {
#if ZX_SPECTRUM_NEXT
    _fetchWin[0] = _fetchWin[1] = 0;
    for (uint32_t i = 0; i < ZX_SPECTRUM_MMU_PAGES; ++i) _pages[i] = 0;
    _alt = 0;
    _altCtl = 0;
    _portDffd = 0;
#endif
    for (uint32_t i = 0; i < 8; ++i) {
      _reg[i] = 16;
      map(i);
    }
  }

  // The 128K of RAM and the ROM, as it is after a reset with port 0x7FFD as it is given
  inline void reset(uint8_t* ram, const uint8_t* rom, uint32_t port7ffd) {
    _ram = ram;
    _rom = rom;
#if ZX_SPECTRUM_NEXT
    if (ram) for (uint32_t i = 0; i < 16; ++i) _pages[i] = ram + (i << 13);
    _altCtl = 0;
    _portDffd = 0;
#endif
    _port1ffd = 0;
    _l2Port = 0;
    _l2Offset = 0;
    ports(port7ffd, true);
  }

  // A write to port 0x7FFD that is not locked, with the ROM that it selects
  inline __attribute__((always_inline)) void write7ffd(uint32_t port7ffd, const uint8_t* rom) {
    _rom = rom;
    ports(port7ffd, false);
  }

  // A write to port 0x1FFD that is not locked
  inline __attribute__((always_inline)) void write1ffd(uint32_t port1ffd, uint32_t port7ffd) {
    const bool wasSpecial = _port1ffd & 1;
    _port1ffd = port1ffd & 7;
    ports(port7ffd, wasSpecial);
  }

  inline uint8_t port1ffd() { return _port1ffd; }

  // A write to port 0x123B, with the 16K bank of register 0x12 or 0x13 as layer2Shadow says
  inline void write123b(uint32_t v, uint32_t bank) {
    if (v & 0x10) _l2Offset = v & 7; else _l2Port = v & 0xCD;
    layer2(bank);
  }

  // When the register of the bank was written
  inline void layer2Bank(uint32_t bank) { if (_l2Port & 0x05) layer2(bank); }

  // Port 0x123B maps the banks of register 0x13
  inline bool layer2Shadow() { return _l2Port & 0x08; }

  // Port 0x123B as it reads, without bit 1
  inline uint8_t port123b() { return _l2Port; }

  // The registers 0x50 to 0x57 of the Next
  inline __attribute__((always_inline)) void writeReg(uint32_t slot, uint8_t v) {
    _reg[slot & 7] = v;
    map(slot & 7);
  }

  inline uint8_t readReg(uint32_t slot) { return _reg[slot & 7]; }

  // The 16K of ROM when the slot from 0x0000 shows the ROM, otherwise 0
#if ZX_SPECTRUM_NEXT
  inline const uint8_t* slot0Rom() { return _reg[0] >= ZX_SPECTRUM_MMU_ROM && !(_l2Port & 0x04) && !((_altCtl & 0xC0) == 0x80 && _alt) ? _rom : 0; }

  // The pages from 16 on, from the platform: pages[n] is the start of page n, or 0 for no RAM.
  // The pages 0 to 15 stay the 128K of reset, or with ZX_NEXT_RAM_PAGES are taken from pages too.
  inline void pages(uint8_t* const* pages) {
    for (uint32_t i = ZX_NEXT_RAM_PAGES ? 0 : 16; i < ZX_SPECTRUM_MMU_PAGES; ++i) _pages[i] = pages ? pages[i] : 0;
    for (uint32_t i = 0; i < 8; ++i) map(i);
  }
  inline uint8_t* page(uint32_t n) { return n < ZX_SPECTRUM_MMU_PAGES ? _pages[n] : 0; }

  // The ROM and the alternate ROM, with Next register 0x8C bits 7 and 6 (ctl) and the 16K of the
  // alternate ROM that the ROM of the machine selects (0 for none). Only the slots 0 and 1 change.
  inline void rom(const uint8_t* rom, uint8_t* alt, uint32_t ctl) {
    _rom = rom;
    _alt = alt;
    _altCtl = ctl & 0xC0;
    map(0);
    map(1);
  }

  // A write to port 0xDFFD that is not locked
  inline void writeDffd(uint32_t v, uint32_t port7ffd) {
    _portDffd = v & 0x0f;
    ports(port7ffd, false);
  }
  inline uint8_t portDffd() { return _portDffd; }
#else
  inline const uint8_t* slot0Rom() { return _reg[0] >= ZX_SPECTRUM_MMU_ROM && !(_l2Port & 0x04) ? _rom : 0; }
#endif

  inline uint8_t* memaddr(uint32_t address) {
    return address + _pageaddr[address >> 13];
  }

  // What memaddr is for a write, 0 when the slot of the address cannot be written to:
  // the address of the byte is the address for the Z80 plus this
  inline uint8_t* writeaddr(uint32_t address) {
    return _writeaddr[address >> 13];
  }

  inline bool readOnly(uint32_t address) {
    return !writeaddr(address);
  }

  // The two tables (for the Z80 of ZxNextZ80.c, which reads and writes through them at once)
  uint8_t* const* readTable() const { return _pageaddr; }
  uint8_t* const* writeTable() const { return _writeaddr; }
#if ZX_SPECTRUM_NEXT
  const uint32_t* fetchWindow() const { return _fetchWin; }
  void fetchWindow(uint32_t key, uint32_t mask) { _fetchWin[0] = key; _fetchWin[1] = mask; }
#endif
};
