// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// Sound on the Adafruit Fruit Jam, see FruitJamAudio.h.
//
// The samples go to the codec through the I2S program of audio_i2s.pio, fed by DMA from a ring of
// four blocks of 256 samples. An interrupt after each block frees it for the emulator; if the next
// block has not been filled in time it is sent silent, so that nothing old is played again.
//
// The TLV320DAC3100 is set up as its datasheet (Texas Instruments SLAS666) describes: its PLL runs
// from the bit clock of the I2S (so it cannot drift from the samples), the DAC goes to the speaker
// amplifier and to the headphone drivers. Everything is powered up while the DAC is muted and gets
// silence, and the DAC is unmuted with soft stepping, so there is no click at the start.
// The register values are from the datasheet; PicoMite for the Fruit Jam was read for the pins.
//
// The sample rate is 46875 Hz: 270 MHz / (192 * 30), a whole divider for the PIO.

#include "FruitJamAudio.h"
#if ZX_SPECTRUM_NEXT
#include "FruitJamNext.h"
#endif
#include "ZxSpectrumAudioI2s.h"
#include "ZxSpectrumAudioVol.h"
#include "ZxSpectrumAudio16BitStereo.h"
#include "audio_i2s.pio.h"
#if FJ_WIFI
#include "FruitJamWifi.h"
#endif
#if ZX_SPECTRUM_NEXT
#include "audio_i2s128.pio.h"
#endif
#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/clocks.h"
#include "hardware/i2c.h"
#include "hardware/clocks.h"
#include "hardware/sync.h"

#define FJ_I2S_PIO pio2
#define FJ_I2S_SM 0
#define FJ_I2S_DATA 24     // DIN of the codec
#define FJ_I2S_BCLK 26     // and the word clock on 27
#define FJ_I2C i2c0
#define FJ_I2C_SDA 20
#define FJ_I2C_SCL 21
#define FJ_CODEC_RESET 22  // also resets the ESP32-C6
#define FJ_CODEC_ADDR 0x18

// The ring of the samples: 4 blocks of 256 (21.8 ms). The Next image has 8 (43.7 ms, half of
// it filled): a frame of the Z80 that comes up to about 20 ms late does not empty it (a silent
// block in the music)
#if ZX_SPECTRUM_NEXT
#define FJ_BLOCKS 8
#else
#define FJ_BLOCKS 4
#endif
#define FJ_BLOCK 256
#define FJ_PIO_DIV 30      // 192 PIO cycles for a sample (at 270 MHz; see fj_pio_div)
static uint32_t fj_pio_div = FJ_PIO_DIV;
#if ZX_SPECTRUM_NEXT
// The divider in 1/256 (the Next image: 128 PIO cycles a sample, see audio_i2s128.pio)
static uint32_t fj_pio_div256 = FJ_PIO_DIV * 256;
#endif

// The emulator is told this rate: (1000000 << 5) / 47600 = 672 thirty-seconds of a microsecond for a
// sample, which with 9 of them for a T-state (ZxSpectrum::moderate) is 74 2/3 T-states for a sample.
// At the real 46875 samples a second that is a clock of exactly 3.5 MHz.
#define FJ_EMULATOR_RATE 47600

// (The DMA reads it as a ring, so it is aligned to its size. In the Next image it has a place of
// its own at the top of the RAM (fruitjam_next.ld, FJ_RING_TOP), where that costs nothing; in
// .bss the alignment left up to 8K unused before it.)
#ifdef FJ_RING_TOP
static uint32_t fj_ring[FJ_BLOCKS * FJ_BLOCK] __attribute__((aligned(FJ_BLOCKS * FJ_BLOCK * 4), section(".fj_ring_top")));
#else
static uint32_t fj_ring[FJ_BLOCKS * FJ_BLOCK] __attribute__((aligned(FJ_BLOCKS * FJ_BLOCK * 4)));
#endif
static volatile bool fj_filled[FJ_BLOCKS];  // Block filled by the emulator, or being sent
static volatile uint32_t fj_wb;             // The block the emulator fills
static volatile uint32_t fj_wi;             // and the next sample in it
static volatile uint32_t fj_done;           // Blocks sent
static volatile uint32_t fj_underruns;
static volatile uint32_t fj_silent;
static volatile bool fj_running;
static int fj_dma = -1;
static bool fj_codec_ok;
static bool fj_stereo = false;
// The speaker is off until it is switched on (the menu, "sound" of the control port, or the
// sound= line of /zxspectrum/fruitjam.cfg): the board may sit on a desk where no sound is wanted
static bool fj_speaker = false;
static bool fj_headphones = true;
static uint32_t fj_rate;

// A filter that takes the steady level away (about 7 Hz), so that silence is always 0
// The first sample sets the level that counts as silence, so that the start does not click.
static int32_t fj_dc_x[2], fj_dc_y[2];
static bool fj_dc_started;

// The measurement of what is sent (left channel), see FruitJamAudioStats
static volatile int32_t fj_out_last;
// The frequency of the tone in the output (left channel): rising crossings of +-FJ_FM_HYST, and
// the samples sent, since the last fruitJamAudioFrequency call
#define FJ_FM_HYST 200
static volatile uint32_t fj_fm_samples, fj_fm_cross, fj_fm_first, fj_fm_last;
static volatile bool fj_fm_high;
static volatile uint32_t fj_out_peak, fj_out_step, fj_out_nonzero, fj_out_gap;
static FruitJamAudioStep fj_steps[16];
static uint32_t fj_steps_n;
static uint32_t fj_in_count;  // Samples given by the emulator

#if ZX_SPECTRUM_NEXT
// The Next image: the Z80 keeps step with the display (FruitJamNext.cpp), whose frame is not the
// frame of the Z80 (20 ms against 20.26 ms for the 128K timing, 16.7 ms at 60 Hz), so the samples
// come a little faster or slower than they are sent. The samples out are made at the rate
// fj_rs_step (samples out for each sample in, 1.0 = 65536), which follows how full the ring is:
// half full is the aim. Limits 0.8 to 1.25 (beyond that the ring runs dry or full as before).
// Each sample in is sent 0, 1 or 2 times. FJ_RS_LINEAR=1 puts each sample out between two samples
// of the emulator, weighted by where it falls (linear interpolation). It was tried on 20 December
// against the PC harness and is off: 1 dB closer in Fantasy World Dizzy, but in Deathchase the
// delay jumped by up to 0.8 ms and the difference rose from 12 to 4 dB under the signal (cause not
// found), and it loses more of the highs (sinc squared against sinc).
#ifndef FJ_RS_LINEAR
#define FJ_RS_LINEAR 0
#endif
static volatile uint32_t fj_rs_step = 65536;
static uint32_t fj_rs_phase;
#if FJ_RS_LINEAR
static volatile uint32_t fj_rs_dt = 65536;  // The distance between samples out, in samples in (16.16)
static int32_t fj_rs_pl, fj_rs_pr;          // The sample in before
#endif
static int32_t fj_rs_base = 65536 << 8;   // The slow part (8 more bits)
static volatile bool fj_rs_on;
// The ring ran dry (the menu, a stop, a main loop held by the card): it is filled with silence up to
// the aim before the next sample. Filled by the rate alone, each start was up to 8 % too low in tone for
// 0.4 s, and more after many short runs or a long hold: the slow part above went up to its limit, then
// the ring was full and the Z80 waited for it for up to 2 s. While no samples come the rate stays
static volatile bool fj_rs_dry = true;
static uint32_t fj_rs_in;   // fj_in_count at the last block
// After that the Z80 catches up with the display, up to a frame of samples at once, which is no sign of a
// wrong rate: for so many blocks (85 ms) the slow part stays as it is
#define FJ_RS_SETTLE 16
static volatile uint32_t fj_rs_settle;
static void __not_in_flash_func(fj_rs_follow)() {
  if (!fj_running) return;
  if (!fj_rs_on) {
    // The sound sets the pace of the Z80 as in the other images
    fj_rs_base = 65536 << 8;
    fj_rs_step = 65536;
#if FJ_RS_LINEAR
    fj_rs_dt = 65536;
#endif
    return;
  }
  if (fj_rs_dry || fj_rs_in == fj_in_count) return;
  fj_rs_in = fj_in_count;
  const int32_t blocks = (int32_t)((fj_wb - fj_done) & (FJ_BLOCKS - 1));
  const int32_t err = blocks * FJ_BLOCK + (int32_t)fj_wi - (FJ_BLOCKS * FJ_BLOCK) / 2;
  if (fj_rs_settle) fj_rs_settle = fj_rs_settle - 1;
  else fj_rs_base -= err * 12;
  if (fj_rs_base < (52429 << 8)) fj_rs_base = 52429 << 8;
  if (fj_rs_base > (81920 << 8)) fj_rs_base = 81920 << 8;
  int32_t s = (fj_rs_base >> 8) - err * 8;
  fj_rs_step = s < 52429 ? 52429 : s > 81920 ? 81920 : s;
#if FJ_RS_LINEAR
  fj_rs_dt = (uint32_t)(0x100000000ull / fj_rs_step);
#endif
}
uint32_t fruitJamAudioRateStep() { return fj_rs_step; }
void fruitJamAudioFollow(bool on) { fj_rs_on = on; }
#else
void fruitJamAudioFollow(bool) {}
uint32_t fruitJamAudioRateStep() { return 65536; }
#endif

static void __not_in_flash_func(fj_dma_irq)() {
  dma_hw->ints1 = 1u << fj_dma;
  const uint32_t b = fj_done & (FJ_BLOCKS - 1);
  fj_done = fj_done + 1;
  fj_filled[b] = false;
#if ZX_SPECTRUM_NEXT
  fj_rs_follow();
#endif
  // The block that is being sent now
  const uint32_t n = (b + 1) & (FJ_BLOCKS - 1);
  if (!fj_filled[n]) {
    uint32_t *p = fj_ring + n * FJ_BLOCK;
    for (uint32_t i = 0; i < FJ_BLOCK; ++i) p[i] = 0;
    fj_filled[n] = true;
#if ZX_SPECTRUM_NEXT
    fj_rs_dry = true;
#endif
    if (fj_wb == n) {
      fj_wb = (n + 1) & (FJ_BLOCKS - 1);
      fj_wi = 0;
    }
    if (fj_running) fj_underruns = fj_underruns + 1;
    else fj_silent = fj_silent + 1;
    if (fj_out_last != 0) fj_out_gap = fj_out_gap + 1;
    fj_out_last = 0;
  }
}

static bool codec_write(uint8_t reg, uint8_t val) {
  uint8_t buf[2] = { reg, val };
  return i2c_write_timeout_us(FJ_I2C, FJ_CODEC_ADDR, buf, 2, false, 10000) == 2;
}

static int codec_read(uint8_t reg) {
  uint8_t b = reg;
  if (i2c_write_timeout_us(FJ_I2C, FJ_CODEC_ADDR, &b, 1, true, 10000) != 1) return -1;
  if (i2c_read_timeout_us(FJ_I2C, FJ_CODEC_ADDR, &b, 1, false, 10000) != 1) return -1;
  return b;
}

static void codec_modify(uint8_t reg, uint8_t mask, uint8_t val) {
  const int v = codec_read(reg);
  if (v >= 0) codec_write(reg, (v & ~mask) | (val & mask));
}

static void codec_page(uint8_t page) { codec_write(0x00, page); }

int fruitJamAudioCodecRead(uint32_t page, uint32_t reg) {
  codec_page(page);
  const int v = codec_read(reg);
  codec_page(0);
  return v;
}

bool fruitJamAudioCodecWrite(uint32_t page, uint32_t reg, uint32_t value) {
  codec_page(page);
  const bool r = codec_write(reg, value);
  codec_page(0);
  return r;
}

// The outputs and the data path of the DAC as they are set
static void codec_outputs() {
  codec_page(1);
  // Speaker: class-D driver powered, its volume routed from the left channel, unmuted at 6 dB of gain
  codec_modify(0x20, 0x80, fj_speaker ? 0x80 : 0x00);
  codec_write(0x26, fj_speaker ? 0x80 | 0x0c : 0x7f);   // -6 dB
  codec_modify(0x2a, 0x1c, fj_speaker ? 0x04 : 0x00);
  // Headphones: both drivers, routed from the mixers, unmuted at 0 dB of gain
  codec_modify(0x1f, 0xc0, fj_headphones ? 0xc0 : 0x00);
  codec_write(0x24, fj_headphones ? 0x80 | 0x0a : 0x7f); // -5 dB
  codec_write(0x25, fj_headphones ? 0x80 | 0x0a : 0x7f);
  codec_modify(0x28, 0x7c, fj_headphones ? 0x04 : 0x00);
  codec_modify(0x29, 0x7c, fj_headphones ? 0x04 : 0x00);
  codec_page(0);
}

static void codec_data_path(bool unmuted) {
  // Both DACs powered; each one the mix of both channels (mono) or its own; soft stepping of the volume
  codec_write(0x3f, 0xc0 | (fj_stereo ? 0x14 : 0x3c));
  codec_write(0x40, unmuted ? 0x00 : 0x0c);
}

static bool codec_init() {
#if FJ_WIFI
  // The reset line resets the ESP32-C6 too: its SPI pins (chip select high) are set first, as the
  // NINA firmware wants them when it starts (FruitJamWifi.c). fruitJamAudioResetShared resets the
  // ESP again for a new join (about 150 ms; the codec is set up again as it was)
  fj_nina_init();
#endif
  gpio_init(FJ_CODEC_RESET);
  gpio_set_dir(FJ_CODEC_RESET, GPIO_OUT);
  gpio_put(FJ_CODEC_RESET, 0);
  sleep_ms(10);
  gpio_put(FJ_CODEC_RESET, 1);
  sleep_ms(10);

  i2c_init(FJ_I2C, 100000);
  gpio_set_function(FJ_I2C_SDA, GPIO_FUNC_I2C);
  gpio_set_function(FJ_I2C_SCL, GPIO_FUNC_I2C);
  gpio_pull_up(FJ_I2C_SDA);
  gpio_pull_up(FJ_I2C_SCL);

  codec_page(0);
  if (!codec_write(0x01, 0x01)) return false; // Software reset
  sleep_ms(10);

  // Clocks: PLL_CLKIN = BCLK (1.5 MHz), CODEC_CLKIN = PLL. PLL = BCLK * R * J / P = 1.5 * 2 * 32 = 96 MHz
  codec_write(0x04, 0x07);
  codec_write(0x05, 0x12);  // P = 1, R = 2, powered down for now
  codec_write(0x06, 32);    // J
  codec_write(0x07, 0);     // D = 0
  codec_write(0x08, 0);
  codec_write(0x05, 0x92);  // PLL on
  sleep_ms(10);
  // NDAC = 4 (24 MHz), MDAC = 4 (6 MHz), DOSR = 128: 46875 Hz
  codec_write(0x0b, 0x84);
  codec_write(0x0c, 0x84);
  codec_write(0x0d, 0x00);
  codec_write(0x0e, 128);
  // I2S, 16 bits, BCLK and WCLK come in
  codec_write(0x1b, 0x00);
  codec_write(0x1c, 0x00);
  // Processing block 1
  codec_write(0x3c, 0x01);
  // DAC volume 0 dB, muted for now
  codec_write(0x41, 0x00);
  codec_write(0x42, 0x00);
  codec_data_path(false);

  codec_page(1);
  // DAC_L to the left mixer amplifier, DAC_R to the right one
  codec_write(0x23, 0x44);
  codec_page(0);
  codec_outputs();
  // Headset detection on (page 0 register 67): its state is shown by fruitJamAudioHeadset()
  codec_write(0x43, 0x80);
  // Wait for the drivers to come up (the headphone pop removal ramps for a while), then unmute
  sleep_ms(100);
  codec_data_path(true);
  return true;
}

void fruitJamAudioOutputs(bool speaker, bool headphones) {
  fj_speaker = speaker;
  fj_headphones = headphones;
  if (fj_codec_ok) codec_outputs();
}

bool fruitJamAudioSpeaker() { return fj_speaker; }

int fruitJamAudioHeadset() {
  if (!fj_codec_ok) return -1;
  const int r = fruitJamAudioCodecRead(0, 0x43);
  return r < 0 ? -1 : (r >> 5) & 3;
}
bool fruitJamAudioHeadphones() { return fj_headphones; }

void fruitJamAudioStereo(bool stereo) {
  fj_stereo = stereo;
  if (fj_codec_ok) codec_data_path(true);
}

bool fruitJamAudioIsStereo() { return fj_stereo; }

void fruitJamAudioRunning(bool running) {
#if ZX_SPECTRUM_NEXT
  // Each start is the same, also after a stop too short to run the ring dry
  if (running && !fj_running) fj_rs_dry = true;
#endif
  fj_running = running;
}

FruitJamAudioStats fruitJamAudioStats() {
  FruitJamAudioStats s;
  s.rate = fj_rate;
  s.samples = fj_done * FJ_BLOCK;
  s.underruns = fj_underruns;
  s.silent = fj_silent;
  s.codec = fj_codec_ok;
  s.peak = fj_out_peak;
  s.step = fj_out_step;
  s.nonzero = fj_out_nonzero;
  s.gapSteps = fj_out_gap;
  return s;
}

void fruitJamAudioOutputReset() {
  const uint32_t irq = save_and_disable_interrupts();
  fj_out_peak = 0;
  fj_out_step = 0;
  fj_out_nonzero = 0;
  fj_out_gap = 0;
  restore_interrupts(irq);
}

void i2s_audio_init() {
  // Silence in all blocks, and all of them taken: the emulator gets each one when it has been sent
  for (uint32_t i = 0; i < FJ_BLOCKS * FJ_BLOCK; ++i) fj_ring[i] = 0;
  for (uint32_t i = 0; i < FJ_BLOCKS; ++i) fj_filled[i] = true;
  fj_wb = 0;
  fj_wi = 0;

  gpio_set_function(FJ_I2S_DATA, GPIO_FUNC_PIO2);
  gpio_set_function(FJ_I2S_BCLK, GPIO_FUNC_PIO2);
  gpio_set_function(FJ_I2S_BCLK + 1, GPIO_FUNC_PIO2);
#if ZX_SPECTRUM_NEXT
  // The Next image: exactly 48,000 samples a second, the rate of the HDMI sound (FruitJamHdmiAudio.h):
  // 128 PIO cycles a sample and the divider in 1/256, 54 + 176/256 at 336 MHz (7,000 system clocks
  // a sample). The fraction makes the bit clock alternate between 54 and 55 cycles; the codec's
  // PLL runs from the bit clock (1.536 MHz, PLL 98.3 MHz)
  const uint offset = pio_add_program(FJ_I2S_PIO, &audio_i2s128_program);
  pio_sm_claim(FJ_I2S_PIO, FJ_I2S_SM);
  audio_i2s128_program_init(FJ_I2S_PIO, FJ_I2S_SM, offset, FJ_I2S_DATA, FJ_I2S_BCLK);
  fj_pio_div256 = (uint32_t)(((uint64_t)clock_get_hz(clk_sys) * 256 + 128 * 48000 / 2) / (128 * 48000));
  fj_pio_div = fj_pio_div256 >> 8;
  pio_sm_set_clkdiv_int_frac(FJ_I2S_PIO, FJ_I2S_SM, fj_pio_div256 >> 8, fj_pio_div256 & 255);
  fj_rate = (uint32_t)((uint64_t)clock_get_hz(clk_sys) * 256 / (128 * fj_pio_div256));
#else
  const uint offset = pio_add_program(FJ_I2S_PIO, &audio_i2s_program);
  pio_sm_claim(FJ_I2S_PIO, FJ_I2S_SM);
  audio_i2s_program_init(FJ_I2S_PIO, FJ_I2S_SM, offset, FJ_I2S_DATA, FJ_I2S_BCLK);
  // A whole divider (a part of one would make the bit clock uneven): 30 at 270 MHz, 32 at 288;
  // at the other clocks the nearest, the rate is then up to 1 % off 46,875
  fj_pio_div = (clock_get_hz(clk_sys) + 192 * 46875 / 2) / (192 * 46875);
  pio_sm_set_clkdiv_int_frac(FJ_I2S_PIO, FJ_I2S_SM, fj_pio_div, 0);
  fj_rate = clock_get_hz(clk_sys) / (192 * fj_pio_div);
#endif

  // The DMA sends the ring round and round, a block at a time, with an interrupt after each block
  fj_dma = dma_claim_unused_channel(true);
  dma_channel_config c = dma_channel_get_default_config(fj_dma);
  channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
  channel_config_set_read_increment(&c, true);
  channel_config_set_write_increment(&c, false);
  channel_config_set_ring(&c, false, __builtin_ctz(sizeof(fj_ring)));
  channel_config_set_dreq(&c, pio_get_dreq(FJ_I2S_PIO, FJ_I2S_SM, true));
  dma_channel_configure(fj_dma, &c, &FJ_I2S_PIO->txf[FJ_I2S_SM], fj_ring, dma_encode_transfer_count_with_self_trigger(FJ_BLOCK), false);
  dma_hw->irq_ctrl[1].inte = dma_hw->irq_ctrl[1].inte | (1u << fj_dma);
  irq_set_exclusive_handler(DMA_IRQ_1, fj_dma_irq);
  // Below the timer of the USB host (0x80): it may wait for its state machine in a short window
  irq_set_priority(DMA_IRQ_1, 0xc0);
  irq_set_enabled(DMA_IRQ_1, true);
  dma_channel_start(fj_dma);
  pio_sm_set_enabled(FJ_I2S_PIO, FJ_I2S_SM, true);

  // The PLL of the codec needs the bit clock, which runs now
  sleep_ms(5);
  fj_codec_ok = codec_init();
}

#if FJ_WIFI
extern "C" void fruitJamAudioResetShared() {
  fj_codec_ok = codec_init();
}
#endif

#if FJ_HDMI_AUDIO
// For the HDMI sound (FruitJamHstx.c): the ring the I2S DMA sends, its words, and the channel
extern "C" const uint32_t *fruitJamAudioRing(uint32_t *words, int *dma) {
  *words = FJ_BLOCKS * FJ_BLOCK;
  *dma = fj_dma;
  return fj_ring;
}
#endif

uint32_t i2s_audio_freq() {
  return FJ_EMULATOR_RATE;
}

bool __not_in_flash_func(i2s_audio_ready)() {
  return !fj_filled[fj_wb];
}

// The DC filter works on the mix before the volume, so that a change of the volume does not move the
// steady level (which would click). Muted, the filter gets no new input and its output dies away.
static inline __attribute__((always_inline)) int32_t fj_dc(uint32_t ch, int32_t x, bool mute, int32_t vol) {
  if (!fj_dc_started) fj_dc_x[ch] = x;
  if (mute) x = fj_dc_x[ch];
  // y = x - x' + y' * (1 - 1/1024), y with 10 more bits
  const int32_t y = ((x - fj_dc_x[ch]) << 10) + fj_dc_y[ch] - (fj_dc_y[ch] >> 10);
  fj_dc_x[ch] = x;
  fj_dc_y[ch] = y;
  // The volume as in ZxSpectrumAudio16BitStereo.h: (vol * 60 * mix) >> 8
  const int32_t o = (int32_t)(((int64_t)y * vol) >> 18);
  return o > 32767 ? 32767 : o < -32768 ? -32768 : o;
}

void __not_in_flash_func(i2s_audio_handler)(uint32_t vA, uint32_t vB, uint32_t vC, int32_t s, uint32_t buzzer, bool mute) {
#if ZX_SPECTRUM_NEXT
  FJ_PROF_START(pa);
#endif
  // The mix of ZxSpectrumAudio16BitStereo.h
  const int32_t ml = (int32_t)(vA << 1) + (int32_t)vB + s - (128 * 3);
  const int32_t mr = (int32_t)(vC << 1) + (int32_t)vB + s - (128 * 3);
  const int32_t vol = (int32_t)_vol * 60;
  const int32_t l = fj_dc(0, ml, mute, vol);
  const int32_t r = fj_dc(1, mr, mute, vol);
  fj_dc_started = true;
#if !(ZX_SPECTRUM_NEXT && FJ_RS_LINEAR)
  const uint32_t w = ((uint32_t)l << 16) | ((uint32_t)r & 0xffff);
#endif
  const uint32_t irq = save_and_disable_interrupts();
#if ZX_SPECTRUM_NEXT
  if (fj_rs_dry) {
    // (a block for each sample, so that the interrupts are off for a short time only)
    const uint32_t b = fj_wb;
    if (fj_rs_on && ((b - fj_done) & (FJ_BLOCKS - 1)) < FJ_BLOCKS / 2 && !fj_filled[b]) {
      for (uint32_t i = fj_wi; i < FJ_BLOCK; ++i) fj_ring[b * FJ_BLOCK + i] = 0;
      fj_filled[b] = true;
      fj_wb = (b + 1) & (FJ_BLOCKS - 1);
      fj_wi = 0;
      restore_interrupts(irq);
      return;
    }
    fj_rs_dry = false;
    fj_rs_settle = FJ_RS_SETTLE;
  }
#endif
#if ZX_SPECTRUM_NEXT && FJ_RS_LINEAR
  // The samples out between the sample before (place 0) and this one (place 65536): at
  // fj_rs_phase, then every fj_rs_dt (1 or 2 of them, 0 when the ring is much too full)
  uint32_t wo[3];
  uint32_t k = 0;
  {
    const uint32_t dt = fj_rs_dt;
    uint32_t ph = fj_rs_phase;
    const int32_t pl = fj_rs_pl, pr = fj_rs_pr;
    while (ph < 65536 && k < 3) {
      // (15 bits of the place: the difference of two samples times it stays in 32 bits)
      const int32_t f = (int32_t)(ph >> 1);
      const int32_t ol = pl + (((l - pl) * f) >> 15);
      const int32_t orr = pr + (((r - pr) * f) >> 15);
      wo[k++] = ((uint32_t)ol << 16) | ((uint32_t)orr & 0xffff);
      ph += dt;
    }
    fj_rs_phase = ph >= 65536 ? ph - 65536 : 0;
    fj_rs_pl = l; fj_rs_pr = r;
  }
  for (uint32_t q = 0; q < k; ++q) {
  const uint32_t w = wo[q];
  const int32_t l = (int16_t)(w >> 16);
#elif ZX_SPECTRUM_NEXT
  fj_rs_phase += fj_rs_step;
  uint32_t k = fj_rs_phase >> 16;
  fj_rs_phase &= 0xffff;
  for (; k; --k) {
#else
  uint32_t k = 1;
  for (; k; --k) {
#endif
  const uint32_t b = fj_wb;
  if (!fj_filled[b]) {
    const uint32_t i = fj_wi;
    fj_ring[b * FJ_BLOCK + i] = w;
    const uint32_t a = l < 0 ? -l : l;
    if (a > fj_out_peak) fj_out_peak = a;
    const int32_t d = l - fj_out_last;
    const uint32_t ad = d < 0 ? -d : d;
    if (ad > fj_out_step) fj_out_step = ad;
    if (l) fj_out_nonzero = fj_out_nonzero + 1;
    if (ad > 1000 && fj_steps_n < 16) {
      FruitJamAudioStep& e = fj_steps[fj_steps_n & 15];
      e.sample = fj_in_count;
      e.out = l;
      e.step = d;
      e.vA = vA; e.vB = vB; e.vC = vC; e.s = s; e.buzzer = buzzer;
      fj_steps_n = fj_steps_n + 1;
    }
    fj_out_last = l;
    if (fj_fm_high ? l < -FJ_FM_HYST : l > FJ_FM_HYST) {
      fj_fm_high = !fj_fm_high;
      if (fj_fm_high) {
        if (!fj_fm_cross) fj_fm_first = fj_fm_samples;
        fj_fm_last = fj_fm_samples;
        fj_fm_cross = fj_fm_cross + 1;
      }
    }
    fj_fm_samples = fj_fm_samples + 1;
    if (i + 1 >= FJ_BLOCK) {
      fj_filled[b] = true;
      fj_wb = (b + 1) & (FJ_BLOCKS - 1);
      fj_wi = 0;
    }
    else {
      fj_wi = i + 1;
    }
  }
  }
  fj_in_count = fj_in_count + 1;
  restore_interrupts(irq);
#if ZX_SPECTRUM_NEXT
  FJ_PROF_END(FJ_PROF_AUDIO, pa);
#endif
}

FruitJamAudioFrequency fruitJamAudioFrequency() {
  const uint32_t irq = save_and_disable_interrupts();
  FruitJamAudioFrequency f;
  f.samples = fj_fm_samples;
  f.crossings = fj_fm_cross;
  f.first = fj_fm_first;
  f.last = fj_fm_last;
  fj_fm_samples = fj_fm_cross = fj_fm_first = fj_fm_last = 0;
  restore_interrupts(irq);
  // 270 MHz / 30 / 192: the rate of the I2S output
#if ZX_SPECTRUM_NEXT
  f.rateHz = fj_rate;
#else
  f.rateHz = clock_get_hz(clk_sys) / (fj_pio_div * 192);
#endif
  // Whole periods between the first and the last rising crossing
  f.milliHz = f.crossings > 1 && f.last > f.first ? (uint32_t)((uint64_t)(f.crossings - 1) * f.rateHz * 1000 / (f.last - f.first)) : 0;
  return f;
}

uint32_t fruitJamAudioSteps(FruitJamAudioStep* to) {
  const uint32_t irq = save_and_disable_interrupts();
  const uint32_t n = fj_steps_n < 16 ? fj_steps_n : 16;
  for (uint32_t i = 0; i < n; ++i) to[i] = fj_steps[i];
  fj_steps_n = 0;
  restore_interrupts(irq);
  return n;
}
