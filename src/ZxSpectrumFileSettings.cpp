// SPDX-License-Identifier: MIT
// Copyright (c) 2026 fruit-bat
#include "ZxSpectrumFileSettings.h"
#include "FatFsSpiOutputStream.h"
#include "FatFsSpiInputStream.h"

ZxSpectrumFileSettings::ZxSpectrumFileSettings(SdCardFatFsSpi* sdCard, const char *folder, const char *file) :
  ZxSpectrumSettings(),
  _sdCard(sdCard),
  _path(folder)
{
    _path.push(file);
}

#if ZX_SPECTRUM_NEXT
// next7 saves and reads 16 bytes: padBOnly lives in what was padding there
static_assert(sizeof(ZxSpectrumSettingValues) == 16, "the settings file of next7 is 16 bytes");
#endif

bool ZxSpectrumFileSettings::onSave(ZxSpectrumSettingValues *values) {
  std::string name;
  _path.appendTo(name);
  FatFsSpiOutputStream os(_sdCard, name.c_str());
  if (os.closed()) return false;
  return os.write((uint8_t*)values, sizeof(ZxSpectrumSettingValues)) == sizeof(ZxSpectrumSettingValues);
}

bool ZxSpectrumFileSettings::onLoad(ZxSpectrumSettingValues *values) {
  std::string name;
  _path.appendTo(name);
  FatFsSpiInputStream is(_sdCard, name.c_str());
  if (is.closed()) return false;
  // A file saved before tapeTraps was added is shorter, the rest keeps the defaults
  const int32_t n = is.read((uint8_t*)values, sizeof(ZxSpectrumSettingValues));
#if ZX_SPECTRUM_NEXT
  // (and one saved before padB was added)
  if (n == (int32_t)ZX_SPECTRUM_SETTINGS_SIZE_2) return true;
#endif
  return n == (int32_t)sizeof(ZxSpectrumSettingValues) || n == (int32_t)ZX_SPECTRUM_SETTINGS_SIZE_1;
}
