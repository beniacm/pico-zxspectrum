// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// Sound in the HDMI signal of the Fruit Jam: see FruitJamHdmiAudio.h and NOTES-hdmi-audio.md.
//
// The packet coding follows the HDMI audio of the Neo6502 firmware by the same author
// (neo6502-firmware core/firmware/sources/hardware/hdmi/hda.c and hires-lab/audio, whose NOTES.md
// gives the sources it was checked against). Made again here for the HSTX: a word for each
// pixel with the three lanes in it, 576p50 timing, 48 kHz.

#include "FruitJamHdmiAudio.h"

// HSTX command words (RP2350 datasheet, 12.11)
#define HSTX_CMD_RAW        (0x0u << 12)
#define HSTX_CMD_RAW_REPEAT (0x1u << 12)
#define HSTX_CMD_TMDS       (0x2u << 12)

// TMDS control symbols for C1 C0 = 00, 01, 10, 11 (lane 0: C0 hsync, C1 vsync; 1 = no pulse)
static const uint16_t fj_ctrl[4] = { 0x354, 0x0ab, 0x154, 0x2ab };
#define CTRL_00 0x354u
#define CTRL_01 0x0abu
// TERC4: the 10 bit symbols of the data island for the 16 values of 4 bits
static const uint16_t fj_terc4[16] = {
  0x29c, 0x263, 0x2e4, 0x2e2, 0x171, 0x11e, 0x18e, 0x13c,
  0x2cc, 0x139, 0x19c, 0x2c6, 0x28e, 0x271, 0x163, 0x2c3
};
#define GUARD12 0x133u                  // the island's guard band on lanes 1 and 2
#define VGUARD0 0x2ccu                  // the video guard band: lanes 0 and 2, lane 1 0x133
#define LANES(l0, l1, l2) ((uint32_t)(l0) | (uint32_t)(l1) << 10 | (uint32_t)(l2) << 20)

// The BCH parity (generator x^8 + x^7 + x^6 + 1, least significant bit first) of a byte: the
// parity of the bytes so far, e, goes on with byte b as fj_ecc[e ^ b]. Made by the shift register
// (the host test makes it again that way and compares)
static const uint8_t fj_ecc[256] = {
  0x00, 0xd9, 0xb5, 0x6c, 0x6d, 0xb4, 0xd8, 0x01, 0xda, 0x03, 0x6f, 0xb6, 0xb7, 0x6e, 0x02, 0xdb,
  0xb3, 0x6a, 0x06, 0xdf, 0xde, 0x07, 0x6b, 0xb2, 0x69, 0xb0, 0xdc, 0x05, 0x04, 0xdd, 0xb1, 0x68,
  0x61, 0xb8, 0xd4, 0x0d, 0x0c, 0xd5, 0xb9, 0x60, 0xbb, 0x62, 0x0e, 0xd7, 0xd6, 0x0f, 0x63, 0xba,
  0xd2, 0x0b, 0x67, 0xbe, 0xbf, 0x66, 0x0a, 0xd3, 0x08, 0xd1, 0xbd, 0x64, 0x65, 0xbc, 0xd0, 0x09,
  0xc2, 0x1b, 0x77, 0xae, 0xaf, 0x76, 0x1a, 0xc3, 0x18, 0xc1, 0xad, 0x74, 0x75, 0xac, 0xc0, 0x19,
  0x71, 0xa8, 0xc4, 0x1d, 0x1c, 0xc5, 0xa9, 0x70, 0xab, 0x72, 0x1e, 0xc7, 0xc6, 0x1f, 0x73, 0xaa,
  0xa3, 0x7a, 0x16, 0xcf, 0xce, 0x17, 0x7b, 0xa2, 0x79, 0xa0, 0xcc, 0x15, 0x14, 0xcd, 0xa1, 0x78,
  0x10, 0xc9, 0xa5, 0x7c, 0x7d, 0xa4, 0xc8, 0x11, 0xca, 0x13, 0x7f, 0xa6, 0xa7, 0x7e, 0x12, 0xcb,
  0x83, 0x5a, 0x36, 0xef, 0xee, 0x37, 0x5b, 0x82, 0x59, 0x80, 0xec, 0x35, 0x34, 0xed, 0x81, 0x58,
  0x30, 0xe9, 0x85, 0x5c, 0x5d, 0x84, 0xe8, 0x31, 0xea, 0x33, 0x5f, 0x86, 0x87, 0x5e, 0x32, 0xeb,
  0xe2, 0x3b, 0x57, 0x8e, 0x8f, 0x56, 0x3a, 0xe3, 0x38, 0xe1, 0x8d, 0x54, 0x55, 0x8c, 0xe0, 0x39,
  0x51, 0x88, 0xe4, 0x3d, 0x3c, 0xe5, 0x89, 0x50, 0x8b, 0x52, 0x3e, 0xe7, 0xe6, 0x3f, 0x53, 0x8a,
  0x41, 0x98, 0xf4, 0x2d, 0x2c, 0xf5, 0x99, 0x40, 0x9b, 0x42, 0x2e, 0xf7, 0xf6, 0x2f, 0x43, 0x9a,
  0xf2, 0x2b, 0x47, 0x9e, 0x9f, 0x46, 0x2a, 0xf3, 0x28, 0xf1, 0x9d, 0x44, 0x45, 0x9c, 0xf0, 0x29,
  0x20, 0xf9, 0x95, 0x4c, 0x4d, 0x94, 0xf8, 0x21, 0xfa, 0x23, 0x4f, 0x96, 0x97, 0x4e, 0x22, 0xfb,
  0x93, 0x4a, 0x26, 0xff, 0xfe, 0x27, 0x4b, 0x92, 0x49, 0x90, 0xfc, 0x25, 0x24, 0xfd, 0x91, 0x48,
};
#define ECC(e, b) ((e) = fj_ecc[(e) ^ (b)])

// Lanes 1 and 2 of a packet pixel, by 4 bits: bit 0 and 1 the two bits of subpacket 0 on this
// pixel (lane 1, lane 2), bits 2 and 3 those of subpacket 1; subpackets 2 and 3 are 0
static const uint32_t fj_t12[16] = {
#define T12(i) LANES(0, fj_terc4_c(((i) & 1) | ((i) >> 2 & 1) << 1), fj_terc4_c(((i) >> 1 & 1) | ((i) >> 3 & 1) << 1))
#define fj_terc4_c(v) ((v) == 0 ? 0x29cu : (v) == 1 ? 0x263u : (v) == 2 ? 0x2e4u : 0x2e2u)
  T12(0), T12(1), T12(2), T12(3), T12(4), T12(5), T12(6), T12(7),
  T12(8), T12(9), T12(10), T12(11), T12(12), T12(13), T12(14), T12(15)
#undef T12
};
// The same when all four subpackets are the same (clock regeneration): bits 0 and 1 only
static const uint32_t fj_tacr[16] = {
#define TA(i) LANES(0, ((i) & 1) ? 0x2c3u : 0x29cu, ((i) & 2) ? 0x2c3u : 0x29cu)
  TA(0), TA(1), TA(2), TA(3), TA(0), TA(1), TA(2), TA(3),
  TA(0), TA(1), TA(2), TA(3), TA(0), TA(1), TA(2), TA(3)
#undef TA
};
// Lane 0 of a packet pixel by vsync level: D0 hsync (0: in the pulse), D1 vsync, D2 the header's
// bit, D3 0 only on the first pixel of the island's (only) packet. Index: header bit | not first << 1
static const uint32_t fj_t0[2][4] = {
  { 0x29c, 0x171, 0x2cc, 0x28e },        // vsync pulse: TERC4 of 0, 4, 8, 12
  { 0x2e4, 0x18e, 0x19c, 0x163 },        // no pulse: TERC4 of 2, 6, 10, 14
};
// IEC 60958 channel status, consumer, bit f in frame f: byte 0 0x04 (PCM, no copyright asserted),
// channel 1 left, 2 right (bits 20 and 21), byte 3 0x02 (48 kHz), byte 4 0x02 (16 of 20 bits);
// as the C bit of left (bit 2) and right (bit 6) and the flip of their parity bits (3, 7)
#define CS_L(f) ((f) == 2 || (f) == 20 || (f) == 25 || (f) == 33)
#define CS_R(f) ((f) == 2 || (f) == 21 || (f) == 25 || (f) == 33)
#define CS(f) (CS_L(f) * 0x0C | CS_R(f) * 0xC0)
static const uint8_t fj_cs[40] = {
  CS(0), CS(1), CS(2), CS(3), CS(4), CS(5), CS(6), CS(7), CS(8), CS(9),
  CS(10), CS(11), CS(12), CS(13), CS(14), CS(15), CS(16), CS(17), CS(18), CS(19),
  CS(20), CS(21), CS(22), CS(23), CS(24), CS(25), CS(26), CS(27), CS(28), CS(29),
  CS(30), CS(31), CS(32), CS(33), CS(34), CS(35), CS(36), CS(37), CS(38), CS(39)
};

// One period of 1 kHz at 48 kHz, a quarter of full scale (FJ_HDMI_TONE)
static const int16_t fj_tone[48] = {
  0, 1069, 2120, 3135, 4096, 4987, 5793, 6499, 7094, 7568, 7913, 8122,
  8192, 8122, 7913, 7568, 7094, 6499, 5793, 4987, 4096, 3135, 2120, 1069,
  0, -1069, -2120, -3135, -4096, -4987, -5793, -6499, -7094, -7568, -7913, -8122,
  -8192, -8122, -7913, -7568, -7094, -6499, -5793, -4987, -4096, -3135, -2120, -1069,
};

// ------------------------------------------------------------------------------- setup (flash)
static uint32_t fj_ecc_bytes(uint32_t e, uint32_t x, uint32_t n) {
  for (uint32_t i = 0; i < n; ++i) ECC(e, x >> (8 * i) & 255);
  return e;
}

// A packet with subpackets 0 and 1 (2 and 3 zero, or for the clock regeneration all four as 0)
static void fj_fixed(uint32_t *p, uint32_t header, const uint8_t *pb) {
  p[0] = header | fj_ecc_bytes(0, header, 3) << 24;
  for (uint32_t k = 0; k < 2; ++k) {
    const uint8_t *b = pb + 7 * k;
    const uint32_t lo = b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24;
    const uint32_t hi = b[4] | b[5] << 8 | b[6] << 16;
    p[1 + 2 * k] = lo;
    p[2 + 2 * k] = hi | fj_ecc_bytes(fj_ecc_bytes(0, lo, 4), hi, 3) << 24;
  }
}

static void fj_infoframe(uint32_t *p, uint32_t type, uint32_t version, uint32_t length, uint8_t *pb) {
  uint32_t sum = type + version + length;
  for (uint32_t i = 1; i < 14; ++i) sum += pb[i];
  pb[0] = (uint8_t)-sum;
  fj_fixed(p, type | version << 8 | length << 16, pb);
}

void fj_hdmi_audio_init(fj_hdmi_audio_t *s, const fj_hdmi_audio_config_t *config, const uint32_t *ring, uint32_t ringWords) {
  const fj_hdmi_audio_config_t def = { 17, 2, 1 };
  const fj_hdmi_audio_config_t *c = config ? config : &def;
  uint8_t *z = (uint8_t *)s;
  for (uint32_t i = 0; i < sizeof(*s); ++i) z[i] = 0;
  s->ring = ring;
  s->mask = ringWords - 1;
  s->gain = 65536;
  // Clock regeneration: CTS and N, the same in all four subpackets
  uint8_t acr[14] = { 0, FJ_HDMI_CTS >> 16 & 15, FJ_HDMI_CTS >> 8 & 255, FJ_HDMI_CTS & 255,
                      FJ_HDMI_N >> 16 & 15, FJ_HDMI_N >> 8 & 255, FJ_HDMI_N & 255 };
  for (uint32_t i = 0; i < 7; ++i) acr[7 + i] = acr[i];
  fj_fixed(s->fixed[0], 1, acr);
  // Audio InfoFrame: 2 channels; coding, size and rate "refer to the stream", as HDMI wants
  uint8_t aif[14] = { 0, 1 };
  fj_infoframe(s->fixed[1], 0x84, 1, 10, aif);
  // AVI InfoFrame, version 2: RGB, active format valid, underscan or not; 4:3 (VIC 17) or 16:9
  // (18), active format as the picture; IT content, the RGB range; the VIC; no pixel repetition
  uint8_t avi[14] = { 0 };
  avi[1] = 0x10 | (c->underscan ? 0x02 : 0x00);
  avi[2] = (c->vic == 18 ? 0x20 : 0x10) | 0x08;
  avi[3] = 0x80 | (c->quant & 3) << 2;
  avi[4] = c->vic;
  fj_infoframe(s->fixed[2], 0x82, 2, 13, avi);
}

// ------------------------------------------------------------------------------- a line (RAM)
// The block but for the packet
static inline __attribute__((always_inline)) uint32_t fj_frame_words(uint32_t *b, uint32_t kind) {
  const uint32_t vs = kind != FJ_HDMI_LINE_VSYNC;
  const uint32_t idle = LANES(fj_ctrl[vs << 1 | 1], CTRL_00, CTRL_00);
  const uint32_t pulse = LANES(fj_ctrl[vs << 1], CTRL_00, CTRL_00);
  const uint32_t guard = LANES(fj_terc4[0xC | vs << 1], GUARD12, GUARD12);
  const uint32_t pre = LANES(0, CTRL_01, CTRL_01);
  b[0] = HSTX_CMD_RAW_REPEAT | 8;  b[1] = idle;
  b[2] = HSTX_CMD_RAW_REPEAT | 4;  b[3] = pre | fj_ctrl[vs << 1 | 1];     // the preamble: hsync idle,
  b[4] = HSTX_CMD_RAW_REPEAT | 4;  b[5] = pre | fj_ctrl[vs << 1];         // then in the pulse
  b[6] = HSTX_CMD_RAW | 36;
  b[7] = b[8] = b[41] = b[42] = guard;
  b[43] = HSTX_CMD_RAW_REPEAT | 24; b[44] = pulse;
  if (kind == FJ_HDMI_LINE_ACTIVE) {
    b[45] = HSTX_CMD_RAW_REPEAT | 58; b[46] = idle;
    b[47] = HSTX_CMD_RAW_REPEAT | 8;  b[48] = LANES(fj_ctrl[3], CTRL_01, CTRL_00);
    b[49] = HSTX_CMD_RAW | 2;         b[50] = b[51] = LANES(VGUARD0, GUARD12, VGUARD0);
    b[52] = HSTX_CMD_TMDS | 720;
    return FJ_HDMI_ACTIVE_WORDS;
  }
  b[45] = HSTX_CMD_RAW_REPEAT | (58 + 8 + 2 + 720); b[46] = idle;
  return FJ_HDMI_BLANK_WORDS;
}

// 16 pixels of a packet: 16 bits of the header (h), 32 bits of subpackets 0 (a) and 1 (b); t0
// the lane 0 words of a pixel that is not the first (by the header bit), tab those of lanes 1, 2.
// The bits of a pixel in the four of an index: subpacket 0's two, then subpacket 1's two
static FJ_HDMI_AUDIO_RAM __attribute__((noinline)) void fj_half(uint32_t *d, const uint32_t *t0, uint32_t h,
    uint32_t a, uint32_t b, const uint32_t *tab) {
  const uint32_t even = (a & 0x33333333u) | (b & 0x33333333u) << 2;
  const uint32_t odd = (a >> 2 & 0x33333333u) | (b & 0xccccccccu);
  for (uint32_t i = 0; i < 8; ++i) {
    d[2 * i] = t0[h >> (2 * i) & 1] | tab[even >> (4 * i) & 15];
    d[2 * i + 1] = t0[h >> (2 * i + 1) & 1] | tab[odd >> (4 * i) & 15];
  }
}

// The 32 pixels of a packet: header h (with parity), subpackets 0 and 1 (low and high words)
static inline __attribute__((always_inline)) void fj_packet(uint32_t *d, const uint32_t *t0, uint32_t h,
    uint32_t a0, uint32_t a1, uint32_t b0, uint32_t b1, const uint32_t *tab) {
  fj_half(d, t0 + 2, h, a0, b0, tab);
  fj_half(d + 16, t0 + 2, h >> 16, a1, b1, tab);
  d[0] = t0[h & 1] | tab[(a0 & 3) | (b0 & 3) << 2];   // the island's first pixel: D3 0
}

// One sample as a subpacket: bytes 0, left (16 bits in the top of 24), 0 ... right, flags, parity
static FJ_HDMI_AUDIO_RAM __attribute__((noinline)) void fj_sample(fj_hdmi_audio_t *s, uint32_t f, uint32_t *lo, uint32_t *hi) {
  uint32_t w = s->ring[s->rd & s->mask];
  s->rd = s->rd + 1;
  if (s->source) {
    const uint32_t t = s->tone;
    w = s->source == FJ_HDMI_TONE ? (uint16_t)fj_tone[t] * 0x10001u : 0;
    const uint32_t k = s->toneKhz ? s->toneKhz : 1;  // k kHz: every k-th place of the 1 kHz period
    s->tone = (uint8_t)(t + k >= 48 ? t + k - 48 : t + k);
  }
  if (s->gain != 65536) {
    // A fade in or out (fj_hdmi_audio_fade)
    const int32_t g = s->gain;
    const uint32_t gl = (uint16_t)(((int32_t)(int16_t)(w >> 16) * g) >> 16);
    const uint32_t gr = (uint16_t)(((int32_t)(int16_t)(w & 0xffff) * g) >> 16);
    w = gl << 16 | gr;
    int32_t n = g + s->fade;
    if (n >= 65536) { n = 65536; s->fade = 0; }
    if (n <= 0) { n = 0; s->fade = 0; }
    s->gain = n;
  }
  const uint32_t l = w >> 16, r = w & 0xffff;
  uint32_t p = w ^ w >> 8;                      // the parities of both halves: left bit 16, right bit 0
  p ^= p >> 4; p ^= p >> 2; p ^= p >> 1;
  uint32_t flags = (p >> 16 & 1) << 3 | (p & 1) << 7;
  if (f < 40) flags ^= fj_cs[f];
  uint32_t e = 0;                               // (byte 0 is 0 and leaves it 0)
  ECC(e, l & 255); ECC(e, l >> 8); ECC(e, 0); ECC(e, r & 255); ECC(e, r >> 8); ECC(e, flags);
  *lo = l << 8;
  *hi = r | flags << 16 | e << 24;
}

FJ_HDMI_AUDIO_RAM uint32_t fj_hdmi_audio_line(fj_hdmi_audio_t *s, uint32_t *b, uint32_t kind) {
  const uint32_t words = fj_frame_words(b, kind);
  const uint32_t *t0 = fj_t0[kind != FJ_HDMI_LINE_VSYNC];
  const uint32_t c = s->cycle;
  s->cycle = c == FJ_HDMI_CYCLE - 1 ? 0 : c + 1;
  uint32_t owed = s->owed + FJ_HDMI_SAMPLES;
  uint32_t h, a0, a1, b0, b1;
  const uint32_t *tab = fj_t12;
  if (s->source == FJ_HDMI_AVI_ONLY) {
    const uint32_t *p = s->fixed[2];
    h = 0; a0 = a1 = b0 = b1 = 0;
    if (c == 47) { h = p[0]; a0 = p[1]; a1 = p[2]; b0 = p[3]; b1 = p[4]; }
    owed = 0;
  }
  else if (c == 0 || c == 31 || c == 62 || c == 93) {
    const uint32_t *p = s->fixed[0];
    h = p[0]; a0 = b0 = p[1]; a1 = b1 = p[2];
    tab = fj_tacr;
  }
  else if (c == 47) {
    s->info ^= 1;
    const uint32_t *p = s->fixed[1 + s->info];
    h = p[0]; a0 = p[1]; a1 = p[2]; b0 = p[3]; b1 = p[4];
  }
  else {
    // 1 or 2 samples: as many as are due (192 for each 125 lines, the lines above included)
    uint32_t f = s->frame;
    b0 = b1 = 0;
    h = 2 | 1 << 8 | (f == 0) << 20;
    fj_sample(s, f, &a0, &a1);
    f = f == 191 ? 0 : f + 1;
    owed -= FJ_HDMI_CYCLE;
    if (owed >= FJ_HDMI_CYCLE) {
      h = 2 | 3 << 8 | (h >> 20 & 1) << 20 | (f == 0) << 21;
      fj_sample(s, f, &b0, &b1);
      f = f == 191 ? 0 : f + 1;
      owed -= FJ_HDMI_CYCLE;
    }
    s->frame = (uint8_t)f;
    uint32_t e = 0;
    ECC(e, h & 255); ECC(e, h >> 8 & 255); ECC(e, h >> 16);
    h |= e << 24;
  }
  fj_packet(b + 9, t0, h, a0, a1, b0, b1, tab);
  s->owed = (uint16_t)owed;
  return words;
}

uint32_t fj_hdmi_audio_null(fj_hdmi_audio_t *s, uint32_t *b, uint32_t kind) {
  (void)s;
  const uint32_t words = fj_frame_words(b, kind);
  fj_packet(b + 9, fj_t0[kind != FJ_HDMI_LINE_VSYNC], 0, 0, 0, 0, 0, fj_t12);
  return words;
}

void fj_hdmi_audio_fade(fj_hdmi_audio_t *s, int in) {
  if (in) { s->gain = 0; s->fade = 137; }      // 65536 / 137: 479 samples, 10 ms
  else { if (s->gain == 65536) s->gain = 65535; s->fade = -137; }
}

void fj_hdmi_audio_follow(fj_hdmi_audio_t *s, uint32_t dma, uint32_t lead, uint32_t min, uint32_t max) {
  const uint32_t ahead = (s->rd - dma) & s->mask;
  if (ahead < min || ahead > max) {
    s->rd = (dma + lead) & s->mask;
    s->resets = s->resets + 1;
  }
}
