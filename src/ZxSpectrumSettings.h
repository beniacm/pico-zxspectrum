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
#endif
} ZxSpectrumSettingValues;

// The size of the settings that were saved before tapeTraps was added
#define ZX_SPECTRUM_SETTINGS_SIZE_1 offsetof(ZxSpectrumSettingValues, tapeTraps)
#if ZX_SPECTRUM_NEXT
// The size of the settings that were saved before padB was added
#define ZX_SPECTRUM_SETTINGS_SIZE_2 offsetof(ZxSpectrumSettingValues, padB)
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
