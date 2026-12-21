// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* FruitJamDownloadWin.h: "Download (WiFi)" in the menu of the Next image (ZX_MENU_WIFI): a search
   line, the results of the zxdb-dl service page by page, the download to /zxspectrum/downloads
   and the offer to load it; when no network is set up, how to set one up, or a join from the
   keyboard. The work runs in the jobs of FruitJamNet.c; poll() follows them from the main loop. */
#pragma once
#include "PicoWin.h"
#include <functional>
#include <stdint.h>

class FjDownloadWin : public PicoWin {
public:
  FjDownloadWin(int32_t x, int32_t y, int32_t w, int32_t h);
  // The window was opened from the menu
  void opened();
  // Open, and a text line (search, network or password) takes the keys
  bool typing() const { return _open && (_mode == INPUT || _mode == JOIN_SSID || _mode == JOIN_PASS); }
  void state(char* out, uint32_t max) const;
  // From the main loop while the menu shows
  void poll();
  // Called with the card path when the user asks to load a download
  void onLoad(std::function<void(const char* path)> load) { _load = load; }
  // Called with the card path when a download has been saved (the lists of the menu show it)
  void onSaved(std::function<void(const char* path)> saved) { _saved = saved; }

private:
  enum Mode : uint8_t { INPUT, LIST, SAVED, JOIN_SSID, JOIN_PASS };
  enum Job : uint8_t { NONE, SEARCH, DOWNLOAD, JOIN };
  std::function<void(const char* path)> _load;
  std::function<void(const char* path)> _saved;
  Mode _mode;
  Job _job;
  bool _open;
  bool _loadable;
  uint8_t _state;      // WiFi state (FJ_WL_*), 0xfd: not asked yet
  int8_t _sel;         // the item chosen in the list
  int32_t _rssi;
  uint32_t _ip;
  uint32_t _page;
  uint32_t _lastStatus;
  uint32_t _lastPaint;
  uint32_t _id;        // the item being downloaded
  uint32_t _joinAt;    // when a join was taken by the ESP (0: none being watched)
  char _line[40];      // the search line (or the network name / password being typed)
  char _ssid[34];      // the network name typed, until the password is given
  char _msg[76];       // the last line: what happened
  char _ver[12];       // the NINA version of the ESP ("" until asked)
  uint8_t _try;        // the try of the job shown
  void status();
  void search(uint32_t page);
  void download();
  bool key(uint8_t keycode, uint8_t ascii);
  void paintAll(class PicoPen* pen);
  void edit(uint8_t ascii, uint32_t max);
};

// For the control port's status ("menu shown typing"): the download window is open in a text line,
// so that a test script may type digits there (in the file lists of the menu 1 is DEL)
bool fj_dlwin_typing();
// For the status of the control port and the menu checks on the board (step6.py): the mode, the job
// and the last line of the window (no network name or password is ever in it)
void fj_dlwin_state(char* out, uint32_t max);
