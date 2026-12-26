// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* board.cpp: the control port of the image on the PC, with both its links, for remote_test.py:
   - the code of the image: FruitJamRemote.c, FruitJamNet.c, FruitJamWifi.c,
     FruitJamHttp.c, the guard of the card (FruitJamFsGuard.c) and, out of FruitJamControl.cpp, the
     output, the transfers, the WiFi commands and the poll (mkboard.py);
   - the USB port is a pty (its name is the first line printed);
   - the ESP is a fake one at the bytes of the SPI, which behaves as the NINA firmware does
     (CommandHandler.cpp of 3.1.0 and 3.4.0) and whose sockets are real ones on 127.0.0.1;
   - the card is a folder.
   board <folder>; environment: FAKE_NINA (3.4.0), FAKE_LOSE (1: a segment is lost when the socket
   is read while more comes in, as 3.1.0 does), FAKE_LOSE_AT (in the n-th big read), FAKE_ERR (one of so many commands gets an error
   byte), FAKE_FULL (bytes the card takes), FAKE_SLOW (ms to open a file for writing), FAKE_NOPACE. SIGUSR1: the WiFi goes or comes back. SIGUSR2: the ESP is
   reset. The end of the output has the figures (on SIGTERM). */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>
#include <dirent.h>
#define DIR FF_DIR
#include "ff.h"
#undef DIR
#include "pico/time.h"
#include "hardware/spi.h"
#include "hardware/gpio.h"
#include "FruitJamSend.h"
#include "FruitJamNet.h"
#include "FruitJamWifi.h"
#include "FruitJamRemote.h"
#include "FruitJamWeb.h"

// ---- The card

static const char* root;
static uint32_t card_full = 0xffffffffu, card_slow;
static void where(char* o, const char* p) {
  // As FatFs: '\' is '/', dots and spaces at the end of a name do not count, and no more '/'
  int n = snprintf(o, 600, "%s/%s", root, p);
  if (n > 599) n = 599;
  for (char* c = o + strlen(root); *c; ++c) if (*c == '\\') *c = '/';
  while (n > 0 && (o[n - 1] == '/' || o[n - 1] == '.' || o[n - 1] == ' ')) o[--n] = 0;
}
extern "C" {
FRESULT f_open(FIL* fp, const TCHAR* path, BYTE mode) {
  char p[700];
  where(p, path);
  struct stat st;
  const bool there = !stat(p, &st);
  if (there && S_ISDIR(st.st_mode)) return FR_NO_FILE;
  if (mode & FA_WRITE) usleep(card_slow * 1000);   // (a real card: the clusters of a file that is written over are freed)
  if (mode & FA_CREATE_NEW) { if (there) return FR_EXIST; fp->f = fopen(p, "w+b"); }
  else if (mode & FA_CREATE_ALWAYS) fp->f = fopen(p, "w+b");
  else fp->f = fopen(p, mode & FA_WRITE ? "r+b" : "rb");
  if (!fp->f) return FR_NO_FILE;
  fseek(fp->f, 0, SEEK_END);
  fp->size = (FSIZE_t)ftell(fp->f);
  rewind(fp->f);
  return FR_OK;
}
FRESULT f_close(FIL* fp) { return fclose(fp->f) ? FR_DISK_ERR : FR_OK; }
FRESULT f_read(FIL* fp, void* b, UINT n, UINT* r) { *r = (UINT)fread(b, 1, n, fp->f); return FR_OK; }
FRESULT f_write(FIL* fp, const void* b, UINT n, UINT* w) {
  if ((uint32_t)ftell(fp->f) + n > card_full) { *w = 0; return FR_OK; }   // (a full card, as FatFs says it)
  *w = (UINT)fwrite(b, 1, n, fp->f);
  return FR_OK;
}
FRESULT f_lseek(FIL* fp, FSIZE_t o) { fseek(fp->f, (long)o, SEEK_SET); return FR_OK; }
FRESULT f_truncate(FIL* fp) { fflush(fp->f); return ftruncate(fileno(fp->f), ftell(fp->f)) ? FR_DISK_ERR : FR_OK; }
FRESULT f_unlink(const TCHAR* path) { char p[700]; where(p, path); return remove(p) ? FR_NO_FILE : FR_OK; }
FRESULT f_rename(const TCHAR* a, const TCHAR* b) { char p[700], q[700]; where(p, a); where(q, b); struct stat st; if (!stat(q, &st)) return FR_EXIST; return rename(p, q) ? FR_NO_FILE : FR_OK; }
FRESULT f_mkdir(const TCHAR* path) { char p[700]; where(p, path); return mkdir(p, 0755) ? (errno == EEXIST ? FR_EXIST : FR_NO_FILE) : FR_OK; }
FRESULT f_stat(const TCHAR* path, FILINFO* fi) {
  char p[700];
  where(p, path);
  struct stat st;
  if (stat(p, &st)) return FR_NO_FILE;
  fi->fsize = (FSIZE_t)st.st_size;
  fi->fattrib = S_ISDIR(st.st_mode) ? AM_DIR : 0;
  return FR_OK;
}
FRESULT f_opendir(FF_DIR* d, const TCHAR* path) { char p[700]; where(p, path); snprintf(d->path, sizeof(d->path), "%.299s", p); d->d = opendir(p); return d->d ? FR_OK : FR_NO_FILE; }
FRESULT f_readdir(FF_DIR* d, FILINFO* fi) {
  for (;;) {
    const dirent* e = readdir((::DIR*)d->d);
    fi->fname[0] = 0;
    if (!e) return FR_OK;
    if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
    snprintf(fi->fname, sizeof(fi->fname), "%s", e->d_name);
    char p[900];
    snprintf(p, sizeof(p), "%s/%s", d->path, e->d_name);
    struct stat st;
    stat(p, &st);
    fi->fsize = (FSIZE_t)st.st_size;
    fi->fattrib = S_ISDIR(st.st_mode) ? AM_DIR : 0;
    return FR_OK;
  }
}
FRESULT f_closedir(FF_DIR* d) { closedir((::DIR*)d->d); return FR_OK; }
}

// ---- The fake ESP: the sockets as NINA has them

#define SOCKS 10
static struct { int mode; int fd; int lfd; int waiting; bool connected; uint64_t lastIn; int lastN; } sk[SOCKS];
static bool esp_joined = true;
static int nina_num = 304;
static const char* nina = "3.4.0";
static bool lose;
static int lose_at;
static unsigned err_every, questions, garble_at, given;   // FAKE_GARBLE=n: the reply to the n-th accept that gives a connection cannot be read
static uint32_t lost_segments;
static uint32_t cmds_of[256];
static volatile sig_atomic_t sig_wifi, sig_reset, sig_end;

static struct { bool on; int s; uint8_t b[4096]; uint32_t n, done; uint64_t until; } snd;
static struct { bool cs, wrote; uint8_t cmd[4600]; uint32_t cmdN; uint8_t reply[4600]; uint32_t replyN, pos; uint64_t readyAt; } wire;

static void nonblock(int fd) { fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK); }

static int waiting_bytes(int s) {
  int n = 0;
  if (sk[s].fd < 0 || ioctl(sk[s].fd, FIONREAD, &n)) return 0;
  if (n > 5744) n = 5744;   // (the window of the ESP)
  if (n != sk[s].lastN) { sk[s].lastN = n; sk[s].lastIn = get_absolute_time(); }
  return n;
}

static bool sock_alive(int s) {
  if (sk[s].fd < 0) return false;
  char c;
  const ssize_t r = recv(sk[s].fd, &c, 1, MSG_PEEK | MSG_DONTWAIT);
  return r > 0 || (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK));
}

static void sock_stop(int s) {
  if (sk[s].fd >= 0) close(sk[s].fd);
  sk[s].fd = -1;
  sk[s].mode = 0;       // (the listener goes on, as in NINA)
  sk[s].connected = false;
}

static void send_more() {
  if (!snd.on) return;
  bool dead = sk[snd.s].fd < 0;
  if (!dead) {
    const ssize_t r = send(sk[snd.s].fd, snd.b + snd.done, snd.n - snd.done, MSG_DONTWAIT | MSG_NOSIGNAL);
    if (r > 0) { snd.done += (uint32_t)r; snd.until = get_absolute_time() + 10000000; }
    else if (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK) { dead = true; close(sk[snd.s].fd); sk[snd.s].fd = -1; }
  }
  if (snd.done < snd.n && !dead && get_absolute_time() < snd.until) return;
  snd.on = false;
  const uint8_t r[7] = { 0xe0, FJ_NINA_SEND_DATA_TCP | 0x80, 1, 2, (uint8_t)snd.done, (uint8_t)(snd.done >> 8), 0xee };
  memcpy(wire.reply, r, 7);
  wire.replyN = 7;
}

static void answer1(uint8_t c, int v) {
  const uint8_t r[6] = { 0xe0, (uint8_t)(c | 0x80), 1, 1, (uint8_t)v, 0xee };
  memcpy(wire.reply, r, 6);
  wire.replyN = 6;
}
static void answer(uint8_t c, const void* p, uint32_t n, bool wide = false) {
  uint32_t k = 0;
  wire.reply[k++] = 0xe0; wire.reply[k++] = c | 0x80; wire.reply[k++] = 1;
  if (wide) wire.reply[k++] = (uint8_t)(n >> 8);
  wire.reply[k++] = (uint8_t)n;
  memcpy(wire.reply + k, p, n);
  k += n;
  wire.reply[k++] = 0xee;
  wire.replyN = k;
}

static void esp_command() {
  const uint8_t* c = wire.cmd;
  const uint8_t cmd = c[1];
  ++cmds_of[cmd];
  wire.pos = 0;
  // (as CommandHandlerClass::handle: with this answer the command was not carried out)
  if (err_every && ++questions % err_every == 0) { wire.reply[0] = 0xef; wire.reply[1] = 0; wire.reply[2] = 0xee; wire.replyN = 3; return; }
  switch (cmd) {
    case FJ_NINA_GET_CONN_STATUS: answer1(cmd, esp_joined ? FJ_WL_CONNECTED : FJ_WL_DISCONNECTED); break;
    case FJ_NINA_GET_IPADDR: { const uint8_t ip[4] = { 192, 0, 2, 10 }; answer(cmd, ip, 4); break; }
    case FJ_NINA_GET_CURR_SSID: answer(cmd, "MyNetwork", 9); break;
    case FJ_NINA_GET_CURR_RSSI: { const int32_t v = -50; answer(cmd, &v, 4); break; }
    case FJ_NINA_GET_FW_VERSION: answer(cmd, nina, (uint32_t)strlen(nina) + 1); break;
    case FJ_NINA_SET_PASSPHRASE: case FJ_NINA_SET_NET: esp_joined = true; answer1(cmd, 1); break;
    case FJ_NINA_DISCONNECT: esp_joined = false; answer1(cmd, 1); break;
    case FJ_NINA_REQ_HOST_BY_NAME: answer1(cmd, 1); break;
    case FJ_NINA_GET_HOST_BY_NAME: { const uint8_t ip[4] = { 127, 0, 0, 1 }; answer(cmd, ip, 4); break; }
    case FJ_NINA_GET_SOCKET: {
      int v = 255;
      for (int i = 0; i < SOCKS && v == 255; ++i) if (!sk[i].mode) v = i;
      answer1(cmd, v);
      break;
    }
    case FJ_NINA_START_SERVER_TCP: {
      const int port = (c[4] << 8) | c[5], s = c[7];
      if (sk[s].lfd < 0) {
        const int l = socket(AF_INET, SOCK_STREAM, 0), one = 1;
        setsockopt(l, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        // (the window of the ESP is small)
        const int w = 4096;
        setsockopt(l, SOL_SOCKET, SO_RCVBUF, &w, sizeof(w));
        const int w2 = 8192;
        setsockopt(l, SOL_SOCKET, SO_SNDBUF, &w2, sizeof(w2));
        sockaddr_in a = {};
        a.sin_family = AF_INET; a.sin_port = htons((uint16_t)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (bind(l, (sockaddr*)&a, sizeof(a)) || listen(l, 4)) { close(l); answer1(cmd, 0); break; }
        nonblock(l);
        sk[s].lfd = l;
      }
      sk[s].mode = 1;
      answer1(cmd, 1);
      break;
    }
    case FJ_NINA_GET_STATE_TCP: answer1(cmd, sk[c[4]].lfd >= 0); break;
    case FJ_NINA_START_CLIENT_TCP: {
      const int s = c[12];
      sockaddr_in a = {};
      a.sin_family = AF_INET;
      memcpy(&a.sin_addr, c + 4, 4);
      memcpy(&a.sin_port, c + 9, 2);
      sk[s].fd = socket(AF_INET, SOCK_STREAM, 0);
      sk[s].mode = 1;
      const bool ok = !connect(sk[s].fd, (sockaddr*)&a, sizeof(a));
      if (ok) { nonblock(sk[s].fd); sk[s].connected = true; } else { close(sk[s].fd); sk[s].fd = -1; }
      answer1(cmd, ok);
      break;
    }
    case FJ_NINA_AVAIL_DATA_TCP: {
      const int s = c[4];
      uint16_t v = 0;
      if (sk[s].mode && sk[s].lfd >= 0) {
        v = 255;
        // (the byte where the second parameter would be, whether it was sent or not)
        if (c[2] == 2 && c[6]) {
          for (int i = 0; i < SOCKS; ++i) {
            if (sk[i].mode) continue;
            const int f = accept(sk[s].lfd, 0, 0);
            if (f >= 0) { nonblock(f); sk[i].fd = f; sk[i].mode = 1; sk[i].connected = false; sk[i].lastN = 0; v = (uint16_t)i; }
            break;
          }
        }
      }
      else if (sk[s].mode) v = (uint16_t)waiting_bytes(s);
      answer(cmd, &v, 2);
      if (sk[s].lfd >= 0 && v < SOCKS && ++given == garble_at) wire.reply[wire.replyN - 1] = 0;
      break;
    }
    case FJ_NINA_GET_CLIENT_STATE_TCP: {
      const int s = c[4];
      const bool up = sk[s].mode && sock_alive(s);
      if (!up && sk[s].connected && nina_num >= 304) { sk[s].mode = 0; sk[s].connected = false; }
      answer1(cmd, up ? 4 : 0);
      break;
    }
    case FJ_NINA_STOP_CLIENT_TCP: sock_stop(c[4]); answer1(cmd, 1); break;
    case FJ_NINA_DATA_SENT_TCP: answer1(cmd, 1); break;
    case FJ_NINA_GET_DATABUF_TCP: {
      const int s = c[5];
      uint32_t n = c[8] | (c[9] << 8);
      static uint8_t b[4096];
      waiting_bytes(s);
      // NINA 3.1.0: a segment that comes in while the socket is read can be lost
      const bool moving = get_absolute_time() - sk[s].lastIn < 3000;
      ssize_t r = sk[s].fd >= 0 && n ? recv(sk[s].fd, b, n, MSG_DONTWAIT) : 0;
      if (r < 0) r = 0;
      static int reads;
      if (lose_at && r > 1436 && ++reads == lose_at) { r -= 1436; ++lost_segments; }
      if (lose && moving && r > 1436) { r -= 1436; ++lost_segments; }
      answer(cmd, b, (uint32_t)r, true);
      break;
    }
    case FJ_NINA_SEND_DATA_TCP: {
      snd.s = c[5];
      snd.n = (uint32_t)(c[6] << 8) | c[7];
      memcpy(snd.b, c + 8, snd.n);
      snd.done = 0;
      snd.on = true;
      snd.until = get_absolute_time() + 10000000;
      break;
    }
    default: wire.reply[0] = 0xef; wire.reply[1] = 0; wire.reply[2] = 0xee; wire.replyN = 3; break;
  }
}

static void esp_reset() {
  for (int i = 0; i < SOCKS; ++i) {
    if (sk[i].fd >= 0) close(sk[i].fd);
    if (sk[i].lfd >= 0) close(sk[i].lfd);
    sk[i] = { 0, -1, -1, 0, false, 0, 0 };
  }
  snd.on = false;
  wire = {};
}

static bool nopace;   // without the time the bytes take on the board's SPI
static void spi_time(size_t n) {
  if (nopace) return;
  const uint64_t t = get_absolute_time() + n;   // 8 MHz: a byte is a microsecond
  while (get_absolute_time() < t) {}
}
extern "C" {
bool gpio_get(unsigned pin) {
  if (pin != 3) return true;
  if (wire.cs) return true;
  send_more();
  return snd.on || get_absolute_time() < wire.readyAt;
}
void gpio_put(unsigned pin, bool v) {
  if (pin != 46) return;
  if (!v) { wire.cs = true; wire.wrote = false; wire.cmdN = 0; return; }
  if (!wire.cs) return;
  wire.cs = false;
  if (wire.wrote) {
    esp_command();
    wire.readyAt = get_absolute_time() + (nopace ? 0 : 150);   // the ESP works on it
  }
}
int spi_write_blocking(spi_inst_t*, const uint8_t* p, size_t n) {
  wire.wrote = true;
  if (wire.cmdN + n <= sizeof(wire.cmd)) memcpy(wire.cmd + wire.cmdN, p, n);
  wire.cmdN += (uint32_t)n;
  spi_time(n);
  return (int)n;
}
int spi_read_blocking(spi_inst_t*, uint8_t, uint8_t* p, size_t n) {
  for (size_t i = 0; i < n; ++i) p[i] = wire.pos < wire.replyN ? wire.reply[wire.pos++] : 0xff;
  spi_time(n);
  return (int)n;
}
void fruitJamAudioResetShared(void) { esp_reset(); esp_joined = false; }
}

// ---- The USB port: a pty

static int M;
static uint32_t drops;
static bool con;
static uint8_t utx[4096], urx[4096];
static uint32_t utxn, urxn;
static void usb_task() {
  pollfd p = { M, POLLIN, 0 };
  poll(&p, 1, 0);
  const bool c = !(p.revents & POLLHUP);
  if (con && !c) ++drops;
  con = c;
  if (!c) return;
  if (urxn < 2048) { const ssize_t r = read(M, urx + urxn, 2048 - urxn); if (r > 0) urxn += (uint32_t)r; }
  if (utxn) { const ssize_t w = write(M, utx, utxn); if (w > 0) { memmove(utx, utx + w, utxn - (size_t)w); utxn -= (uint32_t)w; } }
}
static bool fj_usb_connected() { usb_task(); return con; }
static uint32_t fj_usb_read(uint8_t* b, uint32_t n) { usb_task(); if (n > urxn) n = urxn; memcpy(b, urx, n); memmove(urx, urx + n, urxn - n); urxn -= n; return n; }
static uint32_t fj_usb_write_space() { usb_task(); return con ? sizeof(utx) - utxn : 0; }
static uint32_t fj_usb_write(const uint8_t* b, uint32_t n) { usb_task(); if (!con) return 0; if (n > sizeof(utx) - utxn) n = sizeof(utx) - utxn; memcpy(utx + utxn, b, n); utxn += n; return n; }
static int fj_usb_peek() { usb_task(); return urxn ? urx[0] : -1; }
static void fj_usb_write_clear() { utxn = 0; }
static uint32_t fj_usb_drops() { return drops; }

// ---- What the parts of FruitJamControl.cpp need of the board

#define ZX_HSTX_DUMP_LINES 8
static void ZxHstxDumpRequest(uint32_t, uint32_t) {}
static bool ZxHstxDumpReady() { return true; }
static const uint16_t* ZxHstxDumpLine(uint32_t i) { static uint16_t l[720]; for (uint32_t k = 0; k < 720; ++k) l[k] = (uint16_t)((k * i) & 511); return l; }
struct Lines { uint32_t lines; };
static Lines ZxHstxRenderLoopStats(bool) { return { 288 }; }
struct FruitJamControlContext { int x; };
static FruitJamControlContext* fj_ctx;
static void fj_input_sim_key(uint32_t, bool) {}
// (when a key went down or up: to keys.txt)
static void fj_input_zx_key(uint8_t, uint8_t, bool down) {
  char p[700];
  snprintf(p, sizeof(p), "%s/keys.txt", root);
  if (FILE* f = fopen(p, "a")) { fprintf(f, "%s %llu\n", down ? "down" : "up", (unsigned long long)get_absolute_time()); fclose(f); }
}
static bool fj_zx_key(const char*, uint8_t* line, uint8_t* mask) { *line = *mask = 1; return true; }
uint32_t fj_main_loop_ms;
static uint32_t fj_free_ram() { return 0; }
static void rom_reset_usb_boot_extra(int, uint32_t, bool) { printf("BOOTSEL\n"); exit(3); }
static uint32_t restarts;
static void fj_clock_restart() { ++restarts; esp_reset(); fj_remote_boot(); }
static void test_status();

#define FJ_NET_DIAG 0
#define DIR FF_DIR
#include "control.inc"
#undef DIR

static void test_status() {
  for (int i = 0; i < 30; ++i) fj_printf("status line %d of the test board, about as long as the real ones are\n", i);
  fj_printf("restarts %lu\n", (unsigned long)restarts);
}

// FAKE_POLL: us between two polls while no transfer runs, as in the main loops that give the time to their machine (4000 there)
static uint32_t poll_us = 0;

int main(int, char** v) {
  root = v[1];
  const char* e;
  if ((e = getenv("FAKE_NINA"))) { nina = e; nina_num = atoi(e) * 100 + atoi(strchr(e, '.') + 1); }
  lose = getenv("FAKE_LOSE") != 0;
  nopace = getenv("FAKE_NOPACE") != 0;
  if ((e = getenv("FAKE_LOSE_AT"))) lose_at = atoi(e);
  if ((e = getenv("FAKE_POLL"))) poll_us = (uint32_t)atol(e);
  if ((e = getenv("FAKE_GARBLE"))) garble_at = (unsigned)atoi(e);
  if ((e = getenv("FAKE_ERR"))) err_every = (unsigned)atoi(e);
  if ((e = getenv("FAKE_SLOW"))) card_slow = (uint32_t)atol(e);
  if ((e = getenv("FAKE_FULL"))) card_full = (uint32_t)atol(e);
  signal(SIGUSR1, [](int) { sig_wifi = 1; });
  signal(SIGUSR2, [](int) { sig_reset = 1; });
  signal(SIGTERM, [](int) { sig_end = 1; });
  signal(SIGPIPE, SIG_IGN);
  esp_reset();
  M = posix_openpt(O_RDWR | O_NOCTTY);
  grantpt(M);
  unlockpt(M);
  nonblock(M);
  const int h = open(ptsname(M), O_RDWR | O_NOCTTY);
  termios t;
  tcgetattr(h, &t);
  cfmakeraw(&t);
  tcsetattr(h, TCSANOW, &t);
  close(h);
  fj_control_init(0);
  fj_net_boot();
  printf("%s\n", ptsname(M));
  fflush(stdout);
  uint32_t n = 0;
  while (!sig_end) {
    if (sig_wifi) { sig_wifi = 0; esp_joined = !esp_joined; }
    if (sig_reset) { sig_reset = 0; esp_reset(); esp_joined = true; }
    static bool held;
    static uint64_t polled;
    if (held || get_absolute_time() - polled >= poll_us) { polled = get_absolute_time(); held = fj_control_poll(); }
    // The line of the menu, each time it changes, to menu.txt
    static char line[80];
    char now[80];
    zx_menu_net_text(now, sizeof(now));
    if (strcmp(now, line)) {
      strcpy(line, now);
      char p[700];
      snprintf(p, sizeof(p), "%s/menu.txt", root);
      if (FILE* m = fopen(p, "a")) { fprintf(m, "%s\n", line); fclose(m); }
    }
    if (!held) usleep(200);   // the emulator
    ++n;
  }
  uint32_t mis, longest;
  fj_nina_reply_stats(&mis, &longest, false);
  printf("rounds %u poll_max_us %u lost_segments %u misframed %u avail %u sends %u reads %u\n", n, fj_net_poll_max(false), lost_segments, mis,
    cmds_of[FJ_NINA_AVAIL_DATA_TCP], cmds_of[FJ_NINA_SEND_DATA_TCP], cmds_of[FJ_NINA_GET_DATABUF_TCP]);
  return 0;
}
