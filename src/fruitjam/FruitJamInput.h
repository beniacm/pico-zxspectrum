// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

// The keyboards and pads of the Fruit Jam: those on the USB-A ports, and those that the control
// port simulates. What is simulated and what is real is put together:
//   - a USB keyboard and the simulated USB keyboard (boot reports) are one report for the
//     keyboard code of the emulator (ZxSpectrumHidKeyboard) or of the menu;
//   - the keys of the Spectrum pressed by the control port (and "type") are a second keyboard
//     of the Spectrum (keyboard2 of ZxSpectrum), which is ANDed with the first one;
//   - the pads: the DragonRise pad 0079:0006 and the Retro Games joystick 1c59:0024 have their
//     own decoders (FruitJamPad.h), other pads go through the generic HID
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
#if ZX_SPECTRUM_NEXT
  FruitJamJoystick();   // (FruitJamInput.cpp keeps a pointer to it, for the pad test)
#endif
  // Pads 0 and 1 (left and right)
  uint8_t joy(uint32_t pad);
  uint8_t extra();

#if ZX_SPECTRUM_NEXT
  // For the game: as joy, with the setting "Button B" (B or another button can be up, FruitJamPad.h fj_pad_jump).
  // joy itself (the menu, the pad keys) keeps B as fire.
  // With "Fire button" on Tap its fire is short (joyHold: as with Hold).
  uint8_t joyGame(uint32_t pad);
  uint8_t joyHold(uint32_t pad);
  void firePoll(bool menu);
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
// The setting "Button B" (padb): FJ_PAD_B_FIRE (as before, the default), FJ_PAD_B_UP, FJ_PAD_B_ONLY (up, and
// the pad's own up left out in the game); and the button it is about, "Button for up" (FruitJamPad.h)
void fj_input_pad_jump(uint8_t button);
uint8_t fj_input_pad_jump();
void fj_input_pad_b(uint8_t mode);
uint8_t fj_input_pad_b();

// The setting "Fire button" (padfire): false Hold (as before, the default), true Tap (FruitJamPad.h FJ_TAP_FRAMES).
// Not for "joy" and the keys of the control port. The frames are those of the machine (main.cpp)
void fj_input_fire_tap(bool on);
bool fj_input_fire_tap();
uint32_t fj_input_machine_frames();

// The joystick type "Keys" (next9): each control of a pad with its own decoder presses the Spectrum key of
// a table (FruitJamPad.h, FJ_PAD_KEYS entries, FJ_KEY codes); nothing goes to the joystick ports
// from that pad then. Not in the menu. The table is changed in place; then call ..._changed().
void fj_input_pad_keys_on(bool on);
bool fj_input_pad_keys_on();
uint8_t* fj_input_pad_table();
void fj_input_pad_table_changed();
// The controls (FJ_CTL_...) of those pads and the reports of the control port, together
uint16_t fj_input_pad_controls();
// Once a frame from the main loop: the keys that the pad presses (the type Keys, or Select = Enter
// and L = Space), and L and R as Page Up and Page Down while the menu is shown
void fj_input_pad_update(bool menu);
// A screen of the menu has the pad (FruitJamPadWin.h): L and R are not page keys then
void fj_input_pad_screen(bool on);
bool fj_input_pad_screen();

// What the menu's "Pad test" shows of pad 0 (the pad of the menu and of Kempston)
#define FJ_VIEW_NONE       0
#define FJ_VIEW_DRAGONRISE 1   // a pad with its own decoder (vid and pid say which), or a report sent by the control port
#define FJ_VIEW_GENERIC    2   // another USB pad, through the generic HID code
#define FJ_VIEW_KEMPSTON   0   // type: the game reads Kempston
#define FJ_VIEW_SINCLAIR_1 1   //   Sinclair, keys 1-5
#define FJ_VIEW_SINCLAIR_6 2   //   Sinclair, keys 6-0
#define FJ_VIEW_KEYS       3   //   the type Keys
typedef struct {
  uint8_t kind;       // FJ_VIEW_NONE ...
  uint16_t vid, pid;  // the USB id (0 when there is no USB pad)
  uint8_t len;        // bytes in raw (0: no report yet)
  uint8_t raw[8];     // the last report from USB, as it came
  uint8_t simLen;     // bytes in simRaw (0: none since the start)
  uint8_t simRaw[8];  // the last report from the control port ("hid pad")
  uint8_t hat;        // the hat of the report: 0 up, clockwise; 8 or more none
  uint8_t type;       // FJ_VIEW_KEMPSTON ...
  uint8_t game;       // the FJ_JOY_ bits the game gets from pad 0 (not for Keys)
  uint16_t controls;  // FJ_CTL_ (for another pad only the directions)
  uint8_t rows[8];    // Keys: the rows of the Spectrum keyboard that the pad presses (0 bits)
} fj_pad_view_t;
void fj_input_pad_view(fj_pad_view_t* v);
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
#if !ZX_SPECTRUM_NEXT
// The keys of the Spectrum that the buttons Select and L of the pad press (not in the menu)
void fj_input_pad_keys(uint8_t extra, bool menu);
#endif

// ---- What there is to see
// One line for each USB device: address, VID:PID, and what it is
int fj_input_usb_list(char* buf, int n);
// The last report of any device, and the state of the pads as decoded
int fj_input_usb_report(char* buf, int n);
#if ZX_SPECTRUM_NEXT
// The HID report descriptor of an interface (0 to 3) of a device that is mounted, else NULL: len is
// its whole length, the first FJ_USB_DESC_MAX bytes are kept
#define FJ_USB_DESC_MAX 400
const uint8_t* fj_input_usb_desc(uint8_t dev, uint8_t inst, uint32_t* len);
#endif

// The pad, by its VID:PID; the hook of pico-hid-host calls this
extern "C" void hid_app_report_hook(uint8_t dev_addr, uint8_t instance, uint8_t const* report, uint16_t len);
