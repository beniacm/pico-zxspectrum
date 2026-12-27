// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#include "FruitJamInput.h"
#include "hid_host_joy.h"
#include "pico/stdlib.h"
#include "hardware/sync.h"
#include <string.h>
#include <stdio.h>
#include <ctype.h>

// ---- The keys of the Spectrum
//   line 0: CAPS Z X C V   line 1: A S D F G   line 2: Q W E R T   line 3: 1 2 3 4 5
//   line 4: 0 9 8 7 6      line 5: P O I U Y   line 6: ENTER L K J H   line 7: SPACE SYM M N B

static const char* const fj_zx_rows[8][5] = {
  {"caps", "z", "x", "c", "v"},
  {"a", "s", "d", "f", "g"},
  {"q", "w", "e", "r", "t"},
  {"1", "2", "3", "4", "5"},
  {"0", "9", "8", "7", "6"},
  {"p", "o", "i", "u", "y"},
  {"enter", "l", "k", "j", "h"},
  {"space", "sym", "m", "n", "b"}
};

bool fj_zx_key(const char* name, uint8_t* line, uint8_t* mask) {
  char n[8];
  uint32_t i = 0;
  for (; name[i] && i < sizeof(n) - 1; ++i) n[i] = tolower(name[i]);
  n[i] = 0;
  if (!strcmp(n, "shift")) strcpy(n, "caps");
  if (!strcmp(n, "symbol") || !strcmp(n, "ss")) strcpy(n, "sym");
  if (!strcmp(n, "cs")) strcpy(n, "caps");
  if (!strcmp(n, "ent")) strcpy(n, "enter");
  if (!strcmp(n, "spc")) strcpy(n, "space");
  for (uint32_t l = 0; l < 8; ++l) {
    for (uint32_t b = 0; b < 5; ++b) {
      if (!strcmp(n, fj_zx_rows[l][b])) {
        *line = l;
        *mask = 1 << b;
        return true;
      }
    }
  }
  return false;
}

#define K(l, b) (((l) << 3) | (b) | 0x80)
#define CS K(0, 0)
#define SS K(7, 1)

// A character as up to two keys (a shift and a key); 0 for none
struct FjChar { uint8_t a, b; };

static bool fj_char_keys(uint32_t c, FjChar* k) {
  k->a = k->b = 0;
  uint8_t line, mask;
  char s[2] = { (char)tolower(c), 0 };
  if (isalnum(c)) {
    fj_zx_key(s, &line, &mask);
    k->b = K(line, __builtin_ctz(mask));
    if (isupper(c)) k->a = CS;
    return true;
  }
  static const struct { char c; uint8_t a, b; } t[] = {
    {' ', 0, K(7, 0)}, {'\n', 0, K(6, 0)},
    {'!', SS, K(3, 0)}, {'@', SS, K(3, 1)}, {'#', SS, K(3, 2)}, {'$', SS, K(3, 3)}, {'%', SS, K(3, 4)},
    {'&', SS, K(4, 4)}, {'\'', SS, K(4, 3)}, {'(', SS, K(4, 2)}, {')', SS, K(4, 1)}, {'_', SS, K(4, 0)},
    {'<', SS, K(2, 3)}, {'>', SS, K(2, 4)}, {';', SS, K(5, 1)}, {'"', SS, K(5, 0)},
    {'^', SS, K(6, 4)}, {'-', SS, K(6, 3)}, {'+', SS, K(6, 2)}, {'=', SS, K(6, 1)},
    {':', SS, K(0, 1)}, {'?', SS, K(0, 3)}, {'/', SS, K(0, 4)},
    {'*', SS, K(7, 4)}, {',', SS, K(7, 3)}, {'.', SS, K(7, 2)},
    {'[', SS, K(5, 4)}, {']', SS, K(5, 3)}, {'{', SS, K(1, 3)}, {'}', SS, K(1, 4)},
    {'~', SS, K(1, 0)}, {'|', SS, K(1, 1)}, {'\\', SS, K(1, 2)}, {'`', SS, K(0, 2)}, // ` is the pound sign
    // Escapes, see fj_input_type
    {'\b', CS, K(4, 0)},  // DELETE
    {'\x01', CS, K(3, 0)}, // EDIT
    {'\x02', CS, K(4, 1)}, // GRAPHICS
    {'\x03', CS, SS},      // EXTEND MODE
    {'\x04', CS, K(7, 0)}, // BREAK
    {'\x05', CS, K(3, 1)}, // CAPS LOCK
    {'\x06', CS, K(3, 4)}, // cursor left
    {'\x07', CS, K(4, 4)}, // cursor down
    {'\x0e', CS, K(4, 3)}, // cursor up
    {'\x0f', CS, K(4, 2)}, // cursor right
  };
  for (uint32_t i = 0; i < sizeof(t) / sizeof(t[0]); ++i) {
    if (t[i].c == (char)c) {
      k->a = t[i].a;
      k->b = t[i].b;
      return true;
    }
  }
  return false;
}

// ---- State

static FruitJamKeys* fj_keys;
static fj_kbd_handler_t fj_kbd_handler;

// The keys of the Spectrum pressed by the control port, by typing and by the pad, 0 bits are pressed
static uint8_t fj_zx_sim[8] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
static uint8_t fj_zx_type[8] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
static uint8_t fj_zx_pad[8] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};

static void fj_keys_apply() {
  if (!fj_keys) return;
  fj_keys->reset();
  for (uint32_t l = 0; l < 8; ++l) {
    const uint8_t m = fj_zx_sim[l] & fj_zx_type[l] & fj_zx_pad[l];
    if (m != 0xff) fj_keys->press(l, ~m & 0xff);
  }
}

// The keyboards
static hid_keyboard_report_t fj_kbd_real;
static hid_keyboard_report_t fj_kbd_sim;
static hid_keyboard_report_t fj_kbd_prev;
#if ZX_SPECTRUM_NEXT
// The pad's L and R as Page Up and Page Down while the menu is shown (fj_input_pad_update)
static hid_keyboard_report_t fj_kbd_pad;
#define FJ_KBD_SOURCES 3
#else
#define FJ_KBD_SOURCES 2
#endif

#if FJ_HDMI_AUDIO
static volatile uint32_t fj_key_presses;
uint32_t fj_input_key_presses() { return fj_key_presses; }
#endif

static void fj_kbd_update() {
  hid_keyboard_report_t r;
  memset(&r, 0, sizeof(r));
  r.modifier = fj_kbd_real.modifier | fj_kbd_sim.modifier;
  uint32_t n = 0;
#if ZX_SPECTRUM_NEXT
  const hid_keyboard_report_t* src[FJ_KBD_SOURCES] = { &fj_kbd_real, &fj_kbd_sim, &fj_kbd_pad };
#else
  const hid_keyboard_report_t* src[FJ_KBD_SOURCES] = { &fj_kbd_real, &fj_kbd_sim };
#endif
  for (uint32_t s = 0; s < FJ_KBD_SOURCES; ++s) {
    for (uint32_t i = 0; i < 6; ++i) {
      const uint8_t k = src[s]->keycode[i];
      if (!k) continue;
      bool there = false;
      for (uint32_t j = 0; j < n; ++j) there |= r.keycode[j] == k;
      if (!there && n < 6) r.keycode[n++] = k;
    }
  }
  if (memcmp(&r, &fj_kbd_prev, sizeof(r)) == 0) return;
#if FJ_HDMI_AUDIO
  // A key that was not down before (for the menu's question after HDMI sound is turned on)
  for (uint32_t i = 0; i < 6; ++i) {
    const uint8_t k = r.keycode[i];
    if (!k) continue;
    bool was = false;
    for (uint32_t j = 0; j < 6; ++j) was |= fj_kbd_prev.keycode[j] == k;
    if (!was) fj_key_presses++;
  }
#endif
  if (fj_kbd_handler) fj_kbd_handler(&r, &fj_kbd_prev);
  fj_kbd_prev = r;
}

void fj_input_init(FruitJamKeys* keys, fj_kbd_handler_t handler) {
  fj_keys = keys;
  fj_kbd_handler = handler;
}

void fj_input_real_kbd_report(const hid_keyboard_report_t* report) {
  fj_kbd_real = *report;
  fj_kbd_update();
}

void fj_input_sim_kbd_report(const uint8_t* r) {
  memcpy(&fj_kbd_sim, r, sizeof(fj_kbd_sim));
  fj_kbd_update();
}

void fj_input_sim_key(uint8_t usage, bool down) {
  int32_t at = -1, free = -1;
  for (int32_t i = 0; i < 6; ++i) {
    if (fj_kbd_sim.keycode[i] == usage) at = i;
    if (!fj_kbd_sim.keycode[i] && free < 0) free = i;
  }
  if (down && at < 0 && free >= 0) fj_kbd_sim.keycode[free] = usage;
  if (!down && at >= 0) fj_kbd_sim.keycode[at] = 0;
  fj_kbd_update();
}

void fj_input_sim_modifier(uint8_t bits, bool down) {
  if (down) fj_kbd_sim.modifier |= bits;
  else fj_kbd_sim.modifier &= ~bits;
  fj_kbd_update();
}

void fj_input_zx_key(uint8_t line, uint8_t mask, bool down) {
  if (line > 7) return;
  if (down) fj_zx_sim[line] &= ~mask;
  else fj_zx_sim[line] |= mask;
  fj_keys_apply();
}

// ---- Typing

#define FJ_TYPE_SIZE 4096
#if ZX_SPECTRUM_NEXT
// (in the PSRAM: only core 0 uses it, for a character a frame)
static_assert(FJ_TYPE_SIZE <= 0x1000, "fj_next_type_buf");
char* fj_next_type_buf();   // (as in FruitJamNext.h, which would set the optimisation of all of this file)
#define FJ_NEXT_DESC_SIZE 0x2000
uint8_t* fj_next_desc_buf();
#define fj_type_buf (fj_next_type_buf())
#else
static char fj_type_buf[FJ_TYPE_SIZE];
#endif
static volatile uint32_t fj_type_head, fj_type_tail;
static uint32_t fj_type_hold = 3, fj_type_gap = 3;
static uint32_t fj_type_count;   // Frames left of the key or the gap
static bool fj_type_down;
static uint8_t fj_type_last;       // The key of the last character
#define FJ_TYPE_SAME_KEY_GAP 6

bool fj_input_type(const char* text) {
  for (const char* p = text; *p; ++p) {
    char c = *p;
    if (c == '\\' && p[1]) {
      ++p;
      switch (*p) {
        case 'n': c = '\n'; break;
        case 'b': c = '\b'; break;
        case 'e': c = '\x01'; break;
        case 'g': c = '\x02'; break;
        case 'x': c = '\x03'; break;
        case 'k': c = '\x04'; break;
        case 'c': c = '\x05'; break;
        case 'L': c = '\x06'; break;
        case 'D': c = '\x07'; break;
        case 'U': c = '\x0e'; break;
        case 'R': c = '\x0f'; break;
        case 'w': c = '\x10'; break; // A pause of a gap
        default: c = *p; break;
      }
    }
    const uint32_t h = fj_type_head;
    const uint32_t n = (h + 1) % FJ_TYPE_SIZE;
    if (n == fj_type_tail) return false;
    fj_type_buf[h] = c;
    fj_type_head = n;
  }
  return true;
}

uint32_t fj_input_type_pending() {
  return (fj_type_head + FJ_TYPE_SIZE - fj_type_tail) % FJ_TYPE_SIZE + (fj_type_down ? 1 : 0);
}

void fj_input_type_timing(uint32_t hold, uint32_t gap) {
  fj_type_hold = hold ? hold : 1;
  fj_type_gap = gap ? gap : 1;
}

static void fj_type_frame() {
  if (fj_type_count) {
    if (--fj_type_count) return;
  }
  if (fj_type_down) {
    // Up after the hold, then the gap
    for (uint32_t l = 0; l < 8; ++l) fj_zx_type[l] = 0xff;
    fj_keys_apply();
    fj_type_down = false;
    fj_type_count = fj_type_gap;
    return;
  }
  while (fj_type_tail != fj_type_head) {
    const char c = fj_type_buf[fj_type_tail];
    if (c == '\x10') {
      fj_type_tail = (fj_type_tail + 1) % FJ_TYPE_SIZE;
      fj_type_count = fj_type_gap * 4;
      fj_type_last = 0;
      return;
    }
    FjChar k;
    if (!fj_char_keys((uint8_t)c, &k)) {
      fj_type_tail = (fj_type_tail + 1) % FJ_TYPE_SIZE;
      continue;
    }
    // The ROM takes the same key again only after it has been up for 5 frames
    if (k.b == fj_type_last && fj_type_gap < FJ_TYPE_SAME_KEY_GAP) {
      fj_type_last = 0;
      fj_type_count = FJ_TYPE_SAME_KEY_GAP - fj_type_gap;
      return;
    }
    fj_type_tail = (fj_type_tail + 1) % FJ_TYPE_SIZE;
    fj_type_last = k.b;
    if (k.a) fj_zx_type[(k.a >> 3) & 7] &= ~(1 << (k.a & 7));
    if (k.b) fj_zx_type[(k.b >> 3) & 7] &= ~(1 << (k.b & 7));
    fj_keys_apply();
    fj_type_down = true;
    fj_type_count = fj_type_hold;
    return;
  }
}

// ---- Pads

struct FjPad {
  uint8_t dev;          // Address of the device on USB, 0 if none
  fj_pad_state_t s;
};
static FjPad fj_pads[FJ_PADS];
#if ZX_SPECTRUM_NEXT
// The last report of each pad for the menu's "Pad test" (from USB or from the control port)
// [0] from USB, [1] from the control port (a real pad keeps sending, so they are kept apart)
static uint8_t fj_view_raw[2][FJ_PADS][8];
static uint8_t fj_view_len[2][FJ_PADS];
static void fj_view_keep(uint32_t p, const uint8_t* r, uint32_t len, bool sim) {
  const uint32_t n = len < 8 ? len : 8;
  memcpy(fj_view_raw[sim][p], r, n);
  fj_view_len[sim][p] = (uint8_t)n;
}
#endif

// Simulated
static fj_pad_state_t fj_sim_report[FJ_PADS];
static uint8_t fj_sim_joy[FJ_PADS];
static uint32_t fj_sim_joy_until[FJ_PADS];

// The last report of any device
static uint8_t fj_last_dev, fj_last_inst;
static uint16_t fj_last_len;
static uint8_t fj_last[16];
static uint32_t fj_last_count;

// The report of the Retro Games joystick (in flash: RAM is short, and it sends only 100 a second)
static void __attribute__((noinline)) fj_retro_report(uint8_t const* report, uint16_t len, fj_pad_state_t* s) {
  fj_retro_decode(report, len, s);
}

extern "C" void __not_in_flash_func(hid_app_report_hook)(uint8_t dev_addr, uint8_t instance, uint8_t const* report, uint16_t len) {
  fj_last_dev = dev_addr;
  fj_last_inst = instance;
  fj_last_len = len;
  memcpy(fj_last, report, len < sizeof(fj_last) ? len : sizeof(fj_last));
  fj_last_count++;
  uint16_t vid = 0, pid = 0;
  tuh_vid_pid_get(dev_addr, &vid, &pid);
  if (!fj_is_own_pad(vid, pid)) return;
  // The pad of this device, or a free one
  int32_t p = -1;
  for (int32_t i = 0; i < FJ_PADS; ++i) if (fj_pads[i].dev == dev_addr) p = i;
  for (int32_t i = 0; i < FJ_PADS && p < 0; ++i) if (!fj_pads[i].dev || !tuh_mounted(fj_pads[i].dev)) p = i;
  if (p < 0) return;
  fj_pads[p].dev = dev_addr;
  if (fj_is_retro(vid, pid)) fj_retro_report(report, len, &fj_pads[p].s);
  else fj_dragonrise_decode(report, len, &fj_pads[p].s);
#if ZX_SPECTRUM_NEXT
  fj_view_keep(p, report, len, false);
#endif
}

static bool fj_dev_is_own(uint8_t dev) {
  uint16_t vid = 0, pid = 0;
  return tuh_vid_pid_get(dev, &vid, &pid) && fj_is_own_pad(vid, pid);
}

// Another pad: button 1 of a HID one is fire too (an Xbox type pad has no buttons from a descriptor)
static uint8_t fj_generic(ZxSpectrumHidJoystick& hid, tusb_hid_simple_joystick_t* j) {
  return fj_generic_joy(hid.getjoystate(j), j->buttons.length != 0);
}

uint8_t FruitJamJoystick::joy(uint32_t pad) {
  uint8_t j = 0;
  if (pad < FJ_PADS) {
    if (fj_pads[pad].dev && tuh_mounted(fj_pads[pad].dev)) j |= fj_pads[pad].s.joy;
    j |= fj_sim_report[pad].joy;
    j |= fj_sim_joy[pad];
  }
  // Other pads, through the generic code: the first one without a decoder here is pad 0, and so on
  tusb_hid_simple_joystick_t* js[4];
  const uint32_t n = tuh_hid_get_simple_joysticks(js, 4);
  uint32_t k = 0;
  for (uint32_t i = 0; i < n; ++i) {
    if (fj_dev_is_own(js[i]->key.elements.dev_addr) || !js[i]->has_values) continue;
    if (k++ == pad) j |= fj_generic(_hid, js[i]);
  }
  return j;
}

#if ZX_SPECTRUM_NEXT
static uint8_t fj_pad_b_mode;   // The setting "Button B", FJ_PAD_B_...
static uint8_t fj_pad_jump_button = FJ_PAD_JUMP_B;   // The setting "Button for up"
static bool fj_pad_keys_dirty = true;   // fj_input_pad_update works the keys out again
void fj_input_pad_b(uint8_t mode) { fj_pad_b_mode = mode <= FJ_PAD_B_ONLY ? mode : FJ_PAD_B_FIRE; fj_pad_keys_dirty = true; }
void fj_input_pad_jump(uint8_t button) { fj_pad_jump_button = fj_pad_jump_valid(button); fj_pad_keys_dirty = true; }
uint8_t fj_input_pad_jump() { return fj_pad_jump_button; }
uint8_t fj_input_pad_b() { return fj_pad_b_mode; }
// The hooks of ZxSpectrumMenu (the menu item and the settings file)
uint8_t zx_pad_b_get() { return fj_pad_b_mode; }
void zx_pad_b_set(uint8_t mode) { fj_input_pad_b(mode); }
uint8_t zx_pad_jump_get() { return fj_pad_jump_button; }
void zx_pad_jump_set(uint8_t button) { fj_input_pad_jump(button); }

// The type Keys: on or off, and the key of each control (FruitJamPad.h; saved by the menu)
static bool fj_pad_keys_flag;
static uint8_t fj_pad_table[FJ_PAD_KEYS] = {
  FJ_KEY(2,0), FJ_KEY(1,0), FJ_KEY(5,1), FJ_KEY(5,0), FJ_KEY(7,0), 0, 0, 0, FJ_KEY(7,0), 0, FJ_KEY(6,0)
};
static bool fj_pad_screen_on;           // a screen of the menu has the pad
void fj_input_pad_keys_on(bool on) { fj_pad_keys_flag = on; fj_pad_keys_dirty = true; }
bool fj_input_pad_keys_on() { return fj_pad_keys_flag; }
uint8_t* fj_input_pad_table() { return fj_pad_table; }
void fj_input_pad_table_changed() { fj_pad_keys_dirty = true; }
void fj_input_pad_screen(bool on) { fj_pad_screen_on = on; fj_pad_keys_dirty = true; }
bool fj_input_pad_screen() { return fj_pad_screen_on; }
// The hooks of ZxSpectrumMenu (the settings file): the type and the table
bool zx_pad_keys_get(uint8_t* table) {
  memcpy(table, fj_pad_table, FJ_PAD_KEYS);
  return fj_pad_keys_flag;
}
void zx_pad_keys_set(bool on, const uint8_t* table) {
  for (uint32_t c = 0; c < FJ_PAD_KEYS; ++c) fj_pad_table[c] = fj_pad_key_valid(table[c]) ? table[c] : FJ_KEY_NONE;
  fj_input_pad_keys_on(on);
}

static FruitJamJoystick* fj_joystick_self;   // the one of main.cpp
FruitJamJoystick::FruitJamJoystick() { fj_joystick_self = this; }

// One pad's state for the game, with the settings; nothing with the type Keys
static uint8_t fj_pad_game(const fj_pad_state_t& s) {
  return fj_pad_keys_flag ? 0 : fj_pad_state_game(&s, fj_pad_b_mode, fj_pad_jump_button);
}

uint8_t FruitJamJoystick::joyHold(uint32_t pad) {
  if (fj_pad_b_mode == FJ_PAD_B_FIRE && !fj_pad_keys_flag) return joy(pad);
  uint8_t j = 0;
  if (pad < FJ_PADS) {
    if (fj_pads[pad].dev && tuh_mounted(fj_pads[pad].dev)) j |= fj_pad_game(fj_pads[pad].s);
    j |= fj_pad_game(fj_sim_report[pad]);
    j |= fj_sim_joy[pad];
  }
  // Other pads through the generic code: as joy, their buttons by number (not with the type
  // Keys, and not on an Xbox type pad, which has no buttons from a descriptor)
  tusb_hid_simple_joystick_t* js[4];
  const uint32_t n = tuh_hid_get_simple_joysticks(js, 4);
  uint32_t k = 0;
  for (uint32_t i = 0; i < n; ++i) {
    if (fj_dev_is_own(js[i]->key.elements.dev_addr) || !js[i]->has_values) continue;
    if (k++ != pad) continue;
    const uint8_t g = fj_generic(_hid, js[i]);
    j |= fj_pad_keys_flag || !js[i]->buttons.length ? g
       : fj_pad_jump(g, fj_generic_controls(js[i]->values.buttons), FJ_DEV_GENERIC, fj_pad_b_mode, fj_pad_jump_button);
  }
  return j;
}
#endif

#if ZX_SPECTRUM_NEXT
// ---- "Fire button: Tap" (FruitJamPad.h fj_tap_...)
static bool fj_fire_tap;
static struct {
  uint32_t frame, polled;   // the frame of the machine the taps are at, and of the last look at the buttons
  uint16_t held[FJ_PADS][3];// of each pad: with a decoder here, of the control port, generic
  uint16_t heldKeys;        // the type Keys
  uint8_t bit[FJ_PADS][4];  // the taps of the bits 4 to 7 of each pad
  uint8_t key;              // the tap of the key of A, with the type Keys
} fj_tap;

void fj_input_fire_tap(bool on) {
  fj_fire_tap = on;
  memset(&fj_tap, 0, sizeof(fj_tap));
  // (a button held now is no press)
  memset(fj_tap.held, 0xff, sizeof(fj_tap.held));
  fj_tap.heldKeys = 0xffff;
  fj_tap.frame = fj_tap.polled = fj_input_machine_frames();
  fj_pad_keys_dirty = true;
}
bool fj_input_fire_tap() { return fj_fire_tap; }
// The hooks of ZxSpectrumMenu
uint8_t zx_pad_fire_get() { return fj_fire_tap; }
void zx_pad_fire_set(uint8_t tap) { fj_input_fire_tap(tap == 1); }

// The taps to the frame that the machine is in: at each look of the game, so a tap has whole frames
static void fj_tap_sync() {
  const uint32_t f = fj_input_machine_frames();
  uint32_t n = f - fj_tap.frame;
  if (!n) return;
  fj_tap.frame = f;
  if (n > 16) n = 16;   // (a reset, a snapshot: all of them end)
  const bool k = fj_tap_on(fj_tap.key);
  while (n--) {
    for (uint32_t p = 0; p < FJ_PADS; ++p) for (uint32_t i = 0; i < 4; ++i) fj_tap_frame(&fj_tap.bit[p][i]);
    fj_tap_frame(&fj_tap.key);
  }
  if (k != fj_tap_on(fj_tap.key)) fj_pad_keys_dirty = true;
}

// The buttons, after the USB host task. In the menu no press counts, nor a button still held as it closes
void FruitJamJoystick::firePoll(bool menu) {
  fj_tap_sync();
  const bool nf = fj_tap.polled != fj_tap.frame;
  fj_tap.polled = fj_tap.frame;
  // The button that is up is no fire
  const uint8_t no = fj_pad_b_mode == FJ_PAD_B_FIRE ? 0 : (uint8_t)(FJ_PAD_JUMP_CTL(fj_pad_jump_button) >> 4);
  for (uint32_t p = 0; p < FJ_PADS; ++p) {
    uint8_t dev[3] = { FJ_DEV_PAD, FJ_DEV_PAD, FJ_DEV_GENERIC }, now[3] = { 0, 0, 0 };
    const fj_pad_state_t* s[2] = { fj_pads[p].dev && tuh_mounted(fj_pads[p].dev) ? &fj_pads[p].s : NULL, &fj_sim_report[p] };
    for (uint32_t i = 0; i < 2 && !fj_pad_keys_flag; ++i) {
      if (!s[i]) continue;
      if (s[i]->ab & FJ_PAD_RETRO) dev[i] = FJ_DEV_RETRO;
      now[i] = (uint8_t)(fj_pad_controls(s[i]) >> 4) & 0x0f & ~no;
    }
    tusb_hid_simple_joystick_t* js[4];
    const uint32_t n = tuh_hid_get_simple_joysticks(js, 4);
    uint32_t k = 0;
    for (uint32_t i = 0; i < n; ++i) {
      if (fj_dev_is_own(js[i]->key.elements.dev_addr) || !js[i]->has_values || k++ != p) continue;
      if (js[i]->buttons.length) now[2] = (uint8_t)(js[i]->values.buttons & 0x0f & (fj_pad_keys_flag ? 0x0f : ~no));
      else { dev[2] = FJ_DEV_BITS; now[2] = _hid.getjoystate(js[i]) >> 4; }
    }
    uint8_t bits = 0;
    for (uint32_t i = 0; i < 3; ++i) {
      if (menu) fj_tap.held[p][i] = (uint16_t)(now[i] * 0x101);
      else bits |= fj_fire_bits(dev[i], fj_tap_new(&fj_tap.held[p][i], now[i], nf));
    }
    // (all of them are one key of a Sinclair joystick)
    if (bits && mode() != ZxSpectrumJoystickModeKempston) bits = FJ_JOY_FIRE;
    for (uint32_t i = 0; i < 4; ++i) {
      if (menu) fj_tap.bit[p][i] = 0;
      else if (bits & (0x10 << i)) fj_tap_press(&fj_tap.bit[p][i]);
    }
  }
  const uint8_t keys = fj_pad_keys_flag ? (uint8_t)((fj_input_pad_controls() & fj_fire_keys(fj_pad_table)) >> 4) : 0;
  if (menu) { fj_tap.heldKeys = (uint16_t)(keys * 0x101); fj_tap.key = 0; }
  else if (fj_tap_new(&fj_tap.heldKeys, keys, nf)) fj_tap_press(&fj_tap.key);
}

uint8_t FruitJamJoystick::joyGame(uint32_t pad) {
  uint8_t j = joyHold(pad);
  if (!fj_fire_tap || pad >= FJ_PADS) return j;
  fj_tap_sync();
  j = (uint8_t)((j & 0x0f) | fj_sim_joy[pad]);
  for (uint32_t i = 0; i < 4; ++i) if (fj_tap_on(fj_tap.bit[pad][i])) j |= (uint8_t)(0x10 << i);
  return j;
}
#endif

uint8_t FruitJamJoystick::extra() {
  uint8_t e = 0;
  for (uint32_t p = 0; p < FJ_PADS; ++p) {
    if (fj_pads[p].dev && tuh_mounted(fj_pads[p].dev)) e |= fj_pads[p].s.extra;
    e |= fj_sim_report[p].extra;
  }
  return e;
}

#if ZX_SPECTRUM_NEXT
#define FJ_JOY_GAME joyGame
#else
#define FJ_JOY_GAME joy
#endif

uint8_t FruitJamJoystick::sinclairL() {
  // Keys 1 to 5: pad 0, or pad 1 when the menu has the ports the other way round
  return fj_joy_sinclair(FJ_JOY_GAME(mode() == ZxSpectrumJoystickModeSinclairRL ? 1 : 0), true);
}

uint8_t FruitJamJoystick::sinclairR() {
  return fj_joy_sinclair(FJ_JOY_GAME(mode() == ZxSpectrumJoystickModeSinclairRL ? 0 : 1), false);
}

bool FruitJamJoystick::isConnectedL() { return true; }
bool FruitJamJoystick::isConnectedR() { return true; }

void fj_input_sim_joy(uint32_t pad, uint8_t joy, uint32_t ms) {
  if (pad >= FJ_PADS) return;
  fj_sim_joy[pad] = joy;
  fj_sim_joy_until[pad] = ms ? to_ms_since_boot(get_absolute_time()) + ms : 0;
  if (ms && !fj_sim_joy_until[pad]) fj_sim_joy_until[pad] = 1;
}

bool fj_input_sim_pad_report(uint32_t pad, const uint8_t* r, uint32_t len) {
  if (pad >= FJ_PADS) return false;
#if ZX_SPECTRUM_NEXT
  if (len >= 7) fj_view_keep(pad, r, len, true);
#endif
  return fj_dragonrise_decode(r, len, &fj_sim_report[pad]);
}

// ---- Once a frame

void fj_input_frame() {
  fj_type_frame();
  const uint32_t now = to_ms_since_boot(get_absolute_time());
  for (uint32_t p = 0; p < FJ_PADS; ++p) {
    if (fj_sim_joy_until[p] && (int32_t)(now - fj_sim_joy_until[p]) >= 0) {
      fj_sim_joy[p] = 0;
      fj_sim_joy_until[p] = 0;
    }
  }
}

// ---- What there is to see

int fj_input_usb_list(char* buf, int n) {
  int o = 0;
  for (uint8_t d = 1; d <= CFG_TUH_DEVICE_MAX + CFG_TUH_HUB; ++d) {
    if (!tuh_mounted(d)) continue;
    uint16_t vid = 0, pid = 0;
    tuh_vid_pid_get(d, &vid, &pid);
    const char* what = fj_is_dragonrise(vid, pid) ? "DragonRise pad" : fj_is_retro(vid, pid) ? "Retro Games joystick" : "";
    o += snprintf(buf + o, n - o, "dev %u %04x:%04x %s\n", d, vid, pid, what);
    if (o >= n) return n - 1;
  }
  return o;
}

#if ZX_SPECTRUM_NEXT
// The HID report descriptor of each interface as it was mounted, for "usb desc" (in the PSRAM, after
// the text to type; the interface of a device that is mounted has been written since the start)
struct FjDesc { uint16_t len; uint8_t d[FJ_USB_DESC_MAX]; };
static_assert(sizeof(FjDesc) * 5 * 4 <= FJ_NEXT_DESC_SIZE, "fj_next_desc_buf");
static FjDesc* fj_desc(uint8_t dev, uint8_t inst) {
  return dev >= 1 && dev <= 5 && inst < 4 ? (FjDesc*)fj_next_desc_buf() + (dev - 1) * 4 + inst : NULL;
}

extern "C" void hid_app_mount_hook(uint8_t dev_addr, uint8_t instance, uint8_t const* desc, uint16_t len) {
  FjDesc* e = fj_desc(dev_addr, instance);
  if (!e) return;
  e->len = desc ? len : 0;
  if (desc) memcpy(e->d, desc, len < FJ_USB_DESC_MAX ? len : FJ_USB_DESC_MAX);
}

const uint8_t* fj_input_usb_desc(uint8_t dev, uint8_t inst, uint32_t* len) {
  const FjDesc* e = fj_desc(dev, inst);
  if (!e || !tuh_hid_mounted(dev, inst)) return NULL;
  *len = e->len;
  return e->d;
}
#endif

int fj_input_usb_report(char* buf, int n) {
  int o = snprintf(buf, n, "last dev %u inst %u len %u count %lu:", fj_last_dev, fj_last_inst, fj_last_len, (unsigned long)fj_last_count);
  for (uint32_t i = 0; i < fj_last_len && i < sizeof(fj_last) && o < n; ++i) o += snprintf(buf + o, n - o, " %02x", fj_last[i]);
  if (o < n) o += snprintf(buf + o, n - o, "\n");
  for (uint32_t p = 0; p < FJ_PADS && o < n; ++p) {
    o += snprintf(buf + o, n - o, "pad %lu dev %u joy %02x extra %02x sim %02x simreport %02x/%02x\n",
      (unsigned long)p, fj_pads[p].dev, fj_pads[p].s.joy, fj_pads[p].s.extra, fj_sim_joy[p], fj_sim_report[p].joy, fj_sim_report[p].extra);
  }
  if (o < n) o += snprintf(buf + o, n - o, "keyboard real %02x %02x %02x sim %02x %02x %02x\n",
    fj_kbd_real.modifier, fj_kbd_real.keycode[0], fj_kbd_real.keycode[1],
    fj_kbd_sim.modifier, fj_kbd_sim.keycode[0], fj_kbd_sim.keycode[1]);
  return o < n ? o : n - 1;
}

#if !ZX_SPECTRUM_NEXT
// The pad's own keys of the Spectrum: Select is ENTER, L is SPACE (see README-fruitjam.txt)
void fj_input_pad_keys(uint8_t extra, bool menu) {
  for (uint32_t l = 0; l < 8; ++l) fj_zx_pad[l] = 0xff;
  if (!menu) {
    if (extra & FJ_PAD_SELECT) fj_zx_pad[6] &= ~0x01;
    if (extra & FJ_PAD_L) fj_zx_pad[7] &= ~0x01;
  }
  fj_keys_apply();
}
#else
// The controls of the pads with a decoder here (and of the reports of the control port), together
uint16_t fj_input_pad_controls() {
  uint16_t c = 0;
  for (uint32_t p = 0; p < FJ_PADS; ++p) {
    if (fj_pads[p].dev && tuh_mounted(fj_pads[p].dev)) c |= fj_pad_controls(&fj_pads[p].s);
    c |= fj_pad_controls(&fj_sim_report[p]);
  }
  return c;
}

// The keys of the Spectrum that the pad presses, worked out again when something changed:
//   - in a game, the type Keys: the key of each control held (FruitJamPad.h fj_pad_keys_rows);
//     else Select is ENTER and L is SPACE, as before (not the one that is up, "Button for up");
//   - in the menu no key of the Spectrum; L and R are the keyboard's Page Up and Page Down (the
//     file lists page with them, with the key repeat of the keyboard), but not while a screen of
//     the menu has the pad (FruitJamPadWin.h).
// They go into the second keyboard of the Spectrum, which is ANDed with the keyboard's own, so a
// key held on both is just down, and two controls on one key press it once.
void fj_input_pad_update(bool menu) {
  static uint16_t lastC = 0xffff;
  static uint8_t lastM = 0xff;
  if (fj_fire_tap && fj_joystick_self) fj_joystick_self->firePoll(menu);
  const uint16_t c = fj_input_pad_controls();
  const uint8_t m = (uint8_t)((menu ? 1 : 0) | (fj_pad_screen_on ? 2 : 0) | (fj_pad_keys_flag ? 4 : 0));
  if (c == lastC && m == lastM && !fj_pad_keys_dirty) return;
  lastC = c;
  lastM = m;
  fj_pad_keys_dirty = false;
  uint8_t rows[8];
  for (uint32_t l = 0; l < 8; ++l) rows[l] = 0xff;
  if (!menu) {
    if (fj_pad_keys_flag) {
      const uint16_t fire = fj_fire_tap ? fj_fire_keys(fj_pad_table) : 0;
      fj_pad_keys_rows((uint16_t)((c & ~fire) | (fire && fj_tap_on(fj_tap.key) ? FJ_CTL_A : 0)), fj_pad_table, rows);
    }
    else {
      const uint16_t k = fj_pad_b_mode == FJ_PAD_B_FIRE ? c : c & ~FJ_PAD_JUMP_CTL(fj_pad_jump_button);
      if (k & FJ_CTL_SELECT) rows[6] &= ~0x01;
      if (k & FJ_CTL_L) rows[7] &= ~0x01;
    }
  }
  memcpy(fj_zx_pad, rows, sizeof(rows));
  fj_keys_apply();
  memset(&fj_kbd_pad, 0, sizeof(fj_kbd_pad));
  if (menu && !fj_pad_screen_on) {
    uint32_t n = 0;
    if (c & FJ_CTL_L) fj_kbd_pad.keycode[n++] = 0x4B;   // HID Page Up
    if (c & FJ_CTL_R) fj_kbd_pad.keycode[n++] = 0x4E;   // HID Page Down
  }
  fj_kbd_update();
}

// What the menu's "Pad test" shows of pad 0
void fj_input_pad_view(fj_pad_view_t* v) {
  memset(v, 0, sizeof(*v));
  v->hat = 15;
  const uint32_t p = 0;
  const bool real = fj_pads[p].dev && tuh_mounted(fj_pads[p].dev);
  if (real || fj_view_len[1][p]) {
    v->kind = FJ_VIEW_DRAGONRISE;
    if (real) {
      tuh_vid_pid_get(fj_pads[p].dev, &v->vid, &v->pid);
      v->len = fj_view_len[0][p];
      memcpy(v->raw, fj_view_raw[0][p], v->len);
    }
    v->simLen = fj_view_len[1][p];
    memcpy(v->simRaw, fj_view_raw[1][p], v->simLen);
    // The hat: of the USB report, else of the control port's
    if (v->len >= 6) v->hat = v->raw[5] & 0x0f;
    if (v->hat >= 8 && v->simLen >= 6) v->hat = v->simRaw[5] & 0x0f;
    v->controls = (uint16_t)((real ? fj_pad_controls(&fj_pads[p].s) : 0) | fj_pad_controls(&fj_sim_report[p]));
  }
  else {
    // Another pad: its USB id, and its directions as the generic code reads them
    tusb_hid_simple_joystick_t* js[4];
    const uint32_t n = tuh_hid_get_simple_joysticks(js, 4);
    for (uint32_t i = 0; i < n && !v->kind; ++i) {
      const uint8_t d = js[i]->key.elements.dev_addr;
      if (fj_dev_is_own(d) || !js[i]->has_values) continue;
      v->kind = FJ_VIEW_GENERIC;
      tuh_vid_pid_get(d, &v->vid, &v->pid);
    }
  }
  FruitJamJoystick* j = fj_joystick_self;
  if (v->kind == FJ_VIEW_GENERIC && j) {
    const uint8_t b = j->joy(p);
    if (b & FJ_JOY_UP) v->controls |= FJ_CTL_UP;
    if (b & FJ_JOY_DOWN) v->controls |= FJ_CTL_DOWN;
    if (b & FJ_JOY_LEFT) v->controls |= FJ_CTL_LEFT;
    if (b & FJ_JOY_RIGHT) v->controls |= FJ_CTL_RIGHT;
  }
  if (fj_pad_keys_flag) {
    v->type = FJ_VIEW_KEYS;
    fj_pad_keys_rows(v->controls, fj_pad_table, v->rows);
  }
  else if (j) {
    const ZxSpectrumJoystickMode mode = j->mode();
    v->type = mode == ZxSpectrumJoystickModeSinclairLR ? FJ_VIEW_SINCLAIR_1
            : mode == ZxSpectrumJoystickModeSinclairRL ? FJ_VIEW_SINCLAIR_6 : FJ_VIEW_KEMPSTON;
    v->game = j->joyHold(p);   // (the machine stands: a tap would not end)
  }
}
#endif
