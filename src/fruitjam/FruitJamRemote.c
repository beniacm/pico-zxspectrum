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
  O_SEND, O_AVAIL, O_STATE, O_HELLO_AVAIL, O_HELLO_SEND
};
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
  uint8_t closeAfter;    // close the session once all is sent
  uint16_t stops;        // sockets to stop (a bit each)
  uint16_t port, openPort;
  uint16_t rxN, lineN, txFill, avail, steadyN;
  const uint8_t* txp;
  uint32_t txn, opN;
  uint32_t gen, bound;   // the session now, the session of the last line
  uint32_t drops;
  uint32_t ip;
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
  ++R.drops;
  R.rxN = R.txFill = R.avail = 0;
  R.closeAfter = 0;
  R.txn = 0;
  if (R.op == O_SEND) R.sendDrop = 1;
}

static void drop_cand(void) {
  if (R.cand != NO_SOCK) R.stops |= (uint16_t)(1u << R.cand);
  R.cand = NO_SOCK;
  R.candSt = C_NONE;
}

void fj_remote_boot(void) {
  R.listener = R.sess = R.cand = NO_SOCK;
  R.port = FJ_REMOTE_PORT;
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
  fj_net_copy_line(v, sizeof(v), fj_net_cfg_value(t, "remote"));
  R.on = R.saved = !strcmp(v, "on");
}

bool fj_remote_save(void) {
  FIL* f = (FIL*)fj_control_net_file();
  if (!f) return false;
  char t[40];
  const int n = snprintf(t, sizeof(t), "remote=%s\nport=%u\n", R.on ? "on" : "off", (unsigned)R.port);
  if (f_open(f, FJ_REMOTE_CFG, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) return false;
  UINT w = 0;
  const bool ok = f_write(f, t, (UINT)n, &w) == FR_OK && w == (UINT)n;
  if (f_close(f) != FR_OK || !ok) return false;
  R.saved = R.on;
  return true;
}

bool fj_remote_unsaved(void) { return R.on != R.saved; }

bool fj_remote_is_on(void) { return R.on; }

void fj_remote_switch(bool on, uint16_t port) {
  if (port) R.port = port;
  R.on = on;
  if (!on) {
    // The answer to "remote off" over WiFi still goes out
    if (R.inLine) R.closeAfter = 1;
    else drop_session(true);
    drop_cand();
  }
}

void fj_remote_text(char* out, uint32_t max) {
  if (!R.on) snprintf(out, max, "off");
  else if (!R.joined) snprintf(out, max, "waits for WiFi");
  else if (R.listener == NO_SOCK || !R.ip) snprintf(out, max, "starts");
  else snprintf(out, max, "%u.%u.%u.%u:%u", (unsigned)(R.ip & 255), (unsigned)((R.ip >> 8) & 255), (unsigned)((R.ip >> 16) & 255),
    (unsigned)(R.ip >> 24), (unsigned)R.openPort);
}

void fj_remote_stats(uint32_t* sessions, bool* open) {
  *sessions = R.gen;
  *open = R.sess != NO_SOCK;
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

// ---- The ESP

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
      if (v != FJ_WL_CONNECTED && R.joined) { drop_session(true); drop_cand(); }
      if (v != FJ_WL_CONNECTED) R.ip = 0;
      R.joined = v == FJ_WL_CONNECTED;
      break;
    case O_IP:
      if (p && l == 4) R.ip = p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
      break;
    case O_SOCKET:
      if (v >= 0 && v < 16) {
        const uint8_t s = (uint8_t)v, port[2] = { (uint8_t)(R.port >> 8), (uint8_t)R.port }, mode = 0;
        const FjNinaParam q[3] = { { port, 2 }, { &s, 1 }, { &mode, 1 } };
        R.opSock = s;
        R.openPort = R.port;
        ask(O_LISTEN, FJ_NINA_START_SERVER_TCP, q, 3, 0, 5000);
      }
      break;
    case O_LISTEN:
      if (v == 1) {
        R.listener = R.opSock;
        R.listensMs = now + 5000;
      }
      break;
    case O_LISTENS:
      // The ESP was started again by something else
      if (v == 0) fj_remote_esp_reset();
      break;
    case O_ACCEPT:
      if (v < 0 || v >= 16 || v == R.listener || v == R.sess) break;
      R.stops &= (uint16_t)~(1u << v);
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
      R.activeMs = now;
      break;
    case O_AVAIL: {
      if (v < 0 || R.sess != R.opSock) break;
      R.avail = 0;
      if (!v) {
        if (R.gone && !R.rxN) drop_session(true);
        break;
      }
      R.activeMs = now;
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
  drop_session(false);
  R.cand = NO_SOCK;
  R.candSt = C_NONE;
  R.stops = 0;
  R.listener = NO_SOCK;
  R.joined = 0;
  R.ip = 0;
  R.wakeMs = fj_ms() + 2500;
}

// The network, the listener and a new connection; not while a job of FruitJamNet.c uses the ESP.
// True: something was asked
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
  if (R.listener == NO_SOCK) {
    if (!due(R.acceptMs, now)) return false;
    R.acceptMs = now + 1000;
    return ask(O_SOCKET, FJ_NINA_GET_SOCKET, 0, 0, 0, 2000);
  }
  if (R.cand != NO_SOCK) {
    if (due(R.candMs, now)) { drop_cand(); return false; }
    if (R.inLine) return false;
    if (R.candSt != C_HELLO) return send_sock(O_HELLO_SEND, R.cand, R.hello + R.helloAt, (uint32_t)(R.helloN - R.helloAt));
    if (!due(R.helloMs, now)) return false;
    R.helloMs = now + 5;
    return ask_sock(O_HELLO_AVAIL, FJ_NINA_AVAIL_DATA_TCP, R.cand);
  }
  if (due(R.listensMs, now)) {
    R.listensMs = now + 5000;
    return ask_sock(O_LISTENS, FJ_NINA_GET_STATE_TCP, R.listener);
  }
  if (due(R.acceptMs, now)) {
    R.acceptMs = now + 100;
    const uint8_t s = R.listener, one = 1;
    const FjNinaParam p[2] = { { &s, 1 }, { &one, 1 } };
    return ask(O_ACCEPT, FJ_NINA_AVAIL_DATA_TCP, p, 2, 0, 2000);
  }
  return false;
}

void fj_remote_step(void) {
  if (R.op) { settle_step(); return; }
  // Never switched on: nothing of this ever talks to the ESP
  if ((!R.on && R.listener == NO_SOCK && !R.stops) || !fj_net_wire_free() || !fj_nina_ready()) return;
  const uint32_t now = fj_ms();
  if (!due(R.wakeMs, now)) return;
  if (R.stops) {
    uint8_t s = 0;
    while (!(R.stops & (1u << s))) ++s;
    if (ask_sock(O_STOP, FJ_NINA_STOP_CLIENT_TCP, s)) R.stops &= (uint16_t)~(1u << s);
    return;
  }
  // (in a transfer only now and then: whoever comes is told that it is busy)
  if (R.sess == NO_SOCK || !R.busy || due(R.doorMs, now)) {
    R.doorMs = now + 20;
    if (door_step(now)) return;
  }
  // The session
  if (R.sess != NO_SOCK) {
    // Is the PC still there? Asked when nothing came for a while
    if (!R.gone && !R.avail && now - R.stateMs >= 1000 && now - R.activeMs >= 200) {
      R.stateMs = now;
      ask_sock(O_STATE, FJ_NINA_GET_CLIENT_STATE_TCP, R.sess);
      return;
    }
    // (In an upload it is asked in every round, so what is to be sent goes first: "READY" waits
    // here when the file took longer to open than the time to the next question)
    if (due(R.availMs, now) && !(R.raw && (R.avail || R.txn || R.txFill))) {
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
      send_sock(O_SEND, R.sess, R.txp, R.txn < FJ_REMOTE_CHUNK ? R.txn : FJ_REMOTE_CHUNK);
      return;
    }
    if (R.closeAfter && !R.txFill && !R.inLine) { drop_session(true); return; }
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
void fj_remote_busy(bool busy, bool raw) {
  if (raw && !R.raw) R.gapMs = fj_ms();
  if (!raw && R.raw) gap();
  R.busy = busy;
  R.raw = raw;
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
  if (R.sess == NO_SOCK || R.closeAfter) return 0;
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
