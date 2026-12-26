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
#if ZX_SPECTRUM_NEXT && !defined(ZX_SPECTRUM_ROMS_HERE)
// The arrays of the two 128K ROMs are static, so in the Jam tier, where more than one file has
// code of the class, each such file had its own copy (three of the 48 BASIC ROM in the image),
// and the pointers did not compare equal: the tape trap, which compares the ROM in the slot from
// 0x0000 with the 48 BASIC ROM, missed a LOAD from 128 BASIC when the ROM had been paged in by
// code of another file. Now there is one copy, in ZxSpectrum.cpp; the other files use it by
// these pointers. (The other tiers keep the arrays as they were.)
extern const unsigned char* const zx_next_128k_rom_1;
extern const unsigned char* const zx_next_128k_rom_2;
#define zx_128k_rom_1 zx_next_128k_rom_1
#define zx_128k_rom_2 zx_next_128k_rom_2
#else
#include "128k_rom_1.h"
#include "128k_rom_2.h"
#endif
#include "ZxSpectrumAy.h"
#include "ZxSpectrumNextReg.h"
#include "ZxSpectrumMmu.h"
#include "ZxSpectrumTape.h"
#include "ZxSpectrumTapeFiles.h"
#include "hardware/pwm.h"
#include "ZxSpectrumAudio.h"
#include "ZxSpectrumMouse.h"
#include "ZxSpectrumRam.h"
#include "ZxNextConfig.h"
#if ZX_SPECTRUM_NEXT
#include "ZxNext.h"
#include "ZxNextFiles.h"
#include "ZxNextDma.h"
#include "ZxNextCopper.h"
#include "ZxNextCtc.h"
#include "ZxNextPace.h"
#include "ZxNextWait.h"
#ifdef ZX_NEXT_STEP_WHY
// Only to measure: the counts of ZxSpectrumNext.cpp (zxNextWhy)
enum { ZX_NEXT_WHY_LINES, ZX_NEXT_WHY_CSTEPS, ZX_NEXT_WHY_RUNS, ZX_NEXT_WHY_AGAIN, ZX_NEXT_WHY_INTHOLD,
  ZX_NEXT_WHY_PACE, ZX_NEXT_WHY_PACEEND, ZX_NEXT_WHY_DJNZ, ZX_NEXT_WHY_WAIT, ZX_NEXT_WHY_WAITMID,
  ZX_NEXT_WHY_WAITREP, ZX_NEXT_WHY_WAITONCE, ZX_NEXT_WHY_Z80, ZX_NEXT_WHY_HALT, ZX_NEXT_WHY_SB,
  ZX_NEXT_WHY_REQ, ZX_NEXT_WHY_CTC, ZX_NEXT_WHY_INTLINE, ZX_NEXT_WHY_LANE, ZX_NEXT_WHY_SHORT,
  ZX_NEXT_WHY_SPEEDMARK, ZX_NEXT_WHY_STR0, ZX_NEXT_WHY_STR1, ZX_NEXT_WHY_STR2, ZX_NEXT_WHY_N };
extern uint32_t zxNextWhy[ZX_NEXT_WHY_N];
#endif
#define ZX_NEXT_PAGED() nextPaged()
#else
#define ZX_NEXT_PAGED()
#endif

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

#if ZX_SPECTRUM_NEXT
// The Jam tier (see ZxNextConfig.h and README-core.txt): what the machine tells the platform.
// A write to a register or port that is not there (or is there and ignored on purpose), and an
// unknown read: see ZX_NEXT_LOG_*. The default does nothing, the host harness lists them.
#define ZX_NEXT_LOG_REG_WRITE 0      // number = register, value = what was written
#define ZX_NEXT_LOG_REG_READ 1
#define ZX_NEXT_LOG_PORT_WRITE 2     // number = port
#define ZX_NEXT_LOG_PORT_READ 3
#define ZX_NEXT_LOG_IGNORED 0x10     // or-ed in: the register or port is there, and does nothing on purpose
#define ZX_NEXT_LOG_TRACE_REG 0x20   // Every write to a register (for the host harness): number, value
#define ZX_NEXT_LOG_TRACE_PORT 0x21  // Every OUT: port, value
#define ZX_NEXT_LOG_TRACE_NEXTREG 0x22 // Every NEXTREG instruction: register, value
#define ZX_NEXT_LOG_ESX 4            // An esxDOS call (RST 8) that is not done: number = its code, value = A
typedef void (*zx_next_log_t)(uint32_t kind, uint32_t number, uint32_t value);
// Called when the raster starts line y (0 to 255) of the 320x256 picture of the Next
typedef void (*zx_next_line_handler_t)(void* context, uint32_t y);
#endif

#if ZX_SPECTRUM_NEXT
// The time of the runs of the Z80 of the Jam tier (see ZxSpectrumNext.cpp) and what the run loop in
// assembly needs to do the steps of nextSteps by itself (ZX_NEXT_Z80_ASM, ZxNextZ80Asm.S, which
// has the places of the fields: ZxSpectrum::nextInit checks them). Right after the Z80.
struct ZxNextLane {
  uint32_t on;                  //  0 Bit 0: the run may go on to the next steps (nextSteps, the run loop
                                //    in assembly); bit 1: the state is to be tested at the next mark
  uint32_t speedMark;           //  4 _Z80.cycles of this run when the speed changed
  uint32_t speedTicks;          //  8 Sub-clocks in this run before speedMark
  uint32_t bzRun;               // 12 T-states of this run that the beeper filter has had
  uint32_t intHold;             // 16 T-states left of the interrupt pulse
  uint32_t ticks;               // 20 Sub-clocks that are not yet a T-state at 3.5 MHz (0 to 127)
  uint32_t cycle16;             // 24 Sub-clocks of a cycle of the Z80 now
  uint32_t q16;                 // 28 cycle16 at the start of a run: 16 << (3 - speed), or _cycle16Min
  uint32_t bzPend;              // 32 T-states of the steps of nextSteps not yet filtered (same level)
  uint32_t total;               // 36 T-states of the steps of this nextSteps
  uint32_t busyCycles;          // 40 Cycles of the Z80 not in HALT and not in a wait loop (nextBusyCycles)
  uint32_t cycleCount;          // 44 Cycles of the Z80 run (and skipped) up to the end of the last run
  uint32_t slcLim;              // 48 nextSteps: a step that ends with _slc under this has no raster event
  uint32_t left;                // 52 Steps this nextSteps may still do
  const uint8_t* stepBytes;     // 56 The opcodes where a step may skip (zxNextStepBytes), or none
  uint64_t* clock16;            // 60 &_clock16
  uint32_t* slc;                // 64 &_slc
  uint32_t* ayLater;            // 68 The time of the AY not stepped yet (ZxSpectrumAy::laterWords)
  const bool* intOn;            // 72 The CTC can give an interrupt (ZxNextCtc::intOnFlag)
  const bool* paceOn;           // 76 &_pace.on
  const bool* paceArmed;        // 80 &_pace.armed
};
#endif

#ifdef ZX_PORT_LOG
// Test only (board: cmake -DFJ_PORT_LOG=1, "portlog" on the control port; the harness of int-ws
// with -DZX_PORT_LOG): every port read with its value, the frame, the raster line and cycle of
// the line, and the cycles of the Z80 run, to find where two runs of a game part
void zx_port_log(uint32_t frame, uint32_t line, uint32_t cycle, uint32_t zcycles, uint16_t port, uint8_t value);
#endif

class ZxSpectrum {
private:
  // First, so that a read or a write of the Z80 finds its table at the start of this
  ZxSpectrumMmu _mmu;
  Z80 _Z80;
#if ZX_SPECTRUM_NEXT
  ZxNextLane _lane;
#endif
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
#if ZX_SPECTRUM_NEXT
  bool _tapeLate;             // The trap that runs is the one at 0x0562
#endif
  uint16_t _tapeWaitSp;       // SP of a LD-BYTES that waits for a tape, 0 if there is none

  // Next register 0x07: the Z80 runs at 3.5 MHz << _speed
  uint8_t _speed;
  uint32_t _speedFrac;        // The T-states of the Z80 that are not yet a T-state at 3.5 MHz
  // Next register 0x08 bits 0 to 6, which are kept but do nothing here
  uint8_t _nextReg08;

#if ZX_SPECTRUM_NEXT
  // ---- The Jam tier, see ZxSpectrumNext.cpp
  ZxNext _next;
  ZxNextDma _dma;
  ZxNextCopper _copper;
  ZxNextCtc _ctc;
  // The time of the Z80 is counted in sixteenths of a clock of 28 MHz ("sub-clocks"): a T-state
  // at 3.5 MHz is 128 of them, a cycle of the Z80 _lane.cycle16 (16 << (3 - speed), or more when the
  // platform sets a highest speed, see nextMaxSpeed)
  uint64_t _clock16;            // Sub-clocks since the reset (the CTC counts clocks: _clock16 >> 4)
  uint8_t (*_altRom)[0x4000];   // The alternate ROM of register 0x8C: for the 128K ROM and the 48K ROM
                                // (32K from the platform, see nextAltRom; 0: register 0x8C does nothing)
  uint8_t _nr[256];             // The registers that are only kept (read back as written)
  uint8_t _nr03;                // Bits 6-4 display timing, bit 3 lock
  uint8_t _nr8c;                // The alternate ROM
  uint16_t _lineInt;            // Registers 0x22 bit 0 and 0x23: the line of the line interrupt
  bool _lineIntOn;              // Register 0x22 bit 1
  bool _ulaIntOff;              // Register 0x22 bit 2
  uint8_t _intStatus;           // Register 0xC8: bit 0 the ULA interrupt came, bit 1 the line interrupt
  uint32_t _lineT;              // T-states of a line at 3.5 MHz (register 0x03)
  uint32_t _frameLines;         // Lines of a frame
  uint32_t _rasterOffset;       // The active line (registers 0x1E, 0x1F) is (_sl + this) % _frameLines
  uint32_t _cycle16Min;         // The fewest sub-clocks of a cycle, from nextMaxSpeed (0: no limit)
  bool _fastSteps;              // step() does several steps at once (nextSteps), see nextFastSteps
  uint8_t _fastStepsMax;        // The most steps of one nextSteps
  uint8_t _stretch;             // The kind of the last step for nextStretch (1 DJNZ $ or a wait loop, 2 the pace routine, 0 none)
  uint16_t _waitPc;             // A wait loop (see nextWaitSkip) at this address has just gone once
  bool _waitSkip;               // Wait loops are skipped (nextWaitSkip)
  ZxNextPace _pace;             // The pace routine of converted games (see nextPaceStep)
  uint32_t _stepT;              // T-states at 3.5 MHz of the step so far
  uint32_t _cvc;                // The active line now
  zx_next_line_handler_t _lineHandler;
  void* _lineContext;
  zx_next_log_t _log;
  ZxNextFiles* _files;          // The files of the esxDOS calls, 0 for none (then RST 8 is the ROM's)
  bool _esxDot;                 // A dot command runs: its esxDOS calls give HL and L, not IX and IXL
  uint8_t _nextResetAsked;      // Register 0x02 asked for a reset (1 soft, 2 hard): done by step()
  uint8_t _nextLastReset;       // Register 0x02 read: the last reset (1 soft, 2 hard)
  bool _tapeTrapOn;             // The tape routines are caught now (see tapeTrapUpdate)
  bool _nexRun;                 // A .nex was loaded since the reset: no tape traps (see tapeTrapUpdate)

  static zuint8 z80nIllegal(Z80* cpu, zuint8 opcode);
  void nextInit();
  static void copperWrite(void* context, uint32_t reg, uint8_t value);
  void nextWrite(uint32_t reg, uint8_t value, uint32_t tstates);
  int32_t nextRead(uint32_t reg);
  void nextPaged();
  void nextSpeed(uint32_t speed, uint32_t tstates);
  void nextRate(uint32_t tstates);
  void nextBeeper();
  uint32_t nextWaitLoopAt(uint32_t s, uint32_t& m, uint32_t& n);
  uint32_t nextWaitLoop(uint32_t pc, uint32_t& m, uint32_t& start);
  inline void nextPaceWatch();
  // The ROM in the slot from 0x0000 has the opcodes of the traps in SA-BYTES and LD-BYTES (and a RET or
  // PUSH HL before each), as the Z80 needs it for the traps in the fetch window (see nextPaceWatch)
  inline bool nextTrapRom() {
    const uint8_t* m = _mmu.memaddr(0);
    auto two = [m](uint32_t a) { uint16_t v; memcpy(&v, m + a - 1, 2); return v; };   // (little endian)
    return two(ZX_SPECTRUM_TAPE_SA_BYTES) == 0x21C9 && two(ZX_SPECTRUM_TAPE_LD_BYTES) == 0x14C9 && two(ZX_SPECTRUM_TAPE_LD_BYTES_LATE) == 0xDBE5;
  }
  // The opcode fetches of a wait loop at s (8 bytes) are all plain (a trap is never in one: the
  // loops of the ROM have none of the three addresses)
  inline bool nextFetchPlain(uint32_t s) {
    const uint32_t* w = _mmu.fetchWindow();
    return w[1] == 0x1FFFF || (w[1] == 0xFFFF && (uint16_t)(w[0] - s) >= 8);
  }
  uint32_t nextWaitRun(uint32_t pc, uint32_t s, uint32_t m, uint32_t per, uint32_t cycles);
  bool nextWaitPrep(uint32_t s, uint32_t m, uint32_t per, ZxNextWaitLoop& w);
  uint32_t nextWaitGo(const ZxNextWaitLoop& w, uint32_t pc, uint32_t cycles);
  void nextWaitLoad(const ZxNextWaitLoop& w, uint32_t pc, ZxNextWaitState& st);
  void nextWaitStore(const ZxNextWaitLoop& w, const ZxNextWaitState& st, uint8_t r, uint32_t k, uint32_t cycles);
  template<uint32_t kind> bool nextStretchRun(uint32_t q, const ZxNextWaitLoop* w);
  bool nextStretchDjnz(uint32_t q);
#ifdef ZX_NEXT_WAIT_CHECK
  // The check of nextWaitRun (host harness): the run done again by the Z80 from the state before
  // it, the two states compared (counts in _waitCheckOk and _waitCheckBad)
  void nextWaitCheck(uint32_t cycles, uint32_t k);
  Z80 _waitBefore;
  uint32_t _waitCheckOk, _waitCheckBad;
#endif
  bool nextPaceMatch(uint32_t h, ZxNextPace& p);
  void nextPaceFind();
  void nextPaceHead();
  void nextPaceRecord(uint32_t address);
  void nextPaceRegs(ZxNextPace::Regs& r);
  void nextPaceLineAt(int32_t d, uint32_t& sl, uint32_t& sub);
  uint32_t nextPaceModel(uint32_t lim, uint32_t max);
  void nextPaceState(ZxNextPace::Regs& r, uint8_t& rr);
  bool nextPaceStart(uint32_t cycles);
  uint32_t nextPaceRun(uint32_t cycles, uint32_t& real);
  void nextPaceEnd();
  void nextPaceFetch();
  static uint8_t paceFetch(void* context, uint16_t address);
  void nextTiming(uint32_t timing);
  uint32_t nextRasterLine();
  uint64_t nextClock();
  void nexRegisters(bool keep);
  void nexScreen(bool layer2, uint8_t nr15, uint8_t timex);
  void nextCtcRun();
  void nextReset();
  void nextResetAsked();
  uint32_t z80StepNext(uint32_t tstates);
  template<bool defer> uint32_t z80StepNextBody(uint32_t tstates);
  void stepScanlineNext(uint32_t c);
  uint32_t nextSteps();
  void nextSamples();
  bool nextStepEnd(uint32_t c);
  bool nextStretch();
  void nextBeeperFlush();
  void nextSlcLim();
  void nextFrameInt();
  // The T-states of the next step of the Z80: 32, or less in the last line of the frame, so that a
  // step ends at the end of the frame and the interrupt comes with the first instruction that ends
  // there or later, as in the real machine (not up to a whole step late)
  inline uint32_t nextStepLen() const {
    if (_sl + 1 < _frameLines) return 32;
    const uint32_t left = _lineT - _slc;   // (_slc < _lineT between the steps)
    return left < 32 ? left : 32;
  }
  bool nextPortWrite(uint16_t address, uint8_t value);
  int32_t nextPortRead(uint16_t address);
  inline void nextLog(uint32_t kind, uint32_t number, uint32_t value) { if (_log) _log(kind, number, value); }
#endif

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

 #ifdef ZX_PORT_LOG
 inline uint8_t readIO(uint16_t address) {
    const uint8_t v = readIOBody(address);
    zx_port_log(frames(), _sl, _slc, (uint32_t)_Z80.cycles, address, v);
    return v;
  }
 inline uint8_t readIOBody(uint16_t address)
 #else
 inline uint8_t readIO(uint16_t address)
 #endif
  {
    if (!(address & 0x0001)) {
      uint8_t kb = _keyboard1->read(address);
      if (_keyboard2) kb &= _keyboard2->read(address);
#if ZX_SPECTRUM_NEXT && !defined(EAR_PIN)
      // Bit 6: the tape while it plays. Else nothing is at the EAR socket, and the ULA reads there what
      // it puts out itself: bit 4 of the last OUT to the port, as the 48K of issue 3 and the
      // 128K do (issue 2: bit 3 too)
      return (kb & 0xBF) | ((_pulseChain.playing() ? _ear ^ _earInvert : _port254 >> 4) & 1) << 6;
#else
      return (kb & 0xBF) | (((_ear ^ _earInvert) << 6) & (1 << 6));
#endif
    }else
    if (address == 0xFFFD) {
      return _ay.readData();
    }else
    if (address == 0x7FFD && has7ffd()) {
      // reading #7FFD port is the same as writing #FF into it.
      uint8_t value = 0xFF;
      _portMem = value;
      _mmu.write7ffd(value, rom(value));
      ZX_NEXT_PAGED();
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

#if ZX_SPECTRUM_NEXT
    {
      const int32_t r = nextPortRead(address);
      if (r >= 0) return r;
    }
#endif
    return 0xFF;
  }

  // A write to the data port of the Next registers, but for the registers of the memory, and to
  // port 0x123B. They are not inlined in writeIO, as they are long and are not used often, but
  // they are in RAM as it is.
  void __attribute__((noinline)) __not_in_flash_func(writeNextData)(uint32_t reg, uint8_t value) {
#if ZX_SPECTRUM_NEXT
    // The Jam tier has its own path for all registers, also for NEXTREG
    nextWrite(reg, value, 12);
    return;
#endif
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
#if ZX_SPECTRUM_NEXT
    {
      const int32_t r = nextRead(reg);
      if (r >= 0) return r;
    }
#endif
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
#if ZX_SPECTRUM_NEXT
    if (_log) _log(ZX_NEXT_LOG_TRACE_PORT, address, value);
    // Port 0xDFFD, before the AY that has the same bits
    if ((address & 0xF003) == 0xD001) {
      nextPortWrite(address, value);
      return;
    }
#endif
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
          ZX_NEXT_PAGED();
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
#if ZX_SPECTRUM_NEXT
          if (_log) _log(ZX_NEXT_LOG_TRACE_REG, reg, value);
#endif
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
#if ZX_SPECTRUM_NEXT
      nextPortWrite(address, value);
#endif
  	}
    else
	    {
#if ZX_SPECTRUM_NEXT
        // The beeper filter up to now with the old level (the run can be long)
        if ((_port254 ^ value) & 0x10) nextBeeper();
#endif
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
  
#if ZX_SPECTRUM_NEXT
  // SA-BYTES, LD-BYTES and where many loaders enter it
  static inline bool tapeTrapAt(uint16_t a) {
    return (a >> 9) == 2 && (a == ZX_SPECTRUM_TAPE_SA_BYTES || a == ZX_SPECTRUM_TAPE_LD_BYTES || a == ZX_SPECTRUM_TAPE_LD_BYTES_LATE);
  }
#endif

  // The opcode fetch while the tape routines are caught: the start of SA-BYTES and of LD-BYTES
  // gives the trap opcode, which calls hookTrap. Only installed by tapeTrapUpdate.
  static uint8_t __not_in_flash_func(fetchTrap)(void * context, uint16_t address) {
#if ZX_SPECTRUM_NEXT
    if (tapeTrapAt(address)) return Z80_HOOK;
#else
    if ((address >> 9) == 2 && (address == ZX_SPECTRUM_TAPE_SA_BYTES || address == ZX_SPECTRUM_TAPE_LD_BYTES)) return Z80_HOOK;
#endif
    return ((ZxSpectrum*)context)->readByte(address);
  }

  static uint8_t hookTrap(void * context, uint16_t address);
#if ZX_SPECTRUM_NEXT
  // The opcode fetch when there are files for esxDOS: RST 8 lands on 0x0008, caught while the
  // divMMC automap (register 0x0A bit 4) is on
  static uint8_t __not_in_flash_func(fetchNext)(void * context, uint16_t address) {
    ZxSpectrum* z = (ZxSpectrum*)context;
    if (address == 0x0008 && (z->_nr[0x0A] & 0x10)) return Z80_HOOK;
    if (z->_tapeTrapOn && tapeTrapAt(address)) return Z80_HOOK;
    return z->readByte(address);
  }
#endif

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
#if ZX_SPECTRUM_NEXT
  bool loadTrapLate();
  bool tapeLateHere() { return _tapeTrapOn && readByte(ZX_SPECTRUM_TAPE_LD_BYTES_LATE) != Z80_HOOK; }
#endif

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
  
  // The banks of RAM, see ZxSpectrumRam.h: from the board, or here as before
#if ZX_NEXT_RAM_PAGES
  // The 128K is in the page table (see ZxNextConfig.h). A bank of 16K as two pages, for the snapshots
  #define ZX_BANK_BYTE(m, i) (((i) < 0x2000 ? (m) : _bankHi - 0x2000)[i])
  uint8_t* _bankHi;
#elif ZX_SPECTRUM_RAM_FROM_PLATFORM
  uint8_t (*_RAM)[ZX_SPECTRUM_RAM_BANK_SIZE];
  #define ZX_BANK_BYTE(m, i) (m)[i]
#else
  uint8_t _RAM[ZX_SPECTRUM_RAM_BANKS][ZX_SPECTRUM_RAM_BANK_SIZE];
  #define ZX_BANK_BYTE(m, i) (m)[i]
#endif
  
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

#if !ZX_NEXT_RAM_PAGES
  inline uint8_t* screenPtr() { return (unsigned char*)&_RAM[(_portMem & 8) ? 7 : 5]; }
#endif
  // The screen is the one of RAM page 7
  inline bool shadowScreen() { return _portMem & 8; }
#if !ZX_NEXT_RAM_PAGES
  inline uint8_t* memPtr(uint32_t i) { return (unsigned char*)&_RAM[i]; }
#endif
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
#if ZX_SPECTRUM_NEXT
      nextSlcLim();
#endif
    }
  }

  void setAudioDriver(zx_spectrum_audio_driver_t* audio_driver);

  // For a control port or a debugger: the memory as the Z80 sees it now, and the registers of the Next
  uint8_t peek(uint16_t address) { return readByte(address); }
  void poke(uint16_t address, uint8_t value) { writeByte(address, value); }
  // A Next register as port 0x253B gives it, but read straight, not through the ports: a read
  // by the control port between two steps must not touch the state of the machine (through the
  // ports it also went past what the core watches of them, and Cisco Heat ran differently from
  // run to run while a script polled "nexstate"). The register that the program selected stays.
  uint8_t nextRegRead(uint32_t reg) {
    if ((reg & 0xF8) == ZX_SPECTRUM_NEXT_REG_MMU0) return _mmu.readReg(reg & 7);
    return readNextData(reg);
  }
  void nextRegWrite(uint32_t reg, uint8_t value) {
    const uint8_t s = _nextReg.readSelect();
    writeIO(0x243B, reg);
    writeIO(0x253B, value);
    _nextReg.writeSelect(s);
  }

  inline zx_spectrum_audio_driver_t* getAudioDriver() {
    return _audio_driver;
  }

  // The tape routines of the ROM are done at once (ZxSpectrumTape.h), on by default
  void tapeTraps(bool on);
  bool tapeTraps() { return _tapeTraps; }
#if ZX_SPECTRUM_NEXT
  // For the control port: bit 0 the setting, 1 caught now, 2 a .nex runs, 3 the ROM with the tape
  // routines is in the slot from 0x0000, 4 the fetch is the trap's, 5 the fetch of the esxDOS calls,
  // 6 the fetch of the pace loop, 7 the plain fetch
  uint32_t tapeTrapState() {
    const uint8_t* tapeRom = _romFixed ? _romFixed : zx_128k_rom_2;
    const Z80Read plain = readByte, trap = fetchTrap, next = fetchNext, pace = paceFetch;
    return (_tapeTraps ? 1 : 0) | (_tapeTrapOn ? 2 : 0) | (_nexRun ? 4 : 0) | (_mmu.slot0Rom() == tapeRom ? 8 : 0) |
      (_Z80.fetch_opcode == trap ? 16 : 0) | (_Z80.fetch_opcode == next ? 32 : 0) |
      (_Z80.fetch_opcode == pace ? 64 : 0) | (_Z80.fetch_opcode == plain ? 128 : 0);
  }
#endif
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
#if ZX_SPECTRUM_NEXT
  // ---- The Jam tier (see README-core.txt)
  // The memory from page 16 on: pages[n] is the start of 8K page n (16 to 223), or 0 for none.
  // Call it once before reset or loadNex; the array is copied.
  void nextPages(uint8_t* const* pages) { _mmu.pages(pages); }
  // 32K for the alternate ROM of register 0x8C (16K for the 128K ROM, then 16K for the 48K ROM),
  // cleared here. Most .nex loaders of the batch use it, but only while they load: slow memory
  // (PSRAM) is fine for it. Give it before reset or loadNex; without it register 0x8C is only kept.
  void nextAltRom(uint8_t* mem);
  // A reset to the machine that .nexload gives a .nex, and the .nex loaded and started
  // (see ZxSpectrumNex.cpp). Gives false when the file is not a .nex or needs memory that is not there.
  bool loadNex(InputStream* is);
  // The files of the esxDOS calls (RST 8 with the divMMC automap of register 0x0A bit 4 on), see
  // ZxSpectrumNex.cpp. Give it before loadNex; 0 for none.
  void nextFiles(ZxNextFiles* files) { _files = files; tapeTrapUpdate(); }
  // The platform starts a dot command (true) or a program (false, from the start)
  void nextEsxDot(bool dot) { _esxDot = dot; }
  ZxNext* next() { return &_next; }
  // The line function of the Next picture, see ZxNext::line
  uint32_t nextLine(uint32_t y, uint16_t* out) { return _next.line(y, out); }
  // and in its parts for two cores, see ZxNext::capture
  void nextCapture(uint32_t y, ZxNextLineState& s) { _next.capture(y, s); }
  // and the bytes of the ULA screen on that line into copy (16 words), see ZxNext::captureUla
  void nextCaptureUla(ZxNextLineState& s, uint32_t* copy) { _next.captureUla(s, copy); }
  uint32_t nextRender(const ZxNextLineState& s, ZxNextScratch& w, uint16_t* out) const { return _next.render(s, w, out); }
  void nextDone(const ZxNextLineState& s) const { _next.done(s); }
  // The scratch of nextLine, for the one core that draws with nextRender (nextLine not used then)
  ZxNextScratch& nextScratch() { return _next.scratch(); }

  // The highest speed of the Z80 in kHz, 0 for none (the default). When a game sets a higher one
  // (register 0x07), the Z80 runs at this speed instead, while all the rest of the machine (the
  // raster, the interrupts, the copper, the CTC, the sound) keeps its time: the Z80 just gets
  // fewer cycles in a line. For a platform that cannot reach 28 MHz: it can set this at any
  // time, for example per line from the time it has. 28000 or more has no effect.
  void nextMaxSpeed(uint32_t khz) {
    _cycle16Min = khz ? (28000u * 16u + khz - 1) / khz : 0;
    nextRate(0);
  }
  // A wait loop of the form LD A,(nn) / CP n (or OR A, AND A) / JR cc back, that only reads
  // memory, is skipped to the next thing that is due (the end of the step, an interrupt): the
  // Z80 ends in the same state as if it had run it, R and the time included. The same switch is
  // for the pace routine of converted games (see ZxNextPace.h). On by default. Off in the middle
  // of a skip of the pace routine: that skip ends at the next head of the loop.
  // Several steps at once in step() where it can (on by default, the same results): off for one
  // step at a time, as before
  void nextFastSteps(bool on, uint32_t most = 16);
  void nextWaitSkip(bool on) {
    _waitSkip = on;
    _waitPc = 0;
    _pace.armed = false;
    if (_pace.on) _pace.stop = true;
    else { _pace.head = 0; nextPaceFetch(); }
  }
  // The pace routine (see ZxNextPace.h): for tests
  ZxNextPace& nextPace() { return _pace; }
  // The cycles of the Z80 since the last call that were not in HALT or in a wait loop as above:
  // what the game needs (a little more: other wait loops count as work). For measuring.
  // The sound samples due at the end of a step of the run loop in assembly (ZX_NEXT_Z80_ASM)
  void nextLaneSamples();
  uint32_t nextBusyCycles() { const uint32_t c = _lane.busyCycles; _lane.busyCycles = 0; return c; }
  // The pages that the picture reads now, see ZxNext::pagesShown
  uint32_t nextPagesShown(uint8_t* out) { return _next.pagesShown(out); }
  // The same and the Layer 2 buffer shown before (ZxNext::pagesShownAll, up to 32 pages)
  uint32_t nextPagesShownAll(uint8_t* out, uint32_t& shown) { return _next.pagesShownAll(out, shown); }
  void nextTimeLines(uint32_t y0, uint32_t n, ZxNextScratch& w, uint16_t* out, uint32_t (*clock)(), ZxNext::Timing& t) {
    _next.timeLines(y0, n, w, out, clock, t);
  }
  void lineHandler(zx_next_line_handler_t handler, void* context) { _lineHandler = handler; _lineContext = context; }
  void nextLogHandler(zx_next_log_t log) { _log = log; }
  // T-states at 3.5 MHz of a frame, as register 0x03 sets it
  uint32_t frameTStates() { return _lineT * _frameLines; }
  uint32_t frames() { return _next.frameCount(); }
  // The active line (registers 0x1E and 0x1F) now
  uint32_t rasterLine() { return nextRasterLine(); }
  Z80* z80() { return &_Z80; }
  ZxSpectrumMmu* mmu() { return &_mmu; }
  uint8_t portMem() { return _portMem; }
  bool esxCall();
  uint8_t dmaRead(uint16_t address, bool io);
  void dmaWrite(uint16_t address, uint8_t value, bool io);
  // n bytes from memory to memory, as n calls of dmaRead and dmaWrite (dSrc, dDst: +1, -1 or 0)
  void dmaCopy(uint16_t src, uint16_t dst, uint32_t n, int32_t dSrc, int32_t dDst);
  void dmaStall(uint32_t cycles);
#endif
  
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
