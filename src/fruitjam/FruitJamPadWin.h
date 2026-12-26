// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* FruitJamPadWin.h: two screens of the menu of the Next image (next9), in one window:
     - "Pad test": what the pad sends, live: the report in hex, the directions, the buttons by
       name, and what the game gets with the joystick type and "Button B";
     - "Keys": the table of the joystick type Keys, one Spectrum key for each control of the pad,
       set from the pad alone (or from the keyboard).
   While it is open the pad does not move the menu: main.cpp gives the pad's controls to poll().
   It leaves with Esc on the keyboard, or with Start held for a second (and A in "Keys"). It draws
   from the state of FruitJamInput.cpp each time the menu is drawn, over the same characters
   (no clearing, so no flicker), and makes no list and reads nothing from the card. */
#pragma once
#include "PicoWin.h"
#include <functional>
#include <stdint.h>

class FjPadWin : public PicoWin {
public:
  enum Mode : uint8_t { TEST, KEYS };
  FjPadWin(int32_t x, int32_t y, int32_t w, int32_t h);
  // The window was opened from the menu, as one of the two screens
  void opened(Mode mode);
  bool isOpen() const { return _open; }
  // From the main loop while the menu shows and the window is open: the controls of the pad
  // (FJ_CTL_...). True when it is to be left (the menu then goes back a step).
  bool poll(uint16_t controls);
  // Called when the table of keys was changed, as the screen is left (to save it)
  void onChanged(std::function<void()> changed) { _changed = changed; }

private:
  std::function<void()> _changed;
  Mode _mode;
  bool _open;
  bool _dirty;          // the table was changed since the screen was opened
  uint8_t _sel;         // "Keys": the line chosen (0-10 the controls, 11 "Set all")
  uint8_t _preset;      // "Keys": the preset shown on the line "Set all"
  uint16_t _last;       // the controls at the last poll
  uint32_t _startMs;    // when Start was pressed (0: not held)
  uint32_t _repeatMs;   // "Keys": when a held direction acts again
  void closed();
  void step(uint16_t dir);
  bool key(uint8_t keycode, uint8_t ascii);
  void paintTest(class PicoPen* pen);
  void paintKeys(class PicoPen* pen);
};
