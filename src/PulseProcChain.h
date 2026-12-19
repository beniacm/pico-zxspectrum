// SPDX-License-Identifier: MIT
// Copyright (c) 2026 fruit-bat
#pragma once

#include "PulseProc.h"
#include "InputStream.h"

#include "PulseProcTone.h"
#include "PulseProcTap.h"
#include "PulseProcStdHeader.h"
#include "PulseProcStdByteStream.h"
#include "PulseProcStdByte.h"
#include "PulseProcTzx.h"
#include "PulseProcPauseMillis.h"
#include <functional>

// Consecutive steps that produce no pulse before the tape is treated as broken.
// Stops a malformed TZX (e.g. a jump back to an empty block) spinning forever.
#ifndef PULSE_PROC_MAX_IDLE_STEPS
#define PULSE_PROC_MAX_IDLE_STEPS 0x10000
#endif

class PulseProcChain {
private:
  InputStream *_is;
  PulseProc* _top;
  int32_t _state;
  int32_t _stateP;
  uint32_t _acc;
  uint32_t _idle;
  bool _tap; // The tape is a .tap file
  
  PulseProcTone _ppTone1;
  PulseProcStdByte _ppStdByte;
  PulseProcStdByteStream _ppStdByteStream;
  PulseProcStdHeader _ppStdHeader;
  PulseProcPauseMillis _ppPause;
  PulseProcTap _ppTap;
  PulseProcTzx _ppTzx;
  
public:

  PulseProcChain();
  
  void init(InputStream *is, PulseProc* top);
  
  void advance(uint32_t tstates, bool *pstate);
  
  inline bool end() { return _state < 0 && _state != PP_PAUSE; }
  
  void reset();
  
  void loadTap(
    InputStream *is,
    uint32_t tsPerMs
  );
    
  void loadTzx(
    InputStream *is,
    uint32_t tsPerMs,
    bool is48k
  );
  
  void pause(bool pause);

  // For loading a block of a .tap file at once (see ZxSpectrumTape.h):
  // The tape is a .tap file that plays, it is not paused and not at its end
  inline bool tapPlaying() { return _tap && _state >= 0; }
  // Where the block under the head starts in the stream, at its length: the block that plays,
  // or in the pause after a block the next one
  uint32_t tapBlock();
  inline InputStream* stream() { return _is; }
  // The block was loaded: the tape goes on with the pause after it, and then the next block,
  // which starts in the stream where it is now
  void tapSkipBlock();
  
  inline bool paused() { return _state == PP_PAUSE; }

  inline bool playing() { return _state >= 0; }
  
  void optionHandlers(
    std::function<void()> clearOptions,
    std::function<void(const char *)> addOption,
    std::function<void()> showOptions
  ) {
    _ppTzx.optionHandlers(
      clearOptions,
      addOption,
      showOptions
    );
  }
  
  void option(uint32_t option);
};
