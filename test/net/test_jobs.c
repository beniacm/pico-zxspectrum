// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* test_jobs.c: the GET job of FruitJamNet.c and the NINA SPI steps of FruitJamWifi.c (the same
   files as in the image) on the PC, with a fake ESP at the SPI bytes (shim/hardware/spi.h and
   gpio.h: the chip select, the ready line, the bytes each way). It models the faults measured on
   the board with NINA 3.1.0:
   - a piece of the stream (one segment of 1436 bytes) never comes (the firmware lost it): the
     body of a reply with a length ends short, a chunked body has a bad chunk; the job must send
     the GET again (FJ_NET_TRIES in all) and save the right file;
   - the server closes while the ESP still holds the last bytes: once the job asks the state of
     the socket, NINA frees it and the bytes are lost, so the job must read all that is there
     before it asks;
   - a body that is really short stays an error (after the tries) and its file is removed;
   - a reply with a right start and command byte and then garbage (lengths that add up to more
     than NINA can send, or bytes that come slowly): the read stops within its bounds (4096
     bytes, 250 ms), it is counted, and the job sends the GET again.
   - the NINA version (GET_FW_VERSION; not known, 3.1.0, 3.4.0): the reads paced (the count
     standing still 8 ms) only below 3.2.0 or when not known; the ESP reset before a second join
     only below 3.4.0; the retries in both;
   - an error byte to the count or state question (3.4.0 sends one now and then): asked again,
     one try; error bytes that go on still end the try (the GET again).
   - "wifi get" of card images (8 MB and 1 byte, 34, 64 and 70 MB), with pauses of the sender and
     of the card, and a segment lost near the end; more than a full card or 1,000,000,000 bytes
     is an error and leaves no file; a download from the service stays at 8 MB.
   test_jobs     (run.sh builds and runs it) */
#include "FruitJamNet.h"
#include "FruitJamWifi.h"
#include "FruitJamHttp.h"
#include "ff.h"
#include "pico/time.h"
#include "hardware/spi.h"
#include "hardware/gpio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint64_t fake_us = 1000000;
static int fails, passes;

static void check(int ok, const char* what) {
  if (ok) ++passes;
  else {
    ++fails;
    printf("FAIL %s\n", what);
  }
}

static uint32_t crc32(uint32_t crc, const uint8_t* p, uint32_t n) {
  static uint32_t t[256];
  if (!t[1]) {
    for (uint32_t i = 0; i < 256; ++i) {
      t[i] = i;
      for (int k = 0; k < 8; ++k) t[i] = t[i] & 1 ? 0xedb88320u ^ (t[i] >> 1) : t[i] >> 1;
    }
  }
  crc = ~crc;
  while (n--) crc = t[(crc ^ *p++) & 255] ^ (crc >> 8);
  return ~crc;
}

// ---- What FruitJamControl.cpp gives the job

static uint8_t netbuf[4096];
static FIL netfile;
uint8_t* fj_control_net_buffer(uint32_t* size) { *size = sizeof(netbuf); return netbuf; }
void* fj_control_net_file(void) { return &netfile; }
uint32_t fj_control_crc(uint32_t crc, const uint8_t* p, uint32_t n) { return crc32(crc, p, n); }
static int resets;   // of the ESP (and the codec: the same line)
void fruitJamAudioResetShared(void) { ++resets; }

// ---- One card file in the RAM

#define BIG (70u * 1024u * 1024u)
static uint8_t card[BIG + 100000];
static uint32_t cardMax = sizeof(card);   // the room on the card
static uint32_t cardPauseEvery;           // the card stands still for 1.5 s once in so many bytes (0: never)
static uint32_t cardPauses;
static uint32_t cardSize;
static int cardOpen, cardRemoved;

FRESULT f_open(FIL* fp, const char* path, BYTE mode) {
  (void)path;
  if (mode & FA_READ) return FR_NO_FILE;   // no wifi.cfg
  fp->open = 1;
  fp->pos = 0;
  cardSize = 0;
  cardOpen = 1;
  cardRemoved = 0;
  return FR_OK;
}
FRESULT f_close(FIL* fp) { fp->open = 0; cardOpen = 0; return FR_OK; }
FRESULT f_read(FIL* fp, void* b, UINT n, UINT* r) { (void)fp; (void)b; (void)n; *r = 0; return FR_DISK_ERR; }
FRESULT f_write(FIL* fp, const void* b, UINT n, UINT* w) {
  if (!fp->open || fp->pos + n > cardMax) return FR_DISK_ERR;
  if (cardPauseEvery && (fp->pos + n) / cardPauseEvery != fp->pos / cardPauseEvery) { fake_us += 1500000; ++cardPauses; }
  memcpy(card + fp->pos, b, n);
  fp->pos += n;
  if (fp->pos > cardSize) cardSize = fp->pos;
  *w = n;
  return FR_OK;
}
FRESULT f_lseek(FIL* fp, FSIZE_t o) { fp->pos = o; return FR_OK; }
FRESULT f_truncate(FIL* fp) { cardSize = fp->pos; return FR_OK; }
FRESULT f_unlink(const char* path) { (void)path; cardRemoved = 1; return FR_OK; }
FRESULT f_mkdir(const char* path) { (void)path; return FR_OK; }

// ---- The fake ESP

static struct {
  const uint8_t* reply;   // what the server sends (the whole HTTP reply)
  uint32_t len;
  uint32_t loseAt;        // a segment from here is lost...
  int loseTries;          // ...in the first loseTries connections
  uint32_t step;          // bytes that come in per question of the job
} sc;
static uint32_t sendPauseEvery;   // the sender stands still for 10 s once in so many bytes (0: never)
static uint32_t sendPauses;
static uint64_t sendUntil;

static struct {
  int conns;              // connections made (the try)
  uint32_t got;           // bytes of the stream in the ESP so far
  uint32_t buffered;      // ... of which not read yet
  uint32_t next;          // the next byte of the reply to come in
  int closed;             // the server closed (all of it is in)
  int freed;              // NINA freed the socket (asked the state after the close)
  uint32_t lostBytes;     // bytes the job lost by asking the state too early
  uint8_t buf[8192];
} esp;

static uint8_t lastCmd;
static const char* fakeVersion;   // the answer to GET_FW_VERSION (0: the command fails)
static struct {
  uint32_t lastAvail;     // the last count the ESP gave
  uint64_t changedUs;     // when it last changed
  uint64_t minSteady;     // the shortest time the count stood still before a GET_DATABUF
  int joins;              // join commands (SET_PASSPHRASE, SET_NET) the ESP got
  int errAvailAt;         // the n-th AVAIL_DATA_TCP of the first connection gets the error byte (0: none)
  int errAvailOn;         // ...and every one after it in that connection
  int errState;           // the first GET_CLIENT_STATE_TCP of the first connection gets the error byte
  int avails;
} fk;
static uint8_t lastIn[2][256];
static uint32_t lastInLen[2];


// More of the stream comes into the ESP
static void esp_arrive(void) {
  if (esp.closed || esp.freed) return;
  if (fake_us < sendUntil) return;
  uint32_t n = sc.step;
  if (sendPauseEvery && (esp.next + n) / sendPauseEvery != esp.next / sendPauseEvery) { sendUntil = fake_us + 10000000; ++sendPauses; }
  while (n && esp.next < sc.len && esp.buffered < sizeof(esp.buf)) {
    // The lost segment
    if (esp.conns <= sc.loseTries && esp.next == sc.loseAt) {
      esp.next += 1436;
      if (esp.next > sc.len) esp.next = sc.len;
      continue;
    }
    esp.buf[esp.buffered++] = sc.reply[esp.next++];
    --n;
  }
  if (esp.next >= sc.len) esp.closed = 1;   // the server closes at once after the last byte
}

static int put(uint8_t* out, uint32_t max, const void* p, uint32_t n) {
  (void)max;
  if (n + 2 > max) return FJ_NINA_EEND;
  out[0] = (uint8_t)n;
  out[1] = (uint8_t)(n >> 8);
  memcpy(out + 2, p, n);
  return 1;
}

// The answer of the fake ESP to the last command, as parameters in out (2 bytes of length, low
// first, then the bytes); the number of parameters
static int fake_answer(uint8_t cmd, uint8_t* out, uint32_t max) {
  uint8_t v = 1;
  switch (cmd) {
    case FJ_NINA_GET_CONN_STATUS: v = FJ_WL_CONNECTED; return put(out, max, &v, 1);
    case FJ_NINA_REQ_HOST_BY_NAME: return put(out, max, &v, 1);
    case FJ_NINA_GET_HOST_BY_NAME: { const uint8_t ip[4] = { 192, 168, 1, 20 }; return put(out, max, ip, 4); }
    case FJ_NINA_GET_SOCKET: v = 0; return put(out, max, &v, 1);
    case FJ_NINA_START_CLIENT_TCP:
      ++esp.conns;
      esp.got = esp.buffered = esp.next = 0;
      esp.closed = esp.freed = 0;
      return put(out, max, &v, 1);
    case FJ_NINA_GET_CLIENT_STATE_TCP:
      if (esp.closed) {
        // NINA: the client is not connected, so the socket is freed with what it still holds
        if (!esp.freed) esp.lostBytes += esp.buffered;
        esp.freed = 1;
        esp.buffered = 0;
      }
      v = esp.closed ? 0 : 4;
      return put(out, max, &v, 1);
    case FJ_NINA_SEND_DATA_TCP: {
      const uint8_t w[2] = { (uint8_t)lastInLen[1], (uint8_t)(lastInLen[1] >> 8) };
      return put(out, max, w, 2);
    }
    case FJ_NINA_DATA_SENT_TCP: return put(out, max, &v, 1);
    case FJ_NINA_AVAIL_DATA_TCP: {
      esp_arrive();
      const uint32_t a = esp.freed ? 0 : esp.buffered;
      if (a != fk.lastAvail) { fk.lastAvail = a; fk.changedUs = fake_us; }
      const uint8_t w[2] = { (uint8_t)a, (uint8_t)(a >> 8) };
      return put(out, max, w, 2);
    }
    case FJ_NINA_GET_DATABUF_TCP: {
      if (fake_us - fk.changedUs < fk.minSteady) fk.minSteady = fake_us - fk.changedUs;
      uint32_t want = lastIn[1][0] | (lastIn[1][1] << 8);
      if (esp.freed) want = 0;
      if (want > esp.buffered) want = esp.buffered;
      const int r = put(out, max, esp.buf, want);
      memmove(esp.buf, esp.buf + want, esp.buffered - want);
      esp.buffered -= want;
      return r;
    }
    case FJ_NINA_STOP_CLIENT_TCP: return put(out, max, &v, 1);
    case FJ_NINA_GET_FW_VERSION:
      if (!fakeVersion) return FJ_NINA_EFAIL;
      return put(out, max, fakeVersion, (uint32_t)strlen(fakeVersion) + 1);
    case FJ_NINA_SET_PASSPHRASE:
    case FJ_NINA_SET_NET: ++fk.joins; return put(out, max, &v, 1);
    default: return FJ_NINA_EFAIL;
  }
}

// ---- The SPI bytes of the fake ESP (FruitJamWifi.c talks to these)

static struct {
  int cs;                 // the chip select is low
  int wrote;              // this transfer is a command
  uint8_t cmd[300];       // the bytes of the command
  uint32_t cmdN;
  uint8_t reply[8192];    // the reply waiting for the next transfer
  uint32_t replyN, replyPos;
  int garbageAt;          // the reply to the n-th GET_DATABUF of a connection is garbage (0: never)
  int garbageSlow;        // ...and its bytes come slowly (100 us each)
  int garbageTries;       // ...in this many connections
  int databufs;           // GET_DATABUF commands in this connection
  uint32_t longestBytes;  // the most bytes read in one reply transfer
  uint32_t longestUs;     // the longest reply transfer
  uint32_t t0, bytes;
} wire;

bool gpio_get(unsigned pin) {
  // The ready line: low when the ESP waits for a transfer, high once it saw the chip select
  (void)pin;
  return wire.cs;
}

// A command has come in whole: parse it, make the reply
static void fake_command(void) {
  const uint8_t* c = wire.cmd;
  if (wire.cmdN < 4 || c[0] != 0xe0) return;
  lastCmd = c[1];
  const int n = c[2];
  const int in16 = lastCmd == FJ_NINA_SEND_DATA_TCP || lastCmd == FJ_NINA_GET_DATABUF_TCP;
  uint32_t o = 3;
  for (int i = 0; i < n && i < 2; ++i) {
    uint32_t l = c[o++];
    if (in16) l = (l << 8) | c[o++];
    lastInLen[i] = l;
    memcpy(lastIn[i], c + o, l < 256 ? l : 256);
    o += l;
  }
  uint8_t out[8192];
  const int count = fake_answer(lastCmd, out, sizeof(out));
  const int out16 = lastCmd == FJ_NINA_GET_DATABUF_TCP;
  uint8_t* r = wire.reply;
  uint32_t k = 0;
  r[k++] = 0xe0;
  r[k++] = (uint8_t)(lastCmd | 0x80);
  if (lastCmd == FJ_NINA_START_CLIENT_TCP) wire.databufs = 0;
  if ((lastCmd == FJ_NINA_AVAIL_DATA_TCP && esp.conns == 1 && fk.errAvailAt &&
       (++fk.avails == fk.errAvailAt || (fk.errAvailOn && fk.avails > fk.errAvailAt))) ||
      (lastCmd == FJ_NINA_GET_CLIENT_STATE_TCP && esp.conns == 1 && fk.errState && fk.errState--)) {
    // NINA 3.4.0 answers this now and then with its error byte (seen on the board)
    wire.reply[0] = 0xef;
    wire.reply[1] = 0xee;
    wire.replyN = 2;
    wire.replyPos = 0;
    return;
  }
  if (lastCmd == FJ_NINA_GET_DATABUF_TCP && esp.conns <= wire.garbageTries && ++wire.databufs == wire.garbageAt) {
    // Garbage after a right start: 200 parameters; of 65535 bytes each (more than NINA can
    // send), or, when slow, of 16 bytes each (3,600 bytes in all, but at 100 us a byte)
    r[k++] = 200;
    while (k + 18 <= sizeof(wire.reply)) {
      r[k++] = 0xff * !wire.garbageSlow;
      r[k++] = wire.garbageSlow ? 16 : 0xff;
      for (int m = 0; m < 16; ++m) r[k++] = 0x55;
    }
    while (k < sizeof(wire.reply)) r[k++] = 0x55;
    wire.replyN = k;
    wire.replyPos = 0;
    return;
  }
  if (count < 0) { r[k++] = 0xff; r[k++] = 0xee; wire.replyN = k; wire.replyPos = 0; return; }
  r[k++] = (uint8_t)count;
  uint32_t o2 = 0;
  for (int i = 0; i < count; ++i) {
    const uint32_t l = out[o2] | (out[o2 + 1] << 8);
    if (out16) r[k++] = (uint8_t)(l >> 8);
    r[k++] = (uint8_t)l;
    memcpy(r + k, out + o2 + 2, l);
    k += l;
    o2 += 2 + l;
  }
  r[k++] = 0xee;
  wire.replyN = k;
  wire.replyPos = 0;
}

void gpio_put(unsigned pin, bool value) {
  (void)pin;
  if (!value && !wire.cs) {
    wire.cs = 1;
    wire.wrote = 0;
    wire.cmdN = 0;
    wire.t0 = (uint32_t)fake_us;
    wire.bytes = 0;
  }
  else if (value && wire.cs) {
    wire.cs = 0;
    if (wire.wrote) fake_command();
    else {
      // A reply transfer ends: what it read is used up
      wire.replyN = wire.replyPos = 0;
      if (wire.bytes > wire.longestBytes) wire.longestBytes = wire.bytes;
      if ((uint32_t)fake_us - wire.t0 > wire.longestUs) wire.longestUs = (uint32_t)fake_us - wire.t0;
    }
  }
}

int spi_write_blocking(spi_inst_t* s, const uint8_t* src, size_t len) {
  (void)s;
  wire.wrote = 1;
  for (size_t i = 0; i < len && wire.cmdN < sizeof(wire.cmd); ++i) wire.cmd[wire.cmdN++] = src[i];
  return (int)len;
}

int spi_read_blocking(spi_inst_t* s, uint8_t tx, uint8_t* dst, size_t len) {
  (void)s; (void)tx;
  for (size_t i = 0; i < len; ++i) {
    // (the padding read of a command transfer gives filler)
    dst[i] = !wire.wrote && wire.replyPos < wire.replyN ? wire.reply[wire.replyPos++] : 0xff;
    ++wire.bytes;
    if (wire.garbageSlow && !wire.wrote && wire.replyN == sizeof(wire.reply)) fake_us += 100;
  }
  return (int)len;
}

// ---- The replies (the data of server.py /t/len/<n>)

static uint8_t body[BIG];
static uint8_t reply[BIG + 100000];

static void make_body(uint32_t n) {
  uint64_t x = (uint64_t)n * 2654435761u + 12345;
  for (uint32_t i = 0; i < n; ++i) {
    x = (x * 1103515245u + 12345) & 0xffffffffu;
    body[i] = (uint8_t)(x >> 16);
  }
}

// kind 0: Content-Length (claimed: the length said, may be more than sent); 1: chunked of 4000;
// 2: HTTP/1.0 without a length (the body ends at the close)
static uint32_t make_reply(int kind, uint32_t n, uint32_t claimed) {
  uint32_t o = 0;
  if (kind == 0) o = (uint32_t)sprintf((char*)reply, "HTTP/1.1 200 OK\r\nContent-Length: %u\r\n\r\n", claimed);
  if (kind == 1) o = (uint32_t)sprintf((char*)reply, "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n");
  if (kind == 2) o = (uint32_t)sprintf((char*)reply, "HTTP/1.0 200 OK\r\n\r\n");
  if (kind == 1) {
    for (uint32_t i = 0; i < n; i += 4000) {
      const uint32_t k = n - i < 4000 ? n - i : 4000;
      o += (uint32_t)sprintf((char*)reply + o, "%x\r\n", k);
      memcpy(reply + o, body + i, k);
      o += k;
      memcpy(reply + o, "\r\n", 2);
      o += 2;
    }
    memcpy(reply + o, "0\r\n\r\n", 5);
    o += 5;
  }
  else {
    memcpy(reply + o, body, n);
    o += n;
  }
  return o;
}

static const FjNetResult* run(int kind, uint32_t n, uint32_t sent, uint32_t loseAt, int loseTries, uint32_t step) {
  make_body(n);
  memset(&sc, 0, sizeof(sc));
  memset(&esp, 0, sizeof(esp));
  sc.reply = reply;
  sc.len = make_reply(kind, sent, n);
  sc.loseAt = loseAt;
  sc.loseTries = loseTries;
  sc.step = step;
  fk.lastAvail = 0;
  fk.changedUs = fake_us;
  fk.minSteady = (uint64_t)-1;
  const char* why = 0;
  if (!fj_net_get("example.test", 80, "/t/x", "/zxspectrum/downloads/x.tap", 0, &why)) {
    printf("cannot start: %s\n", why);
    return 0;
  }
  for (int i = 0; i < 2000000 && fj_net_busy(); ++i) {
    fj_net_poll();
    fake_us += 1000;
  }
  return fj_net_result();
}

static void good(const char* name, const FjNetResult* r, uint32_t n, int tries) {
  char t[160];
  snprintf(t, sizeof(t), "%s: err %d (%s) bytes %u tries %u file %u lost %u", name, r ? r->err : 99, r && r->why ? r->why : "-",
    r ? r->bytes : 0, r ? r->tries : 0, cardSize, esp.lostBytes);
  const int ok = r && r->err == 0 && r->bytes == n && r->crc == crc32(0, body, n) && cardSize == n && !memcmp(card, body, n) &&
    !cardRemoved && r->tries == tries && esp.lostBytes == 0;
  check(ok, t);
  if (ok) printf("ok   %s\n", t);
}

static void bad(const char* name, const FjNetResult* r, const char* why) {
  char t[160];
  snprintf(t, sizeof(t), "%s: err %d (%s) tries %u removed %d", name, r ? r->err : 99, r && r->why ? r->why : "-", r ? r->tries : 0, cardRemoved);
  const int ok = r && r->err != 0 && r->why && !strcmp(r->why, why) && r->tries == FJ_NET_TRIES && cardRemoved;
  check(ok, t);
  if (ok) printf("ok   %s\n", t);
}

int main(void) {
  fj_net_boot();
  const uint32_t N = 300000;
  good("length, no fault", run(0, N, N, 0, 0, 2920), N, 1);
  // The last 2,920 bytes are in the ESP when the server closes: all of them must be read
  good("length, the tail in the ESP at the close", run(0, N, N, 0, 0, 2920), N, 1);
  good("length, small steps", run(0, N, N, 0, 0, 536), N, 1);
  good("length, a segment lost in try 1", run(0, N, N, 165000, 1, 2920), N, 2);
  good("length, a segment lost in tries 1 and 2", run(0, N, N, 18000, 2, 2920), N, 3);
  bad("length, a segment lost in every try", run(0, N, N, 129000, 3, 2920), "the connection closed too early");
  bad("length, the body really short", run(0, N, N - 1436, 0, 0, 2920), "the connection closed too early");
  good("chunked, no fault", run(1, N, N, 0, 0, 2920), N, 1);
  good("chunked, a segment lost in try 1", run(1, N, N, 100000, 1, 2920), N, 2);
  good("close-delimited, no fault", run(2, N, N, 0, 0, 2920), N, 1);
  for (int slow = 0; slow < 2; ++slow) {
    // Garbage after a right start in the 20th GET_DATABUF of the first try
    uint32_t m0, l0;
    fj_nina_reply_stats(&m0, &l0, true);
    wire.garbageAt = 20;
    wire.garbageSlow = slow;
    wire.garbageTries = 1;
    wire.longestBytes = wire.longestUs = 0;
    const FjNetResult* r = run(0, N, N, 0, 0, 2920);
    wire.garbageAt = 0;
    uint32_t m1, l1;
    fj_nina_reply_stats(&m1, &l1, false);
    char t[200];
    snprintf(t, sizeof(t), "a garbage reply%s: misframed %u, the longest reply transfer %u bytes %u us", slow ? " (slow bytes)" : "",
      m1 - m0, wire.longestBytes, wire.longestUs);
    const int ok = m1 - m0 == 1 && wire.longestBytes <= 4096 + 20 && wire.longestUs <= 250000 + 20000;
    check(ok, t);
    if (ok) printf("ok   %s\n", t);
    good(slow ? "length, a slow garbage reply in try 1" : "length, a garbage reply in try 1", r, N, 2);
  }
  {
    // An empty body (the service answers some ids with 200 and nothing): an error, no file
    const FjNetResult* r = run(0, 0, 0, 0, 0, 2920);
    check(r && r->err && r->why && !strcmp(r->why, "the server sent an empty file") && cardRemoved, "an empty body is an error, no file");
    if (r && r->err && cardRemoved) printf("ok   an empty body: %s, file removed\n", r->why);
  }
  {
    // A body that ends at the close cannot be checked: a lost segment gives a short file without
    // an error (docs/next/fruitjam.md says so; the service always sends a length)
    const FjNetResult* r = run(2, N, N, 50000, 1, 2920);
    check(r && r->err == 0 && r->bytes == N - 1436 && r->tries == 1, "close-delimited, a lost segment is not seen");
    if (r && r->err == 0 && r->bytes == N - 1436) printf("ok   close-delimited, a lost segment is not seen (bytes %u)\n", r->bytes);
  }
  // ---- The NINA version: the reads paced and the reset before a second join only on old ones
  {
    // Not known (the cases above: the ESP did not answer GET_FW_VERSION): as 3.1.0
    check(fj_net_nina_num() == 0, "the version not known before it is asked");
    const FjNetResult* r = run(0, N, N, 0, 0, 2920);
    check(fk.minSteady >= 8000, "version not known: the reads are paced (8 ms steady)");
    good("version not known, paced", r, N, 1);
    // 3.1.0, asked by the poll once the ESP has started (no job running)
    fakeVersion = "3.1.0";
    for (int i = 0; i < 3000 && !fj_net_nina_num(); ++i) { fj_net_poll(); fake_us += 1000; }
    check(fj_net_nina_num() == 301, "the poll asks the version at the start: 3.1.0 is 301");
    printf("%s the poll asked the version: %u\n", fj_net_nina_num() == 301 ? "ok  " : "FAIL", (unsigned)fj_net_nina_num());
  }
  for (int v = 0; v < 2; ++v) {
    char ver[12];
    fakeVersion = v ? "3.4.0" : "3.1.0";
    check(fj_net_version(ver, sizeof(ver)) && !strcmp(ver, fakeVersion) && fj_net_nina_num() == (v ? 304u : 301u), "the version read");
    const char* name = v ? "NINA 3.4.0" : "NINA 3.1.0";
    char t[160];
    const FjNetResult* r = run(0, N, N, 0, 0, 2920);
    snprintf(t, sizeof(t), "%s: reads %s (the count stood still at least %llu us before a read)", name, v ? "at once" : "paced",
      (unsigned long long)fk.minSteady);
    check(v ? fk.minSteady < 8000 : fk.minSteady >= 8000, t);
    printf("%s %s\n", (v ? fk.minSteady < 8000 : fk.minSteady >= 8000) ? "ok  " : "FAIL", t);
    good(v ? "NINA 3.4.0, no fault" : "NINA 3.1.0, no fault", r, N, 1);
    // An error byte to the count question once in the middle of the body, and to the state
    // question once: asked again, one try (every version)
    fk.errAvailAt = 40;
    fk.avails = 0;
    good(v ? "NINA 3.4.0, an error byte to AVAIL: asked again" : "NINA 3.1.0, an error byte to AVAIL: asked again", run(0, N, N, 0, 0, 2920), N, 1);
    fk.errAvailAt = 0;
    fk.errState = 1;
    good(v ? "NINA 3.4.0, an error byte to the state: asked again" : "NINA 3.1.0, an error byte to the state: asked again", run(0, N, N, 0, 0, 2920), N, 1);
    fk.errState = 0;
    // Error bytes that go on (the ESP has lost the socket): the try still ends after 2 s, the GET
    // is sent again
    {
      fk.errAvailAt = 40;
      fk.errAvailOn = 1;
      fk.avails = 0;
      const uint64_t t0 = fake_us;
      const FjNetResult* r = run(0, N, N, 0, 0, 2920);
      fk.errAvailAt = fk.errAvailOn = 0;
      good(v ? "NINA 3.4.0, error bytes that go on: the GET again" : "NINA 3.1.0, error bytes that go on: the GET again", r, N, 2);
      snprintf(t, sizeof(t), "%s: error bytes that go on end the try after %.1f s", name, (double)(fake_us - t0) / 1e6);
      check(fake_us - t0 < 10000000, t);
      printf("%s %s\n", fake_us - t0 < 10000000 ? "ok  " : "FAIL", t);
    }
    // The retries stay in both
    good(v ? "NINA 3.4.0, a segment lost in try 1" : "NINA 3.1.0, a segment lost in try 1", run(0, N, N, 165000, 1, 2920), N, 2);
    bad(v ? "NINA 3.4.0, a segment lost in every try" : "NINA 3.1.0, a segment lost in every try", run(0, N, N, 129000, 3, 2920), "the connection closed too early");
    // Two joins: the ESP is reset before the second one only below 3.4.0
    const char* why;
    const int r0 = resets, j0 = fk.joins;
    for (int k = 0; k < 2; ++k) {
      check(fj_net_join("ExampleNet", "example-pass", &why), "a join starts");
      for (int i = 0; i < 30000 && fj_net_busy(); ++i) { fj_net_poll(); fake_us += 1000; }
    }
    snprintf(t, sizeof(t), "%s: two joins, %d resets of the ESP, %d join commands", name, resets - r0, fk.joins - j0);
    const int ok = resets - r0 == (v ? 0 : 1) && fk.joins - j0 == 2;
    check(ok, t);
    printf("%s %s\n", ok ? "ok  " : "FAIL", t);
  }
  // ---- Card images by "wifi get" (NINA 3.4.0 from here on)
  {
    static const uint32_t size[4] = { 8u * 1024u * 1024u + 1, 34u * 1024u * 1024u, 64u * 1024u * 1024u, BIG };
    char t[160];
    for (int i = 0; i < 4; ++i) {
      snprintf(t, sizeof(t), "wifi get of %u bytes", size[i]);
      good(t, run(0, size[i], size[i], 0, 0, 2920), size[i], 1);
    }
    // The sender stands still for 10 s and the card for 1.5 s, about every 7 and 5 MB
    sendPauseEvery = 7000000;
    cardPauseEvery = 5000000;
    sendPauses = cardPauses = 0;
    good("wifi get of 70 MB with pauses", run(0, BIG, BIG, 0, 0, 2920), BIG, 1);
    snprintf(t, sizeof(t), "the pauses: %u of the sender, %u of the card", sendPauses, cardPauses);
    check(sendPauses >= 10 && cardPauses >= 14, t);
    printf("%s %s\n", sendPauses >= 10 && cardPauses >= 14 ? "ok  " : "FAIL", t);
    good("wifi get of 70 MB with pauses, a segment lost at 69 MB in try 1", run(0, BIG, BIG, 69u * 1024u * 1024u, 1, 2920), BIG, 2);
    sendPauseEvery = cardPauseEvery = 0;
    // The card is full after 20 MB
    cardMax = 20u * 1024u * 1024u;
    const FjNetResult* r = run(0, BIG, BIG, 0, 0, 2920);
    int ok = r && r->err && r->why && !strcmp(r->why, "cannot write") && r->tries == 1 && cardRemoved;
    check(ok, "a full card: cannot write, file removed");
    if (ok) printf("ok   a full card: %s, file removed\n", r->why);
    cardMax = sizeof(card);
    // A length above the limit: refused on the header
    make_body(1000);
    sc.len = make_reply(0, 1000, 1000000001u);
    sc.loseTries = 0;
    esp.conns = 0;
    const char* why;
    check(fj_net_get("example.test", 80, "/t/x", "/zxspectrum/downloads/x.img", 0, &why), "a get starts");
    for (int i = 0; i < 100000 && fj_net_busy(); ++i) { fj_net_poll(); fake_us += 1000; }
    r = fj_net_result();
    ok = r->err && r->why && !strcmp(r->why, "too big") && r->bytes == 0 && cardRemoved;
    check(ok, "1,000,000,001 bytes: too big, file removed");
    if (ok) printf("ok   1,000,000,001 bytes: %s, file removed\n", r->why);
    // The service (a download by its id) stays at 8 MB
    for (int i = 0; i < 2; ++i) {
      const uint32_t n = 8u * 1024u * 1024u + (uint32_t)i;
      make_body(n);
      sc.len = make_reply(0, n, n);
      esp.conns = 0;
      check(fj_net_download(1, "x.nex", &why), "a download starts");
      for (int k = 0; k < 2000000 && fj_net_busy(); ++k) { fj_net_poll(); fake_us += 1000; }
      r = fj_net_result();
      ok = i ? r->err && r->why && !strcmp(r->why, "too big") && r->bytes == 0 && cardRemoved : !r->err && r->bytes == n && cardSize == n;
      snprintf(t, sizeof(t), "a download of the service, %u bytes: %s", n, r->why ? r->why : "saved");
      check(ok, t);
      if (ok) printf("ok   %s\n", t);
    }
  }
  printf("test_jobs: %d passed, %d failed\n", passes, fails);
  return fails ? 1 : 0;
}
