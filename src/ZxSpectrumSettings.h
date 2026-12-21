// SPDX-License-Identifier: MIT
// Copyright (c) 2026 fruit-bat
#pragma once

#include <stdlib.h>
#include <stddef.h>
#include "ZxSpectrumJoystick.h"
#include "ZxSpectrumMouse.h"
#include "ZxSpectrumAudioDriver.h"
#include "ZxSpectrumVideoDriverEnum.h"

typedef struct {
  uint32_t volume;
  ZxSpectrumJoystickMode joystickMode;
  ZxSpectrumMouseMode mouseMode;
  ZxSpectrumJoystickMode mouseJoystickMode;
  uint8_t videoDriverDefault;
  uint8_t audioDriverDefault[ZX_SPECTRUM_VIDEO_DRIVER_COUNT];
  // Added later, settings saved before have the bytes up to here only
  uint8_t tapeTraps; // 1 when SAVE and LOAD of the ROM use .tap files at once, 0 when not
#if ZX_SPECTRUM_NEXT
  // Added in next7 (the Fruit Jam Next image): a file saved before has the bytes up to here only,
  // and an image without it reads the bytes up to here and leaves the rest
  uint8_t padB;      // The pad's B button for games: 0 fire (as before), 1 up
  // Added in next8, in two bytes that were padding before (the struct and the file stay 16 bytes):
  // ZX_SPECTRUM_PAD_B_ONLY_1 and _2 with padB 1 is "Up, stick up off" (the pad's own up left out in
  // the game). next7 does not look at these bytes, so it reads such a file as Up. When next7
  // saves, it writes back the bytes it read from a 16-byte file; after a shorter file they hold
  // what was on its stack, hence two bytes: the chance that they match by accident is 1 in 65536.
  uint8_t padBOnly[2];
#endif
} ZxSpectrumSettingValues;

// The size of the settings that were saved before tapeTraps was added
#define ZX_SPECTRUM_SETTINGS_SIZE_1 offsetof(ZxSpectrumSettingValues, tapeTraps)
#if ZX_SPECTRUM_NEXT
// The size of the settings that were saved before padB was added
#define ZX_SPECTRUM_SETTINGS_SIZE_2 offsetof(ZxSpectrumSettingValues, padB)
// padBOnly for "Up, stick up off" (values that bytes of padding are not likely to hold)
#define ZX_SPECTRUM_PAD_B_ONLY_1 0xA5
#define ZX_SPECTRUM_PAD_B_ONLY_2 0x5A
#endif

class ZxSpectrumSettings {
private:
  void sanitise(ZxSpectrumSettingValues *values);
protected:
  virtual bool onSave(ZxSpectrumSettingValues *values);
  virtual bool onLoad(ZxSpectrumSettingValues *values);
public:
  ZxSpectrumSettings();
  virtual ~ZxSpectrumSettings();
  bool save(ZxSpectrumSettingValues *values);
  bool load(ZxSpectrumSettingValues *values);
  void defaults(ZxSpectrumSettingValues *values);
};
