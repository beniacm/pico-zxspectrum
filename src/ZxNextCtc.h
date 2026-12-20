// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// The CTC of the ZX Spectrum Next (Jam tier): ports 0x183B to 0x1F3B, registers 0xC5 and 0xC9.
//
// What the Next has, from ports.txt and nextreg.txt of the Next and the Zilog Z80 CTC data
// sheet: four channels (ports 0x183B to 0x1B3B; 0x1C3B to 0x1F3B write nothing and read 0),
// clocked at 28 MHz. A channel counts down from its time constant (0 means 256):
//   - as a timer, once every 16 or 256 clocks (control bit 5), or
//   - as a counter (control bit 6), once for each pulse of the channel before it (channel 0
//     counts the pulses of channel 3).
// When the count would become 0 the channel gives a pulse (ZC/TO), loads the time constant again
// and, if its interrupt is enabled (control bit 7 or register 0xC5), interrupts the Z80.
// A read of the port gives the count.
//
// The control word (bit 0 = 1): bit 7 interrupt, bit 6 counter, bit 5 prescaler 256, bit 4 rising
// edge, bit 3 timer waits for a trigger, bit 2 time constant follows, bit 1 reset. A write with
// bit 0 = 0 is the vector, which only the hardware IM2 mode uses (not here).
//
// How it differs from the Next:
//   - The time is counted when a port is read or written, or each step of the Z80 when an
//     interrupt is enabled, so the count is right to about one instruction.
//   - Channel 0 counting the pulses of channel 3 sees the pulses of the step before.
//   - A change of the edge (bit 4) starts a waiting timer but does not count as a pulse.
//   - The hardware IM2 mode (register 0xC0 bit 0) is not there: interrupts are the pulses of the
//     standard mode, with the vector from the bus.
#pragma once
#include <stdint.h>

class ZxNextCtc {
public:
  static const uint32_t CHANNELS = 4;

private:
  enum State : uint8_t { RESET, RESET_TC, TRIGGER, RUN, RUN_TC };
  struct Channel {
    uint8_t control;   // Bits 7 to 3 of the control word
    uint8_t tc;        // The time constant
    uint8_t count;     // The count, 0 means 256
    uint8_t p;         // The prescaler, counting clocks
    State state;
  };
  Channel _ch[CHANNELS];
  uint64_t _at;        // The time (clocks of 28 MHz) the channels have been counted to
  uint32_t _pulsesIn0; // Pulses of channel 3 for channel 0 in the next count
  uint8_t _status;     // Register 0xC9: a channel has given a pulse
  uint8_t _intEnabled; // Channels with the interrupt enabled
  bool _running;       // A channel is counting
  bool _intOn;         // _running and _intEnabled (for the test of each step)

  void update() {
    _running = false;
    _intEnabled = 0;
    for (uint32_t i = 0; i < CHANNELS; ++i) {
      const Channel& c = _ch[i];
      if (c.state == RUN || c.state == RUN_TC || c.state == TRIGGER) _running = true;
      if (c.control & 0x80) _intEnabled |= 1 << i;
    }
    _intOn = _running && _intEnabled;
  }

  // Counts ticks on a running channel: gives the number of pulses
  static uint32_t tick(Channel& c, uint32_t ticks) {
    if (!ticks) return 0;
    const uint32_t first = c.count ? c.count : 256;
    if (ticks < first) {
      c.count = (uint8_t)(c.count - ticks);
      return 0;
    }
    const uint32_t period = c.tc ? c.tc : 256;
    const uint32_t after = ticks - first;
    c.count = (uint8_t)(c.tc - after % period);
    return 1 + after / period;
  }

public:
  ZxNextCtc() { reset(0); }

  void reset(uint64_t now) {
    for (uint32_t i = 0; i < CHANNELS; ++i) _ch[i] = Channel{ 0, 0, 0, 0, RESET };
    _at = now;
    _pulsesIn0 = 0;
    _status = 0;
    update();
  }

  // True when the time must be counted at each step, for the interrupts
  inline bool intOn() const { return _intOn; }
  const bool* intOnFlag() const { return &_intOn; }
  inline bool running() const { return _running; }

  // Clocks of 28 MHz from the time counted to (the last run) until the first pulse of a channel
  // with its interrupt on can come: exact for a timer, 16 for a counter or a timer that waits for
  // a trigger (they follow the pulses of another channel). 0xFFFFFFFF when none can come.
  uint32_t nextInt() const {
    uint32_t best = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < CHANNELS; ++i) {
      const Channel& c = _ch[i];
      if (!(c.control & 0x80)) continue;
      if (c.state == TRIGGER || ((c.state == RUN || c.state == RUN_TC) && (c.control & 0x40))) {
        if (best > 16) best = 16;
        continue;
      }
      if (c.state != RUN && c.state != RUN_TC) continue;
      const uint32_t shift = (c.control & 0x20) ? 8 : 4;
      const uint32_t first = c.count ? c.count : 256;
      const uint32_t n = (first << shift) - (c.p & ((1u << shift) - 1));
      if (n < best) best = n;
    }
    return best;
  }

  // Counts the time to now. Gives the channels that have given a pulse with the interrupt on.
  uint32_t run(uint64_t now) {
    if (now <= _at) return 0;
    const uint64_t d = now - _at;
    _at = now;
    if (!_running) return 0;
    const uint32_t n = d > 0x40000000u ? 0x40000000u : (uint32_t)d;
    uint32_t pulses = _pulsesIn0, ints = 0;
    for (uint32_t i = 0; i < CHANNELS; ++i) {
      Channel& c = _ch[i];
      uint32_t out = 0;
      if (c.state == TRIGGER && pulses) c.state = RUN;
      if (c.state == RUN || c.state == RUN_TC) {
        uint32_t ticks;
        if (c.control & 0x40) ticks = pulses;
        else {
          const uint32_t shift = (c.control & 0x20) ? 8 : 4;
          const uint32_t mask = (1u << shift) - 1;
          ticks = ((c.p & mask) + n) >> shift;
          c.p = (uint8_t)(c.p + n);
        }
        out = tick(c, ticks);
        if (out) {
          _status |= 1 << i;
          if (c.control & 0x80) ints |= 1 << i;
        }
      }
      pulses = out;
    }
    _pulsesIn0 = pulses;
    return ints;
  }

  // A port write, after run(now)
  void write(uint32_t channel, uint8_t v) {
    if (channel >= CHANNELS) return;
    Channel& c = _ch[channel];
    if (c.state == RESET_TC || c.state == RUN_TC) {
      c.tc = v;
      if (c.state == RUN_TC) c.state = RUN;
      else {
        c.count = v;
        c.p = 0;
        // A timer that waits for a trigger waits, the others start
        c.state = (!(c.control & 0x40) && (c.control & 0x08)) ? TRIGGER : RUN;
      }
      update();
      return;
    }
    if (!(v & 1)) return;   // The vector
    const bool edgeChange = ((v ^ c.control) & 0x10) != 0;
    c.control = v & 0xF8;
    if (v & 0x02) {
      c.state = (v & 0x04) ? RESET_TC : RESET;
      c.count = c.tc;
      c.p = 0;
    }
    else if (v & 0x04) {
      if (c.state == RUN) c.state = RUN_TC;
      else c.state = RESET_TC;
    }
    else if (c.state == TRIGGER && edgeChange) c.state = RUN;
    update();
  }

  // A port read, after run(now)
  uint8_t read(uint32_t channel) const {
    if (channel >= CHANNELS) return 0;
    const Channel& c = _ch[channel];
    // Not counting: the count is the time constant
    return (c.state == RUN || c.state == RUN_TC) ? c.count : c.tc;
  }

  // Register 0xC5: the interrupt enables of the channels, bit 7 of their control words
  void writeIntEnable(uint8_t v) {
    for (uint32_t i = 0; i < CHANNELS; ++i) {
      if (v & (1 << i)) _ch[i].control |= 0x80;
      else _ch[i].control &= 0x7F;
    }
    update();
  }
  uint8_t intEnable() const { return _intEnabled; }

  // Register 0xC9
  uint8_t status() const { return _status; }
  void clearStatus(uint8_t v) { _status &= ~v; }
};
