// SPDX-License-Identifier: MIT
// Copyright (c) 2026 fruit-bat
#pragma once
#pragma GCC optimize ("O2")

#include "Z80.h"
#include "ZxSpectrumKeyboard.h"
#include "ZxSpectrumJoystick.h"
#include "InputStream.h"
#include "OutputStream.h"
#include <pico/stdlib.h>
#include "PulseProcChain.h"
#include "128k_rom_1.h"
#include "128k_rom_2.h"
#include "ZxSpectrumAy.h"
#include "ZxSpectrumNextReg.h"
#include "ZxSpectrumMmu.h"
#include "ZxSpectrumTape.h"
#include "ZxSpectrumTapeFiles.h"
#include "hardware/pwm.h"
#include "ZxSpectrumAudio.h"
#include "ZxSpectrumMouse.h"

// #define DEBUG_SPEC
#ifdef DEBUG_SPEC
#define DBG_SPEC(...) printf(__VA_ARGS__)
#else
#define DBG_SPEC(...)
#endif

enum ZxSpectrumType {
  ZxSpectrum48k,
  ZxSpectrum128k,
  // A ROM of 16K that was built in with ZX_EXTRA_ROMS (see zx_extra_roms.cmake), on the 48K
  ZxSpectrumRom48k,
  // and on the 128K: port 0x7FFD is not locked and does not change the ROM, all of the 128K
  // of RAM and the sound chip are there, and port 0x1FFD as on the 128K (see
  // ZX_SPECTRUM_PORT_ENABLE_RESET).
  ZxSpectrumRom128k
};

// A ROM that was built in with ZX_EXTRA_ROMS: the name in the menu, the 16K of the ROM
// and the machine it is on, ZxSpectrumRom48k or ZxSpectrumRom128k
struct ZxSpectrumExtraRom {
  const char* name;
  const uint8_t* rom;
  ZxSpectrumType type;
};

// The longest name of a ROM: it is kept in a .z80 snapshot, see writeZ80HeaderV3
#define ZX_SPECTRUM_EXTRA_ROM_NAME 18

enum ZxSpectrumIntSource {
  SyncToDisplay = 0,
  SyncToCpu     = 1
};

// The time of the longest line of the layers of the Next (ZX_SPECTRUM_VIDEO_LAYERS) in the last
// frame that had one, in cycles of the processor. The renderer sets it, the menu shows it.
extern volatile uint32_t zxSpectrumLayersLineCycles;

// Next register 0x82 after a reset. Bit 3 is port 0x1FFD, and it is 0 here: a machine of this
// emulator is a 128K, and on a 128K the port addresses 0x1000 to 0x1FFF (with A0 = 1 and A1 = 0)
// are port 0x7FFD. Many programs page with OUT (0xFD),A, and A is also the upper byte of the
// address: with A from 0x10 to 0x1F that is such an address. A program for the Next writes bit 3
// as 1 to have port 0x1FFD. The Next itself has 0xFF after a reset, with port 0x1FFD on.
#define ZX_SPECTRUM_PORT_ENABLE_RESET 0xF7
#define ZX_SPECTRUM_PORT_ENABLE_1FFD 0x08

class ZxSpectrum {
private:
  // First, so that a read or a write of the Z80 finds its table at the start of this
  ZxSpectrumMmu _mmu;
  Z80 _Z80;
  uint32_t _tu32;
  int32_t _ta32; // audio out timer
  int32_t _te32; // audio in timer
  int32_t u32pas; // Time for a single audio out sample in 32nds of a micro second
  int32_t u32pes; // Time for a single audio in sample in 32nds of a micro second
  uint32_t _moderate;
  ZxSpectrumKeyboard *_keyboard1;
  ZxSpectrumKeyboard *_keyboard2;
  ZxSpectrumJoystick *_joystick;
  ZxSpectrumMouse *_mouse;
  uint8_t _borderColour;
  uint8_t _port254;
  uint8_t _portMem;
  uint8_t _portEnable;      // Next register 0x82, see ZX_SPECTRUM_PORT_ENABLE_RESET
  const uint8_t* _romFixed; // The ROM of a machine that has only one
  int32_t _extraRom;        // The ROM of ZX_EXTRA_ROMS of the machine, or -1
  bool _ear;
  uint32_t _earInvert;
  uint32_t _earDc;
  uint32_t _eb; // 32 audio in samples
  uint32_t _ebc; // index into the above
  
  PulseProcChain _pulseChain;
  
  ZxSpectrumAy _ay;
  ZxSpectrumNextReg _nextReg;
  ZxSpectrumType _type;
  ZxSpectrumIntSource _intSource;
  uint32_t _modMul;
  bool _mute;
  int32_t _buzzer;
  int32_t _buzzerl;
  int32_t _bzf;
  uint32_t _sl;
  uint32_t _slc;
  uint32_t _fc;  // Screen flip count
  uint32_t _fcf; // Screen flip count per frame
  zx_spectrum_audio_handler_t _audio_handler;
  zx_spectrum_audio_ready_t _audio_ready;
  zx_spectrum_audio_driver_t* _audio_driver;

  // The tape routines of the ROM are done at once with .tap files, see ZxSpectrumTape.h
  ZxSpectrumTapeFiles* _tapeFiles;
  bool _tapeTraps;            // On in the menu
  bool _tapeInTrap;           // A trap is running
  uint16_t _tapeWaitSp;       // SP of a LD-BYTES that waits for a tape, 0 if there is none

  // Next register 0x07: the Z80 runs at 3.5 MHz << _speed
  uint8_t _speed;
  uint32_t _speedFrac;        // The T-states of the Z80 that are not yet a T-state at 3.5 MHz
  // Next register 0x08 bits 0 to 6, which are kept but do nothing here
  uint8_t _nextReg08;

  volatile uint8_t _borderBuf[240];       //Border Buffer 240 lines

  uint32_t tStatesPerMilliSecond();
  
  // As z80Step, with the Z80 faster than 3.5 MHz: the beeper is filtered in its own time
  template<bool turbo> uint32_t stepBody();
  uint32_t __attribute__((noinline)) stepTurbo();

  inline uint32_t z80StepTurbo(uint32_t tstates) {
    const int32_t q = 4 << _speed;
    uint32_t t = 0;
    while(true) {
      const uint32_t k = z80_run(&_Z80, 6);
      _bzf += k;
      t += k;
      const int32_t j = (int32_t)((_port254 >> 3) & 2) - 1;
      while(_bzf > q) {
        _buzzer -= _buzzer >> 6;
        _buzzerl -= _buzzerl >> 10;
        _buzzer += MUL32(j, 95);
        _buzzerl += MUL32(j, 1024);
        _bzf -= q;
      }
      if (t >= tstates ) return t;
    }
  }

  inline uint32_t z80Step(uint32_t tstates) {  
    uint32_t t = 0;
    while(true) {
      const uint32_t k = z80_run(&_Z80, 6);
      _bzf += k;
      t += k;
      const int32_t j = (int32_t)((_port254 >> 3) & 2) - 1;
       while(_bzf > 4) {
        _buzzer -= _buzzer >> 6;
        _buzzerl -= _buzzerl >> 10;
        _buzzer += MUL32(j, 95);
        _buzzerl += MUL32(j, 1024);
        _bzf -= 4;
      }
      if (t >= tstates ) return t;
    }
  }
  
  inline void z80Power(bool state) {
    z80_power(&_Z80, true);
  }
  
  inline void z80Reset() {
    z80_instant_reset(&_Z80);
  }
  
  inline uint8_t* memaddr(uint32_t address) {
    return _mmu.memaddr(address);
  }
  
  inline uint8_t readByte(uint16_t address) {
    return *memaddr(address);
  }
  
  inline void writeByte(uint16_t address, uint8_t value) {
    uint8_t* p = _mmu.writeaddr(address);
    if (p) p[address] = value;
  }

  // Next register 0x69: bit 7 is Layer 2 on, as bit 1 of port 0x123B, bit 6 is bit 3 of port 0x7FFD,
  // the screen of RAM page 7, also when the port is locked, and bits 0 to 5 are the ones of port 0xFF
  inline void writeDisplay1(uint8_t v) {
    _nextReg.nextWritten();
    _nextReg.layer2On(v & 0x80);
    if (has7ffd()) {
      const uint8_t m = (_portMem & ~8) | ((v >> 3) & 8);
      _fc += ((_portMem ^ m) >> 3) & 1;
      _portMem = m;
    }
    _nextReg.writeTimex((_nextReg.timex() & 0xc0) | (v & 0x3f));
  }

  // The machine has port 0x7FFD, and port 0x1FFD when Next register 0x82 switches it on
  inline bool has7ffd() {
    return _type == ZxSpectrum128k || _type == ZxSpectrumRom128k;
  }

  // The ROM that port 0x7FFD selects
  inline const uint8_t* rom(uint32_t port7ffd) {
    return _romFixed ? _romFixed : (port7ffd & 0x10) ? zx_128k_rom_2 : zx_128k_rom_1;
  }

 inline uint8_t readIO(uint16_t address)
  {
    if (!(address & 0x0001)) {
      uint8_t kb = _keyboard1->read(address);
      if (_keyboard2) kb &= _keyboard2->read(address);
      return (kb & 0xBF) | (((_ear ^ _earInvert) << 6) & (1 << 6));
    }else
    if (address == 0xFFFD) {
      return _ay.readData();
    }else
    if (address == 0x7FFD && has7ffd()) {
      // reading #7FFD port is the same as writing #FF into it.
      uint8_t value = 0xFF;
      _portMem = value;
      _mmu.write7ffd(value, rom(value));
      tapeTrapUpdate();
      return 0xFF;
    }

    if ((!(address==0x7FFD))&&(!(address&0x00E0))) {
       return (_joystick ? _joystick->getKempston() : 0) | (_mouse ? _mouse->getKempston() : 0);
    }

    // Kempston mouse
    // 64479	FBDF	xxxx x011 xx0x xxxx	X axis	00-FF Roll over at 0 and $FF
    // 65503	FFDF	xxxx x111 xx0x xxxx	Y Axis	00-FF Roll over at 0 and $FF
    // 64223	FADF	xxxx x010 xx0x xxxx	Buttons	D0:Right D1:Left D2:Middle (Some compatables only)
    if ((address | 0b1111100011011111) == 0xFBDF) {
      return _mouse->xAxis();
    }
    if ((address | 0b1111100011011111) == 0xFFDF) {
      return _mouse->yAxis();
    }
    if ((address | 0b1111100011011111) == 0xFADF) {
      return _mouse->buttons();
    }

    if (address == ZX_SPECTRUM_ULAPLUS_DATA_PORT) {
      return _nextReg.readData();
    }

    if (address == ZX_SPECTRUM_NEXT_REG_DATA_PORT) {
      // The registers of the memory are here, the other ones with the video.
      // Without the ports of the Next the selected register reads as 0xFF.
      const uint32_t reg = _nextReg.readSelect();
      if ((reg & 0xF8) == ZX_SPECTRUM_NEXT_REG_MMU0) return _mmu.readReg(reg & 7);
      return readNextData(reg);
    }

    if (address == ZX_SPECTRUM_LAYER2_PORT && _nextReg.nextPresent()) {
      return _mmu.port123b() | (_nextReg.layer2On() ? 0x02 : 0);
    }

    if (address == ZX_SPECTRUM_NEXT_REG_SELECT_PORT) {
      return _nextReg.readSelect();
    }

    // Timex screen mode
    if ((address & 0xFF) == 0xFF) {
      return _nextReg.readTimex();
    }

    return 0xFF;
  }

  // A write to the data port of the Next registers, but for the registers of the memory, and to
  // port 0x123B. They are not inlined in writeIO, as they are long and are not used often, but
  // they are in RAM as it is.
  void __attribute__((noinline)) __not_in_flash_func(writeNextData)(uint32_t reg, uint8_t value) {
    if (reg == ZX_SPECTRUM_NEXT_REG_PORT_ENABLE) _portEnable = value;
    else if (reg == ZX_SPECTRUM_NEXT_REG_SPEED) _speed = value & 3;
    else if (reg == ZX_SPECTRUM_NEXT_REG_PERIPHERAL3) {
      // Bit 7 unlocks port 0x7FFD
      if ((value & 0x80) && has7ffd()) _portMem &= ~0x20;
      _nextReg08 = value & 0x7f;
    }
    else if (reg == ZX_SPECTRUM_NEXT_REG_DISPLAY1) writeDisplay1(value);
    else {
      _nextReg.writeNextReg(value);
      // The bank that port 0x123B maps in
      if ((reg & 0xfe) == ZX_SPECTRUM_NEXT_REG_L2_BANK) {
        _mmu.layer2Bank(_nextReg.layer2Bank(_mmu.layer2Shadow()));
        tapeTrapUpdate();
      }
    }
  }

  void __attribute__((noinline)) __not_in_flash_func(writeLayer2Port)(uint8_t value) {
    if (!(value & 0x10)) {
      _nextReg.nextWritten();
      _nextReg.layer2On(value & 0x02);
    }
    _mmu.write123b(value, _nextReg.layer2Bank(value & 0x10 ? _mmu.layer2Shadow() : value & 0x08));
    tapeTrapUpdate();
  }

  // and a read of the data port
  uint8_t __attribute__((noinline)) __not_in_flash_func(readNextData)(uint32_t reg) {
    if (reg == ZX_SPECTRUM_NEXT_REG_PORT_ENABLE) return _portEnable;
    if (reg == ZX_SPECTRUM_NEXT_REG_SPEED) return (_speed << 4) | _speed;
    // Bit 7 is 1 when port 0x7FFD is not locked. A 48K machine has no lock, so it reads 1 as on the Next.
    if (reg == ZX_SPECTRUM_NEXT_REG_PERIPHERAL3) return (has7ffd() && (_portMem & 0x20) ? 0 : 0x80) | _nextReg08;
    if (reg == ZX_SPECTRUM_NEXT_REG_DISPLAY1) {
      return (_nextReg.layer2On() ? 0x80 : 0) | (has7ffd() ? (_portMem & 8) << 3 : 0) | (_nextReg.timex() & 0x3f);
    }
    return _nextReg.readNextReg();
  }

inline void writeIO(uint16_t address, uint8_t value)
  {
	  if (address & 0x0001)
	  {
      if ((address & 0xC002) == 0xC000)
	  	{ 
		  	_ay.writeCtrl(value);
			  return;
  		} //FFFD
		
      if ((address & 0xC002) == 0x8000) 
		  { 
			  _ay.writeData(value);
  			return;
	  	} //BFFD
		
      if (!(address & 0x8002) && has7ffd())
  		{
        if ((_portMem & 0x20) == 0) { 
          if ((address & 0xF000) == 0x1000 && (_portEnable & ZX_SPECTRUM_PORT_ENABLE_1FFD) && _nextReg.nextPresent()) {
            // Port 0x1FFD of the +3, when bit 3 of Next register 0x82 has switched it on.
            // Otherwise it is one more address of port 0x7FFD, as on a 128K.
            _mmu.write1ffd(value, _portMem);
          }
          else {
            _fc += ((_portMem ^ value) >> 3) & 1;
            _portMem = value;
            _mmu.write7ffd(value, rom(value));
          }
          tapeTrapUpdate();
        }
			  return;
		  }; 

      if (address == ZX_SPECTRUM_ULAPLUS_REG_PORT)
      {
        _nextReg.writeReg(value);
        return;
      } //BF3B

      if (address == ZX_SPECTRUM_ULAPLUS_DATA_PORT)
      {
        _nextReg.writeData(value);
        return;
      } //FF3B

      if (address == ZX_SPECTRUM_NEXT_REG_DATA_PORT)
      {
        const uint32_t reg = _nextReg.readSelect();
        if ((reg & 0xF8) == ZX_SPECTRUM_NEXT_REG_MMU0) {
          _mmu.writeReg(reg & 7, value);
          tapeTrapUpdate();
        }
        else writeNextData(reg, value);
        return;
      } //253B

      if (address == ZX_SPECTRUM_LAYER2_PORT && _nextReg.nextPresent())
      {
        writeLayer2Port(value);
        return;
      } //123B

      if (address == ZX_SPECTRUM_NEXT_REG_SELECT_PORT)
      {
        _nextReg.writeSelect(value);
        return;
      } //243B

      if ((address & 0xFF) == 0xFF)
      {
        _nextReg.writeTimex(value);
        return;
      } //xxFF Timex screen mode
  	}
    else
	    {
        _port254 = value;
        _borderColour = value & 7;
      }
  }

  static uint8_t __not_in_flash_func(readByte)(void * context, uint16_t address) {
    return ((ZxSpectrum*)context)->readByte(address);
  }
  
  static void __not_in_flash_func(writeByte)(void * context, uint16_t address, uint8_t value) {
    ((ZxSpectrum*)context)->writeByte(address, value);
  }
   
  static uint8_t __not_in_flash_func(readIO)(void * context, uint16_t address) {
    return ((ZxSpectrum*)context)->readIO(address);
  }

  static void __not_in_flash_func(writeIO)(void * context, uint16_t address, uint8_t value) {
    ((ZxSpectrum*)context)->writeIO(address, value);
  }
  
  // The opcode fetch while the tape routines are caught: the start of SA-BYTES and of LD-BYTES
  // gives the trap opcode, which calls hookTrap. Only installed by tapeTrapUpdate.
  static uint8_t __not_in_flash_func(fetchTrap)(void * context, uint16_t address) {
    if ((address >> 9) == 2 && (address == ZX_SPECTRUM_TAPE_SA_BYTES || address == ZX_SPECTRUM_TAPE_LD_BYTES)) return Z80_HOOK;
    return ((ZxSpectrum*)context)->readByte(address);
  }

  static uint8_t hookTrap(void * context, uint16_t address);

  // Catch the tape routines when the setting is on and the ROM with them is in the slot from
  // 0x0000. Called after every change of the memory map, so that the opcodes are fetched as
  // before at all other times.
  void tapeTrapUpdate();

  ZxSpectrumTapeRegs tapeRegs();
  void tapeRegs(const ZxSpectrumTapeRegs& r);
  void tapeReturn(const ZxSpectrumTapeRegs& r);
  uint16_t readWord(uint16_t address) { return readByte(address) | (readByte(address + 1) << 8); }
  bool saveTrap();
  bool loadTrap();
  int32_t loadTrapBlock(const ZxSpectrumTapeRegs& r);
  bool tapeAutoInsert(const ZxSpectrumTapeRegs& r);
  bool loadTrapResume();

  // T-states of the Z80 at 3.5 MHz << _speed as T-states at 3.5 MHz
  inline uint32_t speedTime(uint32_t t) {
    t += _speedFrac;
    _speedFrac = t & ((1 << _speed) - 1);
    return t >> _speed;
  }

  static uint8_t __not_in_flash_func(readInt)(void * context, uint16_t address) {
    z80_int(&(((ZxSpectrum*)context)->_Z80), false);
    return 0xff;
  }
  
  uint8_t _RAM[8][1<<14];
  
  void transmute(ZxSpectrumType type);
  void reset(ZxSpectrumType type, int32_t extraRom);
  int32_t findExtraRom(const uint8_t* name);
  int32_t loadZ80MemV0(InputStream *is);
  int32_t loadZ80MemV1(InputStream *is);
  int32_t loadZ80Header(InputStream *is);
  int32_t loadZ80HeaderV2(InputStream *is, ZxSpectrumType *type);
  int32_t loadZ80MemBlock(InputStream *is, const ZxSpectrumType type);
  int32_t writeZ80Header(OutputStream *os, int32_t version);
  int32_t writeZ80HeaderV3(OutputStream *os);
  int32_t writeZ80(OutputStream *os, int32_t version);
  int32_t writeZ80MemV0(OutputStream *os);
  int32_t writeZ80MemV1(OutputStream *os);
  int32_t writeZ80MemV2(OutputStream *os, uint8_t *blk);
  int32_t writeZ80MemV2(OutputStream *os, const uint8_t b, const uint8_t p);
  int32_t writeZ80MemV2(OutputStream *os);
  int32_t z80BlockToPage(const uint8_t b, const ZxSpectrumType type);
  
  inline int32_t getBuzzerSmoothed() {
    const int32_t a1 = (_buzzer >> 4) - (_buzzerl >> 12) ;
    const int32_t a2 = a1 < -112 ? -112 : a1 > 111 ? 112 : a1;
    const int32_t a3 = _ear ? -16 : 16;
    return a2 + a3 + 128;
  }
  
  inline uint32_t getBuzzer() {
    return ((_port254 >> 4) ^ _ear) & 1;
  }

  void stepScanline(const uint32_t c);

  inline void interrupt() {
    z80_int(&_Z80, true);
    _Z80.int_line = false;
    _fcf = _fc;
    _fc = 0;
  }

public:

  ZxSpectrum(
    ZxSpectrumKeyboard *keyboard1,
    ZxSpectrumKeyboard *keyboard2,
    ZxSpectrumJoystick *joystick,
    ZxSpectrumMouse *mouse
  );

  inline uint8_t* screenPtr() { return (unsigned char*)&_RAM[(_portMem & 8) ? 7 : 5]; }
  // The screen is the one of RAM page 7
  inline bool shadowScreen() { return _portMem & 8; }
  inline uint8_t* memPtr(uint32_t i) { return (unsigned char*)&_RAM[i]; }
  inline uint32_t flipsPerFrame() { return _fcf; }
  void reset(ZxSpectrumType type);
  ZxSpectrumType type() { return _type; }
  // The ROMs of ZX_EXTRA_ROMS
  static uint32_t extraRoms();
  static const ZxSpectrumExtraRom* extraRom(uint32_t i);
  // A reset to the machine of one of them
  void resetExtraRom(uint32_t i);
  // The one of the machine, 0 if it has none of them
  const ZxSpectrumExtraRom* extraRom() { return _extraRom < 0 ? 0 : extraRom(_extraRom); }
  ZxSpectrumIntSource intSource() { return _intSource; }
  void intSource(ZxSpectrumIntSource intSource) { _intSource = intSource; }
    
  uint32_t step();

  inline void vsync() {
    if (_intSource == SyncToDisplay) {
      interrupt();
      _sl = 0; 
      _slc = 0;
    }
  }

  void setAudioDriver(zx_spectrum_audio_driver_t* audio_driver);

  inline zx_spectrum_audio_driver_t* getAudioDriver() {
    return _audio_driver;
  }

  // The tape routines of the ROM are done at once (ZxSpectrumTape.h), on by default
  void tapeTraps(bool on);
  bool tapeTraps() { return _tapeTraps; }
  void tapeFiles(ZxSpectrumTapeFiles* tapeFiles) { _tapeFiles = tapeFiles; }
  // The speed of Next register 0x07: 0 for 3.5 MHz, 1 for 7, 2 for 14 and 3 for 28 MHz
  uint32_t speed() { return _speed; }

  void moderate(uint32_t mul);
  void toggleModerate();
  uint32_t moderate() { return _moderate; }
  void mute(bool mute) { _mute = mute; }
  void toggleMute() { _mute = !_mute; }
  bool mute() { return _mute; }

  inline uint8_t borderColour() { return _borderColour; }
  inline uint8_t borderColour(uint32_t y) { return _borderBuf[y]; }

  void setEar(bool ear) { _ear = ear; }
  bool getEar() { return _ear; }
  void loadZ80(InputStream *inputStream);
  bool saveZ80(OutputStream *outputStream);
  void loadTap(InputStream *inputStream);
  void loadTzx(InputStream *inputStream);
  void ejectTape();
  bool tapePaused();
  void pauseTape(bool pause);
  void togglePauseTape();
  ZxSpectrumJoystick *joystick() { return _joystick; }
  ZxSpectrumKeyboard *keyboard1() { return _keyboard1; }
  ZxSpectrumKeyboard *keyboard2() { return _keyboard2; }
  ZxSpectrumMouse *mouse() { return _mouse; }
  ZxSpectrumNextReg *nextReg() { return &_nextReg; }
  
  void tzxOptionHandlers(
    std::function<void()> clearOptions,
    std::function<void(const char *)> addOption,
    std::function<void()> showOptions
  ) {
    _pulseChain.optionHandlers(
      clearOptions,
      addOption,
      showOptions
    );
  }
  void tzxOption(uint32_t option) { _pulseChain.option(option); }

  void toggleIntSource() { 
    switch(_intSource) {
      case SyncToCpu: _intSource = SyncToDisplay; break;
      default: _intSource = SyncToCpu; break;
    }
   }
};
