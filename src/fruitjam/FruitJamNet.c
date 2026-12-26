// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* FruitJamNet.c: WiFi and downloads in the Next image (FJ_WIFI).

   A job (join, scan, resolve, HTTP GET) runs in steps from the main loop: a command the ESP answers
   at once is sent and read in the same step (at most 50 ms of waiting); a command the ESP works on
   (finding a host, connecting, scanning, joining) is sent, and its reply is read in a later round
   of the main loop once the ready line says it is there. So the main loop never stops for long
   (the 3 second check of main.cpp). The body of a reply goes to the card, to the list of results,
   or is only counted. A partial file is removed when a download fails.

   wifi.cfg in /zxspectrum holds the network and the service (lines ssid=, pass=, host=, port=).
   The password is read from it only to send it to the ESP and is not kept in the RAM. */
// FJ_NET_DIAG=1 (a measuring build, not the release): checks the test data of test/net/server.py
// as it comes, "wifi pace", the diag line of "wifi stats", and partial files are kept
#ifndef FJ_NET_DIAG
#define FJ_NET_DIAG 0
#endif
#include "FruitJamNet.h"
#include "FruitJamNetWire.h"
#include "FruitJamRemote.h"
#include "FruitJamWifi.h"
#include "ff.h"
#include "pico/time.h"
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>

#define FJ_NET_CFG "/zxspectrum/wifi.cfg"
#define FJ_NET_DIR "/zxspectrum/downloads"

// The folder of a download: in the folder of the menu's list for its type (so the lists show it),
// else /zxspectrum/downloads
static const char* fj_net_folder(const char* name) {
  const char* d = strrchr(name, '.');
  if (d && (!strcasecmp(d, ".tap") || !strcasecmp(d, ".tzx"))) return "/zxspectrum/tapes/downloads";
  if (d && !strcasecmp(d, ".z80")) return "/zxspectrum/snapshots/downloads";
  if (d && !strcasecmp(d, ".nex")) return "/zxspectrum/nex/downloads";
  return FJ_NET_DIR;
}
#define FJ_NET_HOST "zxdb.remysharp.com"
#ifndef FJ_NET_CHUNK
#define FJ_NET_CHUNK 2048
#endif
// The largest download from the service (a .nex of the Next can be big), the largest file of
// "wifi get" (a card image: what the length parser takes, below the 4 GB of FAT32; a full card
// ends it with "cannot write") and the largest list reply
#define FJ_NET_MAX_FILE (8u * 1024u * 1024u)
#define FJ_NET_MAX_GET 1000000000u
#define FJ_NET_MAX_LIST 8192u
// Waiting for the reply of a quick command
#define FJ_NET_QUICK_US 50000

enum {
  J_IDLE, J_JOIN_REPLY, J_SCAN_REPLY, J_SCAN_POLL, J_DNS_REPLY, J_START, J_SOCKET, J_CONN_REPLY,
  J_CONN_POLL, J_SEND, J_SENT_POLL, J_RECV, J_RESOLVED, J_JOIN_RESET
};

// The ESP and the codec share the reset line (FruitJamAudio.cpp)
void fruitJamAudioResetShared(void);

typedef struct {
  uint8_t kind;        // FJ_NET_* of the job running, FJ_NET_NONE when idle
  uint8_t st;          // J_*
  uint8_t sink;        // FJ_NET_COUNT, FJ_NET_FILE or FJ_NET_LIST
  uint8_t sock;        // 255: none
  uint8_t pending;     // the command whose reply is awaited (0: none)
  uint8_t pendingFlags;
  uint8_t drain;       // a reply that came too late, to be read and dropped
  uint8_t ended;       // a job ended (for fj_net_ended)
  uint8_t abort;       // stop asked
  uint8_t leave;       // leave the network asked
  uint8_t fileOpen;
  uint8_t autoJoin;    // join from wifi.cfg once the ESP is up
  uint8_t configured;  // wifi.cfg has an ssid
  uint8_t scanTries;
  uint8_t joinSent;    // a join was sent since the ESP was last reset
  uint8_t tries;       // of the GET running
  uint16_t port;       // of this job
  uint16_t cfgPort;    // of the service
  uint32_t ip;
  uint32_t t0;         // the start of the job (ms)
  uint32_t until;      // the time limit of this step (ms)
  uint32_t tData;      // the last data (ms)
  uint32_t drainUntil;
  uint32_t bootMs;
  uint32_t page;
  uint32_t jobs;
  uint32_t totalBytes;
  int reply;           // the number of parameters of the reply (or an error)
  FjHttpHeader header;
  FjNetResult res;
  char host[48];       // the host of this job
  char cfgHost[48];    // the host of the service
  char path[100];      // the path of this job's request
  char file[80];       // the card path of the download
  char term[24];       // the last search
} FjNetJob;

static FjNetJob J;
static FjHttp fj_http;
static FjZxdb fj_list;

// The NINA version of the ESP as major * 100 + minor (3.4.0: 304), 0 while not known. Asked once
// the ESP has started; a version not known is taken as an old one (3.1.0, the first Fruit Jams)
static uint16_t fj_nina_num;
static uint8_t fj_nina_asks;
static uint32_t fj_nina_ask_ms;

static uint16_t fj_net_vnum(const char* v) {
  // Read by hand: sscanf would bring in 364 bytes of RAM for the C library's locale
  unsigned a = 0, b = 0;
  if (*v < '0' || *v > '9') return 0;
  while (*v >= '0' && *v <= '9' && a < 600) a = a * 10 + (unsigned)(*v++ - '0');
  if (*v == '.') ++v;
  while (*v >= '0' && *v <= '9' && b < 100) b = b * 10 + (unsigned)(*v++ - '0');
  if (b > 99) b = 99;
  return (uint16_t)(a * 100 + b);
}

uint32_t fj_net_nina_num(void) { return fj_nina_num; }

static uint32_t fj_ms(void) { return to_ms_since_boot(get_absolute_time()); }

static uint8_t* fj_net_buf(uint32_t* size) {
  return fj_control_net_buffer(size);
}

// ---- The ESP

// A command the ESP answers at once; a reply that does not come in time is dropped later
static int fj_net_quick_wait(uint8_t cmd, const FjNinaParam* in, int nin, uint8_t* out, uint32_t max, uint32_t flags, uint32_t us) {
  int r = fj_nina_send(cmd, in, nin, flags, us);
  if (r < 0) return r;
  r = fj_nina_recv(cmd, out, max, flags, us);
  if (r == FJ_NINA_EBUSY) {
    J.drain = cmd;
    J.drainUntil = fj_ms() + 10000;
  }
  return r;
}

static int fj_net_quick(uint8_t cmd, const FjNinaParam* in, int nin, uint8_t* out, uint32_t max, uint32_t flags) {
  return fj_net_quick_wait(cmd, in, nin, out, max, flags, FJ_NET_QUICK_US);
}

// The first byte of parameter 0 of a reply (-1 when there is none)
static int fj_net_byte0(const uint8_t* out, int count) {
  uint32_t l;
  const uint8_t* p = count > 0 ? fj_nina_param(out, count, 0, &l) : 0;
  return p && l ? p[0] : -1;
}

// A number of 1 or 2 bytes, low byte first
static int fj_net_u16(const uint8_t* out, int count) {
  uint32_t l;
  const uint8_t* p = count > 0 ? fj_nina_param(out, count, 0, &l) : 0;
  if (!p || !l) return -1;
  return l > 1 ? p[0] | (p[1] << 8) : p[0];
}

static bool fj_net_can_ask(void) {
  // A command of the remote control port on its way (FruitJamRemote.c): its reply first
  if (!fj_remote_settle(FJ_NET_QUICK_US)) return false;
  return !J.pending && !J.drain;
}

// ---- For FruitJamRemote.c (FruitJamNetWire.h)

bool fj_net_wire_free(void) { return !J.pending && !J.drain; }

static bool fj_net_drain(uint32_t now) {
  if (!J.drain) return false;
  if (fj_nina_ready()) {
    fj_nina_recv(J.drain, 0, 0, J.drain == FJ_NINA_GET_DATABUF_TCP ? FJ_NINA_OUT16 : 0, 1000);
    J.drain = 0;
  }
  else if ((int32_t)(now - J.drainUntil) > 0) J.drain = 0;
  return true;
}

void fj_net_wire_pump(void) { fj_net_drain(fj_ms()); }

void fj_net_wire_late(uint8_t cmd) {
  J.drain = cmd;
  J.drainUntil = fj_ms() + 10000;
}

int fj_net_wire(uint8_t cmd, const FjNinaParam* in, int nin, uint8_t* out, uint32_t max, uint32_t flags, uint32_t us) {
  return fj_net_quick_wait(cmd, in, nin, out, max, flags, us);
}

// Send a command the ESP works on; its reply is read in the poll, then the job goes to state next
static bool fj_net_ask(uint8_t cmd, const FjNinaParam* in, int nin, uint32_t flags, uint8_t next, uint32_t ms) {
  if (fj_nina_send(cmd, in, nin, flags, FJ_NET_QUICK_US) < 0) return false;
  J.pending = cmd;
  J.pendingFlags = (uint8_t)flags;
  J.st = next;
  J.until = fj_ms() + ms;
  return true;
}

// ---- The end of a job

static void fj_net_finish(int err, const char* why) {
  // An empty body is no file (the service answers some ids so: 92277 gave 200 and 0 bytes)
  if (!err && J.kind == FJ_NET_GET && J.sink == FJ_NET_FILE && fj_http.body == 0) {
    err = -1;
    why = "the server sent an empty file";
  }
  if (J.st == J_JOIN_RESET) {
    // The name and the password of the join wait there
    uint32_t size;
    uint8_t* b = fj_net_buf(&size);
    if (b) memset(b, 0, 100);
  }
  if (J.sock != 255) {
    if (!J.pending) {
      uint8_t o[8];
      const FjNinaParam p = { &J.sock, 1 };
      fj_net_quick(FJ_NINA_STOP_CLIENT_TCP, &p, 1, o, sizeof(o), 0);
    }
    J.sock = 255;
  }
  if (J.fileOpen) {
    FIL* f = (FIL*)fj_control_net_file();
    if (f) f_close(f);
    J.fileOpen = 0;
#if !FJ_NET_DIAG
    if (err) f_unlink(J.file);
#endif
  }
  if (J.sink == FJ_NET_LIST) fj_zxdb_end(&fj_list);
  if (err && J.sink == FJ_NET_LIST) fj_list.n = 0;
  J.res.kind = J.kind;
  J.res.sink = J.sink;
  J.res.err = (int8_t)(err < 0 ? err : (err ? -1 : 0));
  J.res.why = err ? why : 0;
  J.res.status = fj_http.status;
  J.res.chunked = fj_http.chunked;
  J.res.length = fj_http.length;
  J.res.bytes = fj_http.body;
  J.res.ms = fj_ms() - J.t0;
  J.res.tries = J.tries;
  J.totalBytes += fj_http.body;
  J.kind = FJ_NET_NONE;
  J.st = J_IDLE;
  J.ended = 1;
  // A reply still on its way is read and dropped when it comes
  if (J.pending) {
    J.drain = J.pending;
    J.drainUntil = fj_ms() + 20000;
    J.pending = 0;
  }
}

#if FJ_NET_DIAG
extern char fj_net_diag[];
// The test data of test/net/server.py (/t/len/<n>), checked as it comes
static uint32_t fj_dx, fj_dpos, fj_dbad;
static struct { uint32_t body, avail, want, got; } fj_dring[8];
static uint32_t fj_dn;
static void fj_diag_read(uint32_t body, uint32_t avail, uint32_t want, uint32_t got) {
  fj_dring[fj_dn & 7].body = body; fj_dring[fj_dn & 7].avail = avail;
  fj_dring[fj_dn & 7].want = want; fj_dring[fj_dn & 7].got = got; ++fj_dn;
}
static void fj_diag_check(const uint8_t* p, uint32_t n) {
  if (fj_dbad || fj_http.length <= 0) return;
  if (fj_dpos == 0 && fj_dx == 0) fj_dx = (uint32_t)fj_http.length * 2654435761u + 12345u;
  for (uint32_t i = 0; i < n; ++i) {
    fj_dx = fj_dx * 1103515245u + 12345u;
    if (p[i] != ((fj_dx >> 16) & 0xff)) {
      fj_dbad = 1;
      int k = snprintf(fj_net_diag, 200, "bad at %lu (read at %lu+%lu) reads:", (unsigned long)(fj_dpos + i), (unsigned long)fj_dpos, (unsigned long)n);
      for (uint32_t m = fj_dn > 6 ? fj_dn - 6 : 0; m < fj_dn && k < 180; ++m)
        k += snprintf(fj_net_diag + k, 200 - k, " %lu/%lu/%lu/%lu", (unsigned long)fj_dring[m & 7].body, (unsigned long)fj_dring[m & 7].avail,
          (unsigned long)fj_dring[m & 7].want, (unsigned long)fj_dring[m & 7].got);
      return;
    }
  }
  fj_dpos += n;
}
#endif

static int fj_net_sink(void* ctx, const uint8_t* p, uint32_t n) {
  (void)ctx;
#if FJ_NET_DIAG
  if (J.sink == FJ_NET_COUNT) fj_diag_check(p, n);
#endif
  J.res.crc = fj_control_crc(J.res.crc, p, n);
  if (J.sink == FJ_NET_FILE) {
    FIL* f = (FIL*)fj_control_net_file();
    UINT w = 0;
    if (!f || f_write(f, p, n, &w) != FR_OK || w != n) return -1;
  }
  else if (J.sink == FJ_NET_LIST) {
    fj_zxdb_feed(&fj_list, p, n);
  }
  return 0;
}

static bool fj_net_begin(uint8_t kind, const char** why) {
  if (J.kind != FJ_NET_NONE) { *why = "busy"; return false; }
  if (!fj_net_can_ask()) { *why = "the ESP is busy"; return false; }
  uint32_t size;
  if (!fj_net_buf(&size)) { *why = "the control port is busy"; return false; }
  memset(&J.res, 0, sizeof(J.res));
  J.res.length = -1;
  fj_http_init(&fj_http, fj_net_sink, 0, 0, 0);
#if FJ_NET_DIAG
  fj_dx = fj_dpos = fj_dbad = fj_dn = 0;
#endif
  J.kind = kind;
  J.sink = FJ_NET_COUNT;
  J.sock = 255;
  J.abort = 0;
  J.ended = 0;
  J.t0 = fj_ms();
  J.tries = 1;
  J.autoJoin = 0;
  ++J.jobs;
  return true;
}

// ---- wifi.cfg

char* fj_net_cfg_value(char* t, const char* key) {
  const size_t k = strlen(key);
  for (char* l = t; l && *l;) {
    char* e = strchr(l, '\n');
    if (!strncmp(l, key, k) && l[k] == '=') {
      char* v = l + k + 1;
      return v;
    }
    l = e ? e + 1 : 0;
  }
  return 0;
}

void fj_net_copy_line(char* out, uint32_t max, const char* v) {
  uint32_t o = 0;
  if (v) {
    while (*v && *v != '\n' && *v != '\r' && o + 1 < max) out[o++] = *v++;
  }
  out[o] = 0;
}

// Read wifi.cfg; ssid and pass may be 0. The host and port go to the settings.
static bool fj_net_cfg_read(char* ssid, uint32_t ssidMax, char* pass, uint32_t passMax) {
  FIL* f = (FIL*)fj_control_net_file();
  if (!f) return false;
  char t[200];
  UINT n = 0;
  ++fj_private_ok;
  const FRESULT o = f_open(f, FJ_NET_CFG, FA_READ);
  --fj_private_ok;
  if (o != FR_OK) return false;
  f_read(f, t, sizeof(t) - 1, &n);
  f_close(f);
  t[n] = 0;
  char s[34];
  fj_net_copy_line(s, sizeof(s), fj_net_cfg_value(t, "ssid"));
  J.configured = s[0] != 0;
  if (ssid) fj_net_copy_line(ssid, ssidMax, fj_net_cfg_value(t, "ssid"));
  if (pass) fj_net_copy_line(pass, passMax, fj_net_cfg_value(t, "pass"));
  char h[48];
  fj_net_copy_line(h, sizeof(h), fj_net_cfg_value(t, "host"));
  if (h[0]) strcpy(J.cfgHost, h);
  fj_net_copy_line(h, sizeof(h), fj_net_cfg_value(t, "port"));
  if (h[0]) {
    const long p = strtol(h, 0, 10);
    if (p > 0 && p < 65536) J.cfgPort = (uint16_t)p;
  }
  memset(t, 0, sizeof(t));
  memset(s, 0, sizeof(s));
  return true;
}

int fj_net_save(const char* ssid, const char* pass) {
  char s[34], p[66];
  s[0] = p[0] = 0;
  if (!ssid) fj_net_cfg_read(s, sizeof(s), p, sizeof(p));
  else {
    fj_net_copy_line(s, sizeof(s), ssid);
    fj_net_copy_line(p, sizeof(p), pass);
  }
  FIL* f = (FIL*)fj_control_net_file();
  if (!f) return FR_LOCKED;
  char t[200];
  const int n = snprintf(t, sizeof(t), "ssid=%s\npass=%s\nhost=%s\nport=%u\n", s, p, J.cfgHost, (unsigned)J.cfgPort);
  memset(s, 0, sizeof(s));
  memset(p, 0, sizeof(p));
  ++fj_private_ok;
  FRESULT r = f_open(f, FJ_NET_CFG, FA_CREATE_ALWAYS | FA_WRITE);
  --fj_private_ok;
  if (r == FR_OK) {
    UINT w = 0;
    r = f_write(f, t, (UINT)n, &w);
    f_close(f);
    if (r == FR_OK && w != (UINT)n) r = FR_DISK_ERR;
  }
  memset(t, 0, sizeof(t));
  if (r == FR_OK) J.configured = ssid ? ssid[0] != 0 : J.configured;
  return r;
}

bool fj_net_configured(void) { return J.configured; }
const char* fj_net_host(void) { return J.cfgHost; }
uint16_t fj_net_port(void) { return J.cfgPort; }

void fj_net_set_host(const char* host, uint16_t port) {
  fj_net_copy_line(J.cfgHost, sizeof(J.cfgHost), host && host[0] ? host : FJ_NET_HOST);
  J.cfgPort = port ? port : 80;
}

void fj_net_boot(void) {
  strcpy(J.cfgHost, FJ_NET_HOST);
  J.cfgPort = 80;
  J.sock = 255;
  J.bootMs = fj_ms();
  fj_net_cfg_read(0, 0, 0, 0);
  J.autoJoin = J.configured;
  fj_remote_boot();
}

// ---- Jobs

#if FJ_NET_DIAG
// "wifi joinreset 0|1" of the measuring build: 0 = no reset of the ESP before a second join
uint32_t fj_net_join_reset = 1;
#endif

static bool fj_net_join_send(const char* ssid, const char* pass) {
  J.joinSent = 1;
  const FjNinaParam p[2] = { { ssid, (uint16_t)strlen(ssid) }, { pass, (uint16_t)strlen(pass) } };
  if (pass[0]) return fj_net_ask(FJ_NINA_SET_PASSPHRASE, p, 2, 0, J_JOIN_REPLY, 8000);
  return fj_net_ask(FJ_NINA_SET_NET, p, 1, 0, J_JOIN_REPLY, 8000);
}

// The reset before a second join: below NINA 3.4.0, and while the version is not known
static bool fj_net_join_resets(void) { return fj_nina_num < 304; }

bool fj_net_join(const char* ssid, const char* pass, const char** why) {
  if (!ssid || !ssid[0] || strlen(ssid) > 32 || strlen(pass) > 63) { *why = "ssid of 1-32 and password of 0-63 characters"; return false; }
  if (!fj_net_begin(FJ_NET_JOIN, why)) return false;
#if FJ_NET_DIAG
  if (J.joinSent && fj_net_join_reset && fj_net_join_resets()) {
#else
  if (J.joinSent && fj_net_join_resets()) {
#endif
    // After a join that failed (a wrong password) NINA 3.1 takes no other network until it is
    // reset: so the ESP is reset first, and the join is sent from the poll once it is up again.
    // NINA 3.4.0 stops a running connection attempt itself before a join (nina-fw PR 85):
    // measured, a wrong password then the right one joins without the reset (and the sound of
    // the codec, on the same reset line, does not stop for a second).
    // The name and the password wait in the network buffer (no upload or bench while a job runs).
    uint32_t size;
    char* b = (char*)fj_net_buf(&size);
    strcpy(b, ssid);
    strcpy(b + 34, pass);
    fruitJamAudioResetShared();
    fj_remote_esp_reset();
    J.joinSent = 0;
    J.st = J_JOIN_RESET;
    J.until = fj_ms() + 8000;
    return true;
  }
  if (!fj_net_join_send(ssid, pass)) {
    fj_net_finish(-1, "the ESP does not answer");
    *why = "the ESP does not answer";
    return false;
  }
  return true;
}

bool fj_net_join_cfg(const char** why) {
  char s[34], p[66];
  bool ok = false;
  if (!fj_net_cfg_read(s, sizeof(s), p, sizeof(p)) || !s[0]) *why = "no network in wifi.cfg";
  else ok = fj_net_join(s, p, why);
  memset(s, 0, sizeof(s));
  memset(p, 0, sizeof(p));
  return ok;
}

bool fj_net_scan(const char** why) {
  if (!fj_net_begin(FJ_NET_SCAN, why)) return false;
  if (!fj_net_ask(FJ_NINA_START_SCAN_NETWORKS, 0, 0, 0, J_SCAN_REPLY, 12000)) {
    fj_net_finish(-1, "the ESP does not answer");
    *why = "the ESP does not answer";
    return false;
  }
  return true;
}

static bool fj_net_numeric(const char* h, uint32_t* ip) {
  uint32_t v = 0, part = 0, dots = 0, digits = 0;
  for (; *h; ++h) {
    if (*h == '.') {
      if (!digits || part > 255 || ++dots > 3) return false;
      v |= part << (8 * (dots - 1));
      part = 0;
      digits = 0;
    }
    else if (*h >= '0' && *h <= '9') {
      part = part * 10 + (*h - '0');
      if (++digits > 3) return false;
    }
    else return false;
  }
  if (dots != 3 || !digits || part > 255) return false;
  *ip = v | (part << 24);
  return true;
}

// Find the host (J.host): a number, or a question to the ESP
static bool fj_net_find_host(void) {
  if (fj_net_numeric(J.host, &J.ip)) {
    J.st = J.kind == FJ_NET_RESOLVE ? J_RESOLVED : J_SOCKET;
    return true;
  }
  const FjNinaParam p = { J.host, (uint16_t)strlen(J.host) };
  return fj_net_ask(FJ_NINA_REQ_HOST_BY_NAME, &p, 1, 0, J_DNS_REPLY, 12000);
}

static bool fj_net_connected(void) {
  uint8_t o[8];
  const int r = fj_net_quick(FJ_NINA_GET_CONN_STATUS, 0, 0, o, sizeof(o), 0);
  return r > 0 && fj_net_byte0(o, r) == FJ_WL_CONNECTED;
}

bool fj_net_resolve(const char* host, const char** why) {
  if (!host || !host[0] || strlen(host) >= sizeof(J.host)) { *why = "a host name of 1-47 characters"; return false; }
  if (!fj_net_begin(FJ_NET_RESOLVE, why)) return false;
  strcpy(J.host, host);
  if (!fj_net_connected()) { fj_net_finish(-1, "WiFi not connected"); *why = "WiFi not connected"; return false; }
  if (!fj_net_find_host()) { fj_net_finish(-1, "the ESP does not answer"); *why = "the ESP does not answer"; return false; }
  return true;
}

static bool fj_net_get_start(const char* host, uint16_t port, const char* path, const char** why) {
  if (!host || !host[0] || strlen(host) >= sizeof(J.host)) { *why = "a host name of 1-47 characters"; return false; }
  if (!path || path[0] != '/' || strlen(path) >= sizeof(J.path)) { *why = "a path that starts with / (at most 99 characters)"; return false; }
  for (const char* s = path; *s; ++s) {
    if (*s <= ' ' || *s == 127) { *why = "no spaces in the path"; return false; }
  }
  strcpy(J.host, host);
  strcpy(J.path, path);
  J.port = port ? port : 80;
  J.st = J_START;
  return true;
}

// Open the card file for a download: a safe name in folder, a number added when it is there
static bool fj_net_open_file(const char* folder, const char* name, const char** why) {
  FIL* f = (FIL*)fj_control_net_file();
  if (!f) { *why = "the control port is busy"; return false; }
  char safe[64];
  fj_safe_name(name, safe, sizeof(safe));
  if (!folder) folder = fj_net_folder(safe);
  // The folder and the one above it (inside /zxspectrum only, see FruitJamFsGuard.c)
  char up[64];
  const char* slash = strrchr(folder, '/');
  if (slash && (uint32_t)(slash - folder) < sizeof(up)) {
    memcpy(up, folder, slash - folder);
    up[slash - folder] = 0;
    f_mkdir(up);
  }
  f_mkdir(folder);
  for (uint32_t k = 1; k < 100; ++k) {
    char n[64];
    if (k == 1) strcpy(n, safe);
    else fj_numbered_name(safe, k, n, sizeof(n));
    snprintf(J.file, sizeof(J.file), "%s/%s", folder, n);
    const FRESULT r = f_open(f, J.file, FA_CREATE_NEW | FA_WRITE);
    if (r == FR_OK) {
      J.fileOpen = 1;
      return true;
    }
    if (r != FR_EXIST) { *why = "cannot write the card"; return false; }
  }
  *why = "too many files of that name";
  return false;
}

bool fj_net_get(const char* host, uint16_t port, const char* path, const char* file, FjHttpHeader header, const char** why) {
  if (!fj_net_begin(FJ_NET_GET, why)) return false;
  if (!fj_net_get_start(host, port, path, why)) { fj_net_finish(-1, *why); return false; }
  fj_http.header = header;
  fj_http.maxBody = FJ_NET_MAX_GET;
  if (file) {
    // The card file: inside /zxspectrum only, with a safe name in the folder given
    const char* slash = strrchr(file, '/');
    char folder[64];
    if (slash && (uint32_t)(slash - file) < sizeof(folder)) {
      memcpy(folder, file, slash - file);
      folder[slash - file] = 0;
    }
    else strcpy(folder, FJ_NET_DIR);
    if (strncasecmp(folder, "/zxspectrum", 11) || strstr(folder, "..")) { fj_net_finish(-1, "only inside /zxspectrum"); *why = "only inside /zxspectrum"; return false; }
    if (!fj_net_open_file(folder, slash ? slash + 1 : file, why)) { fj_net_finish(-1, *why); return false; }
    J.sink = FJ_NET_FILE;
  }
  return true;
}

bool fj_net_search(const char* term, uint32_t page, const char** why) {
  char t[sizeof(J.term)];
  fj_zxdb_term(term ? term : "", t, sizeof(t));
  if (!t[0]) { *why = "a search term"; return false; }
  if (page > 999) { *why = "page 0-999"; return false; }
  if (!fj_net_begin(FJ_NET_GET, why)) return false;
  char path[64];
  snprintf(path, sizeof(path), "/v2/?s=%s&p=%lu", t, (unsigned long)page);
  if (!fj_net_get_start(J.cfgHost, J.cfgPort, path, why)) { fj_net_finish(-1, *why); return false; }
  fj_zxdb_init(&fj_list);
  strcpy(J.term, t);
  J.page = page;
  fj_http.maxBody = FJ_NET_MAX_LIST;
  J.sink = FJ_NET_LIST;
  return true;
}

bool fj_net_download(uint32_t id, const char* name, const char** why) {
  if (!id) { *why = "an id"; return false; }
  if (!name) {
    for (uint32_t i = 0; i < fj_list.n; ++i) {
      if (fj_list.item[i].id == id) name = fj_list.item[i].file;
    }
    if (!name) { *why = "not in the last list: search first, or give a name"; return false; }
  }
  if (!fj_net_begin(FJ_NET_GET, why)) return false;
  char path[32];
  snprintf(path, sizeof(path), "/v2/get/%lu", (unsigned long)id);
  if (!fj_net_get_start(J.cfgHost, J.cfgPort, path, why)) { fj_net_finish(-1, *why); return false; }
  fj_http.maxBody = FJ_NET_MAX_FILE;
  if (!fj_net_open_file(0, name, why)) { fj_net_finish(-1, *why); return false; }
  J.sink = FJ_NET_FILE;
  return true;
}

void fj_net_abort(void) {
  if (J.kind != FJ_NET_NONE) J.abort = 1;
}

void fj_net_leave(void) {
  if (J.kind != FJ_NET_NONE || !fj_net_can_ask()) {
    J.leave = 1;
    return;
  }
  uint8_t o[8];
  const uint8_t d = 0xff;
  const FjNinaParam p = { &d, 1 };
  fj_net_quick(FJ_NINA_DISCONNECT, &p, 1, o, sizeof(o), 0);
}

// ---- The steps

// Send the request: GET path, Host, Connection: close
static bool fj_net_send_request(void) {
  uint32_t size;
  uint8_t* b = fj_net_buf(&size);
  if (!b) return false;
  int n;
  if (J.port == 80) n = snprintf((char*)b, size, "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: ZxSpectrumFruitJam\r\nConnection: close\r\n\r\n", J.path, J.host);
  else n = snprintf((char*)b, size, "GET %s HTTP/1.1\r\nHost: %s:%u\r\nUser-Agent: ZxSpectrumFruitJam\r\nConnection: close\r\n\r\n", J.path, J.host, (unsigned)J.port);
  uint32_t sent = 0;
  while (sent < (uint32_t)n) {
    const uint32_t k = (uint32_t)n - sent < 64 ? (uint32_t)n - sent : 64;
    uint8_t o[8];
    const FjNinaParam p[2] = { { &J.sock, 1 }, { b + sent, (uint16_t)k } };
    const int r = fj_net_quick(FJ_NINA_SEND_DATA_TCP, p, 2, o, sizeof(o), FJ_NINA_IN16);
    const int w = r > 0 ? fj_net_u16(o, r) : -1;
    if (w <= 0) return false;
    sent += (uint32_t)w;
  }
  return true;
}

#if FJ_NET_DIAG
char fj_net_diag[200];
#endif

// The pacing of the reads (see fj_net_recv): a read only once the count of bytes waiting in the
// ESP has stayed the same for FJ_NET_STEADY_US
#ifndef FJ_NET_STEADY_US
#define FJ_NET_STEADY_US 8000
#endif
#if FJ_NET_DIAG
// "wifi pace <mode> <gap_us> <steady_us>" of the measuring build. mode 0: read what is there at
// once; mode 1: paced as above; mode 2: by the NINA version, as the release. gap_us: no command
// for that long after a read.
uint32_t fj_net_pace_mode = 2, fj_net_pace_gap_us = 0, fj_net_pace_steady_us = FJ_NET_STEADY_US;
uint32_t fj_net_reads;
#define fj_net_paced() (fj_net_pace_mode == 1 || (fj_net_pace_mode == 2 && fj_nina_num < 302))
#else
// Paced below NINA 3.2.0 (and while the version is not known); 3.2.0 and later read at once
#define fj_net_paced() (fj_nina_num < 302)
#define fj_net_pace_steady_us FJ_NET_STEADY_US
#endif
// (only a job has one, and nothing is swept while one runs)
uint32_t fj_net_wire_socks(void) { return 0; }

bool fj_net_wire_paced(void) { return fj_net_paced(); }
static uint32_t fj_pace_last_avail, fj_pace_since, fj_busy_since;
// Error bytes to the count or state question of a GET, asked again ("wifi stats")
static uint32_t fj_net_asked_again;
uint32_t fj_net_reasks(void) { return fj_net_asked_again; }
#if FJ_NET_DIAG
static uint32_t fj_pace_after;
#endif

// The body ended short or a chunk could not be read: send the GET again from the start (the
// card file is emptied, the list started again). The services do not answer a Range request
// (checked: they send the whole file), so a try cannot go on from where the last one stopped.
static void fj_net_retry(int err, const char* why) {
  if (J.tries >= FJ_NET_TRIES || J.abort) { fj_net_finish(err, why); return; }
  if (J.sock != 255) {
    uint8_t o[8];
    const FjNinaParam p = { &J.sock, 1 };
    fj_net_quick(FJ_NINA_STOP_CLIENT_TCP, &p, 1, o, sizeof(o), 0);
    J.sock = 255;
  }
  if (J.fileOpen) {
    FIL* f = (FIL*)fj_control_net_file();
    if (!f || f_lseek(f, 0) != FR_OK || f_truncate(f) != FR_OK) { fj_net_finish(-1, "cannot write the card"); return; }
  }
  if (J.sink == FJ_NET_LIST) fj_zxdb_init(&fj_list);
  J.totalBytes += fj_http.body;
  const FjHttpHeader header = fj_http.header;
  const uint32_t maxBody = fj_http.maxBody;
  fj_http_init(&fj_http, fj_net_sink, header, 0, maxBody);
  J.res.crc = 0;
#if FJ_NET_DIAG
  fj_dx = fj_dpos = fj_dbad = fj_dn = 0;
#endif
  ++J.tries;
  // The address is known: a new socket and the request again
  J.st = J_SOCKET;
}

// Read what has come in, for at most about 10 ms.
// NINA 3.1.0 (the firmware of the first Fruit Jams) can lose a received segment (about 1.4 KB)
// when one comes in while a GET_DATABUF_TCP reads the socket: its task that watches the sockets
// for the interrupt line reads them too, and the read did not take the lock of the socket
// (nina-fw issue 73, fixed in 3.2.0 by PR 74). Measured on the LAN with 300 KB replies: 22 of 30
// came short when every count was read at once. So a read waits until the count of the ESP has
// stayed the same for FJ_NET_STEADY_US (the sender waits for the window, nothing is coming in):
// 0 of 90 came short, 2 s for 300 KB. A body that still comes short is sent again (fj_net_retry).
// NINA 3.2.0 and later take the lock (PR 74): measured on 3.4.0, 0 of 90 short with every count
// read at once, 0.52 s for 300 KB. So only versions below 3.2.0 (or not known) are paced.
static void fj_net_recv(void) {
  uint32_t size;
  uint8_t* b = fj_net_buf(&size);
  if (!b) { fj_net_finish(-1, "the control port is busy"); return; }
  const uint32_t t0 = time_us_32();
  do {
    uint8_t o[8];
    const FjNinaParam ps = { &J.sock, 1 };
    int r = fj_net_quick(FJ_NINA_AVAIL_DATA_TCP, &ps, 1, o, sizeof(o), 0);
#if FJ_NET_DIAG
    if (r <= 0) snprintf(fj_net_diag, sizeof(fj_net_diag), "noanswer avail r %d body %lu", r, (unsigned long)fj_http.body);
#endif
    // A late answer (the ESP is busy with its WiFi for a moment) is read and dropped later, and
    // the question asked again in the next round: only 2 s of that sends the GET again.
    // An error byte for an answer is asked again the same way: NINA 3.4.0 sends one now and then
    // (measured: about once in 100 GETs of 300 KB, once in 1.3 million commands); the question
    // reads nothing, so nothing is lost. A socket that is really gone still ends the try: the
    // ESP answers 0 bytes and the state "closed", or the errors go on and the 2 s run out.
    if (r == FJ_NINA_EBUSY || r == FJ_NINA_EERR) {
      if (r == FJ_NINA_EERR) ++fj_net_asked_again;
      if (!fj_busy_since) fj_busy_since = fj_ms() | 1;
      if ((int32_t)(fj_ms() - fj_busy_since) < 2000) return;   // signed: the first time, the mark can be 1 ms ahead
    }
    if (r <= 0) { fj_busy_since = 0; fj_net_retry(-1, "the ESP does not answer"); return; }
    fj_busy_since = 0;
    const int avail = fj_net_u16(o, r);
    if (avail > 0 && fj_net_paced()) {
      // Wait until the count stays the same (no segment coming in), then read
      const uint32_t now = time_us_32();
      if ((uint32_t)avail != fj_pace_last_avail) {
        fj_pace_last_avail = (uint32_t)avail;
        fj_pace_since = now;
        continue;
      }
      if (now - fj_pace_since < fj_net_pace_steady_us) continue;
    }
    int state = 4;
    if (avail <= 0) {
      // The server's close. Asked only when nothing is waiting: when NINA finds the close it frees
      // its socket, and bytes it still held would be lost
      r = fj_net_quick(FJ_NINA_GET_CLIENT_STATE_TCP, &ps, 1, o, sizeof(o), 0);
#if FJ_NET_DIAG
      if (r <= 0) snprintf(fj_net_diag, sizeof(fj_net_diag), "noanswer state r %d body %lu", r, (unsigned long)fj_http.body);
#endif
      if (r == FJ_NINA_EBUSY || r == FJ_NINA_EERR) {
        if (r == FJ_NINA_EERR) ++fj_net_asked_again;
        if (!fj_busy_since) fj_busy_since = fj_ms() | 1;
        if ((int32_t)(fj_ms() - fj_busy_since) < 2000) return;   // signed: the first time, the mark can be 1 ms ahead
      }
      if (r <= 0) { fj_busy_since = 0; fj_net_retry(-1, "the ESP does not answer"); return; }
      fj_busy_since = 0;
      state = fj_net_byte0(o, r);
    }
    if (avail > 0) {
#if FJ_NET_DIAG
      if (fj_net_pace_gap_us) while (time_us_32() - fj_pace_after < fj_net_pace_gap_us) {}
#endif
      uint32_t want = (uint32_t)avail;
      const uint32_t room = size - 8 < FJ_NET_CHUNK ? size - 8 : FJ_NET_CHUNK;
      if (want > room) want = room;
      const uint8_t len[2] = { (uint8_t)want, (uint8_t)(want >> 8) };
      const FjNinaParam p[2] = { { &J.sock, 1 }, { len, 2 } };
      // Its data would be lost if the answer were dropped as late: a longer wait (the emulator is
      // held while a download runs)
      r = fj_net_quick_wait(FJ_NINA_GET_DATABUF_TCP, p, 2, b, size, FJ_NINA_IN16 | FJ_NINA_OUT16, 300000);
      uint32_t got = 0;
      const uint8_t* d = r > 0 ? fj_nina_param(b, r, 0, &got) : 0;
#if FJ_NET_DIAG
      if (!d) snprintf(fj_net_diag, sizeof(fj_net_diag), "noanswer databuf r %d want %lu body %lu", r, (unsigned long)want, (unsigned long)fj_http.body);
#endif
      if (!d) { fj_net_retry(-1, "the ESP does not answer"); return; }
#if FJ_NET_DIAG
      fj_diag_read(fj_http.body, (uint32_t)avail, want, got);
      ++fj_net_reads;
      fj_pace_after = time_us_32();
#endif
      fj_pace_last_avail = 0;
      if (!got && fj_ms() - J.tData > 15000) { fj_net_retry(-1, "no data for 15 s"); return; }
      if (got) {
        J.tData = fj_ms();
        const int h = fj_http_feed(&fj_http, d, got);
        if (h == FJ_HTTP_DONE) { fj_net_finish(0, 0); return; }
        if (h == FJ_HTTP_ECHUNK) { fj_net_retry(h, fj_http_error(h)); return; }
        if (h < 0) { fj_net_finish(h, fj_http_error(h)); return; }
      }
    }
    else if (state != 4) {
      // Closed by the server and nothing left to read
      // (a body without a length and not chunked ends here and cannot be checked)
      const int h = fj_http_end(&fj_http);
      if (h == FJ_HTTP_ESHORT || h == FJ_HTTP_ECHUNK) fj_net_retry(h, fj_http_error(h));
      else fj_net_finish(h == FJ_HTTP_DONE ? 0 : h, h == FJ_HTTP_DONE ? 0 : fj_http_error(h));
      return;
    }
    else {
      if (fj_ms() - J.tData > 15000) fj_net_retry(-1, "no data for 15 s");
      return;
    }
  } while (time_us_32() - t0 < 10000);
}

static uint32_t fj_net_poll_max_us;

static void fj_net_step(void);

void fj_net_poll(void) {
  const uint32_t t0 = time_us_32();
  fj_net_step();
  fj_remote_step();
  const uint32_t t = time_us_32() - t0;
  if (t > fj_net_poll_max_us) fj_net_poll_max_us = t;
}

uint32_t fj_net_poll_max(bool reset) {
  const uint32_t m = fj_net_poll_max_us;
  if (reset) fj_net_poll_max_us = 0;
  return m;
}

static void fj_net_step(void) {
  const uint32_t now = fj_ms();
  // A reply that came too late
  if (fj_net_drain(now)) return;
  // The reply of the remote control port comes first (fj_remote_step reads it)
  if (fj_remote_waits()) return;
  if (J.kind == FJ_NET_NONE) {
    // The NINA version, once the ESP has started: once a second, at most 20 times
    if (!fj_nina_num && fj_nina_asks < 20 && now - J.bootMs > 1500 && now - fj_nina_ask_ms >= 1000 && fj_nina_ready()) {
      fj_nina_ask_ms = now;
      ++fj_nina_asks;
      char v[12];
      fj_net_version(v, sizeof(v));   // sets fj_nina_num
      return;
    }
    // The join from wifi.cfg, once the ESP has started (it was reset with the codec at the start)
    if (J.autoJoin && now - J.bootMs > 1500) {
      if (now - J.bootMs > 20000) J.autoJoin = 0;
      else if (fj_nina_ready() && fj_control_net_file()) {
        char s[34], p[66];
        const char* why;
        if (fj_net_cfg_read(s, sizeof(s), p, sizeof(p)) && s[0] && fj_net_begin(FJ_NET_JOIN, &why)) {
          if (!fj_net_join_send(s, p)) {
            // Not up yet: again in a second
            fj_net_finish(-1, "the ESP does not answer");
            J.ended = 0;
            J.autoJoin = 1;
            J.bootMs = now - 1000;
          }
        }
        else J.autoJoin = 0;
        memset(s, 0, sizeof(s));
        memset(p, 0, sizeof(p));
      }
    }
    return;
  }
  // A reply to wait for
  if (J.pending) {
    if (!fj_nina_ready()) {
      if ((int32_t)(now - J.until) > 0) fj_net_finish(-1, "no answer in time");
      return;
    }
    uint32_t size;
    uint8_t* b = fj_net_buf(&size);
    if (!b) { fj_net_finish(-1, "the control port is busy"); return; }
    const uint8_t cmd = J.pending;
    J.pending = 0;
    J.reply = fj_nina_recv(cmd, b, size, J.pendingFlags, 1000);
    if (J.reply == FJ_NINA_EFAIL) { fj_net_finish(-1, cmd == FJ_NINA_SCAN_NETWORKS ? "the scan failed (leave the network first)" : "the ESP could not do it"); return; }
    if (J.reply < 0) { fj_net_finish(-1, "a bad reply from the ESP"); return; }
  }
  if (J.leave && !J.pending) {
    J.leave = 0;
    uint8_t o[8];
    const uint8_t d = 0xff;
    const FjNinaParam p = { &d, 1 };
    fj_net_quick(FJ_NINA_DISCONNECT, &p, 1, o, sizeof(o), 0);
  }
  if (J.abort) { fj_net_finish(-1, "stopped"); return; }
  uint32_t size;
  uint8_t* b = fj_net_buf(&size);
  if (!b) { fj_net_finish(-1, "the control port is busy"); return; }
  uint8_t o[16];
  int r;
  switch (J.st) {
    case J_JOIN_RESET:
      // The ESP starts again in about a second (as at power-up); the join is sent once it answers
      if (fj_ms() - J.t0 >= 1000 && fj_nina_ready() && fj_net_join_send((const char*)b, (const char*)b + 34)) {
        memset(b, 0, 100);
      }
      else if ((int32_t)(fj_ms() - J.until) > 0) fj_net_finish(-1, "the ESP does not answer");
      break;
    case J_JOIN_REPLY:
      fj_remote_look();
      fj_net_finish(fj_net_byte0(b, J.reply) == 1 ? 0 : -1, "the ESP did not take the network");
      break;
    case J_SCAN_REPLY:
      // START_SCAN_NETWORKS does nothing; SCAN_NETWORKS scans (a few seconds) and then answers
      J.scanTries = 0;
      if (!fj_net_ask(FJ_NINA_SCAN_NETWORKS, 0, 0, 0, J_SCAN_POLL, 15000)) fj_net_finish(-1, "the ESP does not answer");
      break;
    case J_SCAN_POLL:
      J.res.scanCount = (uint8_t)J.reply;
      fj_net_finish(0, 0);
      break;
    case J_START:
      if (!fj_net_connected()) { fj_net_finish(-1, "WiFi not connected"); break; }
      if (!fj_net_find_host()) fj_net_finish(-1, "the ESP does not answer");
      break;
    case J_DNS_REPLY: {
      if (fj_net_byte0(b, J.reply) != 1) { fj_net_finish(-1, "cannot find the host"); break; }
      r = fj_net_quick(FJ_NINA_GET_HOST_BY_NAME, 0, 0, o, sizeof(o), 0);
      uint32_t l;
      const uint8_t* p = r > 0 ? fj_nina_param(o, r, 0, &l) : 0;
      if (!p || l != 4) { fj_net_finish(-1, "cannot find the host"); break; }
      J.ip = p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
      if (J.ip == 0 || J.ip == 0xffffffffu) { fj_net_finish(-1, "cannot find the host"); break; }
      J.st = J.kind == FJ_NET_RESOLVE ? J_RESOLVED : J_SOCKET;
      break;
    }
    case J_RESOLVED:
      J.res.ip = J.ip;
      fj_net_finish(0, 0);
      break;
    case J_SOCKET: {
      J.res.ip = J.ip;
      r = fj_net_quick(FJ_NINA_GET_SOCKET, 0, 0, o, sizeof(o), 0);
      const int s = r > 0 ? fj_net_byte0(o, r) : -1;
      if (s < 0 || s == 255) { fj_net_finish(-1, "no socket free"); break; }
      J.sock = (uint8_t)s;
      const uint8_t ip[4] = { (uint8_t)J.ip, (uint8_t)(J.ip >> 8), (uint8_t)(J.ip >> 16), (uint8_t)(J.ip >> 24) };
      const uint8_t port[2] = { (uint8_t)(J.port >> 8), (uint8_t)J.port };
      const uint8_t mode = 0;   // TCP
      const FjNinaParam p[4] = { { ip, 4 }, { port, 2 }, { &J.sock, 1 }, { &mode, 1 } };
      if (!fj_net_ask(FJ_NINA_START_CLIENT_TCP, p, 4, 0, J_CONN_REPLY, 15000)) fj_net_finish(-1, "the ESP does not answer");
      break;
    }
    case J_CONN_REPLY:
      if (fj_net_byte0(b, J.reply) != 1) { fj_net_finish(-1, "cannot connect"); break; }
      J.st = J_CONN_POLL;
      J.until = now + 10000;
      break;
    case J_CONN_POLL: {
      const FjNinaParam p = { &J.sock, 1 };
      r = fj_net_quick(FJ_NINA_GET_CLIENT_STATE_TCP, &p, 1, o, sizeof(o), 0);
      if (r > 0 && fj_net_byte0(o, r) == 4) J.st = J_SEND;
      else if ((int32_t)(now - J.until) > 0) fj_net_finish(-1, "cannot connect");
      break;
    }
    case J_SEND:
      if (!fj_net_send_request()) { fj_net_finish(-1, "cannot send the request"); break; }
      J.st = J_SENT_POLL;
      J.until = now + 3000;
      break;
    case J_SENT_POLL: {
      const FjNinaParam p = { &J.sock, 1 };
      r = fj_net_quick(FJ_NINA_DATA_SENT_TCP, &p, 1, o, sizeof(o), 0);
      if (r > 0 && fj_net_byte0(o, r) == 1) {
        J.st = J_RECV;
        J.tData = now;
      }
      else if ((int32_t)(now - J.until) > 0) fj_net_finish(-1, "the request was not sent");
      break;
    }
    case J_RECV:
      fj_net_recv();
      break;
    default:
      fj_net_finish(-1, "lost");
      break;
  }
}

bool fj_net_busy(void) { return J.kind != FJ_NET_NONE; }
bool fj_net_holds(void) { return J.kind != FJ_NET_NONE && J.kind != FJ_NET_JOIN; }

bool fj_net_ended(void) {
  const bool e = J.ended;
  J.ended = 0;
  return e;
}

const FjNetResult* fj_net_result(void) { return &J.res; }
const FjZxdb* fj_net_list(void) { return &fj_list; }
uint32_t fj_net_list_page(void) { return J.page; }
const char* fj_net_list_term(void) { return J.term; }
const char* fj_net_saved(void) { return J.file; }

uint8_t fj_net_try(void) { return J.tries; }

void fj_net_progress(uint32_t* bytes, int32_t* total) {
  *bytes = fj_http.body;
  *total = fj_http.length;
}

// ---- Quick questions

bool fj_net_version(char* out, uint32_t max) {
  if (!fj_net_can_ask()) return false;
  uint8_t o[24];
  const int r = fj_net_quick(FJ_NINA_GET_FW_VERSION, 0, 0, o, sizeof(o), 0);
  uint32_t l;
  const uint8_t* p = r > 0 ? fj_nina_param(o, r, 0, &l) : 0;
  if (!p) return false;
  uint32_t k = 0;
  while (k < l && k + 1 < max && p[k] >= 32 && p[k] < 127) { out[k] = (char)p[k]; ++k; }
  out[k] = 0;
  const uint16_t n = fj_net_vnum(out);
  if (n) fj_nina_num = n;
  return true;
}

bool fj_net_mac(uint8_t mac[6]) {
  if (!fj_net_can_ask()) return false;
  uint8_t o[16];
  const uint8_t d = 0xff;
  const FjNinaParam p = { &d, 1 };
  const int r = fj_net_quick(FJ_NINA_GET_MACADDR, &p, 1, o, sizeof(o), 0);
  uint32_t l;
  const uint8_t* m = r > 0 ? fj_nina_param(o, r, 0, &l) : 0;
  if (!m || l != 6) return false;
  // The ESP sends the last byte first
  for (int i = 0; i < 6; ++i) mac[i] = m[5 - i];
  return true;
}

bool fj_net_status(uint8_t* state, char* ssid, uint32_t ssidMax, uint32_t* ip, int32_t* rssi) {
  if (!fj_net_can_ask()) return false;
  uint8_t o[48];
  int r = fj_net_quick(FJ_NINA_GET_CONN_STATUS, 0, 0, o, sizeof(o), 0);
  if (r <= 0) return false;
  *state = (uint8_t)fj_net_byte0(o, r);
  if (ssid && ssidMax) ssid[0] = 0;
  *ip = 0;
  *rssi = 0;
  if (*state != FJ_WL_CONNECTED) return true;
  const uint8_t d = 0xff;
  const FjNinaParam p = { &d, 1 };
  uint32_t l;
  const uint8_t* v;
  r = fj_net_quick(FJ_NINA_GET_CURR_SSID, &p, 1, o, sizeof(o), 0);
  if (ssid && r > 0 && (v = fj_nina_param(o, r, 0, &l))) {
    uint32_t k = 0;
    while (k < l && k + 1 < ssidMax) { ssid[k] = v[k] >= 32 && v[k] < 127 ? (char)v[k] : '?'; ++k; }
    ssid[k] = 0;
  }
  r = fj_net_quick(FJ_NINA_GET_IPADDR, &p, 1, o, sizeof(o), 0);
  if (r > 0 && (v = fj_nina_param(o, r, 0, &l)) && l == 4) *ip = v[0] | (v[1] << 8) | (v[2] << 16) | ((uint32_t)v[3] << 24);
  r = fj_net_quick(FJ_NINA_GET_CURR_RSSI, &p, 1, o, sizeof(o), 0);
  if (r > 0 && (v = fj_nina_param(o, r, 0, &l)) && l == 4) *rssi = (int32_t)(v[0] | (v[1] << 8) | (v[2] << 16) | ((uint32_t)v[3] << 24));
  return true;
}

const char* fj_net_scan_ssid(int i, int32_t* rssi, uint32_t* len) {
  uint32_t size;
  uint8_t* b = fj_net_buf(&size);
  if (!b || i >= J.res.scanCount) return 0;
  const char* s = (const char*)fj_nina_param(b, J.res.scanCount, i, len);
  *rssi = 0;
  if (s && fj_net_can_ask() && J.kind == FJ_NET_NONE) {
    uint8_t o[16];
    const uint8_t idx = (uint8_t)i;
    const FjNinaParam p = { &idx, 1 };
    const int r = fj_net_quick(FJ_NINA_GET_IDX_RSSI, &p, 1, o, sizeof(o), 0);
    uint32_t l;
    const uint8_t* v = r > 0 ? fj_nina_param(o, r, 0, &l) : 0;
    if (v && l == 4) *rssi = (int32_t)(v[0] | (v[1] << 8) | (v[2] << 16) | ((uint32_t)v[3] << 24));
  }
  return s;
}

const char* fj_net_state_name(uint8_t s) {
  switch (s) {
    case FJ_WL_IDLE: return "idle";
    case FJ_WL_NO_SSID: return "network not found";
    case FJ_WL_SCAN_DONE: return "scan done";
    case FJ_WL_CONNECTED: return "connected";
    case FJ_WL_CONNECT_FAILED: return "join failed";
    case FJ_WL_CONNECTION_LOST: return "connection lost";
    case FJ_WL_DISCONNECTED: return "not connected";
    case FJ_WL_NO_MODULE: return "not started";
    case 254: return "not joined";   // NINA 3.1 before any join
    default: return "unknown";
  }
}

void fj_net_stats(uint32_t* jobs, uint32_t* spiCmds, uint32_t* spiErrors, int* spiLast, uint32_t* bytes) {
  *jobs = J.jobs;
  fj_nina_stats(spiCmds, spiErrors, spiLast);
  *bytes = J.totalBytes;
}
