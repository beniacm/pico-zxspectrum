// SPDX-License-Identifier: MIT
// Copyright (c) 2026 fruit-bat
#pragma once

#include "PicoWin.h"
#include "PicoSelect.h"
#include "PicoOptionText.h"
#include "PicoQuickKeyAscii.h"
#include "PicoWiz.h" 
#include "SdCardFatFsSpi.h"
#include "PicoTextField.h"
#include "InputStream.h"
#include <functional>
#include "QuickSave.h"
#include "PicoExplorer.h"
#include "FatFsFilePath.h"

#include "PicoWizUtils.h"
#include "PicoWizExplorer.h"
#include "PicoSlider.h"
#include "PicoOnScreenKeyboard.h"
#include "ZxSpectrumSettings.h"
#include "ZxSpectrumTapeFiles.h"
#include "ZxSpectrumTape.h"
#include "ZxNextConfig.h"

#ifdef ZX_MENU_WIFI
#include "FruitJamDownloadWin.h"
#endif
#if ZX_SPECTRUM_NEXT
#include "FruitJamPadWin.h"
#endif
class FatFsSpiInputStream;

class ZxSpectrum;

class ZxSpectrumMenu : public PicoWin, public ZxSpectrumTapeFiles {
private:
  int32_t _wizCol1Width;
  int32_t _wizCol2Width;
  int32_t _wizLeftMargin;
  int32_t _wizCols;
  int32_t _menuRowsPerItem;
  int32_t _explorerRowsPerFile;
  int32_t _explorerRows;
  uint8_t _videoDriverIndex;

  FatFsFilePath _pathZxSpectrum;
  FatFsFilePath _pathSnaps;
  FatFsFilePath _pathTapes;
  FatFsFilePath _pathQuickSaves;
  FatFsFilePath _pathSavedTapes;
  SdCardFatFsSpi *_sdCard;
  ZxSpectrum *_zxSpectrum;
  ZxSpectrumSettings *_zxSpectrumSettings;
  InputStream* _tis;
  FatFsSpiInputStream* _saveStream; // The file that SAVE writes a block to
  char _saveName[ZX_SPECTRUM_TAPE_FILE_NAME]; // The file of the last header that SAVE wrote

  PicoQuickKeyAscii _k1;
  PicoQuickKeyAscii _k2;
  PicoQuickKeyAscii _k3;
  PicoQuickKeyAscii _k4;
  PicoQuickKeyAscii _k5;
  PicoQuickKeyAscii _k6;
  PicoQuickKeyAscii _k7;
  PicoQuickKeyAscii _k8;
  PicoQuickKeyAscii _k9;
  PicoQuickKeyAscii _kV;
  PicoQuickKeyAscii _kK;
  PicoQuickKeyAscii _kS;
  PicoQuickKeyAscii _kQ;

  PicoWiz _wiz;
  PicoWizUtils _wizUtils;
  PicoSelect _main;

  PicoOption _tapePlayerOp;
  PicoOption _snapOp;
  PicoOption _freqOp;
  PicoOption _intSourceOp;
  PicoOptionText _audioOp;
  PicoOption _resetOp;
  PicoOption _joystickOp;
  PicoOption _mouseOp;
  
  PicoOption _settingsOp;
  PicoOption _keyboardOp;
  PicoOption _systemOp;
  PicoOption _quickSaveOp;

  PicoSelect _tapePlayer;
  PicoOptionText _chooseTapeOp;
  PicoOptionText _ejectTapeOp;
  PicoOption _pauseTapeOp;
  PicoOption _tapeTrapsOp;
  PicoOptionText _builtinTapesOp;
  PicoSelect _builtinTapes; // The tapes in the flash, see ZxSpectrumBuiltinTapes.h

  PicoWizExplorer _chooseTape;
  PicoWizExplorer _chooseSnap;

  PicoSelect _audioOptions;
  PicoOption _muteOp;
  PicoOption _audioOutOp;
  PicoOption _volumeOp;
#ifdef ZX_MENU_SOUND_OUT
  // Boards with a speaker and a headphone socket: which of them sound
  PicoOption _soundOutOp;
#endif
#ifdef ZX_MENU_HDMI_AUDIO
  // The sound in the HDMI signal, on or off
  PicoOption _hdmiAudioOp;
#endif

  PicoSelect _reset;
  PicoOptionText _reset48kOp;
  PicoOptionText _reset128kOp;

  PicoSelect _joystick;
  PicoOptionText _joystickKempstonOp;
  PicoOptionText _joystickSinclairLROp;
  PicoOptionText _joystickSinclairRLOp;
#if ZX_SPECTRUM_NEXT
  // The pad's B button for games: fire or up (the setting "Button B", saved at once)
  PicoOption _padBOp;
  // The joystick type Keys and the screen of its keys; the pad test (FruitJamPadWin.h)
  PicoOption _padKeysOp;
  PicoOption _padTestOp;
  // The button that "Button B" is about: "Button for up", saved at once too
  PicoOption _padJumpOp;
  // The fire buttons: Hold or Tap, saved at once too
  PicoOption _padFireOp;
#endif

  PicoSelect _mouse;
  PicoOptionText _mouseKempstonMouseOp;
  PicoOptionText _mouseKempstonJoystickOp;
  PicoOptionText _mouseSinclairJoystickLOp;
  PicoOptionText _mouseSinclairJoystickROp;

  PicoSelect _audioOutOptions;
  PicoOptionText _audioNullOp;
  PicoOptionText _audioPioPwmOp;
  PicoOptionText _audioPwmOp;
  PicoOptionText _audioI2sOp;
  PicoOptionText _audioHdmiOp;

  PicoOptionText _videoOp;
  PicoSelect _videoOptions;
  PicoOptionText _videoVgaOp;
  PicoOptionText _videoDviOp;
  PicoOptionText _videoLcdOp;

  PicoSelect _settings;
  PicoOptionText _settingsSaveOp;
  PicoOptionText _settingsLoadOp;

  PicoSelect _system;
  PicoOptionText _systemBootSelOp;
#ifdef ZX_MENU_STATS
  PicoOption _systemStatsOp;    // The statistics line on the picture (not saved)
#endif
#ifdef ZX_MENU_WIFI
  PicoOption _systemRemoteOp;   // The control port over WiFi (on and off for this run)
#endif

  PicoSlider _volume;
  PicoOnScreenKeyboard _keyboard;

  std::string _tapeName;
  std::string _snapName;
#if ZX_SPECTRUM_NEXT
  std::string _nexPending;      // A .nex chosen in the menu, loaded by loadPending()
#endif

  PicoWin _devices;
  PicoSelect _tzxSelect;
  std::function<void(uint32_t option)> _tzxOption;
  std::function<void(const char *name)> _snapLoadedListener;
#if ZX_SPECTRUM_NEXT
  // The Next tier: the programs of the Next (.nex) in /zxspectrum/nex
  FatFsFilePath _pathNex;
  PicoQuickKeyAscii _kN;
  PicoOption _nexOp;
  PicoWizExplorer _chooseNex;
  static bool isNex(const char* filename);
#endif
#ifdef ZX_MENU_WIFI
  // "Download (WiFi)": the zxdb-dl service through the ESP32-C6 of the Fruit Jam
  PicoQuickKeyAscii _kW;
  PicoOption _wifiOp;
  FjDownloadWin _download;
#endif
#if ZX_SPECTRUM_NEXT
  FjPadWin _padWin;
  void padKeysType(bool on);   // the type Keys on or off, saved at once
  void savePadKeys();
#endif
   
  void ejectTape();
  
  static bool isZ80(const char* filename);
  
  PicoQuickKeyAscii *getQuickKey(uint i);

public:
  void showMessage(std::function<void(PicoPen *pen)> message);
  void removeMessage();
  
  void showTzxOptions();
#if ZX_SPECTRUM_NEXT
  void tapeTooLong();   // out with it, and say why
#endif
  void clearTzxOptions();
  void addTzxOption(const char *);
  void tzxOption(std::function<void(uint32_t option)> tzxOption) { _tzxOption = tzxOption; }
  void refresh(std::function<void()> refresh);
  void snapName(const char* name);
  void snapLoaded(std::function<void(const char *name)> listener) { _snapLoadedListener = listener; }
  void nextSnap(int d);
  void quickSave(int slot);
  void quickLoad(int slot);
  void setWizLayout(int32_t margin, int32_t cols1, int32_t cols2, int32_t w);
  void initialise();
  void saveSettings();
  void loadSettings();

  // SAVE and LOAD with .tap files in /zxspectrum/tapes/saved (see ZxSpectrumTapeFiles.h)
  virtual bool saveOpen(const char* name);
  virtual bool saveWrite(uint8_t* buffer, uint32_t length);
  virtual void saveClose();
  virtual InputStream* openTape(const char* name);
  virtual void closeTape(InputStream* is);
  virtual bool insertTape(const char* name);
  virtual bool insertBuiltinTape(const ZxSpectrumBuiltinTape* tape);
#if ZX_SPECTRUM_NEXT || defined(ZX_MENU_LOAD_FILE)
  // A snapshot (.z80) loaded, or a tape (.tap, .tzx) put into the tape player, from a full path
  // on the SD card, as when it is chosen in the menu. False if it cannot be opened. Only for the
  // boards that use it (the control port of the Fruit Jam): the Pico 1 image stays as it was.
  bool loadFile(const char* path);
#endif
#if ZX_SPECTRUM_NEXT
  // The .nex chosen in the menu is loaded here, from the main loop of the board, not deep in the
  // keys of the menu (that went past 4K of stack). True if there was one.
  bool loadPending();
  bool nexPending() const { return !_nexPending.empty(); }
#endif
#ifdef ZX_MENU_WIFI
  // From the main loop while the menu shows: follows the jobs of the download window
  void downloadPoll() { _download.poll(); }
#endif
#if ZX_SPECTRUM_NEXT
  // The screens "Pad test" and "Keys" have the pad while they are open: main.cpp gives them its
  // controls (FJ_CTL_...) instead of moving the menu with it
  bool padWinOpen() const { return _padWin.isOpen(); }
  void padWinPoll(uint16_t controls);
#endif
  const char* tapeName() { return _tapeName.c_str(); }
  
  ZxSpectrumMenu(
    SdCardFatFsSpi* sdCard,
    ZxSpectrum *zxSpectrum,
    ZxSpectrumSettings *settings
  );
};
