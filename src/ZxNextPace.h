// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

#include <stdint.h>

// The pace routine of the converted games (Jam tier only): a loop that reads the active line
// (registers 0x1E and 0x1F) until enough lines have gone by, with a counter that stops it after a
// time. Each time round it adds the lines gone by since the last time to a total and goes out
// when the total is the lines to wait. Within a frame (no interrupt, so the frame count it also
// reads does not change) and while the line does not go down, every time round takes the same
// instructions and the same time; only the total, the line it saw, the counter and two words on
// the stack change, as the line read at three known times gives them. So those times round are
// not run: their end state is worked out (nextPaceModel), up to the next interrupt or the time
// round where the loop goes out (see ZxSpectrum::nextPace* in ZxSpectrumNext.cpp).
//
// The loop is found by its bytes (any addresses in its operands). A skip needs that it has
// been seen once round with all registers the same at both ends (then the time round, its time
// and the place of each instruction in it are known), and the state at its head is checked
// against what the model gives for no change. The steps of the machine stay as they were (each
// run of a skip ends where the Z80 would have ended it), so the time, the raster, the sound and
// the copper are as without the skip. Only the Z80 state and the words the loop writes are not
// there in the middle of a skip; they are put at its end.
struct ZxNextPace {
  static const uint32_t MAX = 96;   // instructions in one time round
  uint16_t head;          // The first instruction of the loop, 0: not found
  const uint8_t* where;   // Its byte in memory when found (another mapping: not the loop)
  uint16_t counter;       // The addresses of its variables: the counter, the line and frame
  uint16_t lineVar, frameVar, frameSrc;   // count it saw, and the frame count it reads
  uint8_t search;         // Frames to the next search
  // One time round as seen: the address of each instruction and its cycles from the head
  bool rec;               // Being seen now
  bool have;              // pc and off are good
  uint8_t n;
  bool valid;             // The time round seen was one of the same
  uint16_t oH, oL, oA;    // Cycles from the head to the three reads of the line (0: not found)
  uint8_t rinc;           // R goes on by this (bits 0-6) each time round
  uint32_t per;           // Cycles of one time round
  uint32_t recBase, recLast;
  uint16_t pc[MAX];
  uint16_t off[MAX];
  // The registers at the head the last time, with its time (cycles of the Z80, see _lane.cycleCount)
  struct Regs {
    uint16_t af, bc, de, hl, af_, bc_, de_, hl_, ix, iy, sp, memptr;
    uint8_t i, im, iff1, iff2, q;
    bool operator==(const Regs& o) const {
      return af == o.af && bc == o.bc && de == o.de && hl == o.hl && af_ == o.af_ && bc_ == o.bc_ && de_ == o.de_ && hl_ == o.hl_ &&
        ix == o.ix && iy == o.iy && sp == o.sp && memptr == o.memptr && i == o.i && im == o.im && iff1 == o.iff1 && iff2 == o.iff2 && q == o.q;
    }
  };
  Regs last;
  uint8_t lastR;
  uint16_t lastCounter;
  uint32_t lastClock;
  bool lastOk;
  // Armed: the head was reached at armClock after a time round that was one of the same
  bool armed;
  Regs arm;
  uint8_t armR;
  uint16_t armCounter;
  uint16_t armLine;       // The line it saw (its variable)
  uint32_t armClock;
  // The state at the end of the times round of the model (nextPaceModel)
  uint32_t mAcc, mAccPrev, mLine, mCounter, mDelta;
  // The skip: times round from vBase (a head) to vEnd (a head) not run
  bool on;
  uint32_t vBase, vEnd;
  uint32_t cycle16;       // The speed when it started
  // For each 16 cycles of the times round, the first instruction that starts in them or after
  // (nextPaceRun looks on from there; the times round has at most MAX instructions of at most
  // 23 cycles)
  uint8_t first16[(MAX * 23 + 15) / 16 + 1];
  uint32_t skipped;       // Cycles not run (for a test)
  uint32_t skips;         // Skips started (for a test)
  uint32_t aborts;        // Skips ended at the next head as something not expected came
  bool stop;              // The switch went off in the middle of a skip (nextWaitSkip)
  // Only to test: check runs the loop and compares the state at the end of each skip it
  // would have made with the model (predict: one is being compared)
  bool check, predict;
  uint32_t checkOk, checkBad;
  // Why no skip (for a test): 0 an interrupt or the copper, 1 no reads seen, 2-3 not in the
  // time round, 4 the state at the head not that of no change, 5 no time round to skip; heads
  // the same as the time before (6) and not (7)
  uint32_t why[8];
};
