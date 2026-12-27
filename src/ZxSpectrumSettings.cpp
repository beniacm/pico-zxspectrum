// SPDX-License-Identifier: MIT
// Copyright (c) 2026 fruit-bat
#include "ZxSpectrumSettings.h"
#include "ZxSpectrumAudioDriver.h"
#include "ZxSpectrumVideoDriver.h"
#if ZX_SPECTRUM_NEXT
#include "FruitJamPad.h"   // the keys of the type Keys, the button for up (the Fruit Jam Next image)
#include <string.h>
#endif

ZxSpectrumSettings::ZxSpectrumSettings()
{
}

ZxSpectrumSettings::~ZxSpectrumSettings()
{
}

inline static bool is_audio_driver_valid(uint32_t i) {
  return i < (uint32_t)ZX_SPECTRUM_AUDIO_DRIVER_COUNT;
}

void ZxSpectrumSettings::sanitise(ZxSpectrumSettingValues *values) {

    // Volume
    if (values->volume > 0x100) values->volume = 0x100;

    // Joystick
    switch(values->joystickMode) {
      case ZxSpectrumJoystickModeKempston:
      case ZxSpectrumJoystickModeSinclairLR:
      case ZxSpectrumJoystickModeSinclairRL:
        break;
      default: 
        values->joystickMode = ZxSpectrumJoystickModeKempston;
        break;
    }

    // Mouse
    switch(values->mouseMode) {
      case ZxSpectrumMouseModeKempstonMouse:
      case ZxSpectrumMouseModeJoystick:
        break;
      default: 
        values->mouseMode = ZxSpectrumMouseModeKempstonMouse;
        break;
    } 

    // Mouse Joystick
    switch(values->mouseJoystickMode) {
      case ZxSpectrumJoystickModeKempston:
      case ZxSpectrumJoystickModeSinclairLR:
      case ZxSpectrumJoystickModeSinclairRL:
        break;
      default: 
        values->mouseJoystickMode = ZxSpectrumJoystickModeKempston;
        break;
    }

    // Video output
    if (values->videoDriverDefault >= ZX_SPECTRUM_VIDEO_DRIVER_COUNT || !isZxSpectrumVideoDriverInstalled((zx_spectrum_video_driver_enum_t)values->videoDriverDefault)) {
      values->videoDriverDefault = (uint8_t)videoDriverIndex();
    }

    // SAVE and LOAD with .tap files, on unless it was turned off
    if (values->tapeTraps > 1) values->tapeTraps = 1;
#if ZX_SPECTRUM_NEXT
    // The pad's B: fire unless it is up
    if (values->padB > 1) values->padB = 0;
    if (values->padB != 1 || values->padBOnly[0] != ZX_SPECTRUM_PAD_B_ONLY_1 || values->padBOnly[1] != ZX_SPECTRUM_PAD_B_ONLY_2) {
      values->padBOnly[0] = 0;
      values->padBOnly[1] = 0;
    }
    // The type Keys and its table: a key that is not one of the 40 is none
    if (values->padKeys > 1) values->padKeys = 0;
    for (uint32_t c = 0; c < sizeof(values->padKeyTable); ++c) {
      if (!fj_pad_key_valid(values->padKeyTable[c])) values->padKeyTable[c] = FJ_KEY_NONE;
    }
    // The button for up: B unless it is one of the others
    values->padJump = fj_pad_jump_valid(values->padJump);
    if (values->padFire != 1) values->padFire = 0;
    memset(values->reserved30, 0, sizeof(values->reserved30));
#endif

    // Audio output
    for(uint8_t i = 0; i <  ZX_SPECTRUM_VIDEO_DRIVER_COUNT; ++i) {
      if (values->audioDriverDefault[i] >= ZX_SPECTRUM_AUDIO_DRIVER_COUNT) {
        zx_spectrum_video_driver_t* videoDriver = getZxSpectrumVideoDriver((zx_spectrum_video_driver_enum_t)i);
        values->audioDriverDefault[i] = videoDriver->audio_default != NULL
          ? (uint8_t)videoDriver->audio_default()
          : 0;
      }
    }
}

bool ZxSpectrumSettings::onSave(ZxSpectrumSettingValues *values)
{
    return false;
}

bool ZxSpectrumSettings::onLoad(ZxSpectrumSettingValues *values)
{
    return false;
}

bool ZxSpectrumSettings::save(ZxSpectrumSettingValues *values)
{
    sanitise(values);
    return onSave(values);
}

bool ZxSpectrumSettings::load(ZxSpectrumSettingValues *values)
{
    defaults(values);
    bool r = onLoad(values);
    if (!r ) r = onLoad(values);
    sanitise(values);
    return r;
}

void ZxSpectrumSettings::defaults(ZxSpectrumSettingValues *values) {
#if ZX_SPECTRUM_NEXT
  // The Fruit Jam Next image: 192, so the loudest AY and beeper sounds stay under full scale on
  // HDMI and the headphones (at 256 Lode Runner's peaks were clipped). A saved volume still wins.
  values->volume = 0xC0;
#else
  values->volume = 0x100;
#endif
  values->joystickMode = ZxSpectrumJoystickModeKempston;
  values->mouseMode = ZxSpectrumMouseModeKempstonMouse;
  values->videoDriverDefault = (uint8_t)videoDriverIndex();
  values->tapeTraps = 1;
#if ZX_SPECTRUM_NEXT
  values->padB = 0;
  values->padBOnly[0] = 0;
  values->padBOnly[1] = 0;
  values->reserved15 = 0;
  values->padKeys = 0;
  fj_pad_preset(0, values->padKeyTable);   // Q A O P, Space; L Space, Select Enter
  values->padJump = FJ_PAD_JUMP_B;
  values->padFire = 0;
#endif
  for(uint32_t i = 0; i < (uint32_t)ZX_SPECTRUM_VIDEO_DRIVER_COUNT; ++i) {
    zx_spectrum_video_driver_t* videoDriver = getZxSpectrumVideoDriver((zx_spectrum_video_driver_enum_t)i);
    values->audioDriverDefault[i] = videoDriver->audio_default != NULL
       ? (uint8_t)videoDriver->audio_default()
       : 0;
  }
}
