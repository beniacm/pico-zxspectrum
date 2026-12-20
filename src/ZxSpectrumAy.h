// SPDX-License-Identifier: MIT
// Copyright (c) 2026 fruit-bat
#pragma once

#include <string.h>
#if ZX_SPECTRUM_NEXT
#include <stddef.h>
#endif
#include <stdlib.h>
#include <pico/printf.h>

// A 440Hz 2034 ? (or is this 220Hz)
// (1/(2*2034*440)) This is the duration of a tick on the ay in seconds
// (1000000/(2*2034*440)) This is the duration of a tick on the ay in micro seconds

// ((32*1000000)/(2*2034*440)) = 17.8778939841

// ((2*2034*440*(1<<12))/(32*1000000))
// Make this divisible by 2
#define STEP 230
#define MUL32 __mul_instruction

static const uint8_t Envelopes[16][32] =
{
  { 15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 },
  { 15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 },
  { 15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 },
  { 15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 },
  { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 },
  { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 },
  { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 },
  { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 },
  { 15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0,15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0 },
  { 15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 },
  { 15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15 },
  { 15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15 },
  { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15 },
  { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15 },
  { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0 },
  { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 }
};

// See https://github.com/retrofw/speccy/blob/master/devices/sound/ay.cpp
#ifdef AY8912_ALT_VOL_MAP
// This volume map looks nore correct
const uint16_t SNDR_VOL_AY_S[32] =
{ 0x0000, 0x0000, 0x00F8, 0x01C2, 0x029E, 0x033A, 0x03F2, 0x04D7, 0x0610, 0x077F, 0x090A, 0x0A42, 0x0C3B, 0x0EC2, 0x1137, 0x13A7,
   0x1750, 0x1BF9, 0x20DF, 0x2596, 0x2C9D, 0x3579, 0x3E55, 0x4768, 0x54FF, 0x6624, 0x773B, 0x883F, 0xA1DA, 0xC0FC, 0xE094, 0xFFFF  };
#else
// This volume map sounds more correct (to fruit-bat at least)
const uint16_t SNDR_VOL_AY_S[32] =
{ 0x0000,0x0000,0x0340,0x0340,0x04C0,0x04C0,0x06F2,0x06F2,0x0A44,0x0A44,0x0F13,0x0F13,0x1510,0x1510,0x227E,0x227E,
	0x289F,0x289F,0x414E,0x414E,0x5B21,0x5B21,0x7258,0x7258,0x905E,0x905E,0xB550,0xB550,0xD7A0,0xD7A0,0xFFFF,0xFFFF };
#endif

static uint8_t Volumes[16];
  
class ZxSpectrumAy {

  uint8_t _l;

  uint32_t _cntA;
  uint32_t _cntB;
  uint32_t _cntC;
  uint32_t _cntE;
  uint32_t _cntN;
  int32_t _tb;
  int32_t _tbN;
  uint32_t _indE;
  uint32_t _indN;
  uint32_t _pmA;
  uint32_t _pmB;
  uint32_t _pmC;
  uint32_t _pmE;
  uint32_t _pmN;
  uint32_t _volA;
  uint32_t _volB;
  uint32_t _volC;
  uint8_t *_env;
  uint8_t _envA;
  uint8_t _envB;
  uint8_t _envC;
  int32_t _ns;
#if ZX_SPECTRUM_NEXT
  // The Next tier steps the AY later (stepLater): the time not yet stepped, as step has it
  // (sum of s, sum of s >> 1, and if there was a step at all, as a step of 0 can still move
  // the counters after a write), stepped at once when something looks at the AY (flush)
  uint32_t _laterS, _laterE, _later;
#endif

  union  {
    uint8_t r8[16];
    uint16_t r16[8];
  } _reg;
  uint8_t _envs[16][32];

  inline uint32_t mixer() { return _reg.r8[7]; }
  inline uint32_t oneIfZero(uint32_t v) { return v ? v : 1; }
  inline uint32_t periodA() { return oneIfZero(_reg.r16[0] & 0x0fffUL) << 15UL; }
  inline uint32_t periodB() { return oneIfZero(_reg.r16[1] & 0x0fffUL) << 15UL; }
  inline uint32_t periodC() { return oneIfZero(_reg.r16[2] & 0x0fffUL) << 15UL; }
  inline uint32_t periodE() { return oneIfZero((((uint32_t)_reg.r8[11]) + (((uint32_t)_reg.r8[12]) << 8)) << 1) << 14UL; };
  inline uint32_t periodN() { return oneIfZero(_reg.r8[6] & 0x1fUL) << 16UL; }
  inline uint32_t volA() { return Volumes[_reg.r8[8] & 0xf]; }
  inline uint32_t volB() { return Volumes[_reg.r8[9] & 0xf]; }
  inline uint32_t volC() { return Volumes[_reg.r8[10] & 0xf]; }
  inline uint8_t shape() { return _reg.r8[13]; }

public:
#if ZX_SPECTRUM_NEXT
  // _laterS, _laterE and _later, one after the other (for the run loop in assembly)
  uint32_t* laterWords() { static_assert(offsetof(ZxSpectrumAy, _laterE) == offsetof(ZxSpectrumAy, _laterS) + 4 &&
    offsetof(ZxSpectrumAy, _later) == offsetof(ZxSpectrumAy, _laterS) + 8, "laterWords"); return &_laterS; }
#endif
  ZxSpectrumAy() {
    for (uint32_t j = 0; j < 16; ++ j) {
      uint32_t v = (((uint32_t)SNDR_VOL_AY_S[j << 1]) + 128) >> 8;
      Volumes[j] = v > 0xff ? 0xff : v;
    }
    for (uint32_t i = 0; i < 16; ++ i) {
      for (uint32_t j = 0; j < 32; ++ j) {
        _envs[i][j] = Volumes[Envelopes[i][j]];
      }
    }
    reset();
  }
  
#if ZX_SPECTRUM_NEXT
  // As many calls of step, at once: the counters each go round as many times in all (the
  // envelope, with its own s >> 1 of each step, the same), the times round counted, the tone
  // flips by its odd or even count, the envelope moves on that many and is held or wraps once as
  // it would in each step, the noise takes that many steps
  inline void stepLater(uint32_t u32s) {
    const uint32_t s = MUL32(u32s, STEP);
    _laterS += s;
    _laterE += s >> 1;
    _later = 1;
    if (_laterS >= 0x40000000u) flush();
  }

  void __not_in_flash_func(flush)() {
    if (!_later) return;
    const uint32_t s = _laterS, e = _laterE;
    _laterS = _laterE = _later = 0;
    _cntA += s;
    _cntB += s;
    _cntC += s;
    _cntE += e;
    _cntN += s;
    if (_cntA >= _pmA) { const uint32_t n = _cntA / _pmA; _cntA -= n * _pmA; _tb ^= n & 1; }
    if (_cntB >= _pmB) { const uint32_t n = _cntB / _pmB; _cntB -= n * _pmB; _tb ^= (n & 1) << 1; }
    if (_cntC >= _pmC) { const uint32_t n = _cntC / _pmC; _cntC -= n * _pmC; _tb ^= (n & 1) << 2; }
    if (_cntE >= _pmE) { const uint32_t n = _cntE / _pmE; _cntE -= n * _pmE; _indE += n; }
    if (_indE > 0x1f) {
      _indE = ((shape() & 9) == 8) ? (_indE & 0x1f) : 0x1f;
    }
    while(_cntN >= _pmN) {
      _cntN -= _pmN;
      _ns = (_ns >> 1) | ((((_ns >> 3) ^ _ns) & 1) << 16);
    }
    _tbN = -(_ns & 1);
  }
#endif

  void __not_in_flash_func(step)(uint32_t u32s) {
#if ZX_SPECTRUM_NEXT
    flush();
#endif
    const uint32_t s = MUL32(u32s, STEP);
    _cntA += s;
    _cntB += s;
    _cntC += s;
    _cntE += s >> 1;
    _cntN += s;
    while(_cntA >= _pmA) { _cntA -= _pmA; _tb ^= 1; }
    while(_cntB >= _pmB) { _cntB -= _pmB; _tb ^= 2; }
    while(_cntC >= _pmC) { _cntC -= _pmC; _tb ^= 4; }
    while(_cntE >= _pmE) { _cntE -= _pmE; ++_indE; }
    if (_indE > 0x1f) {
      _indE = ((shape() & 9) == 8) ? (_indE & 0x1f) : 0x1f;
    }
    while(_cntN >= _pmN) {
      _cntN -= _pmN;
      _ns = (_ns >> 1) | ((((_ns >> 3) ^ _ns) & 1) << 16);
    }
    _tbN = -(_ns & 1);
  }

  inline void reset() {
#if ZX_SPECTRUM_NEXT
    _laterS = _laterE = _later = 0;
#endif
    memset(_reg.r8, 0, sizeof(_reg.r8));
    _reg.r8[7] = 0xFD;
    _reg.r8[14] = 0xFF;

    _cntA = 0;
    _cntB = 0;
    _cntC = 0;
    _cntE = 0;
    _cntN = 0;
    _indE = 0;
    _indN = 0;
    _tb = 0;
    _tbN = 0;
    _volA = 0;
    _volB = 0;
    _volC = 0;
    _env = (uint8_t *)&_envs[0];
    _envA = 0;
    _envB = 0;
    _envC = 0;
    _ns = 0xffff;
    _pmA = periodA();
    _pmB = periodB();
    _pmC = periodC();
    _pmN = periodN();    
    _pmE = periodE();
  }

  inline void writeCtrl(uint8_t v) {
    _l = v & 0xf;
  }

  uint8_t readCtrl() {
    return _l;
  }
  
  uint8_t readData(uint8_t r) {
    return _reg.r8[r];
  }
  
  inline void writeData(uint8_t v) {
#if ZX_SPECTRUM_NEXT
    flush();
#endif
    _reg.r8[_l] = v;
    switch (_l) {
      case 0: case 1:
        _pmA = periodA();
        break;
      case 2: case 3:
        _pmB = periodB();
        break;
      case 4: case 5:
        _pmC = periodC();
        break;
      case 6:
        _pmN = periodN();
        break;
      case 8:
        _volA = volA();
        _envA = (v & 0x10);
        break;
      case 9:
        _volB = volB();
        _envB = (v & 0x10);
        break;
      case 10:
        _volC = volC();
        _envC = (v & 0x10);
        break;
      case 11: case 12:
        _pmE = periodE();
        break;
      case 13:
        _env = (uint8_t *)&_envs[v & 0xf];
        _indE = 0;
        break;
      default:
       break;
    }
  }

  inline uint8_t readData() {
    return _reg.r8[_l];
  }

  inline void vol(uint32_t& vA, uint32_t& vB, uint32_t& vC) {
#if ZX_SPECTRUM_NEXT
    // No channel with a volume or the envelope (a 48K game): all three are 0 whatever the
    // counters are, so they can wait (a write or a later sample steps them, the same)
    if (!(_volA | _volB | _volC | _envA | _envB | _envC)) { vA = vB = vC = 0; return; }
    flush();
#endif
    const uint32_t m = mixer();
    const uint32_t mtb = (_tb | m) & (_tbN | (m >> 3));   
    const uint32_t ae = _env[_indE];
    // See:
    // https://github.com/retrofw/speccy/blob/master/devices/sound/ay.cpp
    // for a possilbly nicer way to switch between the envelope and register volumes
    vA =  MUL32((mtb     ) & 1, _envA ? ae : _volA);
    vB =  MUL32((mtb >> 1) & 1, _envB ? ae : _volB);
    vC =  MUL32((mtb >> 2) & 1, _envC ? ae : _volC);
  }

  int32_t __not_in_flash_func(vol)() {
    uint32_t vA, vB, vC;
    vol(vA, vB, vC);
    return vA + vB + vC;
  }
};
