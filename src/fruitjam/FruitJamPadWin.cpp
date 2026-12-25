// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// The menu's "Pad test" and "Keys" screens (FruitJamPadWin.h)
#include "FruitJamPadWin.h"
#include "FruitJamInput.h"
#include "PicoPen.h"
#include "pico/time.h"
#include <stdio.h>
#include <string.h>

static const char* const fj_ctl_names[FJ_PAD_KEYS] = {
  "Up", "Down", "Left", "Right", "A", "B", "X", "Y", "L", "R", "Select"
};

static uint32_t fj_now_ms() {
  const uint32_t t = to_ms_since_boot(get_absolute_time());
  return t ? t : 1;
}

// A line from x to the end of the window: the text, then spaces over what was there before
static void fj_line(PicoPen* pen, int32_t x, int32_t y, const char* s) {
  const int32_t w = pen->cw() - x;
  if (w > 0) pen->printAtF(x, y, false, "%-*.*s", (int)w, (int)w, s);
}

// A word, inverted when on, and a space after it; the x after it
static int32_t fj_item(PicoPen* pen, int32_t x, int32_t y, const char* s, bool on) {
  pen->setAttrInverse(on);
  pen->printAt(x, y, false, s);
  pen->setAttrInverse(false);
  x += (int32_t)strlen(s);
  pen->printAt(x, y, false, " ");
  return x + 1;
}

FjPadWin::FjPadWin(int32_t x, int32_t y, int32_t w, int32_t h) :
  PicoWin(x, y, w, h),
  _mode(TEST), _open(false), _dirty(false), _sel(0), _preset(0), _last(0), _startMs(0), _repeatMs(0)
{
  // The window is drawn again each time over the same places: no clearing in between
  onClear([](PicoPen* pen) {});
  onPaint([=](PicoPen* pen) {
    if (_mode == KEYS) paintKeys(pen); else paintTest(pen);
    repaint();
  });
  onKeydown([=](uint8_t keycode, uint8_t modifiers, uint8_t ascii) {
    return key(keycode, ascii);
  });
}

void FjPadWin::opened(Mode mode) {
  _mode = mode;
  _open = true;
  _dirty = false;
  _sel = 0;
  _startMs = 0;
  // What is held as it opens (A or B that chose the item) is not a press here
  _last = fj_input_pad_controls();
  fj_input_pad_screen(true);
}

void FjPadWin::closed() {
  _open = false;
  fj_input_pad_screen(false);
  if (_dirty && _changed) _changed();
  _dirty = false;
}

bool FjPadWin::poll(uint16_t c) {
  const uint32_t now = fj_now_ms();
  const uint16_t pressed = c & ~_last;
  _last = c;
  if (c & FJ_CTL_START) {
    if (!_startMs) _startMs = now;
    else if (now - _startMs >= 1000) {
      closed();
      return true;
    }
  }
  else {
    _startMs = 0;
  }
  if (_mode == KEYS) {
    if (pressed & FJ_CTL_A) {
      closed();
      return true;
    }
    const uint16_t dirs = c & (FJ_CTL_UP | FJ_CTL_DOWN | FJ_CTL_LEFT | FJ_CTL_RIGHT);
    if (pressed & dirs) {
      step(pressed & dirs);
      _repeatMs = now + 500;
    }
    else if (dirs && (int32_t)(now - _repeatMs) >= 0) {
      step(dirs);
      _repeatMs = now + 120;
    }
  }
  return false;
}

// "Keys": up and down choose a line, left and right change its key (or the preset)
void FjPadWin::step(uint16_t dir) {
  if (dir & FJ_CTL_UP) _sel = (uint8_t)((_sel + FJ_PAD_KEYS) % (FJ_PAD_KEYS + 1));
  if (dir & FJ_CTL_DOWN) _sel = (uint8_t)((_sel + 1) % (FJ_PAD_KEYS + 1));
  const int32_t d = (dir & FJ_CTL_RIGHT) ? 1 : (dir & FJ_CTL_LEFT) ? -1 : 0;
  if (!d) return;
  uint8_t* t = fj_input_pad_table();
  if (_sel < FJ_PAD_KEYS) {
    t[_sel] = fj_pad_key_step(t[_sel], d);
  }
  else {
    _preset = (uint8_t)((_preset + FJ_PAD_PRESETS + d) % FJ_PAD_PRESETS);
    fj_pad_preset(_preset, t);
  }
  fj_input_pad_table_changed();
  _dirty = true;
}

// The keyboard: Esc leaves (the menu goes back); in "Keys" the arrows move as the stick, and a
// letter, a digit, Space or Enter is the key of the line chosen. Other keys do nothing here.
bool FjPadWin::key(uint8_t keycode, uint8_t ascii) {
  if (keycode == 0x29 || (_mode == TEST && ascii == 129)) {
    closed();
    return true;   // to the menu, which goes back with Esc and Left
  }
  if (_mode != KEYS) return false;
  switch (ascii) {
    case 131: step(FJ_CTL_UP); return false;
    case 130: step(FJ_CTL_DOWN); return false;
    case 129: step(FJ_CTL_LEFT); return false;
    case 128: step(FJ_CTL_RIGHT); return false;
    default: break;
  }
  if (_sel >= FJ_PAD_KEYS) return false;
  char name[6] = {0};
  if (ascii == ' ') strcpy(name, "space");
  else if (ascii == '\r') strcpy(name, "enter");
  else if (ascii >= 'A' && ascii <= 'Z') name[0] = (char)(ascii - 'A' + 'a');
  else if ((ascii >= 'a' && ascii <= 'z') || (ascii >= '0' && ascii <= '9')) name[0] = (char)ascii;
  uint8_t line, mask;
  if (name[0] && fj_zx_key(name, &line, &mask)) {
    uint8_t bit = 0;
    while (bit < 5 && !(mask & (1 << bit))) ++bit;
    fj_input_pad_table()[_sel] = FJ_KEY(line, bit);
    fj_input_pad_table_changed();
    _dirty = true;
  }
  return false;
}

void FjPadWin::paintTest(PicoPen* pen) {
  fj_pad_view_t v;
  fj_input_pad_view(&v);
  char b[96];
  const bool dr = v.kind == FJ_VIEW_DRAGONRISE;
  const bool retro = fj_is_retro(v.vid, v.pid);
  if (dr && (v.vid || v.pid)) {
    snprintf(b, sizeof(b), "Pad: %s %04x:%04x", retro ? "Retro Games joystick" : "DragonRise", v.vid, v.pid);
  }
  else if (dr) {
    snprintf(b, sizeof(b), "Pad: no USB pad; a report from the control port");
  }
  else if (v.kind == FJ_VIEW_GENERIC) {
    snprintf(b, sizeof(b), "Pad: USB pad %04x:%04x (generic: its buttons have no names here)", v.vid, v.pid);
  }
  else {
    snprintf(b, sizeof(b), "Pad: no pad");
  }
  fj_line(pen, 0, 0, b);

  int32_t o = snprintf(b, sizeof(b), "Report:");
  for (uint32_t i = 0; i < v.len && i < 8; ++i) o += snprintf(b + o, sizeof(b) - o, " %02x", v.raw[i]);
  if (!v.len) snprintf(b + o, sizeof(b) - o, " -");
  fj_line(pen, 0, 1, b);
  // A report sent by the control port ("hid pad"), ORed with the pad's own
  b[0] = 0;
  if (v.simLen) {
    o = snprintf(b, sizeof(b), "Control port:");
    for (uint32_t i = 0; i < v.simLen && i < 8; ++i) o += snprintf(b + o, sizeof(b) - o, " %02x", v.simRaw[i]);
  }
  fj_line(pen, 0, 2, b);

  // The directions (the stick and the hat as one, as decoded), and the hat alone
  pen->printAt(0, 3, false, "Directions:  ");
  int32_t x = 13;
  for (uint32_t c = 0; c < 4; ++c) x = fj_item(pen, x, 3, fj_ctl_names[c], v.controls & (1u << c));
  static const char* const hats[8] = { "up", "up-right", "right", "down-right", "down", "down-left", "left", "up-left" };
  snprintf(b, sizeof(b), "   Hat: %s", !dr ? "-" : v.hat < 8 ? hats[v.hat] : "none");
  fj_line(pen, x, 3, b);

  pen->printAt(0, 4, false, "Buttons:     ");
  if (dr) {
    x = 13;
    for (uint32_t c = 4; c < FJ_PAD_KEYS; ++c) x = fj_item(pen, x, 4, fj_ctl_names[c], v.controls & (1u << c));
    x = fj_item(pen, x, 4, "Start", v.controls & FJ_CTL_START);
    fj_line(pen, x, 4, "");
  }
  else {
    fj_line(pen, 13, 4, "-");
  }

  // What the game gets from it
  static const char* const types[4] = { "Kempston", "Sinclair, keys 1-5", "Sinclair, keys 6-0", "Keys" };
  static const char* const padb[3] = { "Fire", "Up", "Up, stick up off" };
  if (v.type == FJ_VIEW_KEYS) snprintf(b, sizeof(b), "Joystick type: %s (Pad B is not used with it)", types[v.type]);
  else if (retro) snprintf(b, sizeof(b), "Joystick type: %s (Pad B is not for this stick)", types[v.type]);
  else snprintf(b, sizeof(b), "Joystick type: %s, Pad B: %s", types[v.type], padb[fj_input_pad_b() % 3]);
  fj_line(pen, 0, 6, b);
  pen->printAt(0, 7, false, "The game gets: ");
  x = 15;
  if (v.type == FJ_VIEW_KEYS) {
    // The keys that the pad holds down
    bool any = false;
    for (uint32_t l = 0; l < 8; ++l) {
      for (uint32_t i = 0; i < 5; ++i) {
        if (!(v.rows[l] & (1 << i)) && x < pen->cw() - 13) {
          x = fj_item(pen, x, 7, fj_pad_key_name(FJ_KEY(l, i)), true);
          any = true;
        }
      }
    }
    fj_line(pen, x, 7, any ? "" : "no key");
  }
  else if (v.type == FJ_VIEW_KEMPSTON) {
    static const char* const k[7] = { "Right", "Left", "Down", "Up", "Fire", "Fire2", "Fire3" };
    for (uint32_t i = 0; i < 7; ++i) x = fj_item(pen, x, 7, k[i], v.game & (1 << i));
    fj_line(pen, x, 7, "");
  }
  else {
    // Sinclair: the keys of the port (left 1-5: left right down up fire; right 6-0: left right down up fire)
    static const char* const s1[5] = { "1 left", "2 right", "3 down", "4 up", "5 fire" };
    static const char* const s6[5] = { "6 left", "7 right", "8 down", "9 up", "0 fire" };
    const uint8_t bits[5] = { FJ_JOY_LEFT, FJ_JOY_RIGHT, FJ_JOY_DOWN, FJ_JOY_UP, 0xf0 };
    for (uint32_t i = 0; i < 5; ++i) x = fj_item(pen, x, 7, (v.type == FJ_VIEW_SINCLAIR_1 ? s1 : s6)[i], v.game & bits[i]);
    fj_line(pen, x, 7, "");
  }
  fj_line(pen, 0, 9, "Leave: Esc on the keyboard, or hold Start on the pad for a second.");
}

void FjPadWin::paintKeys(PicoPen* pen) {
  const uint8_t* t = fj_input_pad_table();
  const uint16_t c = fj_input_pad_controls();
  fj_line(pen, 0, 0, "Joystick type Keys: each control of the pad presses one Spectrum key.");
  fj_line(pen, 0, 1, "Stick up and down: choose a line. Left and right: change its key. A: done.");
  char b[48];
  for (uint32_t i = 0; i < FJ_PAD_KEYS; ++i) {
    const int32_t y = 3 + (int32_t)i;
    pen->printAt(0, y, false, _sel == i ? " > " : "   ");
    int32_t x = fj_item(pen, 3, y, fj_ctl_names[i], c & (1u << i));
    snprintf(b, sizeof(b), "%*s%s", (int)(16 - x), "", fj_pad_key_name(t[i]));
    fj_line(pen, x, y, b);
  }
  pen->printAt(0, 3 + FJ_PAD_KEYS, false, _sel == FJ_PAD_KEYS ? " > " : "   ");
  snprintf(b, sizeof(b), "Set all      < %s >", fj_pad_preset_name(_preset));
  fj_line(pen, 3, 3 + FJ_PAD_KEYS, b);
  fj_line(pen, 0, 16, "Keyboard: the arrows, or a letter, digit, Space or Enter for the key.");
  fj_line(pen, 0, 17, "Leave: A, Esc, or Start held for a second (saved as you leave).");
}
