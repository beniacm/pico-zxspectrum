// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* tapeheap.cpp: tapes and folders that want more memory than there is, with the heap of the board: the code of the image (PulseProc*.cpp,
   FruitJamFsGuard.c) for the Cortex-M33 with newlib's malloc, run by qemu-arm. A malloc without room stops the program, as the SDK's stops the
   firmware. run.sh builds and runs it.
     tapeheap <free bytes> <kind> <n>    kind: blocks, symbols, choices, files. Prints what happened; ends with 0, or 3 for a stop */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <functional>
#include <string>
#include <vector>
#include "PulseProcChain.h"
#if __has_include("PulseProcRoom.h")
#include "PulseProcRoom.h"
#else
static bool pulseProcFull = false;   // (a tree before it)
#define PULSE_PROC_ROOM 0
#endif
extern "C" {
#include "ff.h"
bool fj_dcache_room(uint32_t entries);
uint32_t time_us_32(void) { return 0; }
void watchdog_update(void) {}
void fj_main_progress(void) {}

// ---- Linux under newlib
static long sc(long n, long a, long b, long c) {
  register long r0 asm("r0") = a; register long r1 asm("r1") = b; register long r2 asm("r2") = c; register long r7 asm("r7") = n;
  asm volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
  return r0;
}
int _write(int fd, const void* p, int n) { return sc(4, fd, (long)p, n); }
void _exit(int code) { sc(248, code, 0, 0); for (;;) {} }
#define ARENA 262144
char arena[ARENA] __attribute__((aligned(4096)));   // (its end on a page of malloc, as in the image)
asm(".globl __StackLimit\n.set __StackLimit, arena + 262144");
static uint32_t brk;
void* _sbrk(int n) {
  if (brk + n > ARENA) return (void*)-1;
  void* p = arena + brk; brk += n; return p;
}
void* __dso_handle = 0;
void _init(void) {}
void _fini(void) {}
void __libc_init_array(void);
int main(int, char**);
void __attribute__((used)) cstart(long* sp) {
  // The heap starts so far from its end, before anything is asked for
  uint32_t want = 0;
  if (sp[0] > 1) for (const char* a = (const char*)sp[2]; *a >= '0' && *a <= '9'; ++a) want = want * 10 + (*a - '0');
  brk = ARENA - (want < ARENA ? (want + 7) & ~7u : ARENA);
  __libc_init_array();
  exit(main((int)sp[0], (char**)(sp + 1)));
}
void __attribute__((naked)) _start(void) { asm volatile("mov r0, sp\n bl cstart\n"); }

// ---- The malloc of the SDK
void* __real_malloc(size_t);
void* __wrap_malloc(size_t n) {
  void* p = __real_malloc(n);
  if (!p) { static const char m[] = "STOP: out of memory\n"; _write(1, m, sizeof(m) - 1); _exit(3); }
  return p;
}
void __real_free(void*);
void __wrap_free(void* p) { __real_free(p); }
}

static uint32_t freeNow() { return ARENA - brk + mallinfo().fordblks; }

class Mem : public InputStream {
  const uint8_t* _d; uint32_t _n, _p = 0;
public:
  Mem(const uint8_t* d, uint32_t n) : _d(d), _n(n) {}
  int32_t readByte() { return _p < _n ? _d[_p++] : -1; }
  void close() {}
  bool closed() { return false; }
  int32_t rseek(int32_t o) { return seek(_p + o); }
  int32_t seek(uint32_t p) { if (p > _n) return -2; _p = p; return p; }
  uint32_t pos() { return _p; }
  uint32_t size() { return _n; }
  bool end() { return _p >= _n; }
};

// An option of the menu: as large as PicoOptionText (pico-dvi-menu), on the heap in the same way
struct Option { void* v; std::vector<void*> keys; std::function<void()> f[3]; std::string text; };
static std::vector<Option*> options;
static void clearOptions() { for (Option* o : options) delete o; options.clear(); }

static uint8_t tape[12000];
static uint32_t len;
static void put(uint8_t b) { tape[len++] = b; }
static void make(const char* kind, uint32_t n) {
  len = 0;
  for (char c : { 'Z', 'X', 'T', 'a', 'p', 'e', '!', '\x1a', '\1', '\x14' }) put(c);
  if (!strcmp(kind, "blocks")) while (n--) put(0x22);
  else if (!strcmp(kind, "symbols")) {   // a generalized data block, n symbols of 8 pulses, one of them played
    const uint32_t l = 14 + n * 17 + 3;
    put(0x19); put(l); put(l >> 8); put(0); put(0); put(0); put(0);
    put(1); put(0); put(0); put(0); put(8); put(n); put(0); put(0); put(0); put(0); put(0); put(0);
    for (uint32_t i = 0; i < n; ++i) { put(0); for (int k = 0; k < 8; ++k) { put(200); put(0); } }
    put(0); put(1); put(0);
  }
  else {                                 // a select block, n choices with texts of 30 characters
    const uint32_t l = 1 + n * 33;
    put(0x28); put(l); put(l >> 8); put(n);
    while (n--) { put(1); put(0); put(30); for (int k = 0; k < 30; ++k) put('A'); }
  }
}

static const char* play(PulseProcChain& c, Mem& m) {
  c.reset();
  c.loadTzx(&m, 3500, true);
  bool ear = false;
  for (uint32_t i = 0; c.playing() && i < 200000; ++i) c.advance(1000, &ear);
  return pulseProcFull ? "refused" : c.paused() ? "choices shown" : c.end() ? "played" : "?";
}

int main(int argc, char** argv) {
  if (argc < 4) return 1;
  setvbuf(stdout, 0, _IONBF, 0);
  const uint32_t n = strtoul(argv[3], 0, 10);
  static PulseProcChain c;
  c.optionHandlers(clearOptions, [](const char* s) { Option* o = new Option(); o->text = s; options.push_back(o); }, []() {});
  free(malloc(16));
  // (what the first use of the classes and of printf keeps is no part of it)
  make("blocks", 1);
  Mem one(tape, len);
  play(c, one); c.reset(); printf("%lu free: ", (unsigned long)freeNow());
  const uint32_t before = freeNow();
  if (!strcmp(argv[2], "files")) {
    const bool room = fj_dcache_room(n);
    if (room) {   // what the sort asks for (FatFsDirCacheSorter.cpp)
      std::vector<uint16_t> stack, index;
      stack.reserve(64); index.reserve(n);
      free(malloc(2 * sizeof(FILINFO)));
    }
    printf("%s\n", room ? "sorted" : "not sorted");
    return 0;
  }
  make(argv[2], n);
  Mem m(tape, len);
  const char* r = play(c, m);
  const uint32_t left = freeNow();
  c.reset(); clearOptions(); std::vector<Option*>().swap(options);
  const uint32_t after = freeNow();
  // The next tape
  make("blocks", 10);
  Mem g(tape, len);
  const char* r2 = before >= 5000 ? play(c, g) : "played";
  printf("%s, %lu free with it, %s; the next one %s\n", r, (unsigned long)left, after == before ? "all given back" : "NOT all given back", r2);
  return after == before && !strcmp(r2, "played") ? 0 : 4;
}
