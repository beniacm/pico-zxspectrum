// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* FruitJamRemote.c: the control port over WiFi, see FruitJamRemote.h.

   The ESP's NINA firmware (3.1.0 to 3.4.0, read in its source, CommandHandler.cpp) does the TCP:
   - START_SERVER_TCP on a socket number of GET_SOCKET listens; it never stops until the ESP is
     reset, and STOP_CLIENT_TCP on that number would give the number to the next download while the
     listener still answers there. So the number is kept, and when the port is switched off a
     connection is taken and closed at once.
   - AVAIL_DATA_TCP on the listener, with a second parameter 1, takes a waiting connection: its
     socket number, or 255. A connection it takes stays until STOP_CLIENT_TCP.
   - SEND_DATA_TCP writes to the socket and answers with the count written; when the PC does not
     read it answers only after up to 10 s. So its reply is not waited for in the main loop.

   One thing at a time goes to the ESP (R.op): a round of the main loop sends one command or reads
   one reply that is there, and waits for nothing. Only the reply that carries data is waited for
   (a few ms at most, as in fj_net_recv). A command that got the ESP's error byte was not carried
   out and is sent again. */
#include "FruitJamRemote.h"
#include "FruitJamNet.h"
#include "FruitJamNetWire.h"
#include "FruitJamWifi.h"
#include "FruitJamSend.h"
#include "ff.h"
#include "pico/time.h"
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>

#define NO_SOCK 255
#define FJ_REMOTE_HELLO_MS 5000     // from the connection to its first line
#define FJ_REMOTE_CHUNK 2048
#define FJ_REMOTE_OUT_MS 3000

enum {
  O_NONE, O_STATUS, O_IP, O_SOCKET, O_LISTEN, O_LISTENS, O_ACCEPT, O_STOP,
  O_SEND, O_AVAIL, O_STATE, O_HELLO_AVAIL, O_HELLO_SEND, O_WEB_AVAIL, O_WEB_BUSY
};
// Connections of browsers that have not sent a request yet (they open one or two ahead)
#define FJ_REMOTE_WEBS 2
#define FJ_REMOTE_WEB_MS 3000
#define FJ_REMOTE_WEB_GEN 0x80000000u   // in gen: the session is a request of a browser
// A connection that has not said its first line yet, one that gets the answer, one that is sent away
enum { C_NONE, C_HELLO, C_READY, C_BYE };
#define FJ_REMOTE_HELLO "JAM-REMOTE 1"

typedef struct {
  uint8_t hello[48];     // the first line of a connection, or the answer
  uint8_t rx[FJ_REMOTE_LINE + 2];   // (2: the length before the data of a reply)
  uint8_t tx[512];
  uint8_t helloN, helloAt;
  uint8_t on, saved;     // now, and in remote.cfg
  uint8_t joined, busy, raw, inLine, gone;
  uint8_t op, cmd;       // the command whose reply is awaited
  uint8_t listener, sess, cand, candSt, opSock;
  uint8_t sendDrop;      // the rest of the piece on its way is not wanted any more
  uint8_t closeAfter;    // close the session once all is sent; 2: what still comes is read and thrown away first
  uint8_t doorLast, sentLast;   // whose turn it is: the last question was for the door; the last command of the session sent something
  uint8_t look;          // a network was set up or joined: its state is asked for, also when off
  uint8_t taken;         // a transfer or a job runs
  uint8_t webDoor, webNew, parked;   // the listener for browsers; a request has come; the session that waits for its end
  uint8_t web[FJ_REMOTE_WEBS], opWeb, webTurn;
  uint16_t http;         // its port, 0: none
  uint16_t stops;        // sockets to stop (a bit each)
  uint16_t sweep;        // sockets to stop if nobody has them, see swept
  uint16_t port, openPort;
  uint16_t rxN, lineN, txFill, avail, steadyN;
  const uint8_t* txp;
  uint32_t txn, opN;
  uint32_t gen, bound;   // the session now, the session of the last line
  uint32_t drops;
  uint32_t ip;
  uint32_t webMs[FJ_REMOTE_WEBS], webAskMs;
  uint32_t drainMs, quietMs;    // closeAfter 2: until when at most, when the last of it came
  uint32_t opUntil, wakeMs, statusMs, acceptMs, listensMs, availMs, stateMs, activeMs, candMs, helloMs, doorMs;
  uint32_t steadyUs;
  uint8_t errRow;        // error bytes one after the other
  // For "remote": bytes of the sessions from and to the PC, reads that gave less than was there,
  // commands sent again after an error byte, the longest time without data in an upload
  uint32_t in, out, shorts, again, gapMs, gapMax;
} FjRemote;

static FjRemote R;
int fj_private_ok;

static uint32_t fj_ms(void) { return to_ms_since_boot(get_absolute_time()); }
static bool due(uint32_t t, uint32_t now) { return (int32_t)(now - t) >= 0; }

// ---- What may not go over WiFi

bool fj_private_file(const char* path) {
  static const char name[] = "wifi.cfg";
  // The last name as FatFs reads it: '/' and '\' split, more of them at the end are skipped, and
  // spaces and dots at the end of a name do not count
  const char* e = path + strlen(path);
  while (e > path && (e[-1] == '/' || e[-1] == '\\' || e[-1] == '.' || e[-1] == ' ')) --e;
  const char* b = e;
  while (b > path && b[-1] != '/' && b[-1] != '\\' && b[-1] != ':') --b;
  while (b < e && *b == ' ') ++b;
  return e - b == 8 && !strncasecmp(b, name, 8);
}

bool fj_remote_allows(const char* cmd, const char* word) {
  static const char* const no[][2] = {
    { "wifi", "join" }, { "wifi", "leave" }, { "wifi", "abort" }, { "wifi", "scan" },
    // The bytes of the last reply (a network name can be in them), and a test of the ESP's pins
    { "wifi", "raw" }, { "wifi", "pins" }, { "wifi", "joinreset" }, { "wifi", "pace" },
    // The boot loader has no WiFi: only the USB port gets the board out of it
    { "bootsel", 0 }
  };
  for (unsigned i = 0; i < sizeof(no) / sizeof(no[0]); ++i) {
    if (!strcmp(cmd, no[i][0]) && (!no[i][1] || (word && !strcmp(word, no[i][1])))) return false;
  }
  return true;
}

// ---- remote.cfg

static void drop_session(bool stop) {
  if (R.sess == NO_SOCK) return;
  if (stop) R.stops |= (uint16_t)(1u << R.sess);
  R.sess = NO_SOCK;
  if (!(R.gen & FJ_REMOTE_WEB_GEN)) ++R.drops;
  R.rxN = R.txFill = R.avail = 0;
  R.closeAfter = 0;
  R.txn = 0;
  if (R.op == O_SEND) R.sendDrop = 1;
  if (R.gen & FJ_REMOTE_WEB_GEN) {
    // The end of a request of a browser: the session from before, if there was one
    R.gen &= ~FJ_REMOTE_WEB_GEN;
    R.bound = 0;
    R.webNew = R.gone = 0;
    R.sess = R.parked;
    R.parked = NO_SOCK;
    R.activeMs = R.stateMs = fj_ms();
  }
}

static void drop_webs(void) {
  for (int i = 0; i < FJ_REMOTE_WEBS; ++i) {
    if (R.web[i] != NO_SOCK) R.stops |= (uint16_t)(1u << R.web[i]);
    R.web[i] = NO_SOCK;
  }
}

static void drop_cand(void) {
  if (R.cand != NO_SOCK) R.stops |= (uint16_t)(1u << R.cand);
  R.cand = NO_SOCK;
  R.candSt = C_NONE;
}

// All of them
static void drop_all(bool stop) {
  while (R.sess != NO_SOCK) drop_session(stop);
  if (stop) { drop_cand(); drop_webs(); }
}

void fj_remote_boot(void) {
  R.listener = R.sess = R.cand = R.webDoor = R.parked = NO_SOCK;
  memset(R.web, NO_SOCK, sizeof(R.web));
  R.port = FJ_REMOTE_PORT;
  R.http = 80;
  R.look = fj_net_configured();
  R.wakeMs = fj_ms() + 2500;
  FIL* f = (FIL*)fj_control_net_file();
  if (!f) return;
  char t[100], v[8];
  UINT n = 0;
  if (f_open(f, FJ_REMOTE_CFG, FA_READ) != FR_OK) return;
  f_read(f, t, sizeof(t) - 1, &n);
  f_close(f);
  t[n] = 0;
  fj_net_copy_line(v, sizeof(v), fj_net_cfg_value(t, "port"));
  const long p = strtol(v, 0, 10);
  if (p > 0 && p < 65536) R.port = (uint16_t)p;
  fj_net_copy_line(v, sizeof(v), fj_net_cfg_value(t, "http"));
  if (v[0] >= '0' && v[0] <= '9' && strtol(v, 0, 10) < 65536) R.http = (uint16_t)strtol(v, 0, 10);
  fj_net_copy_line(v, sizeof(v), fj_net_cfg_value(t, "remote"));
  R.on = R.saved = !strcmp(v, "on");
}

bool fj_remote_save(void) {
  FIL* f = (FIL*)fj_control_net_file();
  if (!f) return false;
  char t[48];
  const int n = snprintf(t, sizeof(t), "remote=%s\nport=%u\nhttp=%u\n", R.on ? "on" : "off", (unsigned)R.port, (unsigned)R.http);
  if (f_open(f, FJ_REMOTE_CFG, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) return false;
  UINT w = 0;
  const bool ok = f_write(f, t, (UINT)n, &w) == FR_OK && w == (UINT)n;
  if (f_close(f) != FR_OK || !ok) return false;
  R.saved = R.on;
  return true;
}

void fj_remote_look(void) { R.look = 1; }

bool fj_remote_unsaved(void) { return R.on != R.saved; }

bool fj_remote_is_on(void) { return R.on; }

void fj_remote_switch(bool on, uint16_t port) {
  if (port) R.port = port;
  R.on = on;
  if (!on) {
    // The answer to "remote off" over WiFi still goes out
    if (R.inLine) { R.closeAfter = 1; drop_cand(); drop_webs(); }
    else drop_all(true);
  }
}

static void ip_text(char* out) {
  snprintf(out, 16, "%u.%u.%u.%u", (unsigned)(R.ip & 255), (unsigned)((R.ip >> 8) & 255), (unsigned)((R.ip >> 16) & 255), (unsigned)(R.ip >> 24));
}

void fj_remote_text(char* out, uint32_t max) {
  char a[16];
  ip_text(a);
  if (!R.on) snprintf(out, max, "off");
  else if (!R.joined) snprintf(out, max, "waits for WiFi");
  else if (R.listener == NO_SOCK || !R.ip) snprintf(out, max, "starts");
  else snprintf(out, max, "%s:%u", a, (unsigned)R.openPort);
}

void fj_remote_net_text(char* out, uint32_t max) {
  char a[16];
  ip_text(a);
  if (!R.joined || !R.ip) snprintf(out, max, "WiFi: not joined");
  else if (!R.on) snprintf(out, max, "WiFi %s, control off", a);
  else if (R.listener == NO_SOCK) snprintf(out, max, "WiFi %s, control starts", a);
  else {
    const int n = snprintf(out, max, "WiFi %s:%u", a, (unsigned)R.openPort);
    if (R.webDoor != NO_SOCK && n > 0 && (uint32_t)n < max) {
      const int m = snprintf(out + n, max - (uint32_t)n, "  files: http://%s", a);
      if (R.http != 80 && m > 0 && (uint32_t)(n + m) < max) snprintf(out + n + m, max - (uint32_t)(n + m), ":%u", (unsigned)R.http);
    }
  }
}

void fj_remote_stats(uint32_t* sessions, bool* open) {
  *sessions = R.gen & ~FJ_REMOTE_WEB_GEN;
  *open = (R.gen & FJ_REMOTE_WEB_GEN ? R.parked : R.sess) != NO_SOCK;
}

// ---- A new connection

static void hello_say(const char* text, uint8_t st) {
  R.helloN = (uint8_t)snprintf((char*)R.hello, sizeof(R.hello), "%s\n", text);
  R.helloAt = 0;
  R.candSt = st;
}

// Its first line (without the line end). It is no password: it keeps out what is not made for this
// port, such as a page in a browser that sends a form here (its first line is one of HTTP).
static void hello_line(uint32_t n) {
  if (n && R.hello[n - 1] == '\r') --n;
  if (n != sizeof(FJ_REMOTE_HELLO) - 1 || memcmp(R.hello, FJ_REMOTE_HELLO, n)) { hello_say("ERR the first line must be " FJ_REMOTE_HELLO, C_BYE); return; }
  if (R.sess != NO_SOCK && R.busy) { hello_say("ERR busy (a transfer runs)", C_BYE); return; }
  // An open session is idle, or its PC is gone: this one takes its place
  drop_session(true);
  hello_say(FJ_REMOTE_HELLO " ready", C_READY);
}

static void hello_done(void) {
  if (R.candSt != C_READY) { drop_cand(); return; }
  R.sess = R.cand;
  R.cand = NO_SOCK;
  R.candSt = C_NONE;
  ++R.gen;
  R.txFill = R.avail = R.steadyN = 0;
  R.txn = 0;
  R.closeAfter = R.gone = 0;
  R.activeMs = R.stateMs = fj_ms();
}

// ---- Requests of browsers

// It becomes the session; an idle one waits. (Not while anything of that one is under way)
static bool web_may(void) {
  return !R.taken && !R.busy && !R.inLine && !R.closeAfter && !R.rxN && !R.txn && !R.txFill && !(R.gen & FJ_REMOTE_WEB_GEN);
}

static void web_begin(uint32_t i, uint16_t avail) {
  R.parked = R.sess;
  R.sess = R.web[i];
  R.web[i] = NO_SOCK;
  R.gen |= FJ_REMOTE_WEB_GEN;
  R.bound = R.gen;
  R.webNew = 1;
  R.gone = 0;
  R.avail = avail;
  R.steadyN = 0;
  R.activeMs = R.stateMs = R.availMs = fj_ms();
}

bool fj_remote_web(void) {
  const bool n = R.webNew;
  R.webNew = 0;
  return n;
}
uint32_t fj_remote_web_host(char* out) { ip_text(out); return R.http; }
char* fj_remote_web_buf(void) { return (char*)R.rx; }

// ---- The ESP

// The ESP has given out a connection, but the reply with its number could not be read: nobody would
// ever answer who is at the other end. So each socket that has no owner is stopped (the first 8:
// the lowest free number is given out). Not while a job may be about to take one
#define FJ_REMOTE_SWEEP 0xff
static bool swept(uint32_t s) {
  if (fj_net_busy() || s == R.listener || s == R.webDoor || s == R.sess || s == R.parked || s == R.cand) return false;
  for (int i = 0; i < FJ_REMOTE_WEBS; ++i) if (s == R.web[i]) return false;
  return !((fj_net_wire_socks() >> s) & 1);
}

static bool ask(uint8_t op, uint8_t cmd, const FjNinaParam* p, int n, uint32_t flags, uint32_t ms) {
  if (fj_nina_send(cmd, p, n, flags, 1000) < 0) return false;
  R.op = op;
  R.cmd = cmd;
  R.opUntil = fj_ms() + ms;
  return true;
}

static bool ask_sock(uint8_t op, uint8_t cmd, uint8_t sock) {
  const uint8_t s = sock;
  const FjNinaParam p = { &s, 1 };
  R.opSock = sock;
  return ask(op, cmd, &p, 1, 0, 2000);
}

// NINA below 3.2.0 can lose bytes when it is read while more come in: read only when the count
// has stood still (as fj_net_recv)
static bool steady(uint16_t avail) {
  if (!fj_net_wire_paced()) return true;
  const uint32_t now = time_us_32();
  if (avail != R.steadyN) {
    R.steadyN = avail;
    R.steadyUs = now;
    return false;
  }
  return now - R.steadyUs >= 8000;
}

// The ESP's error byte: it did not understand the command and did nothing (CommandHandlerClass::
// handle), so the same command can go again. Seen about once in 100,000 commands. False: too often
static bool once_more(int r) {
  if (r != FJ_NINA_EERR) return false;
  ++R.again;
  return ++R.errRow < 8;
}

// Read at most n waiting bytes to buf + 2 (buf gets their count); the count (0 too when it is to
// be asked again), or -1
static int read_sock(uint8_t sock, uint8_t* buf, uint32_t n) {
  if (n > FJ_REMOTE_CHUNK) n = FJ_REMOTE_CHUNK;
  const uint8_t len[2] = { (uint8_t)n, (uint8_t)(n >> 8) };
  const FjNinaParam p[2] = { { &sock, 1 }, { len, 2 } };
  const int r = fj_net_wire(FJ_NINA_GET_DATABUF_TCP, p, 2, buf, n + 2, FJ_NINA_IN16 | FJ_NINA_OUT16, 300000);
  uint32_t got = 0;
  R.steadyN = 0;
  if (once_more(r)) return 0;
  if (r <= 0 || !fj_nina_param(buf, r, 0, &got) || got > n) return -1;
  if (got < n) ++R.shorts;
  R.in += got;
  return (int)got;
}

static bool send_sock(uint8_t op, uint8_t sock, const uint8_t* b, uint32_t n);

static void on_reply(void) {
  uint8_t o[24];
  uint32_t l = 0;
  const uint8_t op = R.op;
  const uint8_t cmd = R.cmd;
  R.op = O_NONE;
  const int r = fj_nina_recv(cmd, o, sizeof(o), 0, 1000);
  const uint8_t* p = r > 0 ? fj_nina_param(o, r, 0, &l) : 0;
  const bool again = once_more(r);
  if (r > 0) R.errRow = 0;
  // No answer that can be read: a question is asked again later (NINA 3.4.0 sends an error byte
  // now and then), but nobody knows what became of data that was sent
  const int v = p && l ? (l > 1 ? p[0] | (p[1] << 8) : p[0]) : -1;
  const uint32_t now = fj_ms();
  switch (op) {
    case O_STATUS:
      if (v < 0) break;
      if (v != FJ_WL_CONNECTED && R.joined) drop_all(true);
      if (v != FJ_WL_CONNECTED) R.ip = 0;
      R.joined = v == FJ_WL_CONNECTED;
      break;
    case O_IP:
      if (p && l == 4) R.ip = p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
      break;
    case O_SOCKET:
      if (v >= 0 && v < 16) {
        const uint16_t to = R.opWeb ? R.http : R.port;
        const uint8_t s = (uint8_t)v, port[2] = { (uint8_t)(to >> 8), (uint8_t)to }, mode = 0;
        const FjNinaParam q[3] = { { port, 2 }, { &s, 1 }, { &mode, 1 } };
        R.opSock = s;
        if (!R.opWeb) R.openPort = to;
        ask(O_LISTEN, FJ_NINA_START_SERVER_TCP, q, 3, 0, 5000);
      }
      break;
    case O_LISTEN:
      if (v == 1 && R.opWeb) R.webDoor = R.opSock;
      else if (v == 1) {
        R.listener = R.opSock;
        R.listensMs = now + 5000;
      }
      break;
    case O_LISTENS:
      // The ESP was started again by something else
      if (v == 0) fj_remote_esp_reset();
      break;
    case O_ACCEPT:
      if (v < 0 && !again) R.sweep = FJ_REMOTE_SWEEP;
      if (v < 0 || v >= 16 || v == R.listener || v == R.sess || v == R.webDoor || v == R.parked) break;
      R.stops &= (uint16_t)~(1u << v);
      if (R.opWeb) {
        uint32_t i = 0;
        while (i < FJ_REMOTE_WEBS && R.web[i] != NO_SOCK) ++i;
        if (i == FJ_REMOTE_WEBS || !R.on) { R.stops |= (uint16_t)(1u << v); break; }
        R.web[i] = (uint8_t)v;
        R.webMs[i] = now + FJ_REMOTE_WEB_MS;
        break;
      }
      R.cand = (uint8_t)v;
      R.candMs = now + FJ_REMOTE_HELLO_MS;
      R.helloMs = now;
      R.helloN = 0;
      R.steadyN = 0;
      R.candSt = C_HELLO;
      if (!R.on) drop_cand();
      break;
    case O_SEND:
      if (R.sendDrop) { R.sendDrop = 0; break; }
      if (again) break;   // (the same piece goes again)
      if (v <= 0 || (uint32_t)v > R.opN || R.sess != R.opSock) { drop_session(true); break; }
      R.txp += v;
      R.txn -= (uint32_t)v;
      R.out += (uint32_t)v;
      R.activeMs = R.quietMs = now;
      break;
    case O_AVAIL: {
      if (v < 0 || R.sess != R.opSock) break;
      R.avail = 0;
      if (!v) {
        if (R.gone && !R.rxN) drop_session(true);
        break;
      }
      R.activeMs = now;
      if (R.closeAfter == 2) {
        // The rest of a file that was refused
        const uint8_t s = R.sess, len[2] = { (uint8_t)FJ_REMOTE_CHUNK, FJ_REMOTE_CHUNK >> 8 };
        const FjNinaParam q[2] = { { &s, 1 }, { len, 2 } };
        fj_net_wire(FJ_NINA_GET_DATABUF_TCP, q, 2, 0, 0, FJ_NINA_IN16 | FJ_NINA_OUT16, 300000);
        R.quietMs = now;
        R.availMs = now;
        break;
      }
      if (!steady((uint16_t)v)) { R.availMs = now + 2; break; }
      if (R.raw && !R.rxN) { R.avail = (uint16_t)v; break; }
      uint32_t room = sizeof(R.rx) - 2 - R.rxN;
      if (!room) break;
      if ((uint32_t)v < room) room = (uint32_t)v;
      const int got = read_sock(R.sess, R.rx + R.rxN, room);
      if (got < 0) { drop_session(true); break; }
      memmove(R.rx + R.rxN, R.rx + R.rxN + 2, (uint32_t)got);
      R.rxN += (uint16_t)got;
      break;
    }
    case O_STOP:
      if (again) R.stops |= (uint16_t)(1u << R.opSock);
      break;
    case O_STATE:
      // Gone; what it sent last is read first (it may have come since the last question)
      if (v >= 0 && v != 4 && R.sess == R.opSock) R.gone = 1;
      break;
    case O_HELLO_AVAIL: {
      if (v <= 0 || R.cand != R.opSock || R.candSt != C_HELLO || R.inLine) break;
      if (!steady((uint16_t)v)) break;
      uint32_t room = sizeof(R.hello) - 2 - R.helloN;
      if ((uint32_t)v < room) room = (uint32_t)v;
      const int got = room ? read_sock(R.cand, R.hello + R.helloN, room) : -1;
      if (got < 0) { drop_cand(); break; }
      memmove(R.hello + R.helloN, R.hello + R.helloN + 2, (uint32_t)got);
      R.helloN += (uint8_t)got;
      const uint8_t* e = (const uint8_t*)memchr(R.hello, '\n', R.helloN);
      if (e) {
        // Command lines may follow at once (a script with nc)
        uint8_t more[sizeof(R.hello)];
        const uint32_t n = (uint32_t)(e - R.hello), m = R.helloN - n - 1;
        memcpy(more, e + 1, m);
        hello_line(n);
        if (R.candSt == C_READY) {
          memcpy(R.rx, more, m);
          R.rxN = (uint16_t)m;
        }
      }
      else if (R.helloN >= sizeof(R.hello) - 2) hello_line(R.helloN);
      break;
    }
    case O_HELLO_SEND:
      if (R.cand != R.opSock || again) break;
      if (v <= 0 || v > R.helloN - R.helloAt) { drop_cand(); break; }
      R.helloAt += (uint8_t)v;
      if (R.helloAt >= R.helloN) hello_done();
      break;
    case O_WEB_AVAIL: {
      const uint32_t i = R.opWeb;
      if (v <= 0 || R.web[i] != R.opSock) break;
      if (!R.taken && !R.busy) {
        // (else a line of the session is worked on, or the last request leaves: in a moment)
        if (steady((uint16_t)v) && web_may()) web_begin(i, (uint16_t)v);
        break;
      }
      // Something runs: the request is read and thrown away, and the browser is told
      static const char busy[] = "HTTP/1.1 503 Busy\r\nContent-Type: text/plain\r\nContent-Length: 23\r\nConnection: close\r\n\r\nbusy (a transfer runs)\n";
      const uint8_t s = R.web[i], len[2] = { (uint8_t)FJ_REMOTE_CHUNK, FJ_REMOTE_CHUNK >> 8 };
      const FjNinaParam q[2] = { { &s, 1 }, { len, 2 } };
      fj_net_wire(FJ_NINA_GET_DATABUF_TCP, q, 2, 0, 0, FJ_NINA_IN16 | FJ_NINA_OUT16, 300000);
      if (fj_net_wire_free()) send_sock(O_WEB_BUSY, s, (const uint8_t*)busy, sizeof(busy) - 1);
      break;
    }
    case O_WEB_BUSY:
      if (R.web[R.opWeb] != R.opSock) break;
      R.stops |= (uint16_t)(1u << R.opSock);
      R.web[R.opWeb] = NO_SOCK;
      break;
    default:
      break;
  }
}

static bool send_sock(uint8_t op, uint8_t sock, const uint8_t* b, uint32_t n) {
  const FjNinaParam p[2] = { { &sock, 1 }, { b, (uint16_t)n } };
  R.opSock = sock;
  R.opN = n;
  // The ESP tries for up to 10 s to give the data to the network
  return ask(op, FJ_NINA_SEND_DATA_TCP, p, 2, FJ_NINA_IN16, 15000);
}

bool fj_remote_waits(void) { return R.op != O_NONE; }

static void settle_step(void) {
  if (fj_nina_ready()) { on_reply(); return; }
  if (!due(R.opUntil, fj_ms())) return;
  // No answer: read and dropped when it comes
  const uint8_t op = R.op;
  R.op = O_NONE;
  R.sendDrop = 0;
  fj_net_wire_late(R.cmd);
  if (op == O_SEND) drop_session(true);
  if (op == O_HELLO_SEND) drop_cand();
  if (op == O_WEB_BUSY) drop_webs();
  if (op == O_ACCEPT) R.sweep = FJ_REMOTE_SWEEP;
}

bool fj_remote_settle(uint32_t us) {
  const uint32_t t0 = time_us_32();
  while (R.op) {
    settle_step();
    if (R.op && time_us_32() - t0 >= us) return false;
  }
  return true;
}

void fj_remote_esp_reset(void) {
  R.op = O_NONE;
  R.sendDrop = 0;
  drop_all(false);
  R.cand = NO_SOCK;
  R.candSt = C_NONE;
  R.stops = R.sweep = 0;
  R.listener = R.webDoor = NO_SOCK;
  memset(R.web, NO_SOCK, sizeof(R.web));
  R.joined = 0;
  R.ip = 0;
  R.look = 1;
  R.wakeMs = fj_ms() + 2500;
}

// The network, the listener and a new connection; not while a job of FruitJamNet.c uses the ESP.
// True: something was asked
static bool web_door_step(uint32_t now) {
  if (R.webDoor == NO_SOCK) {
    if (!R.http || !R.on || !due(R.webAskMs, now)) return false;
    R.webAskMs = now + 1000;
    R.opWeb = 1;
    return ask(O_SOCKET, FJ_NINA_GET_SOCKET, 0, 0, 0, 2000);
  }
  if (!due(R.webAskMs, now)) return false;
  // One question every 10 ms while a connection waits, else a new one is looked for every 100 ms
  bool room = false;
  for (uint32_t i = 0; i < FJ_REMOTE_WEBS; ++i) {
    if (R.web[i] == NO_SOCK) { room = true; continue; }
    if (due(R.webMs[i], now)) {
      R.stops |= (uint16_t)(1u << R.web[i]);
      R.web[i] = NO_SOCK;
      return false;
    }
  }
  R.webTurn = (uint8_t)((R.webTurn + 1) % (FJ_REMOTE_WEBS + 1));
  R.webAskMs = now + (R.web[0] != NO_SOCK || R.web[1] != NO_SOCK ? 10 : 100);
  if (R.webTurn < FJ_REMOTE_WEBS && R.web[R.webTurn] != NO_SOCK) {
    // (it waits for the end of the request before it, or of the session's work: not its fault)
    if (R.gen & FJ_REMOTE_WEB_GEN) R.webMs[R.webTurn] = now + FJ_REMOTE_WEB_MS;
    R.opWeb = R.webTurn;
    return ask_sock(O_WEB_AVAIL, FJ_NINA_AVAIL_DATA_TCP, R.web[R.webTurn]);
  }
  if (!room) return false;
  R.opWeb = 1;
  const uint8_t s = R.webDoor, one = 1;
  const FjNinaParam p[2] = { { &s, 1 }, { &one, 1 } };
  return ask(O_ACCEPT, FJ_NINA_AVAIL_DATA_TCP, p, 2, 0, 2000);
}

static bool door_step(uint32_t now) {
  if (fj_net_busy()) return false;
  if (due(R.statusMs, now)) {
    R.statusMs = now + (R.joined ? 5000 : 1000);
    return ask(O_STATUS, FJ_NINA_GET_CONN_STATUS, 0, 0, 0, 2000);
  }
  if (!R.joined) return false;
  if (!R.ip) {
    if (!due(R.listensMs, now)) return false;
    R.listensMs = now + 500;
    return ask_sock(O_IP, FJ_NINA_GET_IPADDR, 0xff);
  }
  // Switched off, and never on since the ESP started: only the address was wanted
  if (!R.on && R.listener == NO_SOCK) return false;
  if (R.listener == NO_SOCK) {
    if (!due(R.acceptMs, now)) return false;
    R.acceptMs = now + 1000;
    R.opWeb = 0;
    return ask(O_SOCKET, FJ_NINA_GET_SOCKET, 0, 0, 0, 2000);
  }
  if (R.cand != NO_SOCK) {
    if (due(R.candMs, now)) { drop_cand(); return false; }
    // (a request of a browser that only sends its answer: in a moment)
    if (R.inLine || ((R.gen & FJ_REMOTE_WEB_GEN) && !R.busy)) return false;
    if (R.candSt != C_HELLO) return send_sock(O_HELLO_SEND, R.cand, R.hello + R.helloAt, (uint32_t)(R.helloN - R.helloAt));
    if (!due(R.helloMs, now)) return false;
    R.helloMs = now + 5;
    return ask_sock(O_HELLO_AVAIL, FJ_NINA_AVAIL_DATA_TCP, R.cand);
  }
  if (due(R.listensMs, now)) {
    R.listensMs = now + 5000;
    return ask_sock(O_LISTENS, FJ_NINA_GET_STATE_TCP, R.listener);
  }
  if (web_door_step(now)) return true;
  if (due(R.acceptMs, now)) {
    R.acceptMs = now + 100;
    R.opWeb = 0;
    const uint8_t s = R.listener, one = 1;
    const FjNinaParam p[2] = { { &s, 1 }, { &one, 1 } };
    return ask(O_ACCEPT, FJ_NINA_AVAIL_DATA_TCP, p, 2, 0, 2000);
  }
  return false;
}

void fj_remote_step(void) {
  if (R.op) { settle_step(); return; }
  // Never switched on and no network set up: nothing of this ever talks to the ESP
  if ((!R.on && R.listener == NO_SOCK && !R.stops && !R.look) || !fj_net_wire_free() || !fj_nina_ready()) return;
  const uint32_t now = fj_ms();
  if (!due(R.wakeMs, now)) return;
  if (R.stops) {
    uint8_t s = 0;
    while (!(R.stops & (1u << s))) ++s;
    if (ask_sock(O_STOP, FJ_NINA_STOP_CLIENT_TCP, s)) R.stops &= (uint16_t)~(1u << s);
    return;
  }
  while (R.sweep) {
    uint8_t s = 0;
    while (!(R.sweep & (1u << s))) ++s;
    R.sweep &= (uint16_t)~(1u << s);
    if (swept(s) && ask_sock(O_STOP, FJ_NINA_STOP_CLIENT_TCP, s)) return;
  }
  // The door and the session take turns, and in the session what is to be sent and the question for
  // more: the main loop may come here so seldom that each of them is due again every time.
  // (In a transfer the door only now and then: whoever comes is told that it is busy)
  const bool door = !R.doorLast;
  R.doorLast = 0;
  if (R.sess == NO_SOCK || (door && (!R.busy || due(R.doorMs, now)))) {
    R.doorMs = now + 20;
    if (door_step(now)) { R.doorLast = 1; return; }
  }
  // The session
  if (R.sess != NO_SOCK) {
    // Is the PC still there? Asked when nothing came for a while
    if (!R.gone && !R.avail && now - R.stateMs >= 1000 && now - R.activeMs >= 200) {
      R.stateMs = now;
      ask_sock(O_STATE, FJ_NINA_GET_CLIENT_STATE_TCP, R.sess);
      return;
    }
    // What is to be sent goes first; after each piece the question has its turn (the stop byte in a
    // download), but not in an upload, where it is due in every round
    const bool out = R.txn || (R.txFill && !R.inLine);
    if (R.closeAfter && !out && !R.txFill && !R.inLine) {
      // All is said. A sender that is still at it would lose the answer if its data met a closed
      // connection: they are read for a while. Not longer, whatever comes
      if (R.closeAfter == 1 || R.gone || due(R.drainMs, now) || now - R.quietMs >= 200) { drop_session(true); return; }
    }
    if (due(R.availMs, now) && !(R.raw && (R.avail || R.txn || R.txFill)) && (!out || R.sentLast)) {
      R.sentLast = 0;
      R.availMs = now + (R.raw ? 0 : R.busy ? 50 : now - R.activeMs < 1000 ? 5 : 20);
      ask_sock(O_AVAIL, FJ_NINA_AVAIL_DATA_TCP, R.sess);
      return;
    }
    if (!R.txn && R.txFill && !R.inLine) {
      R.txp = R.tx;
      R.txn = R.txFill;
      R.txFill = 0;
    }
    if (R.txn) {
      R.sentLast = 1;
      send_sock(O_SEND, R.sess, R.txp, R.txn < FJ_REMOTE_CHUNK ? R.txn : FJ_REMOTE_CHUNK);
      return;
    }
  }
}

// ---- The session for the control port

bool fj_remote_connected(void) { return R.gen && R.sess != NO_SOCK && R.bound == R.gen; }
uint32_t fj_remote_session(void) { return R.bound; }
uint32_t fj_remote_drops(void) { return R.drops; }
static void gap(void) {
  const uint32_t now = fj_ms();
  if (now - R.gapMs > R.gapMax) R.gapMax = now - R.gapMs;
  R.gapMs = now;
}
void fj_remote_busy(bool busy, bool raw, bool taken) {
  if (raw && !R.raw) R.gapMs = fj_ms();
  if (!raw && R.raw) gap();
  R.busy = busy;
  R.raw = raw;
  R.taken = taken;
}
void fj_remote_figures(uint32_t* in, uint32_t* out, uint32_t* shorts, uint32_t* again, uint32_t* gapMax) {
  *in = R.in;
  *out = R.out;
  *shorts = R.shorts;
  *again = R.again;
  *gapMax = R.gapMax;
}
void fj_remote_close(void) { drop_session(true); }

char* fj_remote_line(void) {
  if (R.sess == NO_SOCK || R.closeAfter || (R.gen & FJ_REMOTE_WEB_GEN)) return 0;
  while (R.rxN) {
    uint8_t* e = (uint8_t*)memchr(R.rx, '\n', R.rxN);
    uint32_t n = e ? (uint32_t)(e - R.rx) : R.rxN;
    // A stop for a transfer that had ended by itself: what is before it does not count
    uint8_t* s = 0;
    for (uint32_t i = 0; i < n; ++i) if (R.rx[i] == FJ_SEND_STOP_BYTE) s = R.rx + i;
    if (s) {
      R.rxN -= (uint16_t)(s + 1 - R.rx);
      memmove(R.rx, s + 1, R.rxN);
      continue;
    }
    if (!e && R.rxN < FJ_REMOTE_LINE) return 0;
    if (!e) {
      // Too long; where the next one starts is not known: the session ends
      static const char why[] = "ERR line too long\n";
      R.bound = R.gen;
      fj_remote_out((const uint8_t*)why, sizeof(why) - 1);
      R.rxN = 0;
      R.closeAfter = 1;
      return 0;
    }
    R.lineN = (uint16_t)(n + 1);
    if (n && R.rx[n - 1] == '\r') --n;
    if (n) {
      R.bound = R.gen;
      R.rx[n] = 0;
      R.inLine = 1;
      return (char*)R.rx;
    }
    R.rxN -= R.lineN;
    memmove(R.rx, R.rx + R.lineN, R.rxN);
  }
  return 0;
}

void fj_remote_line_done(void) {
  if (!R.inLine) return;
  R.inLine = 0;
  if (R.rxN >= R.lineN) {
    R.rxN -= R.lineN;
    memmove(R.rx, R.rx + R.lineN, R.rxN);
  }
  R.lineN = 0;
}

// Until the piece on its way is with the ESP
static bool wait_sent(void) {
  const uint32_t t0 = fj_ms();
  while (R.txn && fj_remote_connected()) {
    fj_net_wire_pump();
    fj_remote_step();
    if (fj_ms() - t0 >= FJ_REMOTE_OUT_MS) { drop_session(true); break; }
    if (R.txn && !fj_nina_ready()) sleep_us(50);
  }
  return fj_remote_connected();
}

bool fj_remote_out(const uint8_t* p, uint32_t n) {
  while (n) {
    if (!wait_sent()) return false;
    if (!R.txFill && n >= sizeof(R.tx)) {
      R.txp = p;
      R.txn = n;
      return wait_sent();
    }
    const uint32_t k = n < sizeof(R.tx) - R.txFill ? n : sizeof(R.tx) - R.txFill;
    memcpy(R.tx + R.txFill, p, k);
    R.txFill += (uint16_t)k;
    p += k;
    n -= k;
    if (R.txFill == sizeof(R.tx)) {
      R.txp = R.tx;
      R.txn = R.txFill;
      R.txFill = 0;
    }
  }
  return fj_remote_connected();
}

void fj_remote_end(void) { R.closeAfter = 1; }

void fj_remote_end_rest(void) {
  R.closeAfter = 2;
  R.quietMs = fj_ms();
  R.drainMs = R.quietMs + 3000;
}

void fj_remote_flush(void) {
  if (!wait_sent() || !R.txFill) return;
  R.txp = R.tx;
  R.txn = R.txFill;
  R.txFill = 0;
  if (wait_sent()) fj_remote_settle(1000000);
}

uint32_t fj_remote_space(void) { return fj_remote_connected() && !R.txn && !R.txFill ? 4096 : 0; }

void fj_remote_send(const uint8_t* p, uint32_t n) {
  R.txp = p;
  R.txn = n;
}

void fj_remote_clear(void) {
  R.txFill = 0;
  R.txn = 0;
  if (R.op == O_SEND) R.sendDrop = 1;
}

int fj_remote_peek(void) { return R.rxN ? R.rx[0] : -1; }

void fj_remote_take(void) {
  if (!R.rxN) return;
  --R.rxN;
  memmove(R.rx, R.rx + 1, R.rxN);
}

uint32_t fj_remote_read(uint8_t* buf, uint32_t n, uint32_t room, bool front) {
  if (!fj_remote_connected() || !n) return 0;
  if (R.rxN) {
    const uint32_t k = n < R.rxN ? n : R.rxN;
    memcpy(buf, R.rx, k);
    R.rxN -= (uint16_t)k;
    memmove(R.rx, R.rx + k, R.rxN);
    return k;
  }
  if (!R.avail || R.op || !fj_net_wire_free()) return 0;
  if (n > R.avail) n = R.avail;
  R.avail = 0;
  int got;
  if (front) {
    uint8_t keep[2];
    memcpy(keep, buf - 2, 2);
    got = read_sock(R.sess, buf - 2, n);
    memcpy(buf - 2, keep, 2);
  }
  else {
    if (n > room - 2) n = room - 2;
    got = read_sock(R.sess, buf, n);
    if (got > 0) memmove(buf, buf + 2, (uint32_t)got);
  }
  if (got < 0) { drop_session(true); return 0; }
  if (got) gap();
  R.activeMs = fj_ms();
  return (uint32_t)got;
}
