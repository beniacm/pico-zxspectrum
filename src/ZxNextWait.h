// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once
// The wait loop of z80StepNext (see ZxSpectrum::nextWaitRun): LD A,(nn) / CP n, OR A or AND A /
// JR cc back. What its middle instruction sets in F, as the Z80 sets it, and whether its JR goes.
#include <stdint.h>

// op: 0xFE (CP n), 0xB7 (OR A) or 0xA7 (AND A); a: A; imm: the n of CP n. A does not change.
static inline uint8_t zxNextWaitFlags(uint32_t op, uint32_t a, uint32_t imm) {
  if (op == 0xFE) {
    const uint32_t t = (a - imm) & 0xff;
    return (uint8_t)((t & 0x80) | (t == 0 ? 0x40 : 0) | ((a ^ imm ^ t) & 0x10) | ((((a ^ imm) & (a ^ t)) >> 5) & 4) |
      (a < imm ? 1 : 0) | (imm & 0x28) | 2);
  }
  const uint32_t f = (a & 0xa8) | (a == 0 ? 0x40 : 0) | (__builtin_parity(a) ? 0 : 4);
  return (uint8_t)(op == 0xA7 ? f | 0x10 : f);
}

// jr: 0x20 (JR NZ), 0x28 (JR Z), 0x30 (JR NC) or 0x38 (JR C)
static inline bool zxNextWaitTaken(uint32_t jr, uint32_t f) {
  const bool set = (jr & 0x10) ? (f & 1) : (f & 0x40);
  return (jr & 0x08) ? set : !set;
}

// One wait loop as nextWaitRun finds it (ZxSpectrum::nextWaitPrep): what does not change while
// it goes round
struct ZxNextWaitLoop {
  uint32_t s, s1, s2;     // the addresses of its three instructions
  uint32_t m, per, t1;    // the byte it reads, the cycles round, of the middle instruction
  uint32_t op, jr, nn;
  uint8_t fm;             // F after the middle instruction (with A = m)
};

// The registers a run in a wait loop changes (ZxSpectrum::nextWaitGo), and where it is in the
// loop (pos: 0 at s, 1 at s1, 2 at s2), with the times R has gone on (count)
struct ZxNextWaitState {
  uint32_t pos, memptr, count;
  uint8_t a, f, q, d0;
};

// The run of cycles in the wait loop w from st, as ZxSpectrum::nextWaitRun: the cycles, 0 when
// it cannot (st is then as it was)
static inline uint32_t zxNextWaitStep(const ZxNextWaitLoop& w, ZxNextWaitState& st, uint32_t m, uint32_t cycles) {
  uint32_t pos = st.pos;
  if (pos == 1) { if (st.a != m) return 0; }
  else if (pos == 2) { if (!zxNextWaitTaken(w.jr, st.f)) return 0; }
  uint32_t k = 0, count = 0;
  // To the start (A is m from here on, the middle gives fm), the times round at once, the
  // instructions of the part round at the end (fewer than all three)
  if (pos == 1) { st.f = w.fm; st.q = w.fm; st.d0 = w.op; k = w.t1; count = 1; pos = 2; }
  if (pos == 2 && k < cycles) { st.memptr = w.s; st.q = 0; st.d0 = w.jr; k += 12; ++count; pos = 0; }
  if (pos == 0 && k < cycles) {
    const uint32_t j = (cycles - k) / w.per;
    if (j) { k += j * w.per; count += 3 * j; st.a = m; st.f = w.fm; st.q = 0; st.memptr = w.s; st.d0 = w.jr; }
    if (k < cycles) {
      st.a = m; st.memptr = (w.nn + 1) & 0xffff; st.q = 0; st.d0 = 0x3A; k += 13; ++count; pos = 1;
      if (k < cycles) {
        st.f = w.fm; st.q = w.fm; st.d0 = w.op; k += w.t1; ++count; pos = 2;
        if (k < cycles) { st.memptr = w.s; st.q = 0; st.d0 = w.jr; k += 12; ++count; pos = 0; }
      }
    }
  }
  st.pos = pos;
  st.count = count;
  return k;
}
