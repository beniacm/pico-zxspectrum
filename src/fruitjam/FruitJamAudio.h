// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

// Sound on the Adafruit Fruit Jam: I2S to the TLV320DAC3100, with its speaker and its headphone socket.
// This is the "I2S" driver of ZxSpectrumAudioDriver.h for this board (i2s_audio_init and so on, in the
// place of ZxSpectrumAudioI2s.cpp).

#include <stdint.h>
#include <stdbool.h>

struct FruitJamAudioStats {
  uint32_t rate;        // Samples a second sent to the codec
  uint32_t samples;     // Samples sent since the start
  uint32_t underruns;   // Blocks of 256 samples that the emulator did not fill in time (while it runs)
  uint32_t silent;      // Blocks sent silent while the emulator did not run (the menu)
  bool codec;           // The codec answered on I2C
  // What was sent since the last fruitJamAudioOutput(): to see that silence is silent
  uint32_t peak;        // The largest sample (left, after the DC filter), 0 to 32768
  uint32_t step;        // The largest change from one sample to the next
  uint32_t nonzero;     // Samples that were not 0
  uint32_t gapSteps;    // Silent blocks put in after a sample that was not 0 (a click)
};

FruitJamAudioStats fruitJamAudioStats();

// Start the measurement of peak, step, nonzero and gapSteps again
void fruitJamAudioOutputReset();

// The first 16 big steps (over 1000) since the last call in the output, with what the emulator gave for that sample
struct FruitJamAudioStep {
  uint32_t sample;      // Number of the sample (counted from the start)
  int32_t out;          // The sample sent
  int32_t step;         // Its change from the one before
  uint32_t vA, vB, vC;  // The AY channels
  int32_t s;            // The beeper level (smoothed)
  uint32_t buzzer;
};
// Copies them, the oldest first, and starts again; returns how many
uint32_t fruitJamAudioSteps(FruitJamAudioStep* to);

// The tone in the samples sent (left channel) since the last call: rising crossings of the zero
// line (with a little hysteresis) and its frequency from the whole periods between the first and
// the last crossing; starts again
struct FruitJamAudioFrequency {
  uint32_t samples, crossings, first, last;
  uint32_t rateHz;      // Samples a second out of the I2S
  uint32_t milliHz;     // The frequency in 1/1000 Hz (0 when there are fewer than 2 crossings)
};
FruitJamAudioFrequency fruitJamAudioFrequency();

// The emulator runs (true) or shows the menu (false): only blocks missed while it runs are underruns
void fruitJamAudioRunning(bool running);
// The rate of samples out for each sample of the emulator (65536 = 1.0), see FruitJamAudio.cpp
uint32_t fruitJamAudioRateStep();
// The Next image: the rate follows the fill of the ring (the Z80 keeps step with the display), or
// is 1.0 (the sound sets the pace of the Z80)
void fruitJamAudioFollow(bool on);

// Speaker on or off, headphones on or off (at the start: speaker off, headphones on)
void fruitJamAudioOutputs(bool speaker, bool headphones);
// What the headset detection of the codec sees: 0 nothing, 1 headphones, 3 a headset with a
// microphone, -1 no codec. (It needs the detect pin of the socket wired to the codec: not known
// for the Fruit Jam, see README-next-jam.txt.)
int fruitJamAudioHeadset();
bool fruitJamAudioSpeaker();
bool fruitJamAudioHeadphones();

// Both channels the same (the speaker is the left channel only), or the AY in stereo on the headphones
void fruitJamAudioStereo(bool stereo);
bool fruitJamAudioIsStereo();

// A register of the codec, page 0 or 1; -1 if it does not answer
int fruitJamAudioCodecRead(uint32_t page, uint32_t reg);
bool fruitJamAudioCodecWrite(uint32_t page, uint32_t reg, uint32_t value);
