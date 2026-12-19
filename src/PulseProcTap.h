// SPDX-License-Identifier: MIT
// Copyright (c) 2026 fruit-bat
#pragma once

#include <pico/stdlib.h>
#include "PulseProc.h"
#include "PulseProcTone.h"
#include "PulseProcStdHeader.h"
#include "PulseProcStdByteStream.h"
#include "PulseProcStdByte.h"
#include "PulseProcPauseMillis.h"

class PulseProcTap : public PulseProc {
private:

  PulseProcStdHeader* _header;
  PulseProcStdByte* _byte;
  PulseProcStdByteStream* _data;
  PulseProcPauseMillis* _pause;
  uint32_t _pauseMillis;
  uint32_t _tsPerMs;
  uint32_t _blockPos; // Where the block that plays starts in the stream, at its length

public:

  PulseProcTap(
    PulseProcStdHeader* header,
    PulseProcStdByte* byte,
    PulseProcStdByteStream* data,
    PulseProcPauseMillis* pause
  );
  
  void init(
    PulseProc *nxt,
    uint32_t pauseMillis,
    uint32_t tsPerMs
  );
  
  inline uint32_t blockPos() { return _blockPos; }
  inline uint32_t pauseMillis() { return _pauseMillis; }
  inline uint32_t tsPerMs() { return _tsPerMs; }

  virtual int32_t advance(
    InputStream *is,
    bool *pstate,
    PulseProc **top
  );
};
