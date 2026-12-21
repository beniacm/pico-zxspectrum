// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

// The keyboards and pads of the Fruit Jam: those on the USB-A ports, and those that the control
// port simulates. What is simulated and what is real is put together:
//   - a USB keyboard and the simulated USB keyboard (boot reports) are one report for the
//     keyboard code of the emulator (ZxSpectrumHidKeyboard) or of the menu;
//   - the keys of the Spectrum pressed by the control port (and "type") are a second keyboard
//     of the Spectrum (keyboard2 of ZxSpectrum), which is ANDed with the first one;
//   - the pads: the DragonRise pad 0079:0006 (FruitJamPad.h), other pads through the generic HID
//     code of pico-hid-host, the simulated pad reports and the simulated joystick bits are ORed.

#include "ZxSpectrumJoystick.h"
#include "ZxSpectrumKeyboard.h"
#include "ZxSpectrumHidJoystick.h"
#include "FruitJamPad.h"
#include "tusb.h"

#define FJ_PADS 2

class FruitJamJoystick : public ZxSpectrumJoystick {
  ZxSpectrumHidJoystick _hid;   // For its decoding of other pads
public:
  // Pads 0 and 1 (left and right)
  uint8_t joy(uint32_t pad);
  uint8_t extra();

#if ZX_SPECTRUM_NEXT
  // For the game: as joy, with the setting "Pad B" (B can be up, FruitJamPad.h fj_pad_b_up).
  // joy itself (the menu, the pad keys) keeps B as fire.
  uint8_t joyGame(uint32_t pad);
  virtual uint8_t kempston() { return joyGame(0); }
#else
  virtual uint8_t kempston() { return joy(0); }
#endif
  virtual uint8_t sinclairL();
  virtual uint8_t sinclairR();
  virtual bool isConnectedL();
  virtual bool isConnectedR();
#if ZX_SPECTRUM_NEXT
  virtual uint8_t joy1() { return joyGame(0); }
#else
  virtual uint8_t joy1() { return joy(0); }
#endif
};

#if ZX_SPECTRUM_NEXT
// The setting "Pad B": FJ_PAD_B_FIRE (as before, the default), FJ_PAD_B_UP, FJ_PAD_B_ONLY (up, and
// the pad's own up left out in the game)
#define FJ_PAD_B_FIRE 0
#define FJ_PAD_B_UP   1
#define FJ_PAD_B_ONLY 2
void fj_input_pad_b(uint8_t mode);
uint8_t fj_input_pad_b();
#endif

// The second keyboard of the Spectrum: keys of the control port and of the pad
class FruitJamKeys : public ZxSpectrumKeyboard {
public:
  FruitJamKeys() : ZxSpectrumKeyboard(0, 0) {}
};

// The keys of the Spectrum as line and bit, for names such as "a", "enter", "caps", "sym"
bool fj_zx_key(const char* name, uint8_t* line, uint8_t* mask);

// ---- What the control port sets
// Bits FJ_JOY_... of pad 0 or 1, as on the Spectrum, until ms milliseconds from now (0 for ever)
void fj_input_sim_joy(uint32_t pad, uint8_t joy, uint32_t ms);
// A report of the DragonRise pad, as if it came from a pad on USB, for pad 0 or 1
bool fj_input_sim_pad_report(uint32_t pad, const uint8_t* r, uint32_t len);
// A boot keyboard report (modifier, 0, 6 key codes), as if it came from a keyboard on USB
void fj_input_sim_kbd_report(const uint8_t* r);
// A key (HID usage) of the simulated keyboard down or up, with the modifier bits of the report
void fj_input_sim_key(uint8_t usage, bool down);
void fj_input_sim_modifier(uint8_t bits, bool down);
// A key of the Spectrum down or up
void fj_input_zx_key(uint8_t line, uint8_t mask, bool down);
// Text to type, with \n for ENTER and the escapes of fj_input_type(); false if there is no room
bool fj_input_type(const char* text);
uint32_t fj_input_type_pending();
#if FJ_HDMI_AUDIO
// Keys pressed on a keyboard (or by the control port) since the start
uint32_t fj_input_key_presses();
#endif
// Frames that a key is held and frames between keys when typing
void fj_input_type_timing(uint32_t hold, uint32_t gap);

// ---- For the main loop
// The keyboard report of the real and the simulated keyboard together; calls the handler when it changed
typedef void (*fj_kbd_handler_t)(const hid_keyboard_report_t* report, const hid_keyboard_report_t* prev);
void fj_input_init(FruitJamKeys* keys, fj_kbd_handler_t handler);
// From process_kbd_report: a report of a real keyboard
void fj_input_real_kbd_report(const hid_keyboard_report_t* report);
// Once a frame: typing and timed joystick bits
void fj_input_frame();
// The keys of the Spectrum that the buttons Select and L of the pad press (not in the menu)
void fj_input_pad_keys(uint8_t extra, bool menu);

// ---- What there is to see
// One line for each USB device: address, VID:PID, and what it is
int fj_input_usb_list(char* buf, int n);
// The last report of any device, and the state of the pads as decoded
int fj_input_usb_report(char* buf, int n);

// The pad, by its VID:PID; the hook of pico-hid-host calls this
extern "C" void hid_app_report_hook(uint8_t dev_addr, uint8_t instance, uint8_t const* report, uint16_t len);
