// SPDX-License-Identifier: MIT
// Copyright (c) 2026 fruit-bat
#if ZX_SPECTRUM_NEXT
// The one copy of the 128K ROMs in the Jam tier (see ZxSpectrum.h)
#define ZX_SPECTRUM_ROMS_HERE
#endif
#include "ZxSpectrum.h"
#include "basic.h"
#ifdef ZX_SPECTRUM_EXTRA_ROMS
// Made in the build folder by zx_extra_roms.cmake from the list in ZX_EXTRA_ROMS
#include "zx_extra_roms.h"
#else
#define ZX_SPECTRUM_EXTRA_ROM_COUNT 0
static const ZxSpectrumExtraRom* const zx_spectrum_extra_roms = 0;
#endif

#include <string.h>
#include <pico/printf.h>
#include <pico/stdlib.h>
#include "SizingOutputStream.h"

#if ZX_SPECTRUM_NEXT
extern const unsigned char* const zx_next_128k_rom_1 = zx_128k_rom_1;
extern const unsigned char* const zx_next_128k_rom_2 = zx_128k_rom_2;
#endif

#ifndef ZX_SPECTRUM_INT_SRC 
#define ZX_SPECTRUM_INT_SRC SyncToCpu
#endif

#if ZX_SPECTRUM_RAM_FROM_PLATFORM && !ZX_NEXT_RAM_PAGES
// The RAM of the 128K in the RAM of the Pico, unless the board has its own zx_spectrum_ram_bank
static uint8_t zx_spectrum_ram[ZX_SPECTRUM_RAM_BANKS][ZX_SPECTRUM_RAM_BANK_SIZE];
uint8_t* __attribute__((weak)) __not_in_flash_func(zx_spectrum_ram_bank)(uint32_t bank) {
  return zx_spectrum_ram[bank & (ZX_SPECTRUM_RAM_BANKS - 1)];
}
#endif

ZxSpectrum::ZxSpectrum(
    ZxSpectrumKeyboard *keyboard1,
    ZxSpectrumKeyboard *keyboard2,
    ZxSpectrumJoystick *joystick,
    ZxSpectrumMouse *mouse
) :
  _moderate(9),
  _keyboard1(keyboard1),
  _keyboard2(keyboard2),
  _joystick(joystick),
  _mouse(mouse),
  _borderColour(7),
  _port254(0),
  _portMem(0),
  _portEnable(ZX_SPECTRUM_PORT_ENABLE_RESET),
  _romFixed(0),
  _extraRom(-1),
  _ear(false),
  _earInvert(0),
  _earDc(0),
  _intSource(ZX_SPECTRUM_INT_SRC),
  _mute(false),
  _buzzer(0),
  _buzzerl(0),
  _bzf(0),
  _sl(0),
  _slc(0),
  _tapeFiles(0),
  _tapeTraps(true),
  _tapeInTrap(false),
#if ZX_SPECTRUM_NEXT
  _tapeLate(false),
#endif
  _tapeWaitSp(0),
  _speed(0),
  _speedFrac(0),
  _nextReg08(0x10)
#if ZX_SPECTRUM_NEXT
  , _lineHandler(0),
  _lineContext(0),
  _log(0),
  _files(0),
  _esxDot(false),
  _nextResetAsked(0),
  _nextLastReset(2),
  _tapeTrapOn(false),
  _nexRun(false)
#endif
{ 
#if ZX_SPECTRUM_RAM_FROM_PLATFORM && !ZX_NEXT_RAM_PAGES
  _RAM = (uint8_t (*)[ZX_SPECTRUM_RAM_BANK_SIZE])zx_spectrum_ram_bank(0);
#endif
  // Initialise to the null audio driver
  setAudioDriver(&_zx_spectrum_audio_drivers[zx_spectrum_audio_driver_null_index]);
  z80Power(true);
  _Z80.context = this;
  _Z80.options = Z80_MODEL_ZILOG_NMOS;
  _Z80.read = readByte;
  _Z80.fetch = readByte;
  _Z80.fetch_opcode = readByte;
  _Z80.write = writeByte;
  _Z80.in = readIO;
  _Z80.out = writeIO;
  _Z80.inta = readInt;
#if ZX_SPECTRUM_NEXT
  nextInit();
#endif
  reset(ZxSpectrum128k);
}

void ZxSpectrum::setAudioDriver(zx_spectrum_audio_driver_t* audio_driver) {
  _audio_driver = audio_driver;
  // Set the audio handler
  _audio_handler = audio_driver->handler;
  _audio_ready = audio_driver->ready;
  uint32_t hz = audio_driver->freq();
  // Time for a single audio out sample in 32nds of a micro second
  // 90%: const int32_t u32pas = (90UL * (1000000UL << 5UL)) / (hz * 100UL);
  u32pas = ((1000000 << 5) / hz);
  // Time for a single audio in sample in 32nds of a micro second
  u32pes = ((1000000 << 5) / 1000000);
}

volatile uint32_t zxSpectrumLayersLineCycles = 0;

// The machine as it is after a reset: the ROM, port 0x7FFD and all of the memory map
void ZxSpectrum::transmute(ZxSpectrumType type) {
  _type = type;
  _portEnable = ZX_SPECTRUM_PORT_ENABLE_RESET;
  switch (type) {
    case ZxSpectrum48k:
      _romFixed = basic;
      _portMem = 0x20;
      break;
    // Without its ROM the ROM of the 48K
    case ZxSpectrumRom48k:
      _romFixed = _extraRom < 0 ? basic : zx_spectrum_extra_roms[_extraRom].rom;
      _portMem = 0x20;
      break;
    case ZxSpectrumRom128k:
      _romFixed = _extraRom < 0 ? basic : zx_spectrum_extra_roms[_extraRom].rom;
      _portMem = 0;
      break;
    case ZxSpectrum128k:
    default:
      _romFixed = 0;
      _portMem = 0;
      break;
  }
#if ZX_NEXT_RAM_PAGES
  _mmu.reset(0, rom(_portMem), _portMem);
#else
  _mmu.reset((uint8_t*)_RAM, rom(_portMem), _portMem);
#endif
  ZX_NEXT_PAGED();
  // Port 0x123B is 0, as the memory map is: Layer 2 is off
  _nextReg.layer2On(false);
  tapeTrapUpdate();
}

uint32_t ZxSpectrum::extraRoms() {
  return ZX_SPECTRUM_EXTRA_ROM_COUNT;
}

const ZxSpectrumExtraRom* ZxSpectrum::extraRom(uint32_t i) {
  return i < extraRoms() ? &zx_spectrum_extra_roms[i] : 0;
}

// The ROM of ZX_EXTRA_ROMS with a name of up to ZX_SPECTRUM_EXTRA_ROM_NAME characters, or -1
int32_t ZxSpectrum::findExtraRom(const uint8_t* name) {
  for (uint32_t i = 0; i < extraRoms(); ++i) {
    if (!strncmp((const char*)name, extraRom(i)->name, ZX_SPECTRUM_EXTRA_ROM_NAME)) return i;
  }
  return -1;
}

void ZxSpectrum::resetExtraRom(uint32_t i) {
  const ZxSpectrumExtraRom* r = extraRom(i);
  if (r) reset(r->type, i);
}

void ZxSpectrum::reset(ZxSpectrumType type) {
  reset(type, -1);
}

void ZxSpectrum::reset(ZxSpectrumType type, int32_t extraRom)
{
  _type = type;
  _extraRom = extraRom;
#if ZX_SPECTRUM_NEXT
  _nexRun = false;
  _nextResetAsked = 0;
  _nextLastReset = 2;
#endif
  z80Reset();
  _ta32 = 0;
  _te32 = 0;
  _eb = 0;
  _ebc = 0;
  _earInvert = 0;
  _earDc = 0;
  moderate(9);
  transmute(type);
  _ear = false;
  _pulseChain.reset();
#if ZX_NEXT_RAM_PAGES
  for (uint32_t i = 0; i < 16; ++i) if (_mmu.page(i)) memset(_mmu.page(i), 0, 0x2000);
#elif ZX_SPECTRUM_RAM_FROM_PLATFORM
  for (uint32_t i = 0; i < ZX_SPECTRUM_RAM_BANKS; ++i) memset(memPtr(i), 0, ZX_SPECTRUM_RAM_BANK_SIZE);
#else
  memset(_RAM, 0, sizeof(_RAM));
#endif
  _port254 = 0x20;  //0x30;
  _ay.reset();
  _nextReg.reset();
  if (_keyboard1) _keyboard1->reset();
  if (_keyboard2) _keyboard2->reset();
  if (_mouse) _mouse->reset();
  _tu32 = time_us_32() << 5;
  _sl = 0; 
  _slc = 0;
  _fc = 0;
  _fcf = 0;
#if ZX_SPECTRUM_NEXT
  // The beeper filter as the steps up to now have left it (nextSteps waits with it)
  nextBeeperFlush();
#endif
  _bzf = 0;
  _buzzer = 0;
  _tapeWaitSp = 0;
  _speed = 0;
  _speedFrac = 0;
  // As after a hard reset of the Next: the internal speaker on
  _nextReg08 = 0x10;
#if ZX_SPECTRUM_NEXT
  nextReset();
#endif
}

// 0 - Z80 unmoderated
// 8 - Z80 at 4.0Mhz
// 9 - Z80 at 3.5Mhz
void ZxSpectrum::moderate(uint32_t mul) {
  if (mul == _moderate) return;
  if (mul) {
    _tu32 = time_us_32() << 5;
    _ta32 = 0;
    _te32 = 0;
    _ebc = 32;
    _eb = 0;
  }
  _moderate = mul;
}

void ZxSpectrum::toggleModerate() {
  switch(_moderate) {
    case 9: moderate(8); break;
    case 8: moderate(0); break;
    case 0: moderate(9); break;
    default: break;
  }
}

int32_t ZxSpectrum::writeZ80(OutputStream *os, int32_t version) {
  int32_t r = writeZ80Header(os, version);
  if (r < 0) {
    DBG_SPEC("Failed to write Z80 header\n");
    return r;
  }
  switch(version) {
    case 0: {
      r = writeZ80MemV0(os);
      break;
    }
    case 1: {
      r = writeZ80MemV1(os);
      break;
    }
    case 3: {
      r = writeZ80HeaderV3(os);
      if (r < 0) {
        DBG_SPEC("Failed to write Z80 header V3\n");
        return r;
      }
      r = writeZ80MemV2(os);
      if (r < 0) {
        DBG_SPEC("Failed to write Z80 memory V2\n");
        return r;
      }         
      break;
    }
    default: {
      DBG_SPEC("Writing Z80 version %ld is not implemented!\n", version);
      r = -2;
      break;
    }
  }
  os->close();
  return r;
}

int32_t ZxSpectrum::writeZ80MemV2(OutputStream *os) {
  for (uint32_t b = 0; b < 12; ++b) {
    const int32_t p = z80BlockToPage(b, _type);
    if (p >=0) {
      int32_t r = writeZ80MemV2(os, b, p);
      if (r < 0) {
        DBG_SPEC("Failed to write Z80 V2 block %ld\n", b);
        return r;
      }
    }
  }
  return 0;
}

int32_t ZxSpectrum::writeZ80MemV2(OutputStream *os, const uint8_t b, const uint8_t p) {
#if ZX_NEXT_RAM_PAGES
  uint8_t *blk = _mmu.page(p << 1);
  _bankHi = _mmu.page((p << 1) + 1);
#else
  uint8_t *blk = memPtr(p);
#endif
  SizingOutputStream sos;
  int32_t r = writeZ80MemV2(&sos, blk);
  if (r < 0) return r;
  uint32_t l = sos.length();
  r = os->writeWord(l);
  if (r < 0) return r;
  r = os->writeByte(b);
  if (r < 0) return r;
  return writeZ80MemV2(os, blk);
}

int32_t ZxSpectrum::writeZ80MemV2(OutputStream *os, uint8_t *blk) {
  unsigned char buf[4];
  int32_t l = -1;
  int32_t c = 0;
  for (uint32_t i = 0; i < 0x4000; ++i) {
    int32_t b = ZX_BANK_BYTE(blk, i);
    if (b == l) {
      c++;
      if (c == 0xff || i == 0x3fff || l == 0xed) {
        buf[0] = 0xed;
        buf[1] = 0xed;
        buf[2] = c;
        buf[3] = l;
        int32_t r = os->write(buf, 4);
        if (r < 0) return r;
        l = -1;
        c = 0;
      }
    }
    else {
      if (c > 4) {
        buf[0] = 0xed;
        buf[1] = 0xed;
        buf[2] = c;
        buf[3] = l;
        int32_t r = os->write(buf, 4);
        if (r < 0) return r;
      }
      else if (c > 0) {
        buf[0] = l;
        buf[1] = l;
        buf[2] = l;
        buf[3] = l;
        int32_t r = os->write(buf, c);
        if (r < 0) return r;
      }

      if (l == 0xed || i == 0x3fff) {
        int32_t r = os->writeByte(b);
        if (r < 0) return r;
        l = -1;
        c = 0;
      }
      else {
        l = b;
        c = 1;
      }
    }
  }
  return 0;
}

int32_t ZxSpectrum::writeZ80MemV1(OutputStream *os) {
  unsigned char buf[4];
  int32_t l = -1;
  int32_t c = 0;
  for (uint32_t i = 0x4000; i < 0x10000; ++i) {
    int32_t b = readByte(i);
    if (b == l) {
      c++;
      if (c == 0xff || i == 0xffff || l == 0xed) {
        buf[0] = 0xed;
        buf[1] = 0xed;
        buf[2] = c;
        buf[3] = l;
        int32_t r = os->write(buf, 4);
        if (r < 0) return r;
        l = -1;
        c = 0;
      }
    }
    else {
      if (c > 4) {
        buf[0] = 0xed;
        buf[1] = 0xed;
        buf[2] = c;
        buf[3] = l;
        int32_t r = os->write(buf, 4);
        if (r < 0) return r;
      }
      else if (c > 0) {
        buf[0] = l;
        buf[1] = l;
        buf[2] = l;
        buf[3] = l;
        int32_t r = os->write(buf, c);
        if (r < 0) return r;
      }

      if (l == 0xed || i == 0xffff) {
        int32_t r = os->writeByte(b);
        if (r < 0) return r;
        l = -1;
        c = 0;
      }
      else {
        l = b;
        c = 1;
      }
    }
  }
  return 0;
}

int32_t ZxSpectrum::writeZ80MemV0(OutputStream *os) {
  for (uint32_t i = 0x4000; i < 0x10000; ++i) {
    int32_t b = readByte(i);
    int32_t r = os->writeByte(b);
    if (r < 0) return r;
  }
  return 0;
}

int32_t ZxSpectrum::writeZ80Header(
  OutputStream *os,
  int32_t version
) {
  bool samRom = false; // TODO What is this ! ??
  bool compresed = version == 1;
  unsigned char buf[30];

  buf[0] = Z80_A(_Z80);
  buf[1] = Z80_F(_Z80);
  buf[2] = Z80_C(_Z80);
  buf[3] = Z80_B(_Z80);
  buf[4] = Z80_L(_Z80);
  buf[5] = Z80_H(_Z80);
  buf[6] = version > 1 ? 0 : Z80_PCL(_Z80);
  buf[7] = version > 1 ? 0 : Z80_PCH(_Z80);
  buf[8] = Z80_SPL(_Z80);
  buf[9] = Z80_SPH(_Z80);
  buf[10] = _Z80.i;
  buf[11] = _Z80.r;
  buf[12] = (
    (_Z80.r >> 7) |
    (_borderColour << 1) |
    ((samRom ? 1 : 0) << 4) |
    ((compresed ? 1 : 0) << 5)
  );
  buf[13] = Z80_E(_Z80);
  buf[14] = Z80_D(_Z80);
  buf[15] = Z80_C_(_Z80);
  buf[16] = Z80_B_(_Z80);
  buf[17] = Z80_E_(_Z80);
  buf[18] = Z80_D_(_Z80);
  buf[19] = Z80_L_(_Z80);
  buf[20] = Z80_H_(_Z80);
  buf[21] = Z80_A_(_Z80);
  buf[22] = Z80_F_(_Z80);
  buf[23] = Z80_IYL(_Z80);
  buf[24] = Z80_IYH(_Z80);
  buf[25] = Z80_IXL(_Z80);
  buf[26] = Z80_IXH(_Z80);
  buf[27] = _Z80.iff1;
  buf[28] = _Z80.iff2;
  buf[29] = _Z80.im;

  return os->write(buf, 30);
}

int32_t ZxSpectrum::loadZ80Header(InputStream *is) {
/*
        Offset  Length  Description
        ---------------------------
        0       1       A register
        1       1       F register
        2       2       BC register pair (LSB, i.e. C, first)
        4       2       HL register pair
        6       2       Program counter
        8       2       Stack pointer
        10      1       Interrupt register
        11      1       Refresh register (Bit 7 is not significant!)
        12      1       Bit 0  : Bit 7 of the R-register
                        Bit 1-3: Border colour
                        Bit 4  : 1=Basic SamRom switched in
                        Bit 5  : 1=Block of data is compressed
                        Bit 6-7: No meaning
        13      2       DE register pair
        15      2       BC' register pair
        17      2       DE' register pair
        19      2       HL' register pair
        21      1       A' register
        22      1       F' register
        23      2       IY register (Again LSB first)
        25      2       IX register
        27      1       Interrupt flipflop, 0=DI, otherwise EI
        28      1       IFF2 (not particularly important...)
        29      1       Bit 0-1: Interrupt mode (0, 1 or 2)
                        Bit 2  : 1=Issue 2 emulation
                        Bit 3  : 1=Double interrupt frequency
                        Bit 4-5: 1=High video synchronisation
                                 3=Low video synchronisation
                                 0,2=Normal
                        Bit 6-7: 0=Cursor/Protek/AGF joystick
                                 1=Kempston joystick
                                 2=Sinclair 2 Left joystick (or user
                                   defined, for version 3 .z80 files)
                                 3=Sinclair 2 Right joystick
*/
  DBG_SPEC("Reading Z80 header\n");
  unsigned char buf[30];
  int32_t l = is->read(buf, sizeof(buf));
  if (l < 30) {
    DBG_SPEC("Failed to read Z80 header\n");
    return -2; // error
  }
  if (buf[12] == 255) buf[12] = 1;
  uint32_t pc = ((uint32_t)buf[6]) + (((uint32_t)buf[7]) << 8);
  bool compressed = (1 << 5) & buf[12];
  Z80_A(_Z80) = buf[0];
  Z80_F(_Z80) = buf[1];
  Z80_C(_Z80) = buf[2];
  Z80_B(_Z80) = buf[3];
  Z80_L(_Z80) = buf[4];
  Z80_H(_Z80) = buf[5];
  Z80_PCL(_Z80) = buf[6];
  Z80_PCH(_Z80) = buf[7];
  Z80_SPL(_Z80) = buf[8];
  Z80_SPH(_Z80) = buf[9];
  _Z80.i = buf[10];
  _Z80.r = (buf[11] & 0x7f) + ((buf[12] & 1) << 7);
  _borderColour = (buf[12] & (7 << 1)) >> 1;
  Z80_E(_Z80) = buf[13];
  Z80_D(_Z80) = buf[14];
  Z80_C_(_Z80) = buf[15];
  Z80_B_(_Z80) = buf[16];
  Z80_E_(_Z80) = buf[17];
  Z80_D_(_Z80) = buf[18];
  Z80_L_(_Z80) = buf[19];
  Z80_H_(_Z80) = buf[20];
  Z80_A_(_Z80) = buf[21];
  Z80_F_(_Z80) = buf[22];
  Z80_IYL(_Z80) = buf[23];
  Z80_IYH(_Z80) = buf[24];
  Z80_IXL(_Z80) = buf[25];
  Z80_IXH(_Z80) = buf[26];
  _Z80.iff1 = buf[27] ? 1 : 0;
  _Z80.iff2 = buf[28] ? 1 : 0;
  _Z80.im = buf[29] & 3;
  if (buf[12] & (1<<4)) DBG_SPEC("WARNING: SamRom enabled\n");
  DBG_SPEC("PC %04lX\n", pc);
  DBG_SPEC("IFF1 %02X\n", buf[27]);
  DBG_SPEC("IFF2 %02X\n", buf[28]);
  DBG_SPEC("IM %02X\n", buf[29] & 3);
  DBG_SPEC("Joystick %02X\n", buf[29] >> 6);
  DBG_SPEC("Applied Z80 header\n");

  Z80_MEMPTR(_Z80) = Z80_PC(_Z80);
  return pc == 0 ? 2 : compressed ? 1 : 0;
}

int32_t ZxSpectrum::writeZ80HeaderV3(OutputStream *os) {
  uint8_t buf[57];
  buf[30 - 30] = (sizeof(buf)-2) & 0xff;
  buf[31 - 30] = (sizeof(buf)-2) >> 8;
  buf[32 - 30] = Z80_PCL(_Z80);
  buf[33 - 30] = Z80_PCH(_Z80);
  Z80_MEMPTR(_Z80) = Z80_PC(_Z80);
  switch(_type) {
    case ZxSpectrum48k:
    case ZxSpectrumRom48k: {
      buf[34 - 30] = 0;
      buf[35 - 30] = 255;
      break;
    }
    case ZxSpectrum128k: {
      buf[34 - 30] = 4;
      buf[35 - 30] = _portMem;
      break;
    }
    // The Didaktik Kompakt, which has a 48K ROM
    case ZxSpectrumRom128k: {
      buf[34 - 30] = 11;
      buf[35 - 30] = _portMem;
      break;
    }
    default:
      DBG_SPEC("Invalid machine type to write to Z80 v3 header %d\n", _type);
      return -2;
  }
  buf[36 - 30] = 255;
  buf[37 - 30] = 0x04;
  buf[38 - 30] = _ay.readCtrl();
  for (uint8_t i = 0; i < 16; ++i) buf[39 - 30 + i] = _ay.readData(i);
  buf[55 - 30] = 0;
  buf[56 - 30] = 0;
  buf[57 - 30] = 0;
  buf[58 - 30] = 0;
  buf[59 - 30] = 0;
  buf[60 - 30] = 0;
  buf[61 - 30] = 0;
  buf[62 - 30] = 0;
  for (uint8_t i = 0; i < 10; ++i) buf[63 - 30 + i] = 0;
  for (uint8_t i = 0; i < 10; ++i) buf[73 - 30 + i] = 0;
  // The keys of a joystick that is defined by the user are only used with that joystick in byte 29,
  // which is never written here. With a ROM of ZX_EXTRA_ROMS they are "XR" and its name.
  if (const ZxSpectrumExtraRom* r = extraRom()) {
    buf[63 - 30] = 'X';
    buf[64 - 30] = 'R';
    for (uint32_t i = 0; i < ZX_SPECTRUM_EXTRA_ROM_NAME && r->name[i]; ++i) buf[65 - 30 + i] = r->name[i];
  }
  buf[83 - 30] = 0;
  buf[84 - 30] = 0;
  buf[85 - 30] = 0;
  // Port 0x1FFD when it is switched on (see ZX_SPECTRUM_PORT_ENABLE_RESET). Only bits 0 to 2 are
  // kept, so it is never 255. 255 is what a machine without the port has here.
  buf[86 - 30] = has7ffd() && (_portEnable & ZX_SPECTRUM_PORT_ENABLE_1FFD) && _nextReg.nextPresent() ? _mmu.port1ffd() : 255;
  return os->write(buf, sizeof(buf));
}

int32_t ZxSpectrum::loadZ80HeaderV2(InputStream *is, ZxSpectrumType *type) {
/*
        Offset  Length  Description
        ---------------------------
      * 30      2       Length of additional header block (see below)
      * 32      2       Program counter
      * 34      1       Hardware mode (see below)
      * 35      1       If in SamRam mode, bitwise state of 74ls259.
                        For example, bit 6=1 after an OUT 31,13 (=2*6+1)
                        If in 128 mode, contains last OUT to 0x7ffd
	                      If in Timex mode, contains last OUT to 0xf4
      * 36      1       Contains 0xff if Interface I rom paged
                        If in Timex mode, contains last OUT to 0xff
      * 37      1       Bit 0: 1 if R register emulation on
                        Bit 1: 1 if LDIR emulation on
                        Bit 2: AY sound in use, even on 48K machines
                        Bit 6: (if bit 2 set) Fuller Audio Box emulation
                        Bit 7: Modify hardware (see below)
      * 38      1       Last OUT to port 0xfffd (soundchip register number)
      * 39      16      Contents of the sound chip registers
        55      2       Low T state counter
        57      1       Hi T state counter
        58      1       Flag byte used by Spectator (QL spec. emulator)
                        Ignored by Z80 when loading, zero when saving
        59      1       0xff if MGT Rom paged
        60      1       0xff if Multiface Rom paged. Should always be 0.
        61      1       0xff if 0-8191 is ROM, 0 if RAM
        62      1       0xff if 8192-16383 is ROM, 0 if RAM
        63      10      5 x keyboard mappings for user defined joystick
        73      10      5 x ASCII word: keys corresponding to mappings above
        83      1       MGT type: 0=Disciple+Epson,1=Disciple+HP,16=Plus D
        84      1       Disciple inhibit button status: 0=out, 0ff=in
        85      1       Disciple inhibit flag: 0=rom pageable, 0ff=not
     ** 86      1       Last OUT to port 0x1ffd
*/
  uint8_t buf[57];
  const int32_t hl = is->readWord();
  // V2 headers are 23 bytes and V3 54 or 55; anything shorter leaves fields we read below unset
  if (hl < 23 || hl > 57) {
    DBG_SPEC("Invalud Z80 V2/V3 header length %ld\n", hl);
    return -2; // error
  }
  int32_t l = is->read(buf, hl);
  if (l < hl) {
    DBG_SPEC("Failed to read Z80 V2 header\n");
    return -2; // error
  }
  Z80_PCL(_Z80) = buf[0];
  Z80_PCH(_Z80) = buf[1];
  const int32_t v = (hl >=54) ? 3 : 2;
/*
        Value:          Meaning in v2           Meaning in v3
      -----------------------------------------------------
        0             48k                     48k
        1             48k + If.1              48k + If.1
        2             SamRam                  SamRam
        3             128k                    48k + M.G.T.
        4             128k + If.1             128k
        5             -                       128k + If.1
        6             -                       128k + M.G.T.
       11             -                       Didaktik Kompakt
*/ 
  const int32_t hm = buf[34-32];
  *type = (hm == 0) || (hm == 1) || ((hm == 3) && (v == 3)) ? ZxSpectrum48k : (hm == 11) ? ZxSpectrumRom128k : ZxSpectrum128k;
  // A ROM of ZX_EXTRA_ROMS by its name, see writeZ80HeaderV3. Without it the ROM of the 48K.
  if (hl > 82-32 && buf[63-32] == 'X' && buf[64-32] == 'R' && *type != ZxSpectrum128k) {
    _extraRom = findExtraRom(&buf[65-32]);
    if (_extraRom >= 0 && *type == ZxSpectrum48k) *type = ZxSpectrumRom48k;
  }
  DBG_SPEC("Found header for V%ld and hardware mode %ld is48k %s\n", v, hm, (*type == ZxSpectrum48k ? "yes" : "no"));
  transmute(*type);
  _port254 = 0x20;  //0x30;
  if (has7ffd()) {
    _portMem = buf[35-32];
    _mmu.write7ffd(_portMem, rom(_portMem));
    ZX_NEXT_PAGED();
    // Port 0x1FFD after port 0x7FFD, as it needs the RAM bank of port 0x7FFD.
    // 255 is a file without it, see writeZ80HeaderV3. A value with bits 0 to 2 at 0 is left out too:
    // other programs write 0 here for a 128K. Otherwise the port is switched on, as it was in use.
    if (hl > 86-32 && buf[86-32] != 255 && (buf[86-32] & 7) && _nextReg.nextPresent()) {
      _portEnable |= ZX_SPECTRUM_PORT_ENABLE_1FFD;
      _mmu.write1ffd(buf[86-32], _portMem);
      ZX_NEXT_PAGED();
    }
  }
  for (int32_t i = 0; i < 16; ++i) {
    _ay.writeCtrl(i);
    _ay.writeData(buf[i + 39-32]);
  }
  _ay.writeCtrl(buf[38-32]);
  return 0;
}

/*
        Block   In '48 mode     In '128 mode    In SamRam mode
        ------------------------------------------------------
         0      48K rom         rom (basic)     48K rom
         1      Interface I, Disciple or Plus D rom, according to setting
         2      -               rom (reset)     samram rom (basic)
         3      -               page 0          samram rom (monitor,..)
         4      8000-bfff       page 1          Normal 8000-bfff
         5      c000-ffff       page 2          Normal c000-ffff
         6      -               page 3          Shadow 8000-bfff
         7      -               page 4          Shadow c000-ffff
         8      4000-7fff       page 5          4000-7fff
         9      -               page 6          -
        10      -               page 7          -
        11      Multiface rom   Multiface rom   -

        A ROM of 48K on the 128K is saved as a Didaktik Kompakt (hardware mode 11), which is a 48K
        machine with such a ROM. Here it has the 128K of RAM: the blocks 4, 5 and 8 are where they
        are for the 48K, the other pages are in the blocks that are left: 3 is page 1, 6 page 3,
        7 page 4, 9 page 6 and 10 page 7. A ROM of 48K on the 48K is saved as a 48K.
*/
int32_t ZxSpectrum::z80BlockToPage(const uint8_t b, const ZxSpectrumType type) {
  //                                 0   1   2   3   4   5   6   7   8   9  10  11
  const static int8_t z80p48k[]  = {-1, -1, -1, -1,  2,  0, -1, -1,  5, -1, -1, -1};
  const static int8_t z80p128k[] = {-1, -1, -1,  0,  1,  2,  3,  4,  5,  6,  7, -1};
  const static int8_t z80pkompakt[] = {-1, -1, -1,  1,  2,  0,  3,  4,  5,  6,  7, -1};

  int32_t p = -1;
  switch(type) {
    case ZxSpectrum48k:
    case ZxSpectrumRom48k: p = z80p48k[b]; break;
    case ZxSpectrum128k: p = z80p128k[b]; break;
    case ZxSpectrumRom128k: p = z80pkompakt[b]; break;
    default: break;
  }  
  return p;
}

/*
    Byte    Length  Description
    ---------------------------
    0       2       Length of compressed data (without this 3-byte header)
                    If length=0xffff, data is 16384 bytes long and not compressed
    2       1       Page number of block
    3       [0]     Data
*/   
int32_t ZxSpectrum::loadZ80MemBlock(InputStream *is, const ZxSpectrumType type) {
 
  int32_t l = is->readWord();
  if (l < 0) return l;
  DBG_SPEC("Found Z80 V2 block of length %ld\n", l);
  int32_t b = is->readByte();
  if (b < 0) {
    DBG_SPEC("Failed to read Z80 V2 block number\n");
    return -2;
  }
  DBG_SPEC("Found Z80 V2 block %ld\n", b);

  if (b >= 11) {
    DBG_SPEC("Invalid Z80 V2 block number %ld\n", b);
    return -2;
  }

  int32_t p = z80BlockToPage(b, type);
  
  if (p == -1) {
      DBG_SPEC("Failed to translate Z80 V2 block %ld\n", b);
      return -2;
  }
  
#if ZX_NEXT_RAM_PAGES
  uint8_t *m = _mmu.page(p << 1);
  _bankHi = _mmu.page((p << 1) + 1);
  if (l == 0xffff) {
    int32_t r = is->read(m, 0x2000);
    if (r == 0x2000) r += is->read(_bankHi, 0x2000);
#else
  uint8_t *m = (uint8_t *)&_RAM[p];
  if (l == 0xffff) {
    int32_t r = is->read(m, 1<<14);
#endif
    if (r < 1<<14) {
      DBG_SPEC("Failed to read uncompressed data for Z80 V2 block %ld\n", b);
      return -2;
    }
  }
  else {
    int32_t s = l;
    uint32_t i = 0x0000;
    uint32_t wd = 0;
    uint32_t wf = 0;
    while (i < 0x4000) {
      int32_t r;
      if (s > 0) { r = is->readByte(); s--; } else { r = -1; }
      if (r < -1) return r;
      wd <<= 8; wf <<= 1;
      if (r >= 0) { wd |= r; wf |= 1; }
      if ((wf & 0xf) == 0) break;
      if ((wf & 0xf) == 0xf) {
        if ((wd & 0xffff0000) == 0xeded0000) {
          const uint32_t d = wd & 0xff;
          const uint32_t e = i + ((wd >> 8) & 0xff);
          const uint32_t f = e > 0x4000 ? 0x4000 : e;
          while (i < f) { ZX_BANK_BYTE(m, i) = d; ++i; }
          wf = 0;
        }
      }
      if (wf & 0x8) {
        ZX_BANK_BYTE(m, i) = wd >> 24;
        ++i;
      }
    }
    DBG_SPEC("read %ld compressed block bytes %ld under-run\n", i, s);
  }
  return 0;
}

int32_t ZxSpectrum::loadZ80MemV0(InputStream *is) {
  transmute(ZxSpectrum48k);
  for (uint32_t i = 0x4000; i < 0x10000; ++i) {
    int32_t r = is->readByte();
    if (r < 0) return r;
    writeByte(i, r);
  }
  return -1;
}

int32_t ZxSpectrum::loadZ80MemV1(InputStream *is) {
  transmute(ZxSpectrum48k);
  uint32_t i = 0x4000;
  uint32_t wd = 0;
  uint32_t wf = 0;
  while (i < 0x10000) {
    int32_t r = is->readByte();
    if (r < -1) return r;
    wd <<= 8; wf <<= 1;
    if (r >= 0) { wd |= r; wf |= 1; }
    if ((wf & 0xf) == 0) break;
    if ((wf & 0xf) == 0xf) {
      if (wd == 0x00eded00) break;
      if ((wd & 0xffff0000) == 0xeded0000) {
        const uint32_t d = wd & 0xff;
        const uint32_t e = i + ((wd >> 8) & 0xff);
        const uint32_t f = e > 0x10000 ? 0x10000 : e;
        while (i < f) writeByte(i++, d);
        wf = 0;
      }
    }
    if (wf & 0x8) {
      writeByte(i++, wd >> 24);
    }
  }
  return i - 0x4000;
}

void ZxSpectrum::loadZ80(InputStream *is) {
  reset(ZxSpectrum128k);
  int32_t version = loadZ80Header(is);
  DBG_SPEC("Reading Z80 version %ld\n", version);
  if (version >= 0) {
    switch(version) {
      case 0:
        loadZ80MemV0(is);
        break;
      case 1:
        loadZ80MemV1(is);
        break;
      case 2:
        ZxSpectrumType type;
        if (loadZ80HeaderV2(is, &type) >= 0) {
          while(loadZ80MemBlock(is, type) >= 0);
        }
        break;
      default:
        DBG_SPEC("Reading Z80 version %ld is not implemented!\n", version);
        break;
    }
  }
  is->close();
  tapeTrapUpdate();
}

bool ZxSpectrum::saveZ80(OutputStream *os) {
  return writeZ80(os, 3) >= 0;
}

uint32_t ZxSpectrum::tStatesPerMilliSecond() {
  return _moderate > 0 ? (32000 / _moderate) : 4000;
}

void ZxSpectrum::loadTap(InputStream *inputStream) {
  _pulseChain.loadTap(
    inputStream,
    tStatesPerMilliSecond()
  );
  // A LD-BYTES that waits for a tape loads from it at once
  if (inputStream && !_tapeInTrap) loadTrapResume();
}

void ZxSpectrum::loadTzx(InputStream *inputStream) {
  _pulseChain.loadTzx(
    inputStream,
    tStatesPerMilliSecond(),
    // A tape stops at the TZX block "stop the tape if in 48K mode". A ROM of ZX_EXTRA_ROMS on the
    // 128K counts as a 48K here, as such a ROM is a 48K BASIC: so a program that loads its next
    // part later does not miss it, and for a program that wanted it all at once play is pressed again.
    _type != ZxSpectrum128k
  ); 
}

// ---- The tape routines of the ROM, done at once (see ZxSpectrumTape.h)

// In the Next tier the MMU registers call it for every change of a slot, so it is in the RAM there
#if ZX_SPECTRUM_NEXT
void __not_in_flash_func(ZxSpectrum::tapeTrapUpdate)() {
#else
void ZxSpectrum::tapeTrapUpdate() {
#endif
  // The ROM that has the tape routines: the one of a machine with one ROM, the 48 BASIC ROM of the 128K
  const uint8_t* tapeRom = _romFixed ? _romFixed : zx_128k_rom_2;
#if ZX_SPECTRUM_NEXT
  // Not while a .nex runs: the trap needs the opcode fetch through a function, which turned off
  // the fast run of the Z80 (nextStretch and the asm loop) until the fetch window knew the two
  // addresses (see nextPaceFetch). Before the one copy of the ROMs (see
  // ZxSpectrum.h) the trap never matched there; with it, the many .nex that keep the 48 BASIC ROM
  // in the slot from 0x0000 ran slower (R-Type: the cap fell to 6 MHz, 8,500 early lines in 15 s
  // against 600). A .nex does not load from tape through the ROM.
  const bool trap = _tapeTraps && !_nexRun && _mmu.slot0Rom() == tapeRom;
  _tapeTrapOn = trap;
  // The esxDOS calls only while the divMMC maps in (register 0x0A bit 4): the other opcodes are
  // fetched as before, without the cost of the test
  if (_files && (_nr[0x0A] & 0x10)) {
    _Z80.fetch_opcode = fetchNext;
    _Z80.hook = hookTrap;
    nextPaceFetch();   // (it stays fetchNext: the window of the plain fetch, all but 0x0008)
    return;
  }
#endif
#if ZX_SPECTRUM_NEXT
  if (trap) {
#else
  if (_tapeTraps && _mmu.slot0Rom() == tapeRom) {
#endif
    _Z80.fetch_opcode = fetchTrap;
    _Z80.hook = hookTrap;
#if ZX_SPECTRUM_NEXT
    nextPaceFetch();   // (it stays fetchTrap: the window of the plain fetch, all but the two)
#endif
  }
  else {
    _Z80.fetch_opcode = readByte;
    _Z80.hook = 0;
#if ZX_SPECTRUM_NEXT
    nextPaceFetch();
#endif
  }
}

void ZxSpectrum::tapeTraps(bool on) {
  _tapeTraps = on;
  tapeTrapUpdate();
}

ZxSpectrumTapeRegs ZxSpectrum::tapeRegs() {
  ZxSpectrumTapeRegs r;
  r.a = Z80_A(_Z80);
  r.f = Z80_F(_Z80);
  r.b = Z80_B(_Z80);
  r.c = Z80_C(_Z80);
  r.d = Z80_D(_Z80);
  r.e = Z80_E(_Z80);
  r.h = Z80_H(_Z80);
  r.l = Z80_L(_Z80);
  r.a_ = Z80_A_(_Z80);
  r.f_ = Z80_F_(_Z80);
  r.ix = Z80_IX(_Z80);
  return r;
}

void ZxSpectrum::tapeRegs(const ZxSpectrumTapeRegs& r) {
  Z80_A(_Z80) = r.a;
  Z80_F(_Z80) = r.f;
  Z80_B(_Z80) = r.b;
  Z80_C(_Z80) = r.c;
  Z80_D(_Z80) = r.d;
  Z80_E(_Z80) = r.e;
  Z80_H(_Z80) = r.h;
  Z80_L(_Z80) = r.l;
  Z80_A_(_Z80) = r.a_;
  Z80_F_(_Z80) = r.f_;
  Z80_IX(_Z80) = r.ix;
}

// The routine is done: what SA/LD-RET does but the test of the BREAK key, and on to its RET
void ZxSpectrum::tapeReturn(const ZxSpectrumTapeRegs& r) {
  tapeRegs(r);
  // The border colour of BORDCR
  writeIO(0xFE, (readByte(0x5C48) >> 3) & 7);
  _Z80.iff1 = 1;
  _Z80.iff2 = 1;
  Z80_PC(_Z80) = ZX_SPECTRUM_TAPE_SA_LD_RET_RET;
}

// The trap opcode was fetched: at the start of a tape routine (from fetchTrap), or LD H,H from memory
uint8_t ZxSpectrum::hookTrap(void * context, uint16_t address) {
  ZxSpectrum* z = (ZxSpectrum*)context;
#if ZX_SPECTRUM_NEXT
  // RST 8: an esxDOS call when it is one that is done, otherwise the ROM's code at 0x0008
  if (address == 0x0008 && z->_files && z->esxCall()) return Z80_HOOK;
  if (z->_files && !z->_tapeTrapOn) {
    const uint8_t op = z->readByte(address);
    return op == Z80_HOOK ? 0x40 : op;
  }
#endif
#if ZX_SPECTRUM_NEXT
  // (not an LD H,H that is at this address in other memory)
  const bool late = address == ZX_SPECTRUM_TAPE_LD_BYTES_LATE && z->tapeLateHere();
#endif
  if (!z->_tapeInTrap) {
    z->_tapeInTrap = true;
    const bool done = address == ZX_SPECTRUM_TAPE_SA_BYTES ? z->saveTrap() : address == ZX_SPECTRUM_TAPE_LD_BYTES ? z->loadTrap() :
#if ZX_SPECTRUM_NEXT
      late ? z->loadTrapLate() :
#endif
      false;
    z->_tapeInTrap = false;
    // On from the PC that the routine has set
    if (done) return Z80_HOOK;
  }
  // The instruction that is there. LD H,H is LD B,B, which does the same.
  const uint8_t op = z->readByte(address);
  return op == Z80_HOOK ? 0x40 : op;
}

// SA-BYTES: the block goes to a file, a header starts a new one
bool ZxSpectrum::saveTrap() {
  if (!_tapeFiles) return false;
  const ZxSpectrumTapeRegs r = tapeRegs();
  const uint16_t de = (r.d << 8) | r.e;
  const uint32_t n = zx_spectrum_tape_save_length(de);
  // A .tap file cannot have a longer block
  if (n > 0xFFFF) return false;
  char name[ZX_SPECTRUM_TAPE_FILE_NAME];
  const bool header = r.a == 0 && de == 17;
  if (header) {
    uint8_t h[10];
    for (uint32_t i = 0; i < 10; ++i) h[i] = readByte(r.ix + 1 + i);
    zx_spectrum_tape_file_name(h, name);
  }
  if (!_tapeFiles->saveOpen(header ? name : 0)) return false;
  uint8_t buf[64];
  buf[0] = n & 0xff;
  buf[1] = n >> 8;
  buf[2] = r.a;
  uint32_t k = 3;
  uint8_t parity = r.a;
  uint16_t a = r.ix;
  bool ok = true;
  for (uint32_t i = 1; ok && i < n; ++i) {
    uint8_t b;
    if (i < n - 1) {
      b = readByte(a++);
      parity ^= b;
    }
    else {
      b = parity;
    }
    buf[k++] = b;
    if (k == sizeof(buf)) {
      ok = _tapeFiles->saveWrite(buf, k);
      k = 0;
    }
  }
  if (ok && k) ok = _tapeFiles->saveWrite(buf, k);
  _tapeFiles->saveClose();
  // The routine of the ROM saves it to the tape then
  if (!ok) return false;
  tapeReturn(zx_spectrum_tape_save_registers(r));
  return true;
}

// LOAD, VERIFY or MERGE look for a header with a name and nothing plays: the file of that name
// goes into the tape deck when it has the header that they look for. Then they find it, and do
// not come back here for it again and again.
bool ZxSpectrum::tapeAutoInsert(const ZxSpectrumTapeRegs& r) {
  if (!_tapeFiles) return false;
  if (readWord(Z80_SP(_Z80)) != ZX_SPECTRUM_TAPE_LD_LOOK_H) return false;
  if (r.a != 0 || !(r.f & ZX_SPECTRUM_TAPE_FC) || r.d != 0 || r.e != 17) return false;
  // The type and the name that they look for
  uint8_t want[11];
  for (uint32_t i = 0; i < 11; ++i) want[i] = readByte(r.ix - 17 + i);
  // LOAD "" has 0xFF in place of the name
  if (want[1] == 0xFF) return false;
  char name[ZX_SPECTRUM_TAPE_FILE_NAME];
  zx_spectrum_tape_file_name(want + 1, name);
  // The file on the SD card first, then a tape that is built in (see ZxSpectrumBuiltinTapes.h)
  InputStream* is = _tapeFiles->openTape(name);
  if (is) {
    const bool found = zx_spectrum_tape_has_header(is, want);
    _tapeFiles->closeTape(is);
    if (found) return _tapeFiles->insertTape(name);
  }
  const ZxSpectrumBuiltinTape* t = zx_spectrum_builtin_tape(name);
  if (!t) return false;
  ZxSpectrumMemInputStream ms(t->data, t->length);
  return zx_spectrum_tape_has_header(&ms, want) && _tapeFiles->insertBuiltinTape(t);
}

// The block under the head of the .tap: 1 when it was loaded, 0 when the routine of the ROM
// has to do it, -1 when the tape has no more blocks
int32_t ZxSpectrum::loadTrapBlock(const ZxSpectrumTapeRegs& r) {
  InputStream* is = _pulseChain.stream();
  const uint32_t pos = _pulseChain.tapBlock();
  if (!is || is->seek(pos) < 0) return 0;
  uint32_t len = 0;
  const int32_t lr = is->decodeLsbf(&len, 2);
  if (lr < 0 || len == 0) {
    // Without a block the pulses go on as they were
    is->seek(pos);
    return lr < 0 ? -1 : 0;
  }
  ZxSpectrumTapeLoad ld;
#if ZX_SPECTRUM_NEXT
  if (_tapeLate) ld.beginLate(r); else
#endif
  ld.begin(r);
  auto rd = [this](uint16_t a) { return readByte(a); };
  auto wr = [this](uint16_t a, uint8_t v) { writeByte(a, v); };
  uint8_t buf[64];
  bool more = true;
  for (uint32_t i = 0; more && i < len;) {
    const uint32_t m = len - i < sizeof(buf) ? len - i : sizeof(buf);
    const int32_t got = is->read(buf, m);
    // The file ends before the block: no more bytes come
    if (got <= 0) break;
    for (int32_t j = 0; more && j < got; ++j) more = ld.byte(buf[j], rd, wr);
    i += got;
  }
  ld.end();
  is->seek(pos + 2 + len);
  _pulseChain.tapSkipBlock();
#if ZX_SPECTRUM_NEXT
  if (_tapeLate) {
    // Its end is a RET: to SA/LD-RET, which does the rest, or to where the loader wants
    tapeRegs(ld.registers());
    Z80_PC(_Z80) = ZX_SPECTRUM_TAPE_SA_LD_RET_RET;
    return 1;
  }
#endif
  tapeReturn(ld.registers());
  return 1;
}

// LD-BYTES
bool ZxSpectrum::loadTrap() {
  const ZxSpectrumTapeRegs r = tapeRegs();
  for (int i = 0; i < 2; ++i) {
    if (_pulseChain.tapPlaying()) {
      const int32_t b = loadTrapBlock(r);
      if (b > 0) {
        _tapeWaitSp = 0;
        return true;
      }
      if (b == 0) break;
    }
    // A .tzx, a paused tape or no tape: as before, unless a tape is put in for LOAD "name"
    else if (_pulseChain.paused() || !_pulseChain.end()) break;
    if (i || !tapeAutoInsert(r)) break;
  }
  // The routine of the ROM waits for the pulses; when a .tap goes in it is loaded from at once
  _tapeWaitSp = Z80_SP(_Z80);
  return false;
}

#if ZX_SPECTRUM_NEXT
// LD-BYTES from 0x0562 on: a loader that has done the instructions before it. Without a .tap that
// plays the routine of the ROM goes on, and has the tape at once when one goes in (loadTrapResume)
bool ZxSpectrum::loadTrapLate() {
  _tapeLate = true;
  const bool done = _pulseChain.tapPlaying() && loadTrapBlock(tapeRegs()) > 0;
  _tapeLate = false;
  // (SP as LD-BYTES was called with, see loadTrapResume)
  const uint16_t sp = Z80_SP(_Z80);
  _tapeWaitSp = !done && readWord(sp) == ZX_SPECTRUM_TAPE_SA_LD_RET ? sp + 2 : 0;
  return done;
}
#endif

// A tape went in or was started: is LD-BYTES of the ROM waiting for the first pulse? Then its
// block is loaded at once, as if the tape had been there when LD-BYTES started.
bool ZxSpectrum::loadTrapResume() {
  const uint16_t sp0 = _tapeWaitSp;
#if ZX_SPECTRUM_NEXT
  // (the fetch is fetchNext when the esxDOS calls are on too)
  const bool trapped = _tapeTrapOn;
#else
  const bool trapped = _Z80.fetch_opcode == fetchTrap;
#endif
  if (!sp0 || !trapped) return false;
  const uint16_t pc = Z80_PC(_Z80);
  const uint16_t sp = Z80_SP(_Z80);
  // LD-BYTES has put SA/LD-RET on the stack and is in LD-START (0x056B to 0x0570), or in
  // LD-EDGE-1 (0x05E7 to 0x0604) called from LD-START
  const bool waiting = readWord(sp0 - 2) == ZX_SPECTRUM_TAPE_SA_LD_RET && (
    (pc >= 0x056B && pc <= 0x0570 && sp == (uint16_t)(sp0 - 2)) ||
    (pc >= 0x05E7 && pc <= 0x0604 && sp == (uint16_t)(sp0 - 4) && readWord(sp) == 0x056F));
  if (!waiting) {
    _tapeWaitSp = 0;
    return false;
  }
  // The start of LD-BYTES again: the flag and the carry are in A' and F' now
  const uint16_t af = Z80_AF(_Z80);
  Z80_SP(_Z80) = sp0;
  Z80_A(_Z80) = Z80_A_(_Z80);
  Z80_F(_Z80) = Z80_F_(_Z80);
  _tapeInTrap = true;
#if ZX_SPECTRUM_NEXT
  // (as from 0x0562: F' may have a zero flag that the loader made)
  bool done;
  if (_pulseChain.tapPlaying()) {
    Z80_SP(_Z80) = sp0 - 2;
    done = loadTrapLate();
  }
  else done = loadTrap();
#else
  const bool done = loadTrap();
#endif
  _tapeInTrap = false;
  if (!done) {
    // It goes on waiting
    Z80_SP(_Z80) = sp;
    Z80_AF(_Z80) = af;
    _tapeWaitSp = sp0;
  }
  return done;
}

void ZxSpectrum::ejectTape() {
  _pulseChain.reset();
}

void ZxSpectrum::pauseTape(bool pause) {
  _pulseChain.pause(pause);
  if (!pause) loadTrapResume();
}

void ZxSpectrum::togglePauseTape() {
  pauseTape(!_pulseChain.paused());
}

bool ZxSpectrum::tapePaused() {
  return !_pulseChain.playing();
}

// See https://en.wikipedia.org/wiki/ZX_Spectrum_graphic_modes
#define TOP_ROWS_UNDISPLAYED 29
// clock cycles per horizontal display line:
// 224 CPU cycles for 48k
// 228 CPU cycles for 128k
#define CPU_CYCLES_PER_LINE 228
// Spectrum scan lines per frame:
// 312 lines for 48k
// 311 lines for 128k
#define SCAN_LINES_PER_FRAME 311

void __not_in_flash_func(ZxSpectrum::stepScanline)(const uint32_t c) {
  _slc += c;
  while (_slc >= CPU_CYCLES_PER_LINE)
  {
    _slc -= CPU_CYCLES_PER_LINE;
    _sl++;
    if (_sl >= SCAN_LINES_PER_FRAME)
    {
      _sl = 0;
      if (_intSource == SyncToCpu) interrupt();
    }
    if (_sl >= TOP_ROWS_UNDISPLAYED && _sl < (TOP_ROWS_UNDISPLAYED + 240))
    {
      _borderBuf[_sl - TOP_ROWS_UNDISPLAYED] = borderColour();
    }
  }
}

#ifdef EAR_PIN
// audio in and out
template<bool turbo> inline __attribute__((always_inline)) uint32_t ZxSpectrum::stepBody()
{
  // c is in T-states at 3.5 MHz, which the time of the sound, the tape and the frame is counted in
#if ZX_SPECTRUM_NEXT
  const uint32_t c = z80StepNext(16);
#else
  const uint32_t c = turbo ? speedTime(z80StepTurbo(16 << _speed)) : z80Step(16);
#endif
  uint32_t vA, vB, vC;
  if (_moderate) {
    const uint32_t t32 = MUL32(c, _moderate);
#if ZX_SPECTRUM_NEXT
    // Stepped when the sound is taken or the AY is written (the same as each step, see stepLater)
    _ay.stepLater(t32);
#else
    _ay.step(t32);
#endif
    // Audio out
    _ta32 += t32;
    while(_ta32 >= u32pas) {
      if(_audio_ready()) {
        _ay.vol(vA, vB, vC);
        _audio_handler(vA, vB, vC, getBuzzerSmoothed(), getBuzzer(), _mute);
      }
      _ta32 -= u32pas;
    }
    // Audio in
    if (_earInvert ? (_eb == 0) : (~_eb == 0)) {
      if (_earDc++ > 16000) {
          _earInvert ^= 1;
          _earDc = 0;
      }
    }
    else {
      _earDc = 0;
    }    
    _te32 += t32;
    while(_te32 >= u32pes) {
      _ebc++;
      _te32 -= u32pes;
    }
    while(_ebc >= 32) {
      while (!zxSpectrumEarReady());
      _eb = zxSpectrumReadEar();
      _ebc -= 32;
    }
    if (_pulseChain.end()) _ear = (_eb >> _ebc) & 1;
  }
  else {
    if (_audio_ready()) {
      _ay.vol(vA, vB, vC);
      _audio_handler(vA, vB, vC, getBuzzerSmoothed(), getBuzzer(), _mute);
    }
    const uint32_t tu32 = time_us_32() << 5;
    const uint32_t tud = tu32 - _tu32;
    _tu32 = tu32;     
    if (tud) _ay.step(tud);
  }
#if ZX_SPECTRUM_NEXT
  stepScanlineNext(c);
#else
  stepScanline(c);
#endif
  _pulseChain.advance(c, &_ear);
  return c;
}
#else
// audio output
template<bool turbo> inline __attribute__((always_inline)) uint32_t ZxSpectrum::stepBody()
{
  // c is in T-states at 3.5 MHz, which the time of the sound, the tape and the frame is counted in
#if ZX_SPECTRUM_NEXT
  const uint32_t c = z80StepNext(nextStepLen());
#else
  const uint32_t c = turbo ? speedTime(z80StepTurbo(32 << _speed)) : z80Step(32);
#endif
  uint32_t vA, vB, vC;
  if (_moderate) {
    const uint32_t t32 = MUL32(c, _moderate);
#if ZX_SPECTRUM_NEXT
    // Stepped when the sound is taken or the AY is written (the same as each step, see stepLater)
    _ay.stepLater(t32);
#else
    _ay.step(t32);
#endif
    // Audio out
    _ta32 += t32;
    while(_ta32 >= u32pas) {
      while(!_audio_ready());
      _ay.vol(vA, vB, vC);
      _audio_handler(vA, vB, vC, getBuzzerSmoothed(), getBuzzer(), _mute);
      _ta32 -= u32pas;
    }
  }
  else {
    if (_audio_ready()) {
      _ay.vol(vA, vB, vC);
      _audio_handler(vA, vB, vC, getBuzzerSmoothed(), getBuzzer(), _mute);
    }
    const uint32_t tu32 = time_us_32() << 5;
    const uint32_t tud = tu32 - _tu32;
    _tu32 = tu32;     
    if (tud) _ay.step(tud);
  }
#if ZX_SPECTRUM_NEXT
  stepScanlineNext(c);
#else
  stepScanline(c);
#endif
  _pulseChain.advance(c, &_ear);
  return c;
}
#endif

// The Z80 faster than 3.5 MHz (Next register 0x07) has its own copy of the code, so that the
// loop at 3.5 MHz is as it was
uint32_t __not_in_flash_func(ZxSpectrum::stepTurbo)() {
  return stepBody<true>();
}

uint32_t __not_in_flash_func(ZxSpectrum::step)() {
#if ZX_SPECTRUM_NEXT
  // A reset asked for by register 0x02, between two steps (not inside the OUT that asked for it)
  if (__builtin_expect(_nextResetAsked != 0, 0)) nextResetAsked();
  // The speed is in z80StepNext. The steps up to the end of a line at once when nothing needs
  // one step at a time from outside (nextSteps: the same steps, the same order of all they do)
#if !defined(EAR_PIN) && !defined(ZX_NEXT_OLD_STEP)
  if (_fastSteps && _moderate && !_pulseChain.playing() && _intSource == SyncToCpu) return nextSteps();
#endif
  return stepBody<false>();
#else
  if (__builtin_expect(_speed != 0, 0)) return stepTurbo();
  return stepBody<false>();
#endif
}
