// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// The Jam tier of ZxSpectrum (see ZxNextConfig.h): the Next registers and ports that the Pico 1
// tier does not have, the Z80N instructions, the CPU speed, the timing of register 0x03 and the
// raster. Only built with ZX_SPECTRUM_NEXT.
#include <stdio.h>
#include "ZxSpectrum.h"
#if ZX_SPECTRUM_NEXT
#include "ZxNextZ80n.h"
#include "ZxNextWait.h"
#include "ZxNextBeeper.h"
#include <string.h>
#include <stddef.h>

#ifdef ZX_NEXT_PROF_Z80
// Only for a measurement (not in the images): the cycles of the core spent in z80_run, from the
// cycle counter of the core (DWT, which the board switches on)
#include "hardware/structs/m33.h"
volatile uint32_t zx_prof_run_cycles, zx_prof_run_calls, zx_prof_steps;
static inline size_t zx_prof_z80_run(Z80* z, size_t c) {
  const uint32_t t0 = m33_hw->dwt_cyccnt;
  const size_t r = z80_run(z, c);
  zx_prof_run_cycles += m33_hw->dwt_cyccnt - t0;
  zx_prof_run_calls++;
  return r;
}
#define z80_run zx_prof_z80_run
#endif

#ifdef ZX_NEXT_STEP_WHY
// Only to measure (the host harness prints them, see host/nexhost.cpp): what the steps of
// nextSteps are and why its runs end (ZX_NEXT_WHY_*)
uint32_t zxNextWhy[ZX_NEXT_WHY_N];
#define ZX_NEXT_WHY(i) (++zxNextWhy[i])
#else
#define ZX_NEXT_WHY(i) ((void)0)
#endif

// The colour handlers that make the Next registers present: the line function reads the palettes
// itself, so they do nothing
static void zxNextNoColour(uint32_t, uint32_t) {}
static void zxNextNoUlaPlusColour(uint32_t, uint8_t) {}

void ZxSpectrum::nextAltRom(uint8_t* mem) {
  _altRom = (uint8_t (*)[0x4000])mem;
  if (mem) memset(mem, 0, 0x8000);
}

void ZxSpectrum::nextInit() {
  // The tables at the start of the ZxSpectrum, the context of the Z80 (ZxSpectrum.h): eight
  // pointers for the reads, eight for the writes
  // pointers for the reads, eight for the writes, then the window of the opcode fetch
  if ((const void*)_mmu.readTable() != (const void*)this || _mmu.writeTable() != _mmu.readTable() + 8 ||
      (const void*)_mmu.fetchWindow() != (const void*)(_mmu.readTable() + 16) || _Z80.context != this) __builtin_trap();
  _nextReg.colourHandler(zxNextNoUlaPlusColour);
  _nextReg.nextColourHandler(zxNextNoColour);
  _Z80.illegal = z80nIllegal;
  _next.init(&_nextReg, &_mmu, &_portMem);
  _dma.init(this);
  _altRom = 0;
  memset(_nr, 0, sizeof(_nr));
  _nr8c = 0;
#ifdef ZX_NEXT_Z80_ASM
  // The places of the fields of the Z80 and after it that the run loop in assembly uses
  // (ZxNextZ80Asm.S: from the Z80, which is 124 bytes)
  static_assert(sizeof(Z80) == 124 && sizeof(ZxNextLane) == 84, "ZxNextZ80Asm.S");
  if ((char*)&_lane - (char*)&_Z80 != 124 || (char*)&_ta32 - (char*)&_Z80 != 212 || (char*)&u32pas - (char*)&_Z80 != 220 ||
      (char*)&_moderate - (char*)&_Z80 != 228) __builtin_trap();
#endif
  memset(&_lane, 0, sizeof(_lane));
  _lane.ticks = 0;
  _lane.speedMark = 0;
  _lane.speedTicks = 0;
  _lane.cycle16 = 128;
  _cycle16Min = 0;
  _lane.q16 = 128;
  _lane.bzRun = 0;
  _lane.bzPend = 0;
  _fastSteps = true;
  _fastStepsMax = 16;
  _stretch = 0;
  _waitPc = 0;
  _waitSkip = true;
#ifdef ZX_NEXT_WAIT_CHECK
  _waitCheckOk = _waitCheckBad = 0;
#endif
  _lane.busyCycles = 0;
  _lane.cycleCount = 0;
  memset(&_pace, 0, sizeof(_pace));
  _stepT = 0;
  _lane.intHold = 0;
  _cvc = 0;
  _clock16 = 0;
  nextTiming(2);
  nextSlcLim();
}

// The reset that register 0x02 asked for (step(), between two steps): the plain 128K start, as
// "Reset 128K" of the menu and "reset 128" of the control port; register 0x02 then reads which
void ZxSpectrum::nextResetAsked() {
  const uint8_t kind = _nextResetAsked;
  reset(ZxSpectrum128k);
  _nextLastReset = kind;
}

// The registers after a reset, as nextreg.txt has them (soft reset)
void ZxSpectrum::nextReset() {
  _next.reset();
  _dma.reset();
  _copper.reset();
  memset(_nr, 0, sizeof(_nr));
  _nr[0x05] = 0x01;   // joysticks Sinclair 2, 50 Hz
  _nr[0x06] = 0xA0;
  _nr[0x0A] = 0x01;
  _nr[0x0B] = 0x01;
  _nr[0x0F] = 0x02;   // Board id: issue 4
  _nr[0x7F] = 0xFF;
  _nr[0xC4] = 0x80;
  _nr[0xB8] = 0x83;
  _nr[0xB9] = 0x01;
  _nr[0xBB] = 0xCD;
  // Bits 7-4 of 0x8C after a soft reset are its bits 3-0
  _nr8c = (_nr8c & 0x0f) | ((_nr8c & 0x0f) << 4);
  _lineInt = 0;
  _lineIntOn = false;
  _ulaIntOff = false;
  _intStatus = 0;
  _lane.ticks = 0;
  _lane.speedMark = 0;
  _lane.speedTicks = 0;
  _lane.bzRun = 0;
  _waitPc = 0;
  _lane.intHold = 0;
  {
    const bool check = _pace.check;
    memset(&_pace, 0, sizeof(_pace));
    _pace.check = check;
    nextPaceFetch();
  }
  _ctc.reset(_clock16 >> 4);
  // (reset() has set _speed to 0; _lane.cycle16 stays as it is up to the next run)
  _lane.q16 = 128 > _cycle16Min ? 128 : _cycle16Min;
  // The display timing of the machine
  nextTiming(_type == ZxSpectrum128k || _type == ZxSpectrumRom128k ? 2 : 1);
  _nr03 = 0;
  nextPaged();
  // The fetch of the opcodes again, now that the registers are as after a reset: reset() made
  // it before (transmute), while register 0x0A still had the divMMC automap of a .nex on and the
  // pace loop of the program before was there, so after a .nex the tape trap stayed off on the
  // 48K and 128K (LOAD "" loaded at the speed of the tape)
  tapeTrapUpdate();
  nextSlcLim();
}

// The raster position of the line now under which a step has no raster event (nextSteps): 0
// with the copper on, 128 in the line before the line interrupt's line up to its T-state 128,
// else the end of the line. Again after each change of what it reads (it may only be lower than
// it would be now, which costs time but not exactness: such a step goes by stepScanlineNext).
void ZxSpectrum::nextSlcLim() {
  const uint32_t target = _lineInt == 0 ? _frameLines - 1 : _lineInt - 1;
  // (in the last line of the frame up to its last 32 T-states: these go by nextStepLen)
  _lane.slcLim = _copper.on() ? 0 : (_cvc == target && _slc < 128) ? 128 : _sl + 1 < _frameLines ? _lineT : _lineT - 32;
}

// Register 0x03 bits 6-4: 1 48K, 2 128K, 3 +3, 4 Pentagon (0 is taken as 128K)
void ZxSpectrum::nextTiming(uint32_t timing) {
  switch (timing) {
    case 1:
      _lineT = 224; _frameLines = 312; _rasterOffset = 312 - 64;
      break;
    case 4:
      _lineT = 224; _frameLines = 320; _rasterOffset = 320 - 80;
      break;
    default:
      _lineT = 228; _frameLines = 311; _rasterOffset = 311 - 63;
      break;
  }
  _nr03 = (_nr03 & 0x0f) | ((timing & 7) << 4);
  if (_sl >= _frameLines) _sl = _frameLines - 1;
  // The sprites have 4 clocks of 28 MHz for each pixel of 7 MHz, 2 of them for each T-state
  _next.lineClocks(_lineT * 8);
  nextSlcLim();
}

// The ROM and the alternate ROM after a change of the paging or of register 0x8C
void ZxSpectrum::nextPaged() {
  const uint32_t lock = (_nr8c >> 4) & 3; // bit 1: ROM1 (48K) locked, bit 0: ROM0 (128K) locked
  const uint8_t* r;
  uint32_t half;
  if (_romFixed) {
    r = _romFixed;
    half = lock == 1 ? 0 : 1;
  }
  else {
    const uint32_t sel = lock ? (lock >> 1) & 1 : (_portMem >> 4) & 1;
    r = sel ? zx_128k_rom_2 : zx_128k_rom_1;
    half = sel;
  }
  _mmu.rom(r, _altRom ? _altRom[half] : 0, _nr8c);
}

// A change of register 0x07 at tstates into the instruction that makes it: the time before is
// counted at the old speed, the time after at the new one
void ZX_NEXT_RUN_B(ZxSpectrum::nextSpeed)(uint32_t speed, uint32_t tstates) {
  const uint32_t old = _lane.cycle16;
  _speed = speed & 3;
  nextRate(tstates);
  // Slower: the run of z80StepNext, which is counted in cycles of the old speed, ends after this
  // instruction, so it does not go on for up to 8 times as long in time
  if (_lane.cycle16 > old) z80_break(&_Z80);
}

// The sub-clocks of a cycle of the Z80 from now (tstates into the instruction) on
void ZX_NEXT_RUN_B(ZxSpectrum::nextRate)(uint32_t tstates) {
  const uint32_t at = _Z80.cycles + tstates;
  if (at > _lane.speedMark) {
    _lane.speedTicks += (at - _lane.speedMark) * _lane.cycle16;
    _lane.speedMark = at;
  }
  const uint32_t c = 16u << (3 - _speed);
  _lane.q16 = _lane.cycle16 = c > _cycle16Min ? c : _cycle16Min;
}

// The beeper filter of z80StepNext, for each 4 T-states at 3.5 MHz (ZxNextBeeper.h: the rounds
// while a filter adds the same each round at once, the same as one at a time)
#define ZX_NEXT_BEEPER_FILTER(T) zxNextBeeperFilter(_buzzer, _buzzerl, _bzf, (int32_t)(T), (int32_t)((_port254 >> 3) & 2) - 1)

// Port 0xFE changes the beeper in the middle of a run: the filter up to now with the old level
// (with the steps nextSteps has not filtered yet: the rounds of the same level at once are the
// same as one step at a time)
void ZX_NEXT_RUN_B(ZxSpectrum::nextBeeper)() {
  const uint32_t now = (_lane.ticks + _lane.speedTicks + (_Z80.cycles - _lane.speedMark) * _lane.cycle16) >> 7;
  const uint32_t add = now > _lane.bzRun ? now - _lane.bzRun : 0;
  if (_lane.bzPend + add) ZX_NEXT_BEEPER_FILTER(_lane.bzPend + add);
  _lane.bzPend = 0;
  if (now > _lane.bzRun) _lane.bzRun = now;
}

// The steps of nextSteps not filtered yet, filtered (the level has not changed since)
void ZX_NEXT_RUN_B(ZxSpectrum::nextBeeperFlush)() {
  if (_lane.bzPend) ZX_NEXT_BEEPER_FILTER(_lane.bzPend);
  _lane.bzPend = 0;
}

// A wait loop at s: LD A,(nn) / CP n, OR A or AND A / JR cc to s. Gives the cycles of one time
// round (0 for no such loop), the byte at nn in m and the length of the middle instruction in n.
uint32_t ZX_NEXT_RUN_A(ZxSpectrum::nextWaitLoopAt)(uint32_t s, uint32_t& m, uint32_t& n) {
  if (readByte(s) != 0x3A) return 0;
  const uint32_t op = readByte((s + 3) & 0xffff);
  uint32_t t;
  if (op == 0xFE) { n = 2; t = 7; }
  else if (op == 0xB7 || op == 0xA7) { n = 1; t = 4; }
  else return 0;
  const uint32_t jr = readByte((s + 3 + n) & 0xffff);
  if (jr != 0x20 && jr != 0x28 && jr != 0x30 && jr != 0x38) return 0;
  if (readByte((s + 4 + n) & 0xffff) != ((0xFE - 3 - n) & 0xff)) return 0;   // back to s
  m = readByte(readByte((s + 1) & 0xffff) | (readByte((s + 2) & 0xffff) << 8));
  return 13 + t + 12;
}

// The wait loop that the instruction at pc is one of: gives its cycles round (0 for none), the
// byte it reads in m and its first address in start
uint32_t ZX_NEXT_RUN_A(ZxSpectrum::nextWaitLoop)(uint32_t pc, uint32_t& m, uint32_t& start) {
  // By the byte at pc: the first, the middle or the last instruction of a loop can be there
  // (as trying all starts in turn, but most runs are not in a loop and end at the first test)
  uint32_t n, per;
  switch (readByte(pc)) {
    case 0x3A:
      if ((per = nextWaitLoopAt(pc, m, n))) { start = pc; return per; }
      return 0;
    case 0xFE: case 0xB7: case 0xA7:
      start = (pc - 3) & 0xffff;
      return nextWaitLoopAt(start, m, n);
    case 0x20: case 0x28: case 0x30: case 0x38:
      start = (pc - 4) & 0xffff;
      if ((per = nextWaitLoopAt(start, m, n)) && n == 1) return per;
      start = (pc - 5) & 0xffff;
      if ((per = nextWaitLoopAt(start, m, n)) && n == 2) return per;
      return 0;
    default:
      return 0;
  }
}

// The bytes a wait loop can have at pc (see nextWaitLoop): 0x3A, 0xFE, 0xB7, 0xA7, 0x20, 0x28, 0x30, 0x38
static constexpr uint32_t zxNextWaitBytes[8] = { 0, (1u << 0) | (1u << 8) | (1u << 16) | (1u << 24) | (1u << 26), 0, 0, 0, (1u << 7) | (1u << 23), 0, (1u << 30) };
// The same as one byte each, and 2 for DJNZ (0x10): the test at the start of each run
struct ZxNextStepBytes {
  uint8_t b[256];
  constexpr ZxNextStepBytes() : b() {
    for (uint32_t i = 0; i < 256; ++i) b[i] = (zxNextWaitBytes[i >> 5] >> (i & 31)) & 1;
    b[0x10] = 2;
  }
};
static constexpr ZxNextStepBytes zxNextStepBytes;
// For the steps of the run loop in assembly (see the mark in ZxNextZ80Asm.S): by the byte at pc,
// where a wait loop or DJNZ $ may start: 1 at pc (LD A,(nn)), 2 DJNZ (with $ after it), 3 the middle
// of a loop (LD A,(nn) 3 before), 4 its JR cc (LD A,(nn) 4 or 5 before); none of them when wait
// loops are not skipped
struct ZxNextLaneBytes {
  uint8_t b[256];
  constexpr ZxNextLaneBytes() : b() {
    b[0x3A] = 1; b[0x10] = 2; b[0xFE] = b[0xB7] = b[0xA7] = 3; b[0x20] = b[0x28] = b[0x30] = b[0x38] = 4;
  }
};
static constexpr ZxNextLaneBytes zxNextLaneBytes;
static constexpr uint8_t zxNextNoStepBytes[256] = {};

// The Z80 in the wait loop at s (per cycles round, m the byte it reads, see nextWaitLoop) for a
// run of cycles, as z80_run(cycles) would run it, without running it: the times round at once,
// the instructions of a part round one by one. Only when the loop goes round all the run (the
// JR goes with the flags of m) and no opcode fetch would be seen (nextFetchPlain). Gives the cycles
// run, 0 when it cannot (the run is then done as before).
uint32_t ZX_NEXT_RUN_A(ZxSpectrum::nextWaitRun)(uint32_t pc, uint32_t s, uint32_t m, uint32_t per, uint32_t cycles) {
  if (!nextFetchPlain(s)) return 0;
#ifdef ZX_NEXT_WAIT_CHECK
  _waitBefore = _Z80;
#endif
  ZxNextWaitLoop w;
  if (!nextWaitPrep(s, m, per, w)) return 0;
  return nextWaitGo(w, pc, cycles);
}

// What nextWaitRun reads of the loop; false when its JR does not go with the flags of m
inline __attribute__((always_inline)) bool ZxSpectrum::nextWaitPrep(uint32_t s, uint32_t m, uint32_t per, ZxNextWaitLoop& w) {
  const uint32_t n = per == 32 ? 2 : 1;     // the middle: CP n (7 cycles) or OR A / AND A (4)
  w.s = s;
  w.s1 = (s + 3) & 0xffff;
  w.s2 = (s + 3 + n) & 0xffff;
  w.m = m;
  w.per = per;
  w.t1 = per - 25;
  w.op = readByte(w.s1);
  const uint32_t imm = readByte((w.s1 + 1) & 0xffff);
  w.jr = readByte(w.s2);
  w.nn = readByte((s + 1) & 0xffff) | (readByte((s + 2) & 0xffff) << 8);
  w.fm = zxNextWaitFlags(w.op, m, imm);
  return zxNextWaitTaken(w.jr, w.fm);
}

// The run of nextWaitRun in the loop w from pc
inline __attribute__((always_inline)) uint32_t ZxSpectrum::nextWaitGo(const ZxNextWaitLoop& w, uint32_t pc, uint32_t cycles) {
  ZxNextWaitState st;
  nextWaitLoad(w, pc, st);
  const uint32_t k = zxNextWaitStep(w, st, w.m, cycles);
  if (k) nextWaitStore(w, st, _Z80.r, k, cycles);
  return k;
}

// The state of the Z80 in the loop w at pc, for zxNextWaitStep
inline __attribute__((always_inline)) void ZxSpectrum::nextWaitLoad(const ZxNextWaitLoop& w, uint32_t pc, ZxNextWaitState& st) {
  st.pos = pc == w.s ? 0 : pc == w.s1 ? 1 : 2;
  st.a = Z80_A(_Z80); st.f = Z80_F(_Z80); st.q = _Z80.q; st.d0 = _Z80.data.uint8_array[0];
  st.memptr = Z80_MEMPTR(_Z80);
  st.count = 0;
}

// The state after zxNextWaitStep into the Z80 (r: R before the last run, k and cycles of that run)
inline __attribute__((always_inline)) void ZxSpectrum::nextWaitStore(const ZxNextWaitLoop& w, const ZxNextWaitState& st, uint8_t r, uint32_t k, uint32_t cycles) {
  _Z80.r7 = r;
  _Z80.r = (r & 0x80) | ((r + st.count) & 0x7f);
  Z80_A(_Z80) = st.a; Z80_F(_Z80) = st.f; _Z80.q = st.q; _Z80.data.uint8_array[0] = st.d0;
  Z80_MEMPTR(_Z80) = st.memptr;
  Z80_PC(_Z80) = st.pos == 0 ? w.s : st.pos == 1 ? w.s1 : w.s2;
  _Z80.cycles = k;
  _Z80.cycle_limit = cycles;
}

#ifdef ZX_NEXT_WAIT_CHECK
void ZxSpectrum::nextWaitCheck(uint32_t cycles, uint32_t k) {
  const Z80 worked = _Z80;
  _Z80 = _waitBefore;
  const uint32_t kr = z80_run(&_Z80, cycles);
  const size_t o = offsetof(Z80, data);
  const bool same = kr == k && worked.cycles == _Z80.cycles && worked.cycle_limit == _Z80.cycle_limit &&
    !memcmp((const char*)&worked + o, (const char*)&_Z80 + o, sizeof(Z80) - o);
  if (same) ++_waitCheckOk;
  else if (++_waitCheckBad <= 5) {
    printf("wait check bad: PC %04X->%04X/%04X cycles %u k %u/%u AF %04X/%04X R %02X/%02X MEMPTR %04X/%04X Q %02X/%02X\n",
      Z80_PC(_waitBefore), Z80_PC(worked), Z80_PC(_Z80), (unsigned)cycles, (unsigned)k, (unsigned)kr, Z80_AF(worked), Z80_AF(_Z80),
      worked.r, _Z80.r, Z80_MEMPTR(worked), Z80_MEMPTR(_Z80), worked.q, _Z80.q);
  }
}
#endif

// ---- The pace routine of the converted games (see ZxNextPace.h)
// Only paceFetch (each opcode while a loop is found), nextPaceRecord and nextPaceRun (each run
// of a skip) are in RAM on the board; the rest runs once a time round or less.

// The flags at the head after a time round: SBC HL,BC (BC 0) with delta, then ADD HL,BC
static inline uint32_t zxNextPaceFlags(uint32_t delta, uint32_t accPrev) {
  const uint32_t sz = ((delta >> 8) & 0x80) | (delta == 0 ? 0x40 : 0);
  const uint32_t t = delta + accPrev;
  return sz | ((t >> 8) & 0x28) | (((delta ^ accPrev ^ t) >> 8) & 0x10) | ((t >> 16) & 1);
}

// The loop at h, with the two routines it calls, by its bytes (-1: any byte, an address); gives
// the addresses of its variables in p
bool ZxSpectrum::nextPaceMatch(uint32_t h, ZxNextPace& p) {
  // The loop: the lines gone by (HL) against the lines to wait (DE); the counter one less, out
  // at 0; the line and the frame count now (call); the frames gone by since the last time, the
  // line then; the lines gone by added; back
  static const int16_t loop[] = {
    0xE5, 0xB7, 0xED, 0x52, 0xE1, 0x30, -1,
    0xED, 0x4B, -1, -1, 0x0B, 0xED, 0x43, -1, -1, 0x78, 0xB1, 0x28, -1,
    0xE5, 0xD5, 0xCD, -1, -1,
    0xED, 0x4B, -1, -1, 0xED, 0x53, -1, -1, 0xEB, 0xB7, 0xED, 0x42,
    0xE5, 0x2A, -1, -1, 0xEB, 0x22, -1, -1, 0xB7, 0xED, 0x52, 0x30, 0x04, 0xCD, -1, -1,
    0x09, 0xC1, 0xB7, 0xED, 0x42, 0x30, 0x03, 0x21, 0x00, 0x00, 0xD1, 0xC1, 0x09, 0x18, 0xBC };
  // The line (HL) and the frame count (DE), read again while the frame count changes
  static const int16_t frame[] = { 0xED, 0x5B, -1, -1, 0xCD, -1, -1, 0xE5, 0x2A, -1, -1, 0xB7, 0xED, 0x52, 0xE1, 0x20, 0xEF, 0xC9 };
  // The line from registers 0x1E and 0x1F, read again while bit 8 changes
  static const int16_t line[] = { 0x01, 0x3B, 0x24, 0x3E, 0x1E, 0xED, 0x79, 0x04, 0xED, 0x60, 0x05, 0x3E, 0x1F, 0xED, 0x79, 0x04, 0xED, 0x68,
    0x05, 0x3E, 0x1E, 0xED, 0x79, 0x04, 0xED, 0x78, 0x05, 0xAC, 0xE6, 0x01, 0x20, 0xE3, 0x7C, 0xE6, 0x01, 0x67, 0xC9 };
  auto is = [this](uint32_t a, const int16_t* b, uint32_t n) -> bool {
    for (uint32_t i = 0; i < n; ++i) if (b[i] >= 0 && readByte((a + i) & 0xffff) != b[i]) return false;
    return true;
  };
  auto w = [this](uint32_t a) -> uint32_t { return readWord(a & 0xffff); };
  if (!is(h, loop, sizeof(loop) / sizeof(loop[0]))) return false;
  if (w(h + 9) != w(h + 14) || w(h + 27) != w(h + 31) || w(h + 39) != w(h + 43)) return false;
  const uint32_t f = w(h + 23);
  if (!is(f, frame, sizeof(frame) / sizeof(frame[0])) || w(f + 2) != w(f + 9)) return false;
  if (!is(w(f + 5), line, sizeof(line) / sizeof(line[0]))) return false;
  p.counter = w(h + 9);
  p.frameVar = w(h + 27);
  p.lineVar = w(h + 39);
  p.frameSrc = w(f + 2);
  return true;
}

// Looks for the loop in the 8K where the Z80 is (a few times a second while none is found)
void ZxSpectrum::nextPaceFind() {
#ifdef ZX_NEXT_PACE_NOFIND
  return;
#endif
  const uint32_t base = Z80_PC(_Z80) & 0xE000;
  const uint8_t* m = _mmu.memaddr(base);
  for (uint32_t o = 0; o + 68 <= 0x2000; ++o) {
    if (m[o] != 0xE5 || m[o + 1] != 0xB7 || m[o + 2] != 0xED || m[o + 3] != 0x52 || m[o + 66] != 0x18 || m[o + 67] != 0xBC) continue;
    ZxNextPace p;
    if (!nextPaceMatch(base + o, p)) continue;
    _pace.head = base + o;
    _pace.where = _mmu.memaddr(base + o);
    _pace.counter = p.counter;
    _pace.lineVar = p.lineVar;
    _pace.frameVar = p.frameVar;
    _pace.frameSrc = p.frameSrc;
    _pace.rec = _pace.have = _pace.lastOk = _pace.armed = _pace.on = false;
    nextPaceFetch();
    return;
  }
}

// The opcode fetch that sees the loop: only while one is found (see tapeTrapUpdate)
void ZX_NEXT_RUN_B(ZxSpectrum::nextPaceFetch)() {
  const bool want = _waitSkip && _pace.head;
  const Z80Read plain = readByte;
  if (want && _Z80.fetch_opcode == plain) _Z80.fetch_opcode = paceFetch;
  else if (!want && _Z80.fetch_opcode == paceFetch) _Z80.fetch_opcode = plain;
  nextPaceWatch();
  // The tape traps: all plain, with bit 17 for the three addresses, which the Z80 knows by their
  // opcodes (see ZxNextZ80.c); not when the ROM has other bytes there. The esxDOS calls: all but 0x0008
  const Z80Read f = _Z80.fetch_opcode, trap = fetchTrap, next = fetchNext;
  if (f == trap && nextTrapRom()) _mmu.fetchWindow(0x30000, 0x1FFFF);
  if (f == next && !_tapeTrapOn) _mmu.fetchWindow(0x0008, 0xFFFF);
}

// Where the opcode fetch the Z80 has now is a plain read, for the Z80 of ZxNextZ80.c: all for
// readByte, all but the head for paceFetch while it does not record, none for the others (the tape
// traps and the esxDOS calls: see nextPaceFetch). To be
// called after each change of the fetch callback, of the head or of the recording.
inline void ZxSpectrum::nextPaceWatch() {
  const Z80Read f = _Z80.fetch_opcode, plain = readByte, pace = paceFetch;
  if (f == plain) _mmu.fetchWindow(0x10000, 0x1FFFF);
  else if (f == pace && !_pace.rec) _mmu.fetchWindow(_pace.head, 0xFFFF);
  else _mmu.fetchWindow(0, 0);
}

uint8_t ZX_NEXT_RUN_A(ZxSpectrum::paceFetch)(void* context, uint16_t address) {
  ZxSpectrum* z = (ZxSpectrum*)context;
  if (address == z->_pace.head) z->nextPaceHead();
  else if (z->_pace.rec) z->nextPaceRecord(address);
  z->nextPaceWatch();
  return z->readByte(address);
}

void ZxSpectrum::nextPaceRegs(ZxNextPace::Regs& r) {
  r.af = Z80_AF(_Z80); r.bc = Z80_BC(_Z80); r.de = Z80_DE(_Z80); r.hl = Z80_HL(_Z80);
  r.af_ = Z80_AF_(_Z80); r.bc_ = Z80_BC_(_Z80); r.de_ = Z80_DE_(_Z80); r.hl_ = Z80_HL_(_Z80);
  r.ix = Z80_IX(_Z80); r.iy = Z80_IY(_Z80); r.sp = Z80_SP(_Z80); r.memptr = Z80_MEMPTR(_Z80);
  r.i = _Z80.i; r.im = _Z80.im; r.iff1 = _Z80.iff1; r.iff2 = _Z80.iff2; r.q = _Z80.q;
}

// An instruction of the time round being seen (the opcode after a prefix has the same time)
void ZX_NEXT_RUN_B(ZxSpectrum::nextPaceRecord)(uint32_t address) {
  ZxNextPace& p = _pace;
  const uint32_t c = _lane.cycleCount + _Z80.cycles;
  if (c == p.recLast) return;
  if (p.n >= ZxNextPace::MAX || c - p.recBase >= 0x10000) { p.rec = false; return; }
  p.pc[p.n] = address;
  p.off[p.n] = c - p.recBase;
  p.recLast = c;
  ++p.n;
}

// The head of the loop is fetched: the end of a time round and the start of the next
void ZxSpectrum::nextPaceHead() {
  ZxNextPace& p = _pace;
  p.armed = false;
  if (_mmu.memaddr(p.head) != p.where) { p.rec = p.lastOk = false; return; }
  const uint32_t c = _lane.cycleCount + _Z80.cycles;
  ZxNextPace::Regs r;
  nextPaceRegs(r);
  const uint8_t rr = _Z80.r & 0x7f;
  const uint16_t cnt = readWord(p.counter);
  if (p.predict && (int32_t)(c - p.vEnd) >= 0) {
    // Only to test (check): the state the model gave for this head
    p.predict = false;
    ZxNextPace::Regs m;
    uint8_t mr;
    nextPaceState(m, mr);
    const bool ok = c == p.vEnd && r == m && rr == mr && cnt == p.mCounter && readWord(p.lineVar) == p.mLine &&
      readWord(r.sp - 2) == p.mAccPrev && readWord(r.sp - 8) == p.mLine;
    if (ok) ++p.checkOk; else ++p.checkBad;
#ifdef ZX_NEXT_PACE_DEBUG
    if (!ok && p.checkBad < 12) printf("pace bad: c-vEnd %d rounds %u | hl %04X/%04X bc %04X/%04X de %04X/%04X af %04X/%04X sp %04X/%04X wz %04X/%04X q %d/%d r %02X/%02X cnt %04X/%04X line %04X/%04X s2 %04X/%04X s8 %04X/%04X\n",
      (int)(c - p.vEnd), (p.vEnd - p.vBase) / p.per, r.hl, m.hl, r.bc, m.bc, r.de, m.de, r.af, m.af, r.sp, m.sp, r.memptr, m.memptr, r.q, m.q, rr, mr, cnt, p.mCounter,
      readWord(p.lineVar), p.mLine, readWord(r.sp - 2), p.mAccPrev, readWord(r.sp - 8), p.mLine);
#endif
  }
  if (p.rec) {
    // The time round seen to its end
    p.rec = false;
    p.per = c - p.recBase;
    p.have = p.per < 0x10000;
    p.valid = false;
    // The instructions after the store of the counter and the three reads of the line
    const uint32_t lf = readWord((readWord((p.head + 23) & 0xffff) + 5) & 0xffff);
    p.oH = p.oL = p.oA = 0;
    for (uint32_t i = 0; i < p.n; ++i) {
      if (p.pc[i] == ((lf + 8) & 0xffff)) p.oH = p.off[i];
      if (p.pc[i] == ((lf + 16) & 0xffff)) p.oL = p.off[i];
      if (p.pc[i] == ((lf + 24) & 0xffff)) p.oA = p.off[i];
    }
  }
  // The same as the time before: all registers but R, the counter one less, the line and the
  // frame count as it saw them the last time
  const uint16_t lineNow = readWord(p.lineVar);
  const bool same = p.lastOk && p.have && r == p.last && c - p.lastClock == p.per && cnt == (uint16_t)(p.lastCounter - 1) &&
    lineNow == nextRasterLine() && readWord(p.frameVar) == readWord(p.frameSrc);
  ++p.why[same ? 6 : 7];
  // The state at the head is the one the loop leaves when nothing changed (as the model has it)
  const bool fixed = r.bc == r.hl && (r.af >> 8) == ((lineNow >> 8) & 1) && r.memptr == p.head && (r.af & 0xff) == zxNextPaceFlags(0, r.hl) &&
    readWord(r.sp - 2) == r.hl && readWord(r.sp - 4) == r.de && readWord(r.sp - 6) == 0 && readWord(r.sp - 8) == lineNow;
  if (same && !fixed) ++p.why[4];
  if (same && fixed && !p.predict) {
    p.valid = true;
    p.rinc = (rr - p.lastR) & 0x7f;
    p.armed = true;
    p.arm = r;
    p.armR = rr;
    p.armCounter = cnt;
    p.armLine = lineNow;
    p.armClock = c;
  }
  else if (!same && !p.valid) {
    // See the next time round (from this head on)
    p.rec = true;
    p.n = 1;
    p.pc[0] = p.head;
    p.off[0] = 0;
    p.recBase = p.recLast = c;
  }
  p.last = r;
  p.lastR = rr;
  p.lastCounter = cnt;
  p.lastClock = c;
  p.lastOk = true;
}

// The place of the raster at d cycles of the Z80 from the start of this run (d < 0: before it),
// at the speed now: the line of the frame and the sub-clocks into it
void ZxSpectrum::nextPaceLineAt(int32_t d, uint32_t& sl, uint32_t& sub) {
  const int32_t lineSubs = (int32_t)_lineT * 128;
  int32_t pos = (int32_t)(_slc + _stepT) * 128 + (int32_t)_lane.ticks + d * (int32_t)_lane.cycle16;
  int32_t line = (int32_t)_sl;
  // (d is less than a frame: a few lines at most each way after the division)
  int32_t lines = pos / lineSubs;
  pos -= lines * lineSubs;
  if (pos < 0) { pos += lineSubs; --lines; }
  line += lines;
  while (line < 0) line += _frameLines;
  while (line >= (int32_t)_frameLines) line -= _frameLines;
  sl = (uint32_t)line;
  sub = (uint32_t)pos;
}

// The times round from the armed head on, as the loop does them (see ZxNextPace.h), at most
// up to lim cycles from the start of this run and at most max times: gives how many, and the
// state at the head after them in p (the m* values)
uint32_t ZxSpectrum::nextPaceModel(uint32_t lim, uint32_t max) {
  ZxNextPace& p = _pace;
  const int32_t now = (int32_t)(_lane.cycleCount - p.armClock);   // cycles from the armed head to now
  uint32_t acc = p.arm.hl, accPrev = p.arm.bc, line = p.armLine, c = p.armCounter, delta = 0;
  const uint32_t target = p.arm.de;
  // The raster at the three reads of the line in the first time round, then one time round
  // later each time
  const uint32_t lineSubs = _lineT * 128, step = p.per * _lane.cycle16;
  uint32_t sl[3], sub[3];
  nextPaceLineAt((int32_t)p.oH - now, sl[0], sub[0]);
  nextPaceLineAt((int32_t)p.oL - now, sl[1], sub[1]);
  nextPaceLineAt((int32_t)p.oA - now, sl[2], sub[2]);
  auto shown = [this](uint32_t v) -> uint32_t { v += _rasterOffset; return v >= _frameLines ? v - _frameLines : v; };
  uint32_t i = 0;
  // (the times round that end by now + lim)
  const int64_t endAt = (int64_t)now + lim;
  const int64_t roundsEnd = endAt < 0 ? -1 : endAt / p.per;
  while (i < max) {
    if ((uint64_t)(i + 1) * p.per > (uint64_t)((int64_t)now + lim)) break;   // it must end before the limit
    if ((uint16_t)(c - 1) == 0) break;   // the counter goes to 0: out of the loop
    const uint32_t h = (shown(sl[0]) >> 8) & 1;
    const uint32_t l = shown(sl[1]) & 0xff;
    const uint32_t a = (shown(sl[2]) >> 8) & 1;
    if (h != a) break;   // bit 8 changed between the reads: read again (another way round)
    const uint32_t v = (h << 8) | l;
    if (v < line) break;   // the line is lower: a new frame (another way round)
    delta = v - line;
    accPrev = acc;
    acc = (acc + delta) & 0xffff;
    line = v;
    c = (c - 1) & 0xffff;
    ++i;
    if (acc >= target) break;   // at the head it goes out of the loop
    bool moved = false;
    for (uint32_t j = 0; j < 3; ++j) {
      sub[j] += step;
      while (sub[j] >= lineSubs) {
        sub[j] -= lineSubs;
        if (++sl[j] == _frameLines) sl[j] = 0;
        moved = true;
      }
    }
    // The next times round that read the same three lines as this one (none of the reads has
    // gone on to another line) each add nothing (delta 0) and only count: the tests above give
    // the same but for the limit, max and the counter. Those at once.
    if (!moved) {
      uint32_t n = 0xffffffffu;
      for (uint32_t j = 0; j < 3; ++j) {
        const uint32_t r = (lineSubs - 1 - sub[j]) / step + 1;
        if (r < n) n = r;
      }
      if (n > max - i) n = max - i;
      const uint32_t cl = (uint16_t)(c - 1);
      if (n > cl) n = cl;
      // (round i + r, the last of them, must have (i + r) * per not over now + lim)
      const int64_t last = roundsEnd - (int64_t)i;
      if (last < (int64_t)n) n = last < 0 ? 0 : (uint32_t)last;
      if (n) {
        delta = 0;
        accPrev = acc;
        c = (c - n) & 0xffff;
        i += n;
        for (uint32_t j = 0; j < 3; ++j) {
          sub[j] += n * step;
          while (sub[j] >= lineSubs) {
            sub[j] -= lineSubs;
            if (++sl[j] == _frameLines) sl[j] = 0;
          }
        }
      }
    }
  }
  p.mAcc = acc; p.mAccPrev = accPrev; p.mLine = line; p.mCounter = c; p.mDelta = delta;
  return i;
}

// At the start of a run, armed (the loop went once round as the time before, and on from its
// head): the times round up to the next interrupt or the end of the loop are not run. Gives true
// when the skip starts.
bool ZxSpectrum::nextPaceStart(uint32_t cycles) {
  ZxNextPace& p = _pace;
  p.armed = false;
  (void)cycles;
  if (_Z80.request || _Z80.resume || _Z80.int_line || _Z80.halt_line || _lane.intHold || _copper.on()) { ++p.why[0]; return false; }
  if (_mmu.memaddr(p.head) != p.where || !p.oH || !p.oL || !p.oA) { ++p.why[1]; return false; }
  const uint32_t o = _lane.cycleCount - p.armClock;
  if (o >= p.per) { ++p.why[2]; return false; }
  uint32_t j = 0;
  while (j < p.n && p.off[j] != o) ++j;
  if (j == p.n || p.pc[j] != Z80_PC(_Z80)) { ++p.why[3]; return false; }
  // The bytes are still those of the loop
  ZxNextPace q;
  if (!nextPaceMatch(p.head, q) || q.counter != p.counter || q.lineVar != p.lineVar || q.frameVar != p.frameVar || q.frameSrc != p.frameSrc) {
    p.head = 0;
    nextPaceFetch();
    return false;
  }
  // The next interrupt, in sub-clocks from now: the frame, the line interrupt (128 T-states
  // into the line before its line), the CTC
  const uint32_t t = _slc + _stepT;
  uint64_t lt = (uint64_t)(_frameLines - 1 - _sl) * _lineT + (_lineT > t ? _lineT - t : 0);
  if (_lineIntOn) {
    const uint32_t target = _lineInt == 0 ? _frameLines - 1 : _lineInt - 1;
    const uint32_t d = (target + _frameLines - _cvc) % _frameLines;
    const uint64_t at = (uint64_t)d * _lineT + 128;
    if (at > t && at - t < lt) lt = at - t;
  }
  uint64_t subs = lt * 128;
  subs = subs > _lane.ticks ? subs - _lane.ticks : 0;
  if (_ctc.intOn()) {
    const uint32_t c = _ctc.nextInt();
    const uint64_t cs = c < 0x08000000u ? ((uint64_t)c << 4) - (uint32_t)(_clock16 & 15) : 0xFFFFFFFFull;
    if (cs < subs) subs = cs;
  }
  const uint64_t lim64 = subs / _lane.cycle16;
  const uint32_t lim = lim64 < 0x7fffffff ? (uint32_t)lim64 : 0x7fffffff;
  const uint32_t m = nextPaceModel(lim, 0x7fffffff / p.per);
  if (!m || (uint64_t)m * p.per <= o) { ++p.why[5]; return false; }
  p.vBase = p.armClock;
  p.vEnd = p.armClock + m * p.per;
  p.cycle16 = _lane.cycle16;
  for (uint32_t i = 0, j = 0; i * 16 < p.per && i < sizeof(p.first16); ++i) {
    while (j < p.n && p.off[j] < i * 16) ++j;
    p.first16[i] = j;
  }
  ++p.skips;
  if (p.check) {
    // Only to test: the Z80 runs the loop, the state at vEnd is compared with the model
    p.predict = true;
    return false;
  }
  p.on = true;
  return true;
}

// The state at head vEnd (from the model)
void ZxSpectrum::nextPaceState(ZxNextPace::Regs& r, uint8_t& rr) {
  ZxNextPace& p = _pace;
  const uint32_t rounds = (p.vEnd - p.vBase) / p.per;
  r = p.arm;
  r.hl = p.mAcc;
  r.bc = p.mAccPrev;
  r.af = (((p.mLine >> 8) & 1) << 8) | zxNextPaceFlags(p.mDelta, p.mAccPrev);
  rr = (p.armR + rounds * p.rinc) & 0x7f;
}

// The end of a skip, at the head vEnd
void ZxSpectrum::nextPaceEnd() {
  ZxNextPace& p = _pace;
  p.on = false;
  ZxNextPace::Regs r;
  uint8_t rr;
  nextPaceState(r, rr);
  Z80_AF(_Z80) = r.af; Z80_BC(_Z80) = r.bc; Z80_DE(_Z80) = r.de; Z80_HL(_Z80) = r.hl;
  Z80_SP(_Z80) = r.sp; Z80_MEMPTR(_Z80) = r.memptr; _Z80.q = r.q;
  Z80_PC(_Z80) = p.head;
  // (R goes on by one before each opcode is fetched: rr is as seen at the fetch of the head)
  _Z80.r = (_Z80.r & 0x80) | ((rr - 1) & 0x7f);
  auto ww = [this](uint32_t a, uint32_t v) { writeByte(a & 0xffff, v & 0xff); writeByte((a + 1) & 0xffff, (v >> 8) & 0xff); };
  ww(p.counter, p.mCounter);
  ww(p.lineVar, p.mLine);
  ww(r.sp - 2, p.mAccPrev);
  ww(r.sp - 8, p.mLine);
  // As seen at this head (so that the next time round can arm again)
  p.last = r;
  p.lastR = rr;
  p.lastCounter = p.mCounter;
  p.lastClock = p.vEnd;
  p.lastOk = true;
  if (p.stop) {
    p.stop = false;
    p.head = 0;
    nextPaceFetch();
  }
}

// A run in a skip: the cycles the run would have had (to the first instruction at or after
// cycles). At the end of the skip the Z80 runs the rest (real).
uint32_t ZX_NEXT_RUN_A(ZxSpectrum::nextPaceRun)(uint32_t cycles, uint32_t& real) {
  ZxNextPace& p = _pace;
  real = 0;
  const uint32_t v = _lane.cycleCount - p.vBase;
  uint32_t e = p.vEnd - p.vBase;
  // Not expected (an NMI, the speed or the memory map changed): to the next head
  if (_Z80.request || _Z80.int_line || _lane.cycle16 != p.cycle16 || _mmu.memaddr(p.head) != p.where || p.stop) {
    const uint32_t nh = (v / p.per + 1) * p.per;
    if (nh < e) {
      e = nh;
      p.vEnd = p.vBase + nh;
      nextPaceModel(0x7fffffff, nh / p.per);
      ++p.aborts;
    }
  }
  const uint32_t target = v + cycles;
  uint32_t k;
  if (target <= e) {
    const uint32_t it = target / p.per, rem = target % p.per;
    // The first instruction that starts at rem or after (the offsets go up): on from the first
    // in its 16 cycles (or in the last 16 of the table, for a long times round)
    const uint32_t r16 = rem >> 4;
    uint32_t lo = p.first16[r16 < sizeof(p.first16) ? r16 : sizeof(p.first16) - 1];
    while (lo < p.n && p.off[lo] < rem) ++lo;
    const uint32_t b = lo < p.n ? p.off[lo] : p.per;
    const uint32_t at = it * p.per + b;
    k = at - v;
    _lane.cycleCount += k;
    if (at == e) nextPaceEnd();
  }
  else {
    k = e - v;
    _lane.cycleCount += k;
    nextPaceEnd();
    _lane.speedTicks = k * _lane.cycle16;
    real = z80_run(&_Z80, cycles - k);
    _lane.cycleCount += real;
  }
  p.skipped += k;
  return k;
}

// The Z80 for about tstates T-states at 3.5 MHz, at the speed of register 0x07. The time of the
// machine (frame, beeper, sound, tape) is counted in T-states at 3.5 MHz: at 28 MHz a T-state of
// the Z80 is 1/8 of one. The fraction is kept in sub-clocks (_lane.ticks), so nothing is lost.
// Each run of the Z80 goes on to the next thing that is due: the end of the step, the end of the
// interrupt pulse, or the next interrupt of the CTC. The beeper is filtered at the end of a run
// and when port 0xFE changes it (nextBeeper).
uint32_t ZX_NEXT_RUN_A(ZxSpectrum::z80StepNext)(uint32_t tstates) {
  return z80StepNextBody<false>(tstates);
}

// defer: the beeper filter of the step is left to later (_lane.bzPend), for nextSteps
template<bool defer> inline __attribute__((always_inline)) uint32_t ZxSpectrum::z80StepNextBody(uint32_t tstates) {
#ifdef ZX_NEXT_PROF_Z80
  zx_prof_steps++;
#endif
  uint32_t t = 0;
  while (true) {
    uint32_t left = tstates - t;
    if (_lane.intHold && _lane.intHold < left) left = _lane.intHold;
    uint32_t due = (left << 7) - _lane.ticks;
    if (_ctc.intOn()) {
      // The CTC has been counted to _clock16 >> 4 (the end of the last run)
      const uint32_t c = _ctc.nextInt();
      const uint32_t cs = c < 0x08000000u ? (c << 4) - (uint32_t)(_clock16 & 15) : 0xFFFFFFFFu;
      if (cs < due) due = cs;
    }
    // The speed as it is now (_lane.q16: 16 << (3 - _speed), at least _cycle16Min; a reset sets _speed
    // straight and _lane.q16 with it)
    const uint32_t q = _lane.cycle16 = _lane.q16;
    if (defer) {
      ZX_NEXT_WHY(ZX_NEXT_WHY_RUNS);
      if (t) ZX_NEXT_WHY(ZX_NEXT_WHY_AGAIN);
      if (_lane.intHold && _lane.intHold < tstates - t) ZX_NEXT_WHY(ZX_NEXT_WHY_INTHOLD);
    }
    uint32_t cycles = (due + q - 1) / q;
    if (!cycles) cycles = 1;
#ifdef ZX_NEXT_OLD_CHUNKS
    cycles = 6 << _speed;
#endif
    _lane.speedMark = 0;
    _lane.speedTicks = 0;
    _lane.bzRun = 0;
    uint32_t k;
    uint32_t kz = 0;   // the cycles of the run in _Z80.cycles (with _lane.speedTicks and _lane.speedMark), 0: k
    bool paced = false;
    uint32_t m, start, djnz;
    const uint32_t pc = Z80_PC(_Z80);
    // A wait loop or DJNZ $ can only be where the byte at pc is one of their opcodes (that test
    // first, as it is false in most steps)
    const uint32_t b0 = readByte(pc);
    const uint32_t sb = zxNextStepBytes.b[b0];
    const bool wb = sb & 1;
    const bool free = sb && _waitSkip && !_Z80.request && !_Z80.resume && !_Z80.halt_line;
    if (defer) _stretch = 0;
    const uint32_t per = free && wb ? nextWaitLoop(pc, m, start) : 0;
    if (_pace.on || (_pace.armed && nextPaceStart(cycles))) {
      // The pace routine: times round not run (see ZxNextPace.h)
      uint32_t real;
      const uint32_t v = nextPaceRun(cycles, real);   // (it counts _lane.cycleCount)
      k = v + real;
      paced = true;
      if (defer) ZX_NEXT_WHY(real ? ZX_NEXT_WHY_PACEEND : ZX_NEXT_WHY_PACE);
      if (real) { kz = real; _lane.busyCycles += real; }
      else { kz = k; _Z80.cycles = k; if (defer) _stretch = 2; }
      _waitPc = 0;
    }
    else if (free && !_Z80.int_line && b0 == 0x10 &&
        readByte((pc + 1) & 0xffff) == 0xFE && (djnz = (cycles + 12) / 13) < Z80_B(_Z80)) {
      // DJNZ $ (a delay, as in beeper sound routines): the times round of this run at once, each
      // 13 cycles, B one less and R one more; it is still in the loop at the end of the run
      k = 13 * djnz;
      Z80_B(_Z80) -= djnz;
      _Z80.r = (_Z80.r & 0x80) | ((_Z80.r + djnz) & 0x7f);
      Z80_MEMPTR(_Z80) = pc;
      _Z80.q = 0;
      _Z80.cycles = k;
      _waitPc = 0;
      if (defer) { _stretch = 1; ZX_NEXT_WHY(ZX_NEXT_WHY_DJNZ); }
    }
    else if (per && (k = nextWaitRun(pc, start, m, per, cycles))) {
      // In a wait loop all this run: not run but worked out (see nextWaitRun)
#ifdef ZX_NEXT_WAIT_CHECK
      nextWaitCheck(cycles, k);
#endif
      _waitPc = 0;
      if (defer) { _stretch = 1; ZX_NEXT_WHY(ZX_NEXT_WHY_WAIT); }
    }
    else if (per && pc != start) {
      // In the middle of the loop (the last run ended there): one instruction, on to its start
      k = z80_run(&_Z80, 1);
      _waitPc = 0;
      if (defer) ZX_NEXT_WHY(ZX_NEXT_WHY_WAITMID);
    }
    else if (per && _waitPc == pc && Z80_A(_Z80) == m && cycles >= per) {
      // The loop has just gone round once, and A is still the byte it reads: each time round
      // is the same, but for R and the time, until an interrupt comes, which is not in this run
      const uint32_t n = cycles / per;
      k = n * per;
      _Z80.r = (_Z80.r & 0x80) | ((_Z80.r + 3 * n) & 0x7f);
      _Z80.cycles = k;
      if (defer) ZX_NEXT_WHY(ZX_NEXT_WHY_WAITREP);
    }
    else if (per && cycles > per) {
      // Once round in the Z80, so that its registers are those of the loop
      k = z80_run(&_Z80, per - 1);
      _waitPc = Z80_PC(_Z80) == pc && k == per ? pc : 0;
      if (defer) ZX_NEXT_WHY(ZX_NEXT_WHY_WAITONCE);
    }
    else {
      const bool halted = _Z80.halt_line && !_Z80.request;
      // (nextSteps: when the run is the whole step, it may go on to the next steps when they
      // are plain; bit 1: the mark tests the state, see ZxNextZ80Asm.S)
      _lane.on = defer && !t ? 3 : 0;
#ifdef ZX_NEXT_STEP_WHY
      const uint32_t left0 = _lane.left;
      if (defer) {
        ZX_NEXT_WHY(ZX_NEXT_WHY_Z80);
        if (halted) ZX_NEXT_WHY(ZX_NEXT_WHY_HALT);
        if (sb) ZX_NEXT_WHY(ZX_NEXT_WHY_SB);
        if (_Z80.request || _Z80.resume) ZX_NEXT_WHY(ZX_NEXT_WHY_REQ);
        if (_ctc.intOn()) ZX_NEXT_WHY(ZX_NEXT_WHY_CTC);
        if (_Z80.int_line) ZX_NEXT_WHY(ZX_NEXT_WHY_INTLINE);
      }
#endif
      k = z80_run(&_Z80, cycles);
#ifdef ZX_NEXT_STEP_WHY
      if (defer) {
        zxNextWhy[ZX_NEXT_WHY_LANE] += left0 - _lane.left;
        if (k < cycles) ZX_NEXT_WHY(ZX_NEXT_WHY_SHORT);
        if (_lane.speedMark) ZX_NEXT_WHY(ZX_NEXT_WHY_SPEEDMARK);
      }
#endif
      _lane.on = 0;
      _waitPc = 0;
      if (!halted) _lane.busyCycles += k;
    }
    if (!paced) {
      kz = k;
      _lane.cycleCount += k;
    }
    const uint32_t subs = _lane.speedTicks + (kz - _lane.speedMark) * _lane.cycle16;
    _lane.ticks += subs;
    _clock16 += subs;
    const uint32_t dt = _lane.ticks >> 7;
    _lane.ticks &= 127;
    // Between runs _Z80.cycles is still k: with the mark there, nextClock() and nextRasterLine()
    // add nothing for it
    _lane.speedMark = kz;
    _lane.speedTicks = 0;
    t += dt;
    _stepT = t;
    if (defer) _lane.bzPend += dt - _lane.bzRun;
    else ZX_NEXT_BEEPER_FILTER(dt - _lane.bzRun);
    _lane.bzRun = 0;
    if (_lane.intHold) {
      if (dt >= _lane.intHold) {
        _lane.intHold = 0;
        z80_int(&_Z80, false);
      }
      else _lane.intHold -= dt;
    }
    // Between runs of the Z80 the time is _clock16 (nextClock() is for the middle of a run)
    if (_ctc.intOn() && _ctc.run(_clock16 >> 4)) {
      z80_int(&_Z80, true);
      _lane.intHold = 32;
    }
    if (t >= tstates) {
      _stepT = 0;
      return t;
    }
  }
}

// The sound samples due (_ta32 has reached a sample): the beeper filter first
inline __attribute__((always_inline)) void ZxSpectrum::nextSamples() {
  nextBeeperFlush();
  do {
    uint32_t vA, vB, vC;
    while(!_audio_ready());
    _ay.vol(vA, vB, vC);
    _audio_handler(vA, vB, vC, getBuzzerSmoothed(), getBuzzer(), _mute);
    _ta32 -= u32pas;
  } while (_ta32 >= u32pas);
}

#ifdef ZX_NEXT_Z80_ASM
// The same at the end of a step that the run loop in assembly does by itself (the mark in
// ZxNextZ80Asm.S); the context of the Z80 is the ZxSpectrum (see nextInit)
extern "C" void ZX_NEXT_RUN_A(zxn_lane_sample)(Z80* z) {
  ((ZxSpectrum*)z->context)->nextLaneSamples();
}
void ZX_NEXT_RUN_A(ZxSpectrum::nextLaneSamples)() {
  nextSamples();
}
#endif

// Steps of the Jam tier at once (step() when the sound runs at the speed of the Z80, no tape
// plays and the interrupt comes from the T-states): the same as step() one after the other, each
// with all it does in the same order (the Z80, the AY, the sound, the raster), up to the end of a
// line (where the line is drawn and the board may want to look), or a few steps. The beeper filter
// waits for a sample, a change of the level or the end (nextBeeperFlush): the same rounds.
uint32_t ZX_NEXT_RUN_A(ZxSpectrum::nextSteps)() {
  // (in _lane, for the run loop in assembly, which can do the next steps itself when they are
  // all of the plain kind below: see the mark in ZxNextZ80Asm.S)
  _lane.total = 0;
  _lane.left = _fastStepsMax;
  _lane.stepBytes = _waitSkip ? zxNextLaneBytes.b : zxNextNoStepBytes;
  _lane.clock16 = &_clock16;
  _lane.slc = &_slc;
  _lane.ayLater = _ay.laterWords();
  _lane.intOn = _ctc.intOnFlag();
  _lane.paceOn = &_pace.on;
  _lane.paceArmed = &_pace.armed;
  ZX_NEXT_WHY(ZX_NEXT_WHY_LINES);
  for (;;) {
    // (after a step that was not run, the next ones of the same kind at once: nextStretch)
    if (_stretch && nextStretch()) break;
    ZX_NEXT_WHY(ZX_NEXT_WHY_CSTEPS);
    const uint32_t c = z80StepNextBody<true>(nextStepLen());
    if (!nextStepEnd(c)) break;
  }
  nextBeeperFlush();
  return _lane.total;
}

// The rest of a step of nextSteps after the Z80 (c T-states): the AY, the sound, the raster;
// false when nextSteps ends here
inline __attribute__((always_inline)) bool ZxSpectrum::nextStepEnd(uint32_t c) {
  const uint32_t t32 = MUL32(c, _moderate);
  _ay.stepLater(t32);
  // Audio out
  _ta32 += t32;
  if (_ta32 >= u32pas) nextSamples();
  _lane.total += c;
  // The raster: as stepScanlineNext when it has nothing to do but count (no copper, no line
  // interrupt now, the line goes on)
  // (_lane.slcLim: see nextSlcLim)
  const uint32_t slc = _slc + c;
  if (slc < _lane.slcLim) {
    _slc = slc;
    // (the tape: the pulse chain does nothing while it does not play)
    if (_pulseChain.playing()) { _pulseChain.advance(c, &_ear); return false; }
    // (_moderate and the source of the interrupt are not changed by the Z80)
    return --_lane.left != 0;
  }
  stepScanlineNext(c);
  _pulseChain.advance(c, &_ear);
  return false;
}

// The steps of nextSteps after a step that was not run (DJNZ $, a wait loop worked out, the
// pace routine within its skip: _stretch, set by z80StepNextBody), while each next one is of
// the same kind: each the same as z80StepNextBody<true>(32) and nextStepEnd, but with only the
// tests of that kind (no Z80 code runs here, so the rest stays as it is: no interrupt, no
// write to the memory, the same speed). Gives true when nextSteps ends (at a step that ends
// it), false when the next step is to be done by z80StepNextBody.
// FJ_STRETCH_FLASH (Fruit Jam test): nextStretch in flash, to keep 12K of RAM free
#if FJ_STRETCH_FLASH
bool __attribute__((noinline)) ZxSpectrum::nextStretch() {
#else
bool ZX_NEXT_RUN_A(ZxSpectrum::nextStretch)() {
#endif
  const uint32_t kind = _stretch;
  _stretch = 0;
  if (nextStepLen() < 32) return false;
  if (_lane.intHold || _ctc.intOn() || _Z80.request || _Z80.resume || _Z80.halt_line || _pulseChain.playing()) return false;
  const uint32_t q = _lane.q16;
  ZxNextPace& p = _pace;
  if (kind == 2) {
    // (z80StepNextBody: the pace routine first; its tests that send it elsewhere)
    if (!p.on || _Z80.int_line || q != p.cycle16 || p.stop || _mmu.memaddr(p.head) != p.where) return false;
    return nextStretchRun<2>(q, nullptr);
  }
  if (p.on || p.armed || !_waitSkip) return false;
  const uint32_t pc = Z80_PC(_Z80);
  const uint32_t sb = zxNextStepBytes.b[readByte(pc)];
  if (!sb) return false;
  if (!(sb & 1)) {
    if (_Z80.int_line || readByte((pc + 1) & 0xffff) != 0xFE) return false;
    return nextStretchDjnz(q);
  }
  // The wait loop at pc (nextWaitLoop, nextWaitRun: the tests that do not change while it goes
  // round)
  uint32_t m, start;
  const uint32_t per = nextWaitLoop(pc, m, start);
  if (!per) return false;
  if (!nextFetchPlain(start)) return false;
  ZxNextWaitLoop w;
  if (!nextWaitPrep(start, m, per, w)) return false;
  return nextStretchRun<0>(q, &w);
}

// The steps of nextStretch of one kind (0 the wait loop w, 1 DJNZ $, 2 the pace routine). The
// time, the beeper, the AY, the sound, the raster and the steps are summed here and counted
// when something is due: a sample or an AY flush (the sound up to there, then the sample as
// nextStepEnd would), a raster event or the last step (that step done by nextStepEnd, all
// before it counted)
template<uint32_t kind> inline __attribute__((always_inline)) bool ZxSpectrum::nextStretchRun(const uint32_t q, const ZxNextWaitLoop* w) {
  ZxNextPace& p = _pace;
  const uint32_t mod = _moderate;
  uint32_t ticks = _lane.ticks;
  // The cycles (cc; counted into _clock16 up to ccT), the T-states of the steps here (A;
  // counted up to aT, in the sound up to aS), the steps not counted in _lane.left (nT)
  const uint32_t cc0 = _lane.cycleCount;
  uint32_t cc = cc0, ccT = cc0, A = 0, aT = 0, aS = 0, nT = 0, k = 0;
  // (the wait loop: its state, the places in it where nextWaitLoop has found the same loop, R
  // before the last step, the cycles the last step had to run; DJNZ $: B; R gone on by rc)
  ZxNextWaitState st;
  uint32_t seen = 0, kc = 0, rc = 0, b = 0;
  const uint8_t r0 = _Z80.r;
  uint8_t rPrev = r0;
  if (kind == 0) {
    const uint32_t pc = Z80_PC(_Z80);
    if (pc != w->s && pc != w->s1 && pc != w->s2) return false;
    nextWaitLoad(*w, pc, st);
    seen = 1 << st.pos;
  }
  if (kind == 1) b = Z80_B(_Z80);
  // (the pace routine: the start of the times round the Z80 is in, the last target that is
  // not in the last times round of the skip)
  uint32_t itBase = 0, tEnd = 0;
  if (kind == 2) {
    itBase = (cc - p.vBase) / p.per * p.per;
    const uint32_t e = p.vEnd - p.vBase;
    tEnd = e > p.per ? e - p.per : 0;
  }
  bool any = false;
  auto sound = [&](uint32_t upTo) {
    const uint32_t S = upTo - aS;
    if (!S) return;
    aS = upTo;
    _lane.bzPend += S;
    const uint32_t t32 = MUL32(S, mod);
    _ay.stepLater(t32);
    _ta32 += t32;
  };
  auto count = [&](uint32_t upTo, uint32_t ccUpTo, uint32_t nUpTo) {
    sound(upTo);
    _clock16 += (uint64_t)(ccUpTo - ccT) * q;
    ccT = ccUpTo;
    const uint32_t T = upTo - aT;
    aT = upTo;
    _lane.total += T;
    _slc += T;
    _lane.left -= nUpTo;
    nT -= nUpTo;
  };
  // The first A of a step at whose end a sample or an AY flush is due (up to the step before:
  // the same as one step after the other), of a raster event; 0: each step
  auto dueS = [&]() -> uint32_t {
    if (!mod || mod > 0x4000) return aS;
    const int32_t sd = u32pas - _ta32;
    const uint32_t d = sd <= 0 ? 0 : ((uint32_t)sd + mod - 1) / mod;
    const uint32_t ms = mod * STEP, da = (0x40000000u - _ay.laterWords()[0] + ms - 1) / ms;
    return aS + (da < d ? da : d);
  };
  auto dueR = [&]() -> uint32_t { return aT + (_lane.slcLim > _slc ? _lane.slcLim - _slc : 0); };
  uint32_t aR = dueR(), aSd = dueS(), aDue = aR < aSd ? aR : aSd;
  // (the state of the Z80 the steps here set, for the code they call)
  auto commit = [&]() {
    _lane.cycleCount = cc;
    if (kind == 2) p.skipped += cc - cc0;
    _lane.speedMark = k;
    if (kind == 0) nextWaitStore(*w, st, rPrev, k, kc);
    else _Z80.cycles = k;
    if (kind == 1) {
      Z80_B(_Z80) = b;
      _Z80.r = (r0 & 0x80) | ((r0 + rc) & 0x7f);
      Z80_MEMPTR(_Z80) = Z80_PC(_Z80);
      _Z80.q = 0;
    }
  };
  for (;;) {
    const uint32_t cycles = ((4096 - ticks) + q - 1) / q;
    if (kind == 2) {
      // The pace routine (nextPaceRun with nothing not expected), not in the last times round
      // of the skip (that one ends it, as usual)
      const uint32_t v = cc - p.vBase, target = v + cycles;
      if (target >= tEnd) break;
      while (target - itBase >= p.per) itBase += p.per;
      const uint32_t rem = target - itBase, r16 = rem >> 4;
      uint32_t lo = p.first16[r16 < sizeof(p.first16) ? r16 : sizeof(p.first16) - 1];
      while (lo < p.n && p.off[lo] < rem) ++lo;
      k = itBase + (lo < p.n ? p.off[lo] : p.per) - v;
    }
    else if (kind == 1) {
      // DJNZ $
      const uint32_t times = (cycles + 12) / 13;
      if (times >= b) break;
      k = 13 * times;
      b -= times;
      rc += times;
    }
    else {
      // The wait loop (nextWaitRun), when nextWaitLoop finds the same loop at pc
      const uint32_t at = 1 << st.pos;
      if (!(seen & at)) {
        const uint32_t pc = st.pos == 0 ? w->s : st.pos == 1 ? w->s1 : w->s2;
        uint32_t m2, s2;
        if (!zxNextStepBytes.b[readByte(pc)] || nextWaitLoop(pc, m2, s2) != w->per || m2 != w->m || s2 != w->s) break;
        seen |= at;
      }
#ifdef ZX_NEXT_WAIT_CHECK
      _waitBefore = _Z80;
#endif
      const uint8_t rNow = (r0 & 0x80) | ((r0 + rc) & 0x7f);
      if (!(k = zxNextWaitStep(*w, st, w->m, cycles))) break;
      rPrev = rNow;
      rc += st.count;
      kc = cycles;
#ifdef ZX_NEXT_WAIT_CHECK
      nextWaitStore(*w, st, rPrev, k, kc);
      nextWaitCheck(cycles, k);
#endif
    }
    any = true;
    ZX_NEXT_WHY(ZX_NEXT_WHY_STR0 + kind);
    // The end of the step (z80StepNextBody)
    cc += k;
    ticks += k * q;
    const uint32_t dt = ticks >> 7;
    ticks &= 127;
    A += dt;
    ++nT;
    if (A >= aDue || nT == _lane.left) {
      if (A >= aR || nT == _lane.left) {
        // The raster or the last step: the ones before counted, this one as nextStepEnd does
        count(A - dt, cc - k, nT - 1);
        commit();
        _clock16 += k * q;
        ccT = cc;
        _lane.ticks = ticks;
        _lane.bzPend += dt;
        aS = aT = A;
        nT = 0;
        if (!nextStepEnd(dt)) {
          // (the next nextSteps may go on with the same kind of steps: nextStretch tests them)
          _waitPc = 0;
          _stretch = kind == 2 ? 2 : 1;
          return true;
        }
        aR = dueR();
      }
      else {
        // A sample or an AY flush: the sound up to here (this step too), then as each step would
        sound(A);
        if (_ta32 >= u32pas) nextSamples();
      }
      aSd = dueS();
      aDue = aR < aSd ? aR : aSd;
    }
  }
  if (any) {
    count(A, cc, nT);
    commit();
    _lane.ticks = ticks;
    _lane.cycle16 = q;
    _lane.speedTicks = 0;
    _lane.bzRun = 0;
    _waitPc = 0;
  }
  return false;
}

// The DJNZ $ steps of nextStretch (kind 1) on their own, so that they can be in RAM on the board
// without the other two kinds (Martianoids runs them at 28 MHz)
bool ZX_NEXT_RUN_B(ZxSpectrum::nextStretchDjnz)(const uint32_t q) {
  return nextStretchRun<1>(q, nullptr);
}

// One step at a time from step() (ZX_NEXT_OLD_STEP, or as a switch for tests)
void ZxSpectrum::nextFastSteps(bool on, uint32_t most) {
  nextBeeperFlush();
  _fastSteps = on;
  _fastStepsMax = most < 1 ? 1 : most > 255 ? 255 : most;
}

// A MOVE of the copper
void ZX_NEXT_RUN_B(ZxSpectrum::copperWrite)(void* context, uint32_t reg, uint8_t value) {
  ZxSpectrum* z = (ZxSpectrum*)context;
  z->nextWrite(reg, value, 0);
}

// The raster: lines, the interrupts, the line handler, the copper
void ZX_NEXT_RUN_A(ZxSpectrum::stepScanlineNext)(uint32_t c) {
  const uint32_t before = _slc;
  _slc += c;
  // The line interrupt comes in the line before its line, when the ULA is at pixel 255 of it,
  // 128 T-states after the start of the line
  {
    const uint32_t target = _lineInt == 0 ? _frameLines - 1 : _lineInt - 1;
    if (_cvc == target && before < 128 && _slc >= 128) {
      _intStatus |= 2;
      if (_lineIntOn) {
        z80_int(&_Z80, true);
        _lane.intHold = 32;
      }
    }
  }
  if (_copper.on()) _copper.run(_cvc, _slc < _lineT ? _slc : _lineT, _lineT == 224 ? 116 : 124, _lineT * 2 - 1, copperWrite, this);
  while (_slc >= _lineT) {
    _slc -= _lineT;
    if (++_sl >= _frameLines) {
      _sl = 0;
      _intStatus |= 1;
      if (!_ulaIntOff && _intSource == SyncToCpu) nextFrameInt();
      _next.frame();
      // The pace routine of converted games: looked for a few times a second
      if (_waitSkip && !_pace.head && ++_pace.search >= 16) {
        _pace.search = 0;
        nextPaceFind();
      }
    }
    _cvc = _sl + _rasterOffset;
    if (_cvc >= _frameLines) _cvc -= _frameLines;
    if (_cvc == 0) _copper.frameStart();
    // The copper of the part of the new line that has gone
    if (_copper.on()) _copper.run(_cvc, _slc < _lineT ? _slc : _lineT, _lineT == 224 ? 116 : 124, _lineT * 2 - 1, copperWrite, this);
    {
      const uint32_t target = _lineInt == 0 ? _frameLines - 1 : _lineInt - 1;
      if (_cvc == target && _slc >= 128) {
        _intStatus |= 2;
        if (_lineIntOn) {
          z80_int(&_Z80, true);
          _lane.intHold = 32;
        }
      }
    }
    uint32_t y = _cvc + 32;
    if (y >= _frameLines) y -= _frameLines;
    if (y < ZX_NEXT_LINES) {
      _next.border(y, _borderColour);
      if (_lineHandler) _lineHandler(_lineContext, y);
    }
  }
  nextSlcLim();
}

// The interrupt of the ULA, at the start of the frame: _slc T-states of the frame have gone (the end
// of the instruction that was running). The pulse is 32 T-states long, 36 on the 128K at 3.5 MHz.
inline __attribute__((always_inline)) void ZxSpectrum::nextFrameInt() {
  const uint32_t length = _lineT == 228 && _speed == 0 ? 36 : 32;
  if (_slc < length) {
    z80_int(&_Z80, true);
    _lane.intHold = length - _slc;
  }
  _fcf = _fc;
  _fc = 0;
}

// Clocks of 28 MHz since the reset, in the middle of an instruction too
uint64_t ZX_NEXT_RUN_A(ZxSpectrum::nextClock)() {
  const uint32_t c = _Z80.cycles > _lane.speedMark ? _Z80.cycles - _lane.speedMark : 0;
  return (_clock16 + _lane.speedTicks + c * _lane.cycle16) >> 4;
}

// The CTC counts to now; a channel with its interrupt on interrupts as the ULA does
void ZX_NEXT_RUN_B(ZxSpectrum::nextCtcRun)() {
  if (_ctc.run(nextClock())) {
    z80_int(&_Z80, true);
    _lane.intHold = 32;
  }
}

// The active line now, in the middle of an instruction too
uint32_t ZX_NEXT_RUN_A(ZxSpectrum::nextRasterLine)() {
  const uint32_t part = (_lane.ticks + _lane.speedTicks + (_Z80.cycles - _lane.speedMark) * _lane.cycle16) >> 7;
  uint32_t t = _slc + _stepT + part;
  uint32_t sl = _sl;
  while (t >= _lineT) { t -= _lineT; if (++sl >= _frameLines) sl = 0; }
  uint32_t v = sl + _rasterOffset;
  if (v >= _frameLines) v -= _frameLines;
  return v;
}

zuint8 ZX_NEXT_RUN_B(ZxSpectrum::z80nIllegal)(Z80* cpu, zuint8 opcode) {
  ZxSpectrum* z = (ZxSpectrum*)cpu->context;
  return zxNextZ80n(cpu, opcode, [z](uint8_t reg, uint8_t v, uint32_t tstates) {
    if (z->_log) z->_log(ZX_NEXT_LOG_TRACE_NEXTREG, reg, v);
    z->nextWrite(reg, v, tstates);
  });
}

// The registers that ZxSpectrumNextReg has
static inline bool zxNextRegOfNextReg(uint32_t reg) {
  switch (reg) {
    case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: case 0x17: case 0x18: case 0x1A: case 0x1C:
    case 0x26: case 0x27: case 0x32: case 0x33: case 0x40: case 0x41: case 0x42: case 0x43: case 0x44:
    case 0x4A: case 0x68: case 0x6A: case 0x70: case 0x71:
      return true;
    default:
      return false;
  }
}

// The registers that are kept and read back, but do nothing here on purpose (README-core.txt)
static inline bool zxNextRegKept(uint32_t reg) {
  switch (reg) {
    case 0x05: case 0x06: case 0x0A: case 0x0B: case 0x7F:
    case 0x28: case 0x29: case 0x2A: case 0x2B: case 0x2C: case 0x2D: case 0x2E:
    case 0x80: case 0x81: case 0x83: case 0x84: case 0x85: case 0x86: case 0x87: case 0x88: case 0x89: case 0x8A:
    case 0x8F: case 0x90: case 0x91: case 0x92: case 0x93: case 0x98: case 0x99: case 0x9A: case 0x9B:
    case 0xA0: case 0xA2: case 0xA8: case 0xA9:
    case 0xB8: case 0xB9: case 0xBA: case 0xBB:
    case 0xC2: case 0xC3: case 0xC6: case 0xC7:
    case 0xCB: case 0xCC: case 0xCD: case 0xCE: case 0xCF: case 0xD8: case 0xD9:
      return true;
    default:
      return false;
  }
}

// A write to a Next register: from port 0x253B (tstates 12, the OUT) or from NEXTREG
void ZX_NEXT_RUN_B(ZxSpectrum::nextWrite)(uint32_t reg, uint8_t value, uint32_t tstates) {
  if (_log) _log(ZX_NEXT_LOG_TRACE_REG, reg, value);
  switch (reg) {
    case 0x50: case 0x51: case 0x52: case 0x53: case 0x54: case 0x55: case 0x56: case 0x57:
      _mmu.writeReg(reg & 7, value);
      tapeTrapUpdate();
      return;
    case ZX_SPECTRUM_NEXT_REG_SPEED:
      nextSpeed(value & 3, tstates);
      return;
    case ZX_SPECTRUM_NEXT_REG_PORT_ENABLE:
      _portEnable = value;
      return;
    case ZX_SPECTRUM_NEXT_REG_PERIPHERAL3:
      // Bit 7 unlocks port 0x7FFD
      if ((value & 0x80) && has7ffd()) _portMem &= ~0x20;
      _nextReg08 = value & 0x7f;
      return;
    case ZX_SPECTRUM_NEXT_REG_DISPLAY1:
      writeDisplay1(value);
      return;
    case 0x02:
      // Reset. Bit 1 a hard reset, bit 0 a soft reset: on a Next the soft reset starts NextZXOS
      // again and the hard one reboots the machine; there is neither here, so both give the plain
      // 128K start, as "Reset 128K" of the menu (nextResetAsked). The NMIs of bits 2 and 3 and the
      // reset of the expansion bus (bit 7) are not here: logged.
      if (value & 0x03) _nextResetAsked = (value & 0x02) ? 2 : 1;
      if (value & 0x9C) nextLog(ZX_NEXT_LOG_REG_WRITE, reg, value);
      return;
    case 0x03:
      if (value & 0x80) {
        if (!(_nr03 & 0x08)) nextTiming((value >> 4) & 7);
      }
      if (value & 0x08) _nr03 ^= 0x08;
      if (value & 0x07) nextLog(ZX_NEXT_LOG_REG_WRITE | ZX_NEXT_LOG_IGNORED, reg, value); // machine type: config mode only
      return;
    case 0x09:
      _nr[reg] = value & 0xF7;
      _next.sprites.writeTie(value & 0x10);
      if (value & 0xEF) nextLog(ZX_NEXT_LOG_REG_WRITE | ZX_NEXT_LOG_IGNORED, reg, value);
      return;
    case 0x22:
      _lineIntOn = value & 0x02;
      _ulaIntOff = value & 0x04;
      _lineInt = (_lineInt & 0xff) | ((value & 1) << 8);
      nextSlcLim();
      return;
    case 0x23:
      _lineInt = (_lineInt & 0x100) | value;
      nextSlcLim();
      return;
    case 0xC0:
      // Bit 0, the interrupt vectors of the hardware IM2 mode, is not here
      _nr[reg] = value & 0xE9;
      if (value & 0x01) nextLog(ZX_NEXT_LOG_REG_WRITE, reg, value);
      else if (value & 0x08) nextLog(ZX_NEXT_LOG_REG_WRITE | ZX_NEXT_LOG_IGNORED, reg, value);
      return;
    case 0xC4:
      // Aliases of register 0x22 bits 2 and 1, and the expansion bus
      _ulaIntOff = !(value & 0x01);
      _lineIntOn = value & 0x02;
      _nr[reg] = value & 0x80;
      return;
    case 0xC8:
      _intStatus &= ~(value & 3);
      return;
    case 0xC5:
      nextCtcRun();
      _ctc.writeIntEnable(value);
      return;
    case 0xC9:
      nextCtcRun();
      _ctc.clearStatus(value);
      return;
    case 0xCA:
      return;
    case 0x60: case 0x61: case 0x62: case 0x63:
      _copper.writeReg(reg, value);
      nextSlcLim();
      return;
    case 0x64:
      _nr[reg] = value;
      nextLog(ZX_NEXT_LOG_REG_WRITE | ZX_NEXT_LOG_IGNORED, reg, value);
      return;
    case 0x8C:
      _nr8c = value;
      nextPaged();
      tapeTrapUpdate();
      return;
    case 0x8E: {
      // The 128K paging in one register, as if by the ports
      uint32_t dffd = _mmu.portDffd();
      uint32_t p1ffd = _mmu.port1ffd();
      if (value & 0x08) {
        _portMem = (_portMem & ~0x07) | ((value >> 4) & 7);
        dffd = (dffd & ~1) | (value >> 7);
      }
      if (value & 0x04) p1ffd = 0x01 | ((value & 3) << 1);
      else {
        p1ffd = (value & 2) << 1;
        _portMem = (_portMem & ~0x10) | ((value & 1) << 4);
      }
      _mmu.writeDffd(dffd, _portMem);
      _mmu.write1ffd(p1ffd, _portMem);
      nextPaged();
      tapeTrapUpdate();
      return;
    }
    default:
      break;
  }
  if (reg == 0x0A) {
    // The divMMC automap (bit 4) switches the catch of RST 8 (esxDOS) on and off
    _nr[reg] = value;
    tapeTrapUpdate();
    nextLog(ZX_NEXT_LOG_REG_WRITE | ZX_NEXT_LOG_IGNORED, reg, value);
    return;
  }
  if (zxNextRegKept(reg)) {
    _nr[reg] = value;
    nextLog(ZX_NEXT_LOG_REG_WRITE | ZX_NEXT_LOG_IGNORED, reg, value);
    return;
  }
  if (_next.writeReg(reg, value)) return;
  if (zxNextRegOfNextReg(reg)) {
    _nextReg.writeNextRegAt(reg, value);
    // The bank that port 0x123B maps in
    if ((reg & 0xfe) == ZX_SPECTRUM_NEXT_REG_L2_BANK) {
      _mmu.layer2Bank(_nextReg.layer2Bank(_mmu.layer2Shadow()));
      tapeTrapUpdate();
    }
    return;
  }
  nextLog(ZX_NEXT_LOG_REG_WRITE, reg, value);
}

// A read of a Next register, -1 for the ones that ZxSpectrumNextReg reads
int32_t ZX_NEXT_RUN_C(ZxSpectrum::nextRead)(uint32_t reg) {
  switch (reg) {
    case 0x02: return _nextLastReset;        // the last reset: bit 0 soft, bit 1 hard
    case 0x03: return (_nr03 & 0x78) | 0x03; // machine type: +3, as the Next under NextZXOS
    case 0x1E: return (nextRasterLine() >> 8) & 1;
    case 0x1F: return nextRasterLine() & 0xff;
    case 0x09: return _nr[reg] & 0xF7;
    case 0x0F: return _nr[reg];
    case 0x15: return _nextReg.readNextRegAt(0x15) | _next.sprites.control();
    case 0x1C: return _nextReg.readNextRegAt(0x1C) | _next.clipIndexBits();
    case 0x22: return (_lane.intHold && !_ulaIntOff ? 0x80 : 0) | (_ulaIntOff ? 0x04 : 0) | (_lineIntOn ? 0x02 : 0) | (_lineInt >> 8);
    case 0x23: return _lineInt & 0xff;
    case 0xC0: return (_nr[reg] & 0xE9) | ((_Z80.im & 3) << 1);
    case 0xC4: return _nr[reg] | (_lineIntOn ? 0x02 : 0) | (_ulaIntOff ? 0 : 0x01);
    case 0xC8: return _intStatus;
    case 0xC5: return _ctc.intEnable();
    case 0xC9: nextCtcRun(); return _ctc.status();
    case 0xCA: return 0;
    case 0x60: case 0x61: case 0x62: case 0x63: return _copper.readReg(reg);
    case 0x64: return _nr[reg];
    case 0x68: return (_nextReg.readNextRegAt(0x68) & 0x0C) | _next.nr68();
    case 0x8C: return _nr8c;
    case 0x8E:
      return ((_mmu.portDffd() & 1) << 7) | ((_portMem & 7) << 4) | 0x08 | ((_mmu.port1ffd() & 1) << 2) |
        ((_mmu.port1ffd() & 1) ? (_mmu.port1ffd() >> 1) & 3 : (((_mmu.port1ffd() >> 2) & 1) << 1) | ((_portMem >> 4) & 1));
    default: break;
  }
  if (zxNextRegKept(reg)) return _nr[reg];
  const int32_t r = _next.readReg(reg);
  if (r >= 0) return r;
  if (reg == ZX_SPECTRUM_NEXT_REG_PORT_ENABLE || reg == ZX_SPECTRUM_NEXT_REG_SPEED || reg == ZX_SPECTRUM_NEXT_REG_PERIPHERAL3 ||
      reg == ZX_SPECTRUM_NEXT_REG_DISPLAY1 || reg == 0x00 || reg == 0x01 || reg == 0x0E || zxNextRegOfNextReg(reg)) return -1;
  nextLog(ZX_NEXT_LOG_REG_READ, reg, 0);
  return -1;
}

// True when the Next has a device at the port (ports.txt of the Next; reset settings). A port
// that has none does nothing on the Next too: its reads give 0xFF from the empty bus.
static bool zxNextPortThere(uint16_t address, bool write, uint8_t nr08) {
  switch (address & 0xff) {
    case 0x3B: case 0xFE: case 0xFF: case 0xFD: case 0xF7: case 0xE3: case 0xE7: case 0xEB:
    case 0x57: case 0x5B: case 0x6B: case 0x0B: case 0x3F: case 0xBF: case 0xDF:
      return true;
    case 0x1F:  // Kempston 1 (read), DAC A when the DACs are on (register 0x08 bit 3)
      return !write || (nr08 & 0x08);
    case 0x37:  // Kempston 2
      return !write;
    case 0x0F: case 0x4F: case 0x5F: case 0xF1: case 0xF3: case 0xF9: case 0xFB: case 0xB3:
      return nr08 & 0x08;
    default:
      return false;
  }
}

// An odd port that the Pico 1 tier does not have
bool ZX_NEXT_RUN_A(ZxSpectrum::nextPortWrite)(uint16_t address, uint8_t value) {
  const uint32_t lo = address & 0xff;
  if (address == 0x303B) { _next.sprites.writePort303b(value); return true; }
  if (lo == 0x57) { _next.sprites.writePort57(value); return true; }
  if (lo == 0x5B) { _next.sprites.writePort5b(value); return true; }
  if (lo == 0x6B) { _dma.write(value, false); return true; }
  if (lo == 0x0B) { _dma.write(value, true); return true; }
  if ((address & 0xF003) == 0xD001 && has7ffd()) {
    // Port 0xDFFD: bits 0-3 are bits 3-6 of the bank at 0xC000
    if (!(_portMem & 0x20)) {
      _mmu.writeDffd(value, _portMem);
      tapeTrapUpdate();
    }
    return true;
  }
  if ((address & 0xF8FF) == 0x183B) {
    nextCtcRun();
    _ctc.write((address >> 8) & 7, value);
    return true;
  }
  if (lo == 0xE3 || lo == 0xE7 || lo == 0xEB) {
    // divMMC and its SD card: the games turn the automap off and do not use them
    nextLog(ZX_NEXT_LOG_PORT_WRITE | ZX_NEXT_LOG_IGNORED, address, value);
    return true;
  }
  nextLog(ZX_NEXT_LOG_PORT_WRITE | (zxNextPortThere(address, true, _nextReg08) ? 0 : ZX_NEXT_LOG_IGNORED), address, value);
  return false;
}

int32_t ZX_NEXT_RUN_A(ZxSpectrum::nextPortRead)(uint16_t address) {
  const uint32_t lo = address & 0xff;
  if (address == 0x303B) return _next.sprites.readPort303b();
  if (lo == 0x6B || lo == 0x0B) return _dma.read();
  if ((address & 0xF8FF) == 0x183B) {
    nextCtcRun();
    return _ctc.read((address >> 8) & 7);
  }
  if (lo == 0xE3) { nextLog(ZX_NEXT_LOG_PORT_READ | ZX_NEXT_LOG_IGNORED, address, 0); return 0; }
  nextLog(ZX_NEXT_LOG_PORT_READ | (zxNextPortThere(address, false, _nextReg08) ? 0 : ZX_NEXT_LOG_IGNORED), address, 0);
  return -1;
}

#endif

#if ZX_SPECTRUM_NEXT
// For the DMA
uint8_t ZxSpectrum::dmaRead(uint16_t address, bool io) {
  return io ? readIO(address) : readByte(address);
}
void ZxSpectrum::dmaWrite(uint16_t address, uint8_t value, bool io) {
  if (io) writeIO(address, value);
  else writeByte(address, value);
}
// A block from memory to memory: the same bytes in the same order as dmaRead and dmaWrite. The
// MMU does not change in a block: in parts that stay in one slot for the source and one for the
// destination, by pointers; in RAM on the board
void ZX_NEXT_RUN_B(ZxSpectrum::dmaCopy)(uint16_t src, uint16_t dst, uint32_t n, int32_t dSrc, int32_t dDst) {
  uint32_t s = src, d = dst;
  while (n) {
    uint32_t k = n;
    if (dSrc > 0 && k > 0x2000 - (s & 0x1FFF)) k = 0x2000 - (s & 0x1FFF);
    if (dSrc < 0 && k > (s & 0x1FFF) + 1) k = (s & 0x1FFF) + 1;
    if (dDst > 0 && k > 0x2000 - (d & 0x1FFF)) k = 0x2000 - (d & 0x1FFF);
    if (dDst < 0 && k > (d & 0x1FFF) + 1) k = (d & 0x1FFF) + 1;
    uint8_t* const w = _mmu.writeaddr(d);
    if (w) {
      const uint8_t* ps = _mmu.memaddr(s);
      uint8_t* pd = w + d;
      if (dSrc == 1 && dDst == 1) {
        for (uint32_t i = 0; i < k; ++i) *pd++ = *ps++;   // (the usual case: no increments to read)
      }
      else {
        for (uint32_t i = 0; i < k; ++i) {
          *pd = *ps;
          ps += dSrc;
          pd += dDst;
        }
      }
    }
    s = (s + dSrc * (int32_t)k) & 0xFFFF;
    d = (d + dDst * (int32_t)k) & 0xFFFF;
    n -= k;
  }
}

// The Z80 waits for cycles cycles of its clock
void ZxSpectrum::dmaStall(uint32_t cycles) {
  _Z80.cycles += cycles;
}
#endif
