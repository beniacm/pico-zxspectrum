// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

// When a transfer to the PC (download, dump) ends early. No hardware in here: test/host/test_send.cpp

#include <stdint.h>

// The PC sends this byte (CAN) to stop a transfer
#define FJ_SEND_STOP_BYTE 0x18
// Nothing taken by the PC for so long with the port open: it has stopped reading
#define FJ_SEND_STUCK_MS 10000

enum FjSend {
  FJ_SEND_GO,    // There is room: send
  FJ_SEND_WAIT,  // No room just now
  FJ_SEND_GONE,  // The PC closed the port (or the cable is out)
  FJ_SEND_STOP,  // The PC asked to stop
  FJ_SEND_STUCK  // The PC does not read
};

#ifdef __cplusplus
class FjSendWatch {
  uint32_t _drops = 0;
  uint32_t _since = 0;
public:
  // drops: how often the port was closed so far. It catches a port closed and opened again
  // between two calls, whose new user must not get the rest of the old file
  void begin(uint32_t drops, uint32_t ms) { _drops = drops; _since = ms; }

  // next: the next byte from the PC, -1 if there is none
  FjSend check(uint32_t drops, bool connected, int next, uint32_t space, uint32_t ms) {
    if (!connected || drops != _drops) return FJ_SEND_GONE;
    if (next == FJ_SEND_STOP_BYTE) return FJ_SEND_STOP;
    if (space) { _since = ms; return FJ_SEND_GO; }
    return ms - _since >= FJ_SEND_STUCK_MS ? FJ_SEND_STUCK : FJ_SEND_WAIT;
  }
};
#endif
