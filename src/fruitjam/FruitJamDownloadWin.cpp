// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* FruitJamDownloadWin.cpp: "Download (WiFi)" in the menu of the Next image (see the .h).
   Keys: letters and digits type the search, Enter searches; Down and Up choose a result, Enter
   downloads it; Page Down and Page Up (or + and -) go to the next and the last page; after a
   download Enter loads it. Tab: join a network from the keyboard. Esc stops a job that runs, else
   goes back. The name of the network is not shown (only its signal and the address). */
#include "FruitJamDownloadWin.h"
#include "FruitJamNet.h"
#include "FruitJamWifi.h"
#include "PicoPen.h"
#include "pico/time.h"
#include <string.h>
#include <strings.h>
#include <stdio.h>

static uint32_t fj_win_ms() { return to_ms_since_boot(get_absolute_time()); }

// The file types loadFile of the menu knows
static bool fj_win_loadable(const char* path) {
  const char* d = strrchr(path, '.');
  return d && (!strcasecmp(d, ".tap") || !strcasecmp(d, ".tzx") || !strcasecmp(d, ".z80") || !strcasecmp(d, ".nex"));
}

// The window, for fj_dlwin_typing (there is one)
static FjDownloadWin* fj_dlwin;

bool fj_dlwin_typing() { return fj_dlwin && fj_dlwin->typing(); }

void fj_dlwin_state(char* out, uint32_t max) {
  if (fj_dlwin) fj_dlwin->state(out, max);
  else if (max) out[0] = 0;
}

void FjDownloadWin::state(char* out, uint32_t max) const {
  static const char* const modes[] = { "input", "list", "saved", "join_ssid", "join_pass" };
  static const char* const jobs[] = { "none", "search", "download", "join" };
  snprintf(out, max, "dlwin mode %s job %s try %u net_busy %u msg %s", modes[_mode], jobs[_job], (unsigned)fj_net_try(),
    (unsigned)fj_net_busy(), _mode == JOIN_PASS ? "" : _msg);
}

FjDownloadWin::FjDownloadWin(int32_t x, int32_t y, int32_t w, int32_t h) :
  PicoWin(x, y, w, h),
  _mode(INPUT), _job(NONE), _open(false), _loadable(false), _state(0xfd), _sel(0), _rssi(0), _ip(0),
  _page(0), _lastStatus(0), _lastPaint(0), _id(0), _joinAt(0)
{
  _line[0] = _ssid[0] = _msg[0] = _ver[0] = 0;
  _try = 0;
  fj_dlwin = this;
  onKeydown([=](uint8_t keycode, uint8_t modifiers, uint8_t ascii) {
    return key(keycode, ascii);
  });
  onPaint([=](PicoPen* pen) { paintAll(pen); });
}

void FjDownloadWin::opened() {
  _open = true;
  _state = 0xfd;
  if (_mode == SAVED) _mode = fj_net_list()->n ? LIST : INPUT;
  status();
  if (!fj_net_configured() && _state != FJ_WL_CONNECTED && _mode == INPUT && !_line[0]) {
    snprintf(_msg, sizeof(_msg), "No network set up: press Tab to join one");
  }
  repaint();
}

// Ask the ESP how the WiFi is (only when no job waits for it)
void FjDownloadWin::status() {
  _lastStatus = fj_win_ms();
  if (fj_net_busy()) return;
  uint8_t st;
  uint32_t ip;
  int32_t rssi;
  if (!_ver[0] && fj_net_version(_ver, sizeof(_ver))) repaint();
  if (fj_net_status(&st, 0, 0, &ip, &rssi)) {
    if (st != _state || ip != _ip || rssi / 3 != _rssi / 3) repaint();
    _state = st;
    _ip = ip;
    _rssi = rssi;
  }
  else if (_state != FJ_WL_NO_MODULE) {
    _state = FJ_WL_NO_MODULE;
    repaint();
  }
  // The end of a join: joined, or not after 20 s
  if (_joinAt && (_state == FJ_WL_CONNECTED || (int32_t)(_lastStatus - _joinAt) > 20000)) {
    snprintf(_msg, sizeof(_msg), _state == FJ_WL_CONNECTED ? "Joined the network" :
      "Not joined: check the name (capitals count) and the password, Tab");
    _joinAt = 0;
    repaint();
  }
}

void FjDownloadWin::search(uint32_t page) {
  const char* why = 0;
  if (fj_net_search(_line, page, &why)) {
    _job = SEARCH;
    _page = page;
    snprintf(_msg, sizeof(_msg), "Searching...");
  }
  else snprintf(_msg, sizeof(_msg), "Cannot search: %s", why);
  repaint();
}

void FjDownloadWin::download() {
  const FjZxdb* z = fj_net_list();
  if (_sel < 0 || _sel >= z->n) return;
  const char* why = 0;
  _id = z->item[_sel].id;
  if (fj_net_download(_id, 0, &why)) {
    _job = DOWNLOAD;
    snprintf(_msg, sizeof(_msg), "Downloading %s...", z->item[_sel].file);
  }
  else snprintf(_msg, sizeof(_msg), "Cannot download: %s", why);
  repaint();
}

void FjDownloadWin::poll() {
  // The end of a job is taken whether or not the window was opened from the main menu this time
  // (the menu can come back with this window in front, and opened() is not called then)
  const uint32_t now = fj_win_ms();
  if (_job != NONE) {
    if (fj_net_busy()) {
      // The progress, 5 times a second (and a new try of the job)
      if ((_job == DOWNLOAD && now - _lastPaint > 200) || fj_net_try() != _try) {
        _lastPaint = now;
        _try = fj_net_try();
        repaint();
      }
      return;
    }
    const FjNetResult* r = fj_net_result();
    const Job job = _job;
    _try = 0;
    _job = NONE;
    if (job == SEARCH) {
      const FjZxdb* z = fj_net_list();
      if (r->err) snprintf(_msg, sizeof(_msg), "Search failed: %s", r->why ? r->why : "?");
      else if (!z->n) snprintf(_msg, sizeof(_msg), _page ? "No more results" : "Nothing found");
      else snprintf(_msg, sizeof(_msg), "Enter: download%s%s  [type]: only saved, not loadable", z->n == FJ_ZXDB_PAGE ? ", PgDn: more" : "",
        _page ? ", PgUp: back" : "");
      _sel = 0;
      _mode = z->n ? LIST : INPUT;
    }
    else if (job == DOWNLOAD) {
      if (r->err) snprintf(_msg, sizeof(_msg), "Download failed: %s", r->why ? r->why : "?");
      else {
        _loadable = fj_win_loadable(fj_net_saved());
        if (_saved) _saved(fj_net_saved());
        // The path without "/zxspectrum/"
        const char* p = fj_net_saved();
        if (!strncasecmp(p, "/zxspectrum/", 12)) p += 12;
        snprintf(_msg, sizeof(_msg), "Saved %s (%lu bytes)", p, (unsigned long)r->bytes);
        _mode = SAVED;
      }
    }
    else if (job == JOIN) {
      snprintf(_msg, sizeof(_msg), r->err ? "The ESP did not take the network" : "Joining... (saved in wifi.cfg)");
      _joinAt = r->err ? 0 : fj_win_ms() | 1;
    }
    _state = 0xfd;
    status();
    repaint();
    return;
  }
  // The state of the WiFi every 2 seconds (it changes while joining), while the window shows
  if (_open && now - _lastStatus > 2000) status();
}

void FjDownloadWin::edit(uint8_t ascii, uint32_t max) {
  const uint32_t n = strlen(_line);
  if (ascii == '\b' || ascii == 127) {
    if (n) _line[n - 1] = 0;
  }
  else if (ascii >= 32 && ascii < 127 && n + 1 < max && n + 1 < sizeof(_line)) {
    _line[n] = (char)ascii;
    _line[n + 1] = 0;
  }
  repaint();
}

// false: the key was used here
bool FjDownloadWin::key(uint8_t keycode, uint8_t ascii) {
  _open = true;   // the keys come here: the window is in front
  const bool pageDown = keycode == 0x4e || ascii == '+';
  const bool pageUp = keycode == 0x4b || ascii == '-';
  if (_job != NONE) {
    if (ascii == 27) {
      fj_net_abort();
      snprintf(_msg, sizeof(_msg), "Stopping...");
      repaint();
    }
    return false;
  }
  if (ascii == '\t') {
    _mode = JOIN_SSID;
    _line[0] = 0;
    snprintf(_msg, sizeof(_msg), "Type the name of the network, then Enter (Esc: back)");
    repaint();
    return false;
  }
  switch (_mode) {
    case JOIN_SSID:
    case JOIN_PASS:
      if (ascii == 27) {
        _mode = INPUT;
        _line[0] = _ssid[0] = 0;
        _msg[0] = 0;
        repaint();
        return false;
      }
      if (ascii == 13) {
        if (_mode == JOIN_SSID) {
          if (!_line[0]) return false;
          strcpy(_ssid, _line);
          _line[0] = 0;
          _mode = JOIN_PASS;
          snprintf(_msg, sizeof(_msg), "Type the password, then Enter (none: just Enter)");
        }
        else {
          const char* why = 0;
          int r = fj_net_save(_ssid, _line);
          if (r == 0 && fj_net_join(_ssid, _line, &why)) {
            _job = JOIN;
            snprintf(_msg, sizeof(_msg), "Joining...");
          }
          else snprintf(_msg, sizeof(_msg), r ? "Cannot write wifi.cfg" : "Cannot join: %s", why ? why : "?");
          memset(_line, 0, sizeof(_line));
          memset(_ssid, 0, sizeof(_ssid));
          _mode = INPUT;
        }
        repaint();
        return false;
      }
      if (ascii == 129 || ascii == 128 || ascii == 130 || ascii == 131) return false;
      edit(ascii, _mode == JOIN_SSID ? 33 : 40);
      return false;
    case SAVED:
      if (ascii == 13 && _loadable) {
        if (_load) _load(fj_net_saved());
        _mode = LIST;
        snprintf(_msg, sizeof(_msg), "Loading %s", fj_net_saved());
        repaint();
        return false;
      }
      if (ascii == 27) {
        _mode = LIST;
        _msg[0] = 0;
        repaint();
        return false;
      }
      _mode = LIST;
      break;
    default:
      break;
  }
  const FjZxdb* z = fj_net_list();
  if (pageDown && z->n == FJ_ZXDB_PAGE && _line[0]) { search(_page + 1); return false; }
  if (pageUp && _page && _line[0]) { search(_page - 1); return false; }
  if (_mode == LIST) {
    if (ascii == 130) { if (_sel + 1 < z->n) ++_sel; repaint(); return false; }
    if (ascii == 131) { if (_sel > 0) --_sel; else _mode = INPUT; repaint(); return false; }
    if (ascii == 13 || ascii == 128) { download(); return false; }
    if (ascii >= 32 && ascii < 127) { _mode = INPUT; edit(ascii, sizeof(_line)); return false; }
    if (ascii == '\b') { _mode = INPUT; edit(ascii, sizeof(_line)); return false; }
  }
  else {
    if (ascii == 13) {
      if (_line[0]) search(0);
      return false;
    }
    if (ascii == 130 && z->n) { _mode = LIST; _sel = 0; repaint(); return false; }
    if ((ascii >= 32 && ascii < 127) || ascii == '\b') { edit(ascii, sizeof(_line)); return false; }
  }
  // Esc and Left go back: the window is closed
  if (ascii == 27 || ascii == 129) _open = false;
  return true;
}

void FjDownloadWin::paintAll(PicoPen* pen) {
  _open = true;   // painted: the window is in front
  pen->clear();
  const int32_t w = ww();
  char t[24];
  // The WiFi
  const char* s;
  switch (_state) {
    case 0xfd: s = "asking the ESP..."; break;
    case FJ_WL_CONNECTED: s = 0; break;
    case FJ_WL_NO_MODULE: s = fj_net_busy() ? "busy" : "the ESP does not answer"; break;
    default: s = fj_net_state_name(_state); break;
  }
  if (s) pen->printAtF(0, 0, false, "WiFi: %s%s", s, fj_net_configured() ? "" : " (no network in /zxspectrum/wifi.cfg)");
  else {
    snprintf(t, sizeof(t), "%u.%u.%u.%u", (unsigned)(_ip & 255), (unsigned)((_ip >> 8) & 255), (unsigned)((_ip >> 16) & 255), (unsigned)(_ip >> 24));
    pen->printAtF(0, 0, false, "WiFi: connected, signal %ld dBm, address %s", (long)_rssi, t);
  }
  pen->printAtF(0, 1, false, "Service: %s:%u  (saved in tapes/downloads and so on)", fj_net_host(), (unsigned)fj_net_port());
  // NINA before 3.2.0 can lose a piece of a download (nina-fw issue 73): the GET is sent again
  // (read by hand: sscanf would bring in 364 bytes of RAM for the C library's locale)
  unsigned va = 0, vb = 0;
  const char* v = _ver;
  while (*v >= '0' && *v <= '9') va = va * 10 + (unsigned)(*v++ - '0');
  if (*v == '.') ++v;
  while (*v >= '0' && *v <= '9') vb = vb * 10 + (unsigned)(*v++ - '0');
  if (_ver[0] >= '0' && _ver[0] <= '9' && (va < 3 || (va == 3 && vb < 2))) {
    pen->printAtF(0, 2, false, "NINA %s: downloads may need retries; 3.2 or later is better", _ver);
  }
  // The line being typed
  const bool typing = _mode == INPUT || _mode == JOIN_SSID || _mode == JOIN_PASS;
  const char* prompt = _mode == JOIN_SSID ? "Network: " : _mode == JOIN_PASS ? "Password:" : "Search:  ";
  char shown[sizeof(_line)];
  const uint32_t n = strlen(_line);
  for (uint32_t i = 0; i <= n; ++i) shown[i] = _mode == JOIN_PASS && i < n ? '*' : _line[i];
  pen->printAtF(0, 3, false, "%s %s%s", prompt, shown, typing && _job == NONE ? "_" : "");
  if (!fj_net_configured() && _state != FJ_WL_CONNECTED) {
    pen->printAtF(0, 4, false, "Set up: Tab here, or ssid=<name> and pass=<password> in wifi.cfg,");
    pen->printAtF(0, 5, false, "or \"wifi join <name> <password> save\" on the control port");
  }
  else pen->printAtF(0, 4, false, "Enter: search  Up/Down: choose  PgUp/PgDn: pages  Tab: join a network");
  // The results
  const FjZxdb* z = fj_net_list();
  for (int32_t i = 0; i < z->n && i < FJ_ZXDB_PAGE; ++i) {
    const FjZxdbItem* it = &z->item[i];
    const bool sel = _mode != INPUT && i == _sel;
    PicoPen row(pen, 0, 6 + i, w, 1);
    row.setAttr(sel ? 1 : 0);
    const char* m = it->machine == '1' ? "128K" : it->machine == '4' ? "48K" : "";
    char year[8] = "";
    if (it->year) snprintf(year, sizeof(year), "%u", (unsigned)it->year);
    // The type; in brackets when the emulator cannot load it (zip, dsk, trd...: only saved)
    const char* d = strrchr(it->file, '.');
    char ext[8];
    snprintf(ext, sizeof(ext), fj_win_loadable(it->file) ? "%.4s" : "[%.4s]", d ? d + 1 : "?");
    row.printAtF(0, 0, false, "%c %-40.40s %-4s %-4s %7lu %s", sel ? '>' : ' ', it->title, year, m, (unsigned long)it->size, ext);
  }
  // Where the list is, or the progress
  if (_job == DOWNLOAD) {
    uint32_t b;
    int32_t total;
    fj_net_progress(&b, &total);
    char again[20] = "";
    if (fj_net_try() > 1) snprintf(again, sizeof(again), "  retry %u of %u", (unsigned)fj_net_try(), (unsigned)FJ_NET_TRIES);
    if (total > 0) pen->printAtF(0, 16, false, "%lu of %ld bytes (%lu%%)  Esc: stop%s", (unsigned long)b, (long)total, (unsigned long)(b * 100ull / (uint32_t)total), again);
    else pen->printAtF(0, 16, false, "%lu bytes  Esc: stop%s", (unsigned long)b, again);
  }
  else if (_mode == SAVED) {
    pen->printAtF(0, 16, false, "%.*s", (int)w, _msg);
  }
  else if (z->n) {
    pen->printAtF(0, 16, false, "\"%s\" page %lu, results %lu-%lu%s", fj_net_list_term(), (unsigned long)(fj_net_list_page() + 1),
      (unsigned long)(fj_net_list_page() * FJ_ZXDB_PAGE + 1), (unsigned long)(fj_net_list_page() * FJ_ZXDB_PAGE + z->n),
      z->n == FJ_ZXDB_PAGE ? " (more)" : "");
  }
  if (_mode == SAVED) pen->printAtF(0, 17, false, "%s", _loadable ? "Enter: load it" : "The emulator cannot load this type (only saved)");
  else if (_job == SEARCH && fj_net_try() > 1) pen->printAtF(0, 17, false, "%s retry %u of %u", _msg, (unsigned)fj_net_try(), (unsigned)FJ_NET_TRIES);
  else pen->printAtF(0, 17, false, "%.*s", (int)w, _msg);
}
