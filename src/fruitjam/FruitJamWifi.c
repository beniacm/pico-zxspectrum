// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// Copyright (c) 2021 Pimoroni Ltd
/* FruitJamWifi.c: the ESP32-C6 of the Fruit Jam with the NINA firmware of Adafruit, over SPI1
   (SCK 30, MOSI 31, MISO 28, chip select 46, ready line 3; the reset line 22 is the one of the
   codec, so the ESP is reset by the codec init: at the start, and again before a second join,
   fruitJamAudioResetShared in FruitJamAudio.cpp).

   Origin: the order of the steps (wait for the ready line low, chip select, wait for the line
   high, the bytes, chip select off; the reply read the same way, its start byte searched for; the
   command padded to 4 bytes; 8 or 16 bit lengths, high byte first) is adapted from spi_drv.cpp of
   the esp32spi driver of pimoroni-pico (https://github.com/pimoroni/pimoroni-pico, MIT licence,
   Copyright (c) 2021 Pimoroni Ltd; the notice is below and in docs/next/fruitjam.md). The command
   bytes are those of the NINA firmware. Written again in C here: no waits longer than asked
   (the main loop must go on), the reply into one buffer, no strings.

   The MIT licence of pimoroni-pico:
   Permission is hereby granted, free of charge, to any person obtaining a copy of this software
   and associated documentation files (the "Software"), to deal in the Software without
   restriction, including without limitation the rights to use, copy, modify, merge, publish,
   distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the
   Software is furnished to do so, subject to the following conditions: The above copyright notice
   and this permission notice shall be included in all copies or substantial portions of the
   Software. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED,
   INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE
   AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
   DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
   OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#include "FruitJamWifi.h"
#include "hardware/spi.h"
#include "hardware/gpio.h"
#include "pico/time.h"

#define FJ_WIFI_SPI spi1
#define FJ_WIFI_SCK 30
#define FJ_WIFI_MOSI 31
#define FJ_WIFI_MISO 28
#define FJ_WIFI_CS 46
#define FJ_WIFI_READY 3
#ifndef FJ_WIFI_BAUD
#define FJ_WIFI_BAUD 8000000
#endif

#define FJ_NINA_START 0xe0
#define FJ_NINA_END 0xee
#define FJ_NINA_ERR 0xef
#define FJ_NINA_REPLY 0x80

static bool fj_nina_on;
static uint32_t fj_nina_cmds, fj_nina_errors;
static int fj_nina_last;

void fj_nina_init(void) {
  if (fj_nina_on) return;
  fj_nina_on = true;
  spi_init(FJ_WIFI_SPI, FJ_WIFI_BAUD);
  spi_set_format(FJ_WIFI_SPI, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
  gpio_set_function(FJ_WIFI_SCK, GPIO_FUNC_SPI);
  gpio_set_function(FJ_WIFI_MOSI, GPIO_FUNC_SPI);
  gpio_set_function(FJ_WIFI_MISO, GPIO_FUNC_SPI);
  gpio_init(FJ_WIFI_CS);
  gpio_put(FJ_WIFI_CS, 1);
  gpio_set_dir(FJ_WIFI_CS, GPIO_OUT);
  gpio_init(FJ_WIFI_READY);
  gpio_set_dir(FJ_WIFI_READY, GPIO_IN);
}

bool fj_nina_ready(void) {
  return !gpio_get(FJ_WIFI_READY);
}

static bool fj_nina_level(bool high, uint32_t us) {
  const uint32_t t0 = time_us_32();
  while (gpio_get(FJ_WIFI_READY) != high) {
    if (time_us_32() - t0 >= us) return false;
  }
  return true;
}

// Ready line low, chip select, then the line high (the ESP saw the select)
static bool fj_nina_select(uint32_t waitUs) {
  if (!fj_nina_level(false, waitUs)) return false;
  gpio_put(FJ_WIFI_CS, 0);
  if (!fj_nina_level(true, 200000)) {
    gpio_put(FJ_WIFI_CS, 1);
    return false;
  }
  return true;
}

static void fj_nina_deselect(void) {
  gpio_put(FJ_WIFI_CS, 1);
}

// The first bytes of the last reply, for finding faults ("wifi raw")
static uint8_t fj_nina_raw[24];
static uint32_t fj_nina_raw_n;
static uint8_t fj_nina_raw_cmd;

static uint8_t fj_nina_byte(void) {
  uint8_t b;
  spi_read_blocking(FJ_WIFI_SPI, 0xff, &b, 1);
  if (fj_nina_raw_n < sizeof(fj_nina_raw)) fj_nina_raw[fj_nina_raw_n] = b;
  ++fj_nina_raw_n;
  return b;
}

uint32_t fj_nina_last_raw(uint8_t* cmd, uint8_t* out, uint32_t max) {
  const uint32_t n = fj_nina_raw_n < sizeof(fj_nina_raw) ? fj_nina_raw_n : sizeof(fj_nina_raw);
  for (uint32_t i = 0; i < n && i < max; ++i) out[i] = fj_nina_raw[i];
  *cmd = fj_nina_raw_cmd;
  return fj_nina_raw_n;
}

static int fj_nina_fail(int e) {
  ++fj_nina_errors;
  fj_nina_last = e;
  return e;
}

#ifndef FJ_NET_DIAG
#define FJ_NET_DIAG 0
#endif
#if FJ_NET_DIAG
// The measuring build: the last 8 errors (command byte, error code), for "wifi stats"
uint8_t fj_nina_errlog[16];
uint32_t fj_nina_errlog_n;
static int fj_nina_errnote(uint8_t cmd, int e) {
  fj_nina_errlog[(fj_nina_errlog_n % 8) * 2] = cmd;
  fj_nina_errlog[(fj_nina_errlog_n % 8) * 2 + 1] = (uint8_t)-e;
  ++fj_nina_errlog_n;
  return e;
}
#else
#define fj_nina_errnote(cmd, e) (e)
#endif

int fj_nina_send(uint8_t cmd, const FjNinaParam* in, int nin, uint32_t flags, uint32_t waitUs) {
  fj_nina_init();
  ++fj_nina_cmds;
  if (!fj_nina_select(waitUs)) return fj_nina_fail(fj_nina_errnote(cmd, FJ_NINA_EBUSY));
  uint8_t h[3] = { FJ_NINA_START, (uint8_t)(cmd & ~FJ_NINA_REPLY), (uint8_t)nin };
  spi_write_blocking(FJ_WIFI_SPI, h, 3);
  uint32_t len = 3;
  for (int i = 0; i < nin; ++i) {
    const uint16_t n = in[i].n;
    if (flags & FJ_NINA_IN16) {
      const uint8_t l[2] = { (uint8_t)(n >> 8), (uint8_t)n };
      spi_write_blocking(FJ_WIFI_SPI, l, 2);
      len += 2;
    }
    else {
      const uint8_t l = (uint8_t)n;
      spi_write_blocking(FJ_WIFI_SPI, &l, 1);
      len += 1;
    }
    spi_write_blocking(FJ_WIFI_SPI, (const uint8_t*)in[i].p, n);
    len += n;
  }
  const uint8_t e = FJ_NINA_END;
  spi_write_blocking(FJ_WIFI_SPI, &e, 1);
  ++len;
  // The command is padded to a multiple of 4 bytes
  while (len & 3) {
    fj_nina_byte();
    ++len;
  }
  fj_nina_deselect();
  return 0;
}

// A reply that cannot be one: longer than NINA can send (its SPI buffer, SPI_MAX_DMA_LEN of the
// ESP-IDF, 4092 bytes), or one whose reading takes longer than FJ_NINA_REPLY_US
#define FJ_NINA_REPLY_MAX 4096u
#define FJ_NINA_REPLY_US 250000u
static uint32_t fj_nina_misframed, fj_nina_longest_us;

void fj_nina_reply_stats(uint32_t* misframed, uint32_t* longestUs, bool reset) {
  *misframed = fj_nina_misframed;
  *longestUs = fj_nina_longest_us;
  if (reset) fj_nina_longest_us = 0;
}

// A misframed reply: counted; the read stops here (the chip select goes off after it, and the
// next command waits for the ready line as always), and the job sends its request again
static int fj_nina_misframe(void) {
  ++fj_nina_misframed;
  return FJ_NINA_EEND;
}

static int fj_nina_reply_body(uint8_t cmd, uint8_t* out, uint32_t max, uint32_t flags, uint32_t t0) {
  if (fj_nina_byte() != (uint8_t)(cmd | FJ_NINA_REPLY)) return FJ_NINA_ECMD;
  const int n = fj_nina_byte();
  // 0xfe or 0xff in place of the count: the firmware failed (a scan while it joins: -2)
  if (n >= 0xfe) return fj_nina_byte() == FJ_NINA_END ? FJ_NINA_EFAIL : FJ_NINA_EEND;
  uint32_t o = 0;
  uint32_t total = 3;   // the bytes of the reply so far
  for (int i = 0; i < n; ++i) {
    uint32_t l = fj_nina_byte();
    if (flags & FJ_NINA_OUT16) l = (l << 8) | fj_nina_byte();
    total += (flags & FJ_NINA_OUT16 ? 2 : 1) + l;
    if (total > FJ_NINA_REPLY_MAX || time_us_32() - t0 > FJ_NINA_REPLY_US) return fj_nina_misframe();
    if (out && o + 2 + l <= max) {
      out[o] = (uint8_t)l;
      out[o + 1] = (uint8_t)(l >> 8);
      if (l) {
        spi_read_blocking(FJ_WIFI_SPI, 0xff, out + o + 2, l);
        for (uint32_t k = 0; k < l && fj_nina_raw_n < sizeof(fj_nina_raw); ++k) fj_nina_raw[fj_nina_raw_n++] = out[o + 2 + k];
        if (fj_nina_raw_n >= sizeof(fj_nina_raw)) fj_nina_raw_n += 0;
      }
      o += 2 + l;
    }
    else {
      // Too long: kept with length 0, so the numbers of the parameters stay right
      if (out && o + 2 <= max) {
        out[o] = out[o + 1] = 0;
        o += 2;
      }
      while (l--) fj_nina_byte();
    }
  }
  if (fj_nina_byte() != FJ_NINA_END) return FJ_NINA_EEND;
  return n;
}

static int fj_nina_reply(uint8_t cmd, uint8_t* out, uint32_t max, uint32_t flags) {
  fj_nina_raw_n = 0;
  fj_nina_raw_cmd = cmd;
  // The start byte (the ESP may send some filler first)
  uint8_t b = 0;
  for (int i = 0; i < 1000; ++i) {
    b = fj_nina_byte();
    if (b == FJ_NINA_START || b == FJ_NINA_ERR) break;
  }
  if (b == FJ_NINA_ERR) return FJ_NINA_EERR;
  if (b != FJ_NINA_START) return FJ_NINA_ESTART;
  const uint32_t t0 = time_us_32();
  const int r = fj_nina_reply_body(cmd, out, max, flags, t0);
  const uint32_t t = time_us_32() - t0;
  if (t > fj_nina_longest_us) fj_nina_longest_us = t;
  return r;
}

int fj_nina_recv(uint8_t cmd, uint8_t* out, uint32_t max, uint32_t flags, uint32_t waitUs) {
  fj_nina_init();
  if (!fj_nina_select(waitUs)) return fj_nina_fail(fj_nina_errnote(cmd, FJ_NINA_EBUSY));
  const int r = fj_nina_reply(cmd, out, max, flags);
  fj_nina_deselect();
  return r < 0 ? fj_nina_fail(fj_nina_errnote(cmd, r)) : r;
}

int fj_nina_cmd(uint8_t cmd, const FjNinaParam* in, int nin, uint8_t* out, uint32_t max, uint32_t flags, uint32_t waitUs) {
  const int r = fj_nina_send(cmd, in, nin, flags, waitUs);
  if (r < 0) return r;
  return fj_nina_recv(cmd, out, max, flags, waitUs);
}

const uint8_t* fj_nina_param(const uint8_t* out, int count, int i, uint32_t* len) {
  uint32_t o = 0;
  for (int k = 0; k < count; ++k) {
    const uint32_t l = out[o] | (out[o + 1] << 8);
    if (k == i) {
      if (len) *len = l;
      return out + o + 2;
    }
    o += 2 + l;
  }
  if (len) *len = 0;
  return 0;
}

void fj_nina_pins(uint32_t* r) {
  fj_nina_init();
  // The ready line with no pull, pulled up, pulled down
  r[0] = gpio_get(FJ_WIFI_READY);
  gpio_pull_up(FJ_WIFI_READY);
  sleep_us(2000);
  r[1] = gpio_get(FJ_WIFI_READY);
  gpio_pull_down(FJ_WIFI_READY);
  sleep_us(2000);
  r[2] = gpio_get(FJ_WIFI_READY);
  gpio_disable_pulls(FJ_WIFI_READY);
  sleep_us(2000);
  // The reset line (also of the codec): its level and whether this core drives it
  r[3] = gpio_get(22);
  r[4] = gpio_get_function(22);
  r[5] = gpio_is_dir_out(22);
  // Chip select low for 20 ms: how often the ready line was high
  uint32_t high = 0, n = 0;
  gpio_put(FJ_WIFI_CS, 0);
  const uint32_t t0 = time_us_32();
  while (time_us_32() - t0 < 20000) {
    high += gpio_get(FJ_WIFI_READY);
    ++n;
  }
  gpio_put(FJ_WIFI_CS, 1);
  r[6] = high;
  r[7] = n;
  r[8] = gpio_get(FJ_WIFI_CS);
  r[9] = gpio_get_function(FJ_WIFI_CS);
  r[10] = gpio_get_function(FJ_WIFI_SCK);
  r[11] = gpio_get(23);
}

void fj_nina_stats(uint32_t* cmds, uint32_t* errors, int* last) {
  *cmds = fj_nina_cmds;
  *errors = fj_nina_errors;
  *last = fj_nina_last;
}
