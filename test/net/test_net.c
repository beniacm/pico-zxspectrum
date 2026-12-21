// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* test_net.c: the parts of the downloader that do not need the board (FruitJamHttp.c, the same
   file as in the image), on the PC.
   1. canned replies, fed in pieces of random size;
   2. with a port: real replies of test/net/server.py through a socket (the "socket shim": the
      bytes go to fj_http_feed as they come from recv, as from the ESP).
   test_net [port]       (run.sh starts the server) */
#include "FruitJamHttp.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int fails, passes;

static void check(int ok, const char* what) {
  if (ok) ++passes;
  else {
    ++fails;
    printf("FAIL %s\n", what);
  }
}

static uint32_t crc32(uint32_t crc, const uint8_t* p, uint32_t n) {
  crc = ~crc;
  while (n--) {
    crc ^= *p++;
    for (int k = 0; k < 8; ++k) crc = crc & 1 ? 0xedb88320u ^ (crc >> 1) : crc >> 1;
  }
  return ~crc;
}

typedef struct {
  uint32_t n, crc;
  int stop;   // stop after this many bytes (-1: never)
} Sink;

static int sink(void* ctx, const uint8_t* p, uint32_t n) {
  Sink* s = (Sink*)ctx;
  s->crc = crc32(s->crc, p, n);
  s->n += n;
  if (s->stop >= 0 && s->n >= (uint32_t)s->stop) return -1;
  return 0;
}

// Feed text in pieces of 1..max bytes; then the close if close is set
static int feed(FjHttp* h, const char* t, uint32_t len, uint32_t max, int close) {
  uint32_t i = 0;
  int r = FJ_HTTP_MORE;
  while (i < len && r == FJ_HTTP_MORE) {
    uint32_t k = 1 + (uint32_t)rand() % max;
    if (k > len - i) k = len - i;
    r = fj_http_feed(h, (const uint8_t*)t + i, k);
    i += k;
  }
  if (r == FJ_HTTP_MORE && close) r = fj_http_end(h);
  return r;
}

static void canned(void) {
  static const struct {
    const char* name;
    const char* text;
    int close;
    int want;
    const char* body;
  } t[] = {
    { "length", "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello", 0, FJ_HTTP_DONE, "hello" },
    { "length, bytes after", "HTTP/1.1 200 OK\r\ncontent-length:3\r\n\r\nabcdef", 0, FJ_HTTP_DONE, "abc" },
    { "LF only", "HTTP/1.0 200 OK\nContent-Length: 2\n\nok", 0, FJ_HTTP_DONE, "ok" },
    { "chunked", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n4\r\nWiki\r\n5;x=y\r\npedia\r\n0\r\n\r\n", 0, FJ_HTTP_DONE, "Wikipedia" },
    { "chunked, trailer", "HTTP/1.1 200 OK\r\nTransfer-Encoding: gzip, chunked\r\n\r\nA\r\n0123456789\r\n0\r\nA: b\r\n\r\n", 0, FJ_HTTP_DONE, "0123456789" },
    { "to the close", "HTTP/1.0 200 OK\r\nServer: x\r\n\r\nall of it", 1, FJ_HTTP_DONE, "all of it" },
    { "empty", "HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n", 0, FJ_HTTP_DONE, "" },
    { "404", "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n", 0, FJ_HTTP_ESTATUS, "" },
    { "not http", "SSH-2.0-OpenSSH\r\n", 1, FJ_HTTP_ESTATUS, "" },
    { "short", "HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\nabc", 1, FJ_HTTP_ESHORT, "abc" },
    { "short in headers", "HTTP/1.1 200 OK\r\nContent-Le", 1, FJ_HTTP_ESHORT, "" },
    { "bad chunk", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nzz\r\n", 0, FJ_HTTP_ECHUNK, "" },
    { "chunk without its line end", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n2\r\nabX\r\n", 0, FJ_HTTP_ECHUNK, "ab" },
    { "chunked cut", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n10\r\nabc", 1, FJ_HTTP_ESHORT, "abc" },
    { "unknown coding", "HTTP/1.1 200 OK\r\nTransfer-Encoding: gzip\r\n\r\n", 0, FJ_HTTP_EHEAD, "" },
    { "bad length", "HTTP/1.1 200 OK\r\nContent-Length: x\r\n\r\n", 0, FJ_HTTP_EHEAD, "" },
    { "too big", "HTTP/1.1 200 OK\r\nContent-Length: 2000\r\n\r\n", 0, FJ_HTTP_ETOOBIG, "" },
    { "long header", "HTTP/1.1 200 OK\r\nX-Long: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\r\nContent-Length: 1\r\n\r\nz", 0, FJ_HTTP_DONE, "z" },
  };
  for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); ++i) {
    for (uint32_t max = 1; max <= 64; max *= 4) {
      FjHttp h;
      Sink s = { 0, 0, -1 };
      fj_http_init(&h, sink, 0, &s, 1000);
      const int r = feed(&h, t[i].text, strlen(t[i].text), max, t[i].close);
      const uint32_t want = crc32(0, (const uint8_t*)t[i].body, strlen(t[i].body));
      char what[96];
      snprintf(what, sizeof(what), "canned %s (pieces up to %u): result %d want %d, body %u", t[i].name, max, r, t[i].want, s.n);
      check(r == t[i].want && (r != FJ_HTTP_DONE || (s.n == strlen(t[i].body) && s.crc == want)), what);
    }
  }
  // The sink stops (the card is full)
  FjHttp h;
  Sink s = { 0, 0, 2 };
  fj_http_init(&h, sink, 0, &s, 0);
  const char* x = "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello";
  check(feed(&h, x, strlen(x), 100, 0) == FJ_HTTP_ESINK, "canned sink stops");
}

static void zxdb(void) {
  const char* body =
    "^8831^Dizzy Dice^DizzyDice.tzx^48016^1^1986^4^\n"
    "^69662^Dizzy XII: Underground^DizzyXII-Underground.tzx^93128^1^2001^1^\n"
    "junk line\n"
    "^12^Caf\xc3\xa9 \x01 with a very long title that goes on and on and on^a/b/../c.tap^7^1^^?^\r\n"
    "^x^not an id^f.tap^1^1^1999^4^\n"
    "^77^No line end^n.tap^10^1^2020^1^";
  for (uint32_t max = 1; max <= 64; max *= 8) {
    FjZxdb z;
    fj_zxdb_init(&z);
    uint32_t i = 0, n = strlen(body);
    while (i < n) {
      uint32_t k = 1 + (uint32_t)rand() % max;
      if (k > n - i) k = n - i;
      fj_zxdb_feed(&z, (const uint8_t*)body + i, k);
      i += k;
    }
    fj_zxdb_end(&z);
    check(z.n == 4, "zxdb 4 items");
    check(z.item[0].id == 8831 && z.item[0].size == 48016 && z.item[0].year == 1986 && z.item[0].machine == '4' &&
      !strcmp(z.item[0].title, "Dizzy Dice") && !strcmp(z.item[0].file, "DizzyDice.tzx"), "zxdb item 0");
    check(z.item[1].id == 69662 && z.item[1].machine == '1' && !strcmp(z.item[1].title, "Dizzy XII: Underground"), "zxdb item 1");
    check(z.item[2].id == 12 && z.item[2].year == 0 && z.item[2].machine == '?' && strlen(z.item[2].title) == FJ_ZXDB_TITLE - 1 &&
      !strncmp(z.item[2].title, "Caf? ? with", 11), "zxdb item 2 (UTF-8, control, long)");
    check(z.item[3].id == 77 && !strcmp(z.item[3].file, "n.tap"), "zxdb item 3 (no line end)");
  }
  // 12 lines: 10 kept, 2 counted
  char big[2000] = "";
  for (int i = 1; i <= 12; ++i) {
    char l[64];
    snprintf(l, sizeof(l), "^%d^T%d^f%d.tap^%d^1^2000^4^\n", i, i, i, i * 10);
    strcat(big, l);
  }
  FjZxdb z;
  fj_zxdb_init(&z);
  fj_zxdb_feed(&z, (const uint8_t*)big, strlen(big));
  fj_zxdb_end(&z);
  check(z.n == 10 && z.more == 2 && z.item[9].id == 10, "zxdb 12 lines");
  // An empty page is one line end
  fj_zxdb_init(&z);
  fj_zxdb_feed(&z, (const uint8_t*)"\n", 1);
  fj_zxdb_end(&z);
  check(z.n == 0, "zxdb empty page");
  char t[24];
  fj_zxdb_term("  treasure   island!", t, sizeof(t));
  check(!strcmp(t, "treasure*island"), "term with spaces");
  fj_zxdb_term("a&b=c/../d", t, sizeof(t));
  check(!strcmp(t, "a*b*c*..*d"), "term with odd characters");
  fj_zxdb_term("abcdefghijklmnopqrstuvwxyz", t, sizeof(t));
  check(strlen(t) == sizeof(t) - 1, "term cut");
}

static void names(void) {
  static const char* const t[][2] = {
    { "DizzyDice.tzx", "DizzyDice.tzx" },
    { "Dizzy XII: Underground.TAP", "Underground.tap" },
    { "../../etc/passwd", "passwd" },
    { "a\\b\\c.Z80", "c.z80" },
    { "..tap", "file.tap" },
    { ".hidden", "hidden" },
    { "x..y.sna", "x.y.sna" },
    { "", "file" },
    { "Game (1984)(Pub)[!].tzx", "Game(1984)(Pub)!.tzx" },
    { "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz.tap", "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuv.tap" },
    { "game.longext", "game.long" },
    { "na\xc3\xafve.tap", "nave.tap" },
  };
  for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); ++i) {
    char o[64], what[160];
    fj_safe_name(t[i][0], o, sizeof(o));
    snprintf(what, sizeof(what), "name \"%s\" -> \"%s\" want \"%s\"", t[i][0], o, t[i][1]);
    check(!strcmp(o, t[i][1]) && !strstr(o, "..") && !strchr(o, '/'), what);
  }
  char o[64];
  fj_numbered_name("DizzyDice.tzx", 2, o, sizeof(o));
  check(!strcmp(o, "DizzyDice_2.tzx"), "numbered 2");
  fj_numbered_name("file", 17, o, sizeof(o));
  check(!strcmp(o, "file_17"), "numbered no extension");
}

// ---- The socket shim

static int fetch(int port, const char* path, FjHttp* h, uint32_t piece) {
  const int s = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in a = { 0 };
  a.sin_family = AF_INET;
  a.sin_port = htons((uint16_t)port);
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (connect(s, (struct sockaddr*)&a, sizeof(a))) { close(s); return -100; }
  char req[256];
  const int n = snprintf(req, sizeof(req), "GET %s HTTP/1.1\r\nHost: test\r\nConnection: close\r\n\r\n", path);
  if (write(s, req, n) != n) { close(s); return -101; }
  uint8_t b[4096];
  int r = FJ_HTTP_MORE;
  while (r == FJ_HTTP_MORE) {
    const ssize_t k = recv(s, b, piece < sizeof(b) ? piece : sizeof(b), 0);
    if (k <= 0) { r = fj_http_end(h); break; }
    r = fj_http_feed(h, b, (uint32_t)k);
  }
  close(s);
  return r;
}

// The bytes server.py's data(n) makes
static uint32_t data_crc(uint32_t n) {
  uint32_t x = (uint32_t)((n * 2654435761ull + 12345) & 0xffffffffu), crc = 0;
  for (uint32_t i = 0; i < n; ++i) {
    x = x * 1103515245u + 12345u;
    const uint8_t c = (uint8_t)(x >> 16);
    crc = crc32(crc, &c, 1);
  }
  return crc;
}

static void shim(int port) {
  static const struct { const char* kind; uint32_t n; int want; } t[] = {
    { "len", 100000, FJ_HTTP_DONE }, { "chunked", 100000, FJ_HTTP_DONE }, { "chunked", 7, FJ_HTTP_DONE },
    { "close", 50000, FJ_HTTP_DONE }, { "short", 20000, FJ_HTTP_ESHORT }, { "len", 0, FJ_HTTP_DONE },
  };
  for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); ++i) {
    for (uint32_t piece = 7; piece <= 4096; piece *= 24) {
      FjHttp h;
      Sink s = { 0, 0, -1 };
      fj_http_init(&h, sink, 0, &s, 8u << 20);
      char path[64], what[128];
      snprintf(path, sizeof(path), "/t/%s/%u", t[i].kind, t[i].n);
      const int r = fetch(port, path, &h, piece);
      snprintf(what, sizeof(what), "shim %s: result %d want %d bytes %u", path, r, t[i].want, s.n);
      check(r == t[i].want && (r != FJ_HTTP_DONE || (s.n == t[i].n && s.crc == data_crc(t[i].n))), what);
    }
  }
  {
    FjHttp h;
    Sink s = { 0, 0, -1 };
    fj_http_init(&h, sink, 0, &s, 0);
    check(fetch(port, "/t/404", &h, 4096) == FJ_HTTP_ESTATUS && h.status == 404, "shim 404");
  }
  // The zxdb-dl API of server.py (the files of maketaps.py)
  FjZxdb z;
  fj_zxdb_init(&z);
  FjHttp h;
  fj_http_init(&h, fj_zxdb_feed, 0, &z, 8192);
  int r = fetch(port, "/v2/?s=jam*test&p=0", &h, 13);
  fj_zxdb_end(&z);
  check(r == FJ_HTTP_DONE && z.n == 5, "shim search jam*test: the 5 items server.py lists (the files of maketaps.py)");
  uint32_t big = 0;
  for (int i = 0; i < z.n; ++i) {
    if (!strcmp(z.item[i].file, "JamTestBig.tap")) big = z.item[i].id;
  }
  check(big >= 900000, "shim search: JamTestBig.tap listed");
  if (big) {
    Sink s = { 0, 0, -1 };
    char path[32];
    snprintf(path, sizeof(path), "/v2/get/%u", big);
    fj_http_init(&h, sink, 0, &s, 8u << 20);
    r = fetch(port, path, &h, 1000);
    // The file itself
    FILE* f = fopen("lib/Jam Test Big (2026)(Test)[128K].tap", "rb");
    uint8_t* b = malloc(1 << 20);
    const size_t n = f ? fread(b, 1, 1 << 20, f) : 0;
    if (f) fclose(f);
    check(r == FJ_HTTP_DONE && s.n == n && s.crc == crc32(0, b, (uint32_t)n), "shim get JamTestBig.tap: the bytes of the file");
    free(b);
  }
  fj_zxdb_init(&z);
  fj_http_init(&h, fj_zxdb_feed, 0, &z, 8192);
  r = fetch(port, "/v2/?s=jam*test&p=1", &h, 4096);
  fj_zxdb_end(&z);
  check(r == FJ_HTTP_DONE && z.n == 0, "shim search page 1: empty");
}

int main(int argc, char** argv) {
  srand(1);
  canned();
  zxdb();
  names();
  if (argc > 1) shim(atoi(argv[1]));
  printf("passes %d fails %d\n", passes, fails);
  return fails ? 1 : 0;
}
