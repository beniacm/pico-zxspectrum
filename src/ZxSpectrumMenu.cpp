// SPDX-License-Identifier: MIT
// Copyright (c) 2026 fruit-bat
#include <algorithm>
#include "pico/bootrom.h"
#ifdef ZX_MENU_WIFI
#include "FruitJamNet.h"
#include <strings.h>
#endif
#include "ZxSpectrumMenu.h"
#include "ZxSpectrum.h"
#include "PicoPen.h"
#include "FatFsSpiDirReader.h"
#include "FatFsSpiInputStream.h"
#include "BufferedInputStream.h"
#include "hardware/clocks.h"
#include "ff.h"
#include "ZxSpectrumVoltage.h"
#include "ZxSpectrumAudio.h"
#include "ZxSpectrumAudioVol.h"
#include "ZxSpectrumAudioDriver.h"
#include "ZxSpectrumVideoDriver.h"
#include "PicoCoreVoltage.h"
#if ZX_SPECTRUM_NEXT
#include "FruitJamPad.h"
#endif

// #define DEBUG_ZX_MENU

#define ZX_VERSION_MAJOR 0
#define ZX_VERSION_MINOR 36

#ifdef ZX_MENU_SOUND_OUT
// From the board (FruitJamControl.cpp)
const char* zx_menu_sound_out_name();
void zx_menu_sound_out_next();
#endif
#ifdef ZX_MENU_HDMI_AUDIO
// From the board (FruitJamControl.cpp): the sound in the HDMI signal
const char* zx_menu_hdmi_audio_name();
void zx_menu_hdmi_audio_next();
#endif

#ifdef ZX_MENU_STATS
// From the board (FruitJamStats.cpp): the statistics line on the picture
bool zx_menu_stats();
void zx_menu_stats_next();
#endif

#ifdef ZX_MENU_WIFI
// From the board (FruitJamControl.cpp): the control port over WiFi
void zx_menu_remote_text(char* out, uint32_t max);
void zx_menu_net_text(char* out, uint32_t max);
void zx_menu_remote_next();
void zx_menu_remote_save();
#endif

#ifdef ZX_MENU_MACHINE
// From the board (FruitJamControl.cpp): the other firmware images that the boot chooser can start
const char* zx_menu_machine_name(uint32_t slot);
void zx_menu_machine_start(uint32_t slot);
#endif

#ifdef DEBUG_ZX_MENU
#define DBG_PRINTF(...) printf(__VA_ARGS__)
#else
#define DBG_PRINTF(...)
#endif

#ifndef SZ_WIZ_ML
#define SZ_WIZ_ML 3
#endif
#ifndef SZ_WIZ_CW1
#define SZ_WIZ_CW1 16
#endif
#ifndef SZ_WIZ_CW2
#define SZ_WIZ_CW2 40
#endif
#ifndef SZ_FRAME_COLS
#define SZ_FRAME_COLS 80
#endif
#ifndef SZ_FRAME_ROWS
#define SZ_FRAME_ROWS 30
#endif
#ifndef SZ_FRAME_X
#define SZ_FRAME_X 0
#endif
#ifndef SZ_FRAME_Y
#define SZ_FRAME_Y 0
#endif
#ifndef SZ_MENU_SEP
#define SZ_MENU_SEP 1
#endif
#ifndef SZ_FILE_SEP
#define SZ_FILE_SEP 1
#endif
#ifndef SZ_FILE_ROWS
#define SZ_FILE_ROWS 18
#endif

#define SZ_WIZ_COLS (SZ_FRAME_COLS-(2*SZ_WIZ_ML))

static const char *fext(const char *filename) {
  const char *dot = strrchr(filename, '.');
  if(!dot || dot == filename) return "";
  return dot + 1;
}

PicoQuickKeyAscii *ZxSpectrumMenu::getQuickKey(uint i) {
  switch(i) {
    case 0: return &_k1;
    case 1: return &_k2;
    case 2: return &_k3;
    case 3: return &_k4;
    case 4: return &_k5;
    case 5: return &_k6;
    case 6: return &_k7;
    case 7: return &_k8;
    case 8: return &_k9;
    default: return &_k1;
  }
}

void ZxSpectrumMenu::setWizLayout(int32_t margin, int32_t cols1, int32_t cols2, int32_t w) {
   _wizCol1Width = cols1;
   _wizCol2Width = cols2;
   _wizLeftMargin = margin;
   _wizCols = ww() - (2 * margin);
   _wiz.move(_wizLeftMargin, _wiz.wy(), _wizCols, _wiz.wh());
   _main.move(0, 0, _wizCols, _main.wh());
   _tapePlayer.move(0, 0, _wizCols, _tapePlayer.wh());
   _builtinTapes.move(0, 0, _wizCols, _builtinTapes.wh());
   _chooseTape.move(0, 0, _wizCols, _chooseTape.wh());
   _chooseSnap.move(0, 0, _wizCols, _chooseSnap.wh());
#if ZX_SPECTRUM_NEXT
   _chooseNex.move(0, 0, _wizCols, _chooseNex.wh());
#endif
#ifdef ZX_MENU_WIFI
   _download.move(0, 0, _wizCols, _download.wh());
#endif
#if ZX_SPECTRUM_NEXT
   _padWin.move(0, 0, _wizCols, _padWin.wh());
#endif
   _reset.move(0, 0, _wizCols, _reset.wh());
   _joystick.move(0, 0, _wizCols, _joystick.wh());
   _mouse.move(0, 0, _wizCols, _mouse.wh());
   _devices.move(0, 2, _wizCols, _devices.wh());
   _tzxSelect.move(0, 0, _wizCols, _tzxSelect.wh());
   _keyboard.move(0 , 0, w, 10),
   repaint();
}

#if ZX_SPECTRUM_NEXT
// The setting "Button B" of the board's pad (the Fruit Jam: FruitJamInput.cpp); none here
// 0 fire, 1 up, 2 up and the pad's own up left out ("Up, stick up off")
uint8_t __attribute__((weak)) zx_pad_b_get() { return 0; }
void __attribute__((weak)) zx_pad_b_set(uint8_t) {}
// The button that is up then (FruitJamPad.h FJ_PAD_JUMPS)
uint8_t __attribute__((weak)) zx_pad_jump_get() { return FJ_PAD_JUMP_B; }
void __attribute__((weak)) zx_pad_jump_set(uint8_t) {}
// The fire buttons: 0 Hold, 1 Tap
uint8_t __attribute__((weak)) zx_pad_fire_get() { return 0; }
void __attribute__((weak)) zx_pad_fire_set(uint8_t) {}
// The joystick type Keys: on or off, and the table of keys (ZxSpectrumSettings.h padKeyTable)
bool __attribute__((weak)) zx_pad_keys_get(uint8_t* table) { return false; }
void __attribute__((weak)) zx_pad_keys_set(bool on, const uint8_t* table) {}
// The setting in the settings file (padB, padBOnly) and back
static uint8_t zx_pad_b_of(const ZxSpectrumSettingValues& s) {
  if (s.padB != 1) return 0;
  return s.padBOnly[0] == ZX_SPECTRUM_PAD_B_ONLY_1 && s.padBOnly[1] == ZX_SPECTRUM_PAD_B_ONLY_2 ? 2 : 1;
}
static void zx_pad_b_to(ZxSpectrumSettingValues& s, uint8_t mode) {
  s.padB = mode ? 1 : 0;
  s.padBOnly[0] = mode == 2 ? ZX_SPECTRUM_PAD_B_ONLY_1 : 0;
  s.padBOnly[1] = mode == 2 ? ZX_SPECTRUM_PAD_B_ONLY_2 : 0;
}
#endif

ZxSpectrumMenu::ZxSpectrumMenu(
    SdCardFatFsSpi* sdCard,
    ZxSpectrum *zxSpectrum,
    ZxSpectrumSettings *settings
) :
 PicoWin(SZ_FRAME_X, SZ_FRAME_Y, SZ_FRAME_COLS, SZ_FRAME_ROWS),
   _wizCol1Width(SZ_WIZ_CW1),
   _wizCol2Width(SZ_WIZ_CW2),
   _wizLeftMargin(SZ_WIZ_ML),
   _wizCols(SZ_WIZ_COLS),
   _menuRowsPerItem(SZ_MENU_SEP),
   _explorerRowsPerFile(SZ_FILE_SEP),
   _explorerRows(SZ_FILE_ROWS),
   _videoDriverIndex(0),
   _pathZxSpectrum("/zxspectrum"),
   _pathSnaps(&_pathZxSpectrum, "snapshots"),
   _pathTapes(&_pathZxSpectrum, "tapes"),
   _pathQuickSaves(&_pathSnaps, "quicksaves"),
   _pathSavedTapes(&_pathTapes, "saved"),
  _sdCard(sdCard),
  _zxSpectrum(zxSpectrum),
  _zxSpectrumSettings(settings),
  _tis(0),
  _saveStream(0),
  _saveName{0},

  _k1('1'), _k2('2'), _k3('3'), _k4('4'), _k5('5'), _k6('6'), _k7('7'), _k8('8'), _k9('9'), 
  _kV('v'), _kK('k'), _kS('s'), _kQ('q'),

  _wiz(_wizLeftMargin, 6, _wizCols, _explorerRows * _explorerRowsPerFile),
  _wizUtils(&_wiz, _explorerRowsPerFile, &_k1, &_k2),
#ifdef ZX_MENU_WIFI
  _main(0, 0, _wizCols, 14, _menuRowsPerItem),
#else
  _main(0, 0, _wizCols, 13, _menuRowsPerItem),
#endif
  _audioOp("Audio"),
  _tapePlayer(0, 0, _wizCols, 8, _menuRowsPerItem),

  _chooseTapeOp("Tapes"),
  _ejectTapeOp("Eject tape"),
  _builtinTapesOp("Built-in tapes"),
  _builtinTapes(0, 0, _wizCols, 6, _menuRowsPerItem),
  _chooseTape(&_wizUtils, sdCard, &_pathTapes, 0, 0, _wizCols, _explorerRows, _explorerRowsPerFile),
  _chooseSnap(&_wizUtils, sdCard, &_pathSnaps, 0, 0, _wizCols, _explorerRows, _explorerRowsPerFile),
  
  _audioOptions(0, 0, _wizCols, 6, _menuRowsPerItem),

  _reset(0, 0, _wizCols, 6, _menuRowsPerItem),
  _reset48kOp("Reset 48K ZX Spectrum"),
  _reset128kOp("Reset 128K ZX Spectrum"),
  
#if ZX_SPECTRUM_NEXT
  _joystick(0, 0, _wizCols, 8, _menuRowsPerItem),
#else
  _joystick(0, 0, _wizCols, 6, _menuRowsPerItem),
#endif
  _joystickKempstonOp("Kempston"),
  _joystickSinclairLROp("Sinclair L+R"),
  _joystickSinclairRLOp("Sinclair R+L"),

  _mouse(0, 0, _wizCols, 6, _menuRowsPerItem),
  _mouseKempstonMouseOp("Kempston Mouse"),
  _mouseKempstonJoystickOp("Kemptson Joystick"),
  _mouseSinclairJoystickLOp("Sinclair Joystick L"),
  _mouseSinclairJoystickROp("Sinclair Joystick R"),

  _audioOutOptions(0, 0, _wizCols, 6, _menuRowsPerItem),
  _audioNullOp(_zx_spectrum_audio_drivers[0].name),
  _audioPioPwmOp(_zx_spectrum_audio_drivers[1].name),
  _audioPwmOp(_zx_spectrum_audio_drivers[2].name),
  _audioI2sOp(_zx_spectrum_audio_drivers[3].name),
  _audioHdmiOp(_zx_spectrum_audio_drivers[4].name), 

  _videoOp("Video"),
  _videoOptions(0, 0, _wizCols, 6, _menuRowsPerItem),
  _videoVgaOp("VGA"),
  _videoDviOp("DVI"),
  _videoLcdOp("LCD"),

  _settings(0, 0, _wizCols, 6, _menuRowsPerItem),
  _settingsSaveOp("Save"),
  _settingsLoadOp("Load"),

  _system(0, 0, _wizCols, 6, _menuRowsPerItem),
  _systemBootSelOp("Boot select"),

  _volume(0, 0, 16, 16),
  _keyboard(((SZ_FRAME_COLS-44)/2)-2 , 0, 52, 10),

  _devices(0, 2, _wizCols, 3),
 
  _tzxSelect(0, 0, _wizCols, 6, _menuRowsPerItem)
#if ZX_SPECTRUM_NEXT
  , _pathNex(&_pathZxSpectrum, "nex"),
  _kN('n'),
  _chooseNex(&_wizUtils, sdCard, &_pathNex, 0, 0, _wizCols, _explorerRows, _explorerRowsPerFile)
#endif
#ifdef ZX_MENU_WIFI
  , _kW('w'),
  _download(0, 0, _wizCols, _explorerRows * _explorerRowsPerFile)
#endif
#if ZX_SPECTRUM_NEXT
  , _padWin(0, 0, _wizCols, _explorerRows * _explorerRowsPerFile)
#endif
{ 
  _zxSpectrum->tapeFiles(this);

  _tzxSelect.onToggle(
    [=](PicoOption *option, int32_t i) {
      _wiz.pop(true);
      if (_tzxOption) _tzxOption(i);
    }
  );
  
  addChild(&_devices, false);
  _devices.onPaint([=](PicoPen *pen){
    int32_t jl = (_zxSpectrum->joystick()->isConnectedL() ? 1 : 0) + (_zxSpectrum->mouse()->isConnectedL() ? 1 : 0);
    int32_t jr = (_zxSpectrum->joystick()->isConnectedR() ? 1 : 0) + (_zxSpectrum->mouse()->isConnectedR() ? 1 : 0);
    bool k1 = _zxSpectrum->keyboard1() && _zxSpectrum->keyboard1()->isMounted();
    bool k2 = _zxSpectrum->keyboard2() && _zxSpectrum->keyboard2()->isMounted();
    bool m = _zxSpectrum->mouse() && _zxSpectrum->mouse()->isMounted();
    const float vsys = read_voltage_sensor();
    const float vcore = pico_get_core_voltage();
    const float fmhz = (float)clock_get_hz(clk_sys) / 1000000.0;

    pen->printAtF(0, 0, false, 
        "Clk: %3.1fMhz Vcore:%1.2fv Vsys:%1.2fv",
        fmhz,
        vcore,
        vsys
        );

    pen->printAtF(0, 1, false,"USB: Joystick%s %s%s%s, Keyboard%s %s%s%s, Mice: %s",
       (jl + jr ? "s" : ""),
       (jl ? "L" : ""), (!jl && !jr ? "0" : (!!jl & !!jr ? "&" : "")), (jr ? "R" : ""),
       (k1 == k2 ? "s" : ""),
       (k1 ? "1" : ""), (!k1 && !k2 ? "0" : (k1 & k2 ? "&" : "")), (k2 ? "2" : ""),
       (m ? "1" : "0")
       );

#ifdef ZX_MENU_WIFI
    // The address of the board in the network and the control port (from memory: nothing is asked for it)
    char net[80];
    zx_menu_net_text(net, sizeof(net));
    pen->printAtF(0, 2, false, "%-*s", SZ_FRAME_COLS - 2, net);
#else
    // The longest line of the layers of the Next, against the time that it is shown for: each
    // line of the picture is two lines of the VGA display, 64 us in both modes. Only the VGA
    // renderer sets it.
    const uint32_t lc = zxSpectrumLayersLineCycles;
    if (lc) {
      pen->printAtF(0, 2, false, "Longest line of Next layers: %ld us of 64 (%ld cycles)",
        (long)(lc / (clock_get_hz(clk_sys) / 1000000)), (long)lc);
    }
    else {
      pen->printAtF(0, 2, false, "%-*s", SZ_FRAME_COLS - 2, "");
    }
#endif
    _devices.repaint();
  });
  
  addChild(&_wiz, true);
  _wiz.push(&_main, [](PicoPen *pen){ pen->printAt(0, 0, false, "Main menu"); }, true);
  _wiz.onKeydown([=](uint8_t keycode, uint8_t modifiers, uint8_t ascii) {
     // Escape or Left for back
     return (ascii != 27 && ascii != 129) || !_wiz.pop(true);
   });
   
  _main.addOption(_snapOp.addQuickKey(&_k1));
  _main.addOption(_tapePlayerOp.addQuickKey(&_k2));
  _main.addOption(_freqOp.addQuickKey(&_k3));
  _main.addOption(_intSourceOp.addQuickKey(&_k4));
  _main.addOption(_audioOp.addQuickKey(&_k5));
  _main.addOption(_resetOp.addQuickKey(&_k6));
  _main.addOption(_joystickOp.addQuickKey(&_k7));
  _main.addOption(_mouseOp.addQuickKey(&_k8));
  _main.addOption(_settingsOp.addQuickKey(&_k9));
  _main.addOption(_keyboardOp.addQuickKey(&_kK));
  _main.addOption(_systemOp.addQuickKey(&_kS));
  _main.addOption(_quickSaveOp.addQuickKey(&_kQ));
#if ZX_SPECTRUM_NEXT
  _main.addOption(_nexOp.addQuickKey(&_kN));
  _nexOp.onPaint([=](PicoPen *pen){
    pen->clear();
    pen->printAtF(0, 0, false,"%-*s[ %-*s]", _wizCol1Width, "Next program (.nex)", _wizCol2Width, isNex(_snapName.c_str()) ? _snapName.c_str() : "");
  });
  _nexOp.toggle([=]() {
    _wiz.push(
      &_chooseNex,
      [=](PicoPen *pen){ pen->printAtF(0, 0, false, "%s", "Next programs in /zxspectrum/nex (reset: back to the Spectrum)"); },
      true);
  });
  _chooseNex.onToggle = [=](FILINFO *finfo, int32_t i, const char* path) {
    _nexPending = path;
  };
#endif
#ifdef ZX_MENU_WIFI
  _main.addOption(_wifiOp.addQuickKey(&_kW));
  _wifiOp.onPaint([=](PicoPen *pen){
    pen->clear();
    pen->printAtF(0, 0, false,"%-*s[ %-*s]", _wizCol1Width, "Download (WiFi)", _wizCol2Width,
      fj_net_configured() ? "zxdb-dl" : "no network set up");
  });
  _wifiOp.toggle([=]() {
    _download.opened();
    _wiz.push(
      &_download,
      [=](PicoPen *pen){ pen->printAtF(0, 0, false, "%s", "Download (WiFi) from the zxdb-dl service"); },
      true);
  });
  // Loaded from the main loop as a .nex chosen in the menu is (high in the stack)
  _download.onLoad([=](const char* path) { _nexPending = path; });
  // The list of that type is made again (the new file, and the new downloads folder above it)
  _download.onSaved([=](const char* path) {
    std::string folder(path);
    folder.erase(folder.rfind('/'));
    std::string parent(folder);
    parent.erase(parent.rfind('/'));
    PicoExplorer* e = 0;
    if (strstr(folder.c_str(), "/tapes/")) e = &_chooseTape;
    else if (strstr(folder.c_str(), "/snapshots/")) e = &_chooseSnap;
#if ZX_SPECTRUM_NEXT
    else if (strstr(folder.c_str(), "/nex/")) e = &_chooseNex;
#endif
    if (e) {
      e->folderModified(folder.c_str());
      e->folderModified(parent.c_str());
    }
  });
#endif

  _main.enableQuickKeys();
  _snapOp.onPaint([=](PicoPen *pen){
    pen->clear();
    pen->printAtF(0, 0, false,"%-*s[ %-*s]", _wizCol1Width, "Snapshot", _wizCol2Width, _snapName.c_str());
  });
  _snapOp.toggle([=]() {
    _wiz.push(
      &_chooseSnap, 
      [=](PicoPen *pen){ 
        pen->printAtF(0, 0, false, "%s  [%s]", "Snaps", 
          SZ_FRAME_COLS < 50 ? "1=DE 2=RN 3=CP 4=PA 5=RF 6=SA" : "1=DEL 2=REN 3=CPY 4=PST 5=REF 6=SAV");
      },
      true);
  });
  _tapePlayerOp.onPaint([=](PicoPen *pen){
    pen->clear();
    pen->printAtF(0, 0, false,"%-*s[ %-*s]", _wizCol1Width, "Tape player", _wizCol2Width, _tapeName.c_str());
  });
  _tapePlayerOp.toggle([=]() {
    _wiz.push(
      &_tapePlayer, 
      [=](PicoPen *pen){ 
        pen->printAtF(0, 0, false,"Tape player [ %-*s]", _wizCol2Width, _tapeName.c_str());
      }, 
      true);
  });
  _freqOp.toggle([=]() {
    _zxSpectrum->toggleModerate();
    _main.repaint();
  });
  _freqOp.onPaint([=](PicoPen *pen){
    pen->clear();
    const char *m;
    switch(_zxSpectrum->moderate()) {
      case 9: m = "3.5 Mhz" ; break;
      case 8: m = "4.0 Mhz" ; break;
      case 0: m = "Unmoderated" ; break;
      default: m = "Unknown" ; break;
    }
    // A program can set a faster speed with Next register 0x07
    static const char* next[] = {"", ", Next 7 Mhz", ", Next 14 Mhz", ", Next 28 Mhz"};
    char t[40];
    snprintf(t, sizeof(t), "%s%s", m, next[_zxSpectrum->speed() & 3]);
    pen->printAtF(0, 0, false,"%-*s[ %-*s]", _wizCol1Width, "CPU Speed", _wizCol2Width, t);
  });
  _intSourceOp.toggle([=]() {
    _zxSpectrum->toggleIntSource();
    _main.repaint();
  });
  _intSourceOp.onPaint([=](PicoPen *pen){
    pen->clear();
    const char *m;
    switch(_zxSpectrum->intSource()) {
      case SyncToCpu: m = "Count CPU cycles" ; break;
      case SyncToDisplay: m = "Sync to display" ; break;
      default: m = "Unknown" ; break;
    }
    pen->printAtF(0, 0, false,"%-*s[ %-*s]", _wizCol1Width, "CPU Interrupt", _wizCol2Width, m);
  });
  _audioOp.toggle([=]() {
    _wiz.push(
      &_audioOptions, 
      [=](PicoPen *pen){ 
        pen->printAtF(0, 0, false,"Audio options");
      }, 
      true);
  });
  _resetOp.onPaint([=](PicoPen *pen){
    pen->clear();
    const char *m;
    switch(_zxSpectrum->type()) {
      case ZxSpectrum48k: m = "48k ZX Spectrum" ; break;
      case ZxSpectrum128k: m = "128k ZX Spectrum" ; break;
      // A snapshot of a ROM that is not built in has the ROM of the 48K
      case ZxSpectrumRom48k:
      case ZxSpectrumRom128k: m = _zxSpectrum->extraRom() ? _zxSpectrum->extraRom()->name : _zxSpectrum->type() == ZxSpectrumRom128k ? "128k RAM, 48k ROM" : "48k ZX Spectrum" ; break;
      default: m = "" ; break;
    }
    pen->printAtF(0, 0, false,"%-*s[ %-*s]", _wizCol1Width, "Reset", _wizCol2Width, m);
  });
  _resetOp.toggle([=]() {
    _wiz.push(
      &_reset, 
      [](PicoPen *pen){ pen->printAt(0, 0, false, "Reset options"); }, 
      true);
  });

  _settings.addOption(_settingsSaveOp.addQuickKey(&_k1));
  _settings.addOption(_settingsLoadOp.addQuickKey(&_k2));
  _settings.addOption(_videoOp.addQuickKey(&_k3));
  _settings.enableQuickKeys();
  _settingsSaveOp.toggle([=]() {
    saveSettings();
#ifdef ZX_MENU_WIFI
    zx_menu_remote_save();
#endif
    _wiz.pop(true);
  });
  _settingsLoadOp.toggle([=]() {
    loadSettings();
    _wiz.pop(true);
  });
  _settingsOp.onPaint([=](PicoPen *pen){
    pen->clear();
    pen->printAtF(0, 0, false,"%-*s", _wizCol1Width, "Settings");
  });  
  _settingsOp.toggle([=]() {
    _wiz.push(
      &_settings, 
      [](PicoPen *pen){ pen->printAt(0, 0, false, "Settings"); }, 
      true);
  });

  _system.addOption(_systemBootSelOp.addQuickKey(&_k1));
  _system.enableQuickKeys();
#ifdef ZX_MENU_MACHINE
  // One item for each other image in the flash (none, and no RAM, without the boot chooser)
  for (uint32_t i = 0, k = 1; i < 4; ++i) {   // (FJ_BOOT_SLOTS)
    const char* name = zx_menu_machine_name(i);
    if (!name) continue;
    char t[32];
    snprintf(t, sizeof(t), "Change to machine: %s", name);
    PicoOptionText* op = new PicoOptionText(t);
    op->addQuickKey(getQuickKey(k++));
    op->toggle([=]() {
      _wizUtils.confirm(
        [=](PicoPen *pen){ pen->printAtF(0, 0, false, "Restart as %s, now and at each start?", zx_menu_machine_name(i)); },
        [=]() { zx_menu_machine_start(i); }
      );
    });
    _system.addOption(op);
  }
#endif
#ifdef ZX_MENU_STATS
  _system.addOption(_systemStatsOp.addQuickKey(&_kS));
  _systemStatsOp.onPaint([=](PicoPen *pen){
    pen->clear();
    pen->printAtF(0, 0, false, "Statistics line (F7) [ %s ]", zx_menu_stats() ? "On " : "Off");
  });
  _systemStatsOp.toggle([=]() {
    zx_menu_stats_next();
  });
#endif
#ifdef ZX_MENU_WIFI
  _system.addOption(_systemRemoteOp.addQuickKey(&_kW));
  _systemRemoteOp.onPaint([=](PicoPen *pen){
    char t[40];
    zx_menu_remote_text(t, sizeof(t));
    pen->clear();
    pen->printAtF(0, 0, false, "Control over WiFi [ %-24s ]", t);
  });
  _systemRemoteOp.toggle([=]() {
    zx_menu_remote_next();
  });
#endif
  _systemOp.onPaint([=](PicoPen *pen){
    pen->clear();
    pen->printAtF(0, 0, false,"%-*s", _wizCol1Width, "System");
  });  
  _systemOp.toggle([=]() {
    _wiz.push(
      &_system, 
      [](PicoPen *pen){ pen->printAt(0, 0, false, "System"); }, 
      true);
  });

  _quickSaveOp.onPaint([=](PicoPen *pen){
    pen->clear();
    pen->printAtF(0, 0, false,"%-*s", _wizCol1Width, "Quick save");
  });  
  _quickSaveOp.toggle([=]() {
    quickSave(0);
    if (_snapLoadedListener) _snapLoadedListener("QS1");
  });

  _systemBootSelOp.toggle([=]() {
    _wizUtils.confirm(
      [=](PicoPen *pen){
        pen->printAtF(0, 0, false, "Restart Pico into boot loader?");
      },
      [=]() {
        reset_usb_boot(0,0);
      }
    );
  });

  _keyboard.config(
      [this](uint8_t line, uint8_t key) { _zxSpectrum->keyboard1()->virtuallpress(line,key); }
    );
 
  _keyboardOp.onPaint([=](PicoPen *pen){
    pen->clear();
    pen->printAtF(0, 0, false,"(OSK) Keyboard");
  });
  _keyboardOp.toggle([=]() {
    _wiz.push(
      &_keyboard, 
      [](PicoPen *pen){ pen->printAt(0, 0, false, "On Screen Keyboard"); }, 
      true);
  });


  _joystickOp.onPaint([=](PicoPen *pen){
    pen->clear();
    const char *m = "N/A";
    if (_zxSpectrum->joystick()) {
      switch(_zxSpectrum->joystick()->mode()) {
        case ZxSpectrumJoystickModeKempston: m = "Kempston" ; break;
        case ZxSpectrumJoystickModeSinclairLR: m = "Sinclair L+R" ; break;
        case ZxSpectrumJoystickModeSinclairRL: m = "Sinclair R+L" ; break;
        default: m = "N/A" ; break;
      }
    }
#if ZX_SPECTRUM_NEXT
    uint8_t t[11];
    if (zx_pad_keys_get(t)) m = "Keys";
#endif
    pen->printAtF(0, 0, false,"%-*s[ %-*s]", _wizCol1Width, "Joystick", _wizCol2Width, m);
  });
  _joystickOp.toggle([=]() {
    _wiz.push(
      &_joystick, 
      [](PicoPen *pen){ pen->printAt(0, 0, false, "Joystick mode"); }, 
      true);
  });

  _mouseOp.onPaint([=](PicoPen *pen){
    pen->clear();
    const char *m = "N/A";
    if (_zxSpectrum->mouse()) {
      switch(_zxSpectrum->mouse()->mouseMode()) {
        case ZxSpectrumMouseModeKempstonMouse: m = "Kempston Mouse" ; break;
        case ZxSpectrumMouseModeJoystick: {
          switch(_zxSpectrum->mouse()->mode()) {
            case ZxSpectrumJoystickModeKempston: m = "Kempston Joystick" ; break;
            case ZxSpectrumJoystickModeSinclairLR: m = "Sinclair Joystick L" ; break;
            case ZxSpectrumJoystickModeSinclairRL: m = "Sinclair Joystick R" ; break;
            default: m = "N/A" ; break;
          }
          break;     
        }
        default: m = "N/A" ; break;
      }
    }
    pen->printAtF(0, 0, false,"%-*s[ %-*s]", _wizCol1Width, "Mouse", _wizCol2Width, m);
  });
  _mouseOp.toggle([=]() {
    _wiz.push(
      &_mouse, 
      [](PicoPen *pen){ pen->printAt(0, 0, false, "Mouse mode"); }, 
      true);
  });

  _chooseSnap.onToggle = [=](FILINFO *finfo, int32_t i, const char* path) {
#if ZX_SPECTRUM_NEXT
    if (isNex(finfo->fname)) {
      loadFile(path);
      return;
    }
#endif
    snapName(finfo->fname);
    FatFsSpiInputStream *is = new FatFsSpiInputStream(_sdCard, path);
    _zxSpectrum->loadZ80(is);
    delete is;
    if (_snapLoadedListener) _snapLoadedListener(finfo->fname);
  };
  _chooseSnap.onWizSaveFile = [=](FatFsSpiOutputStream *os) {
    return _zxSpectrum->saveZ80(os);
  };

  // Start of audio settings
  uint audioQuickKeyIndex = 0;
  _audioOptions.addOption(_muteOp.addQuickKey(getQuickKey(audioQuickKeyIndex++)));
  #ifndef BZR_PIN  
  _audioOptions.addOption(_volumeOp.addQuickKey(getQuickKey(audioQuickKeyIndex++)));
  #endif
  _audioOptions.addOption(_audioOutOp.addQuickKey(getQuickKey(audioQuickKeyIndex++)));
#ifdef ZX_MENU_SOUND_OUT
  _audioOptions.addOption(_soundOutOp.addQuickKey(getQuickKey(audioQuickKeyIndex++)));
#endif
#ifdef ZX_MENU_HDMI_AUDIO
  _audioOptions.addOption(_hdmiAudioOp.addQuickKey(getQuickKey(audioQuickKeyIndex++)));
#endif
  _audioOptions.enableQuickKeys();
#ifdef ZX_MENU_SOUND_OUT
  // The board gives the name of the choice and goes to the next one (and keeps it)
  _soundOutOp.onPaint([=](PicoPen *pen){
    pen->clear();
    pen->printAtF(0, 0, false,"%-*s[ %-*s]", _wizCol1Width, "Sound out", _wizCol2Width, zx_menu_sound_out_name());
  });
  _soundOutOp.toggle([=]() {
    zx_menu_sound_out_next();
    _audioOptions.repaint();
  });
#endif
#ifdef ZX_MENU_HDMI_AUDIO
  // Turned on, it asks for a key within 10 s, or goes back to off (the board does that)
  _hdmiAudioOp.onPaint([=](PicoPen *pen){
    pen->clear();
    pen->printAtF(0, 0, false,"%-*s[ %-*s]", _wizCol1Width, "HDMI sound", _wizCol2Width, zx_menu_hdmi_audio_name());
  });
  _hdmiAudioOp.toggle([=]() {
    zx_menu_hdmi_audio_next();
    _audioOptions.repaint();
  });
#endif

  _muteOp.toggle([=]() {
    _zxSpectrum->toggleMute();
    _main.repaint();
  });
  _muteOp.onPaint([=](PicoPen *pen){
    pen->clear();
    pen->printAtF(0, 0, false,"%-*s[ %-*s]", _wizCol1Width, "Audio", _wizCol2Width, _zxSpectrum->mute() ? "Off" : "On");
  });
  _volume.config(
    [](uint32_t v) { zxSpectrumAudioSetVolume(v); },
    []() { return zxSpectrumAudioGetVolume(); }
  );
  _volumeOp.onPaint([=](PicoPen *pen){
    pen->clear();
    pen->printAtF(0, 0, false,"%-*s[ %-*s]", _wizCol1Width, "Volume", _wizCol2Width, _volume.getChars());
  });
  _volumeOp.toggle([=]() {
    _wiz.push(
      &_volume, 
      [](PicoPen *pen){ pen->printAt(0, 0, false, "Volume control"); }, 
      true);
  });
  _audioOutOp.onPaint([=](PicoPen *pen){
    pen->clear();
    const char *m = _zxSpectrum->getAudioDriver()->name;
    pen->printAtF(0, 0, false,"%-*s[ %-*s]", _wizCol1Width, "Audio out", _wizCol2Width, m);
  });
  _audioOutOp.toggle([=]() {
    const char *m = _zxSpectrum->getAudioDriver()->name;
    _wiz.push(
      &_audioOutOptions, 
      [=](PicoPen *pen){ 
        pen->printAtF(0, 0, false, "Audio output [%s]", m); 
      }, 
      true);
  });
// End of audio settings


  _reset.addOption(_reset48kOp.addQuickKey(&_k1));
  _reset.addOption(_reset128kOp.addQuickKey(&_k2));
  // The ROMs of ZX_EXTRA_ROMS after the two machines, with the quick keys 3 to 9
  for (uint32_t i = 0; i < ZxSpectrum::extraRoms(); ++i) {
    std::string text("Reset ");
    text.append(ZxSpectrum::extraRom(i)->name);
    PicoOptionText* op = new PicoOptionText(text.c_str());
    if (i + 2 < 9) op->addQuickKey(getQuickKey(i + 2));
    op->toggle([=]() {
      _snapName.clear();
      _zxSpectrum->resetExtraRom(i);
      _wiz.pop(true);
    });
    _reset.addOption(op);
  }
  _reset.enableQuickKeys();

  _reset48kOp.toggle([=]() {
    _snapName.clear();
    _zxSpectrum->reset(ZxSpectrum48k);
    _wiz.pop(true);
  });
  _reset128kOp.toggle([=]() {
    _snapName.clear();
    _zxSpectrum->reset(ZxSpectrum128k);
    _wiz.pop(true);
  });

  _joystick.addOption(_joystickKempstonOp.addQuickKey(&_k1));
  _joystick.addOption(_joystickSinclairLROp.addQuickKey(&_k2));
  _joystick.addOption(_joystickSinclairRLOp.addQuickKey(&_k3));
#if ZX_SPECTRUM_NEXT
  _joystick.addOption(_padBOp.addQuickKey(&_k4));
  _joystick.addOption(_padKeysOp.addQuickKey(&_k5));
  _joystick.addOption(_padTestOp.addQuickKey(&_k6));
  _joystick.addOption(_padJumpOp.addQuickKey(&_k7));
  _joystick.addOption(_padFireOp.addQuickKey(&_k8));
#endif
  _joystick.enableQuickKeys();
#if ZX_SPECTRUM_NEXT
  // "Button B" (or the button chosen with "Button for up"): it is fire (as before) or up, for games that
  // jump with up, or up with the stick's own up left out. Only for the game: in the menu nothing
  // changes. Choosing it goes to the next of the three; saved in the settings file at once.
  _padBOp.onPaint([=](PicoPen *pen){
    pen->clear();
    char k[16];
    snprintf(k, sizeof(k), "Button %s", fj_pad_jump_name(zx_pad_jump_get()));
    const char* const m = fj_pad_jump_mode_name(zx_pad_b_get(), zx_pad_jump_get());
    uint8_t t[11];
    // Not used with the type Keys (each button has its own key there)
    char b[40];
    snprintf(b, sizeof(b), zx_pad_keys_get(t) ? "%s (not with Keys)" : "%s", m);
    pen->printAtF(0, 0, false, "%-*s[ %-*s]", _wizCol1Width, k, _wizCol2Width, b);
  });
  _padBOp.toggle([=]() {
    zx_pad_b_set((uint8_t)((zx_pad_b_get() + 1) % 3));
    ZxSpectrumSettingValues settings;
    _zxSpectrumSettings->load(&settings);
    zx_pad_b_to(settings, zx_pad_b_get());
    _zxSpectrumSettings->save(&settings);
  });
  // "Button for up": which button that is. Choosing it goes to the next one; saved at once. A joystick's
  // buttons have the names by their number.
  _padJumpOp.onPaint([=](PicoPen *pen){
    pen->clear();
    const uint8_t j = fj_pad_jump_valid(zx_pad_jump_get());
    char b[40];
    snprintf(b, sizeof(b), "%s (button %d of a joystick)", fj_pad_jump_name(j), j + 1);
    pen->printAtF(0, 0, false, "%-*s[ %-*s]", _wizCol1Width, "Button for up", _wizCol2Width, b);
  });
  _padJumpOp.toggle([=]() {
    zx_pad_jump_set((uint8_t)((zx_pad_jump_get() + 1) % FJ_PAD_JUMPS));
    ZxSpectrumSettingValues settings;
    _zxSpectrumSettings->load(&settings);
    settings.padJump = zx_pad_jump_get();
    _zxSpectrumSettings->save(&settings);
    _joystick.repaint();   // (the name in "Button B" too)
  });
  // "Fire button": Hold, or Tap: each press is a short one for the game, however long the button is held.
  // Choosing it goes to the other one; saved at once.
  _padFireOp.onPaint([=](PicoPen *pen){
    pen->clear();
    pen->printAtF(0, 0, false, "%-*s[ %-*s]", _wizCol1Width, "Fire button", _wizCol2Width,
      zx_pad_fire_get() ? "Tap (a held button is one press)" : "Hold");
  });
  _padFireOp.toggle([=]() {
    zx_pad_fire_set(zx_pad_fire_get() ? 0 : 1);
    ZxSpectrumSettingValues settings;
    _zxSpectrumSettings->load(&settings);
    settings.padFire = zx_pad_fire_get();
    _zxSpectrumSettings->save(&settings);
  });
  // "Keys": the joystick type Keys (the pad presses Spectrum keys). Choosing it turns it on (saved
  // at once) and opens the screen of the keys; Kempston or Sinclair turn it off again.
  _padKeysOp.onPaint([=](PicoPen *pen){
    pen->clear();
    uint8_t t[11];
    const bool on = zx_pad_keys_get(t);
    pen->printAtF(0, 0, false, "%-*s[ %-*s]", _wizCol1Width, "Keys", _wizCol2Width, on ? "On: define the keys" : "Off (the pad as keys)");
  });
  _padKeysOp.toggle([=]() {
    padKeysType(true);
    _wiz.push(
      &_padWin,
      [](PicoPen *pen){ pen->printAt(0, 0, false, "Keys: the pad as keys"); },
      true);
    _padWin.opened(FjPadWin::KEYS);
  });
  // "Pad test": what the pad sends and what the game gets, live
  _padTestOp.onPaint([=](PicoPen *pen){
    pen->clear();
    pen->printAtF(0, 0, false, "%-*s[ %-*s]", _wizCol1Width, "Pad test", _wizCol2Width, "live view of the pad");
  });
  _padTestOp.toggle([=]() {
    _wiz.push(
      &_padWin,
      [](PicoPen *pen){ pen->printAt(0, 0, false, "Pad test"); },
      true);
    _padWin.opened(FjPadWin::TEST);
  });
  _padWin.onChanged([=]() { savePadKeys(); });
#endif

  _joystickKempstonOp.toggle([=]() {
    if (_zxSpectrum->joystick()) {
      _zxSpectrum->joystick()->mode(ZxSpectrumJoystickModeKempston);
    }
#if ZX_SPECTRUM_NEXT
    padKeysType(false);
#endif
    _wiz.pop(true);
  });
  _joystickSinclairLROp.toggle([=]() {
    if (_zxSpectrum->joystick()) {
      _zxSpectrum->joystick()->mode(ZxSpectrumJoystickModeSinclairLR);
    }
#if ZX_SPECTRUM_NEXT
    padKeysType(false);
#endif
    _wiz.pop(true);
  });
  _joystickSinclairRLOp.toggle([=]() {
    if (_zxSpectrum->joystick()) {
      _zxSpectrum->joystick()->mode(ZxSpectrumJoystickModeSinclairRL);
    }
#if ZX_SPECTRUM_NEXT
    padKeysType(false);
#endif
    _wiz.pop(true);
  });

  _mouse.addOption(_mouseKempstonMouseOp.addQuickKey(&_k1));
  _mouse.addOption(_mouseKempstonJoystickOp.addQuickKey(&_k2));
  _mouse.addOption(_mouseSinclairJoystickLOp.addQuickKey(&_k3));
  _mouse.addOption(_mouseSinclairJoystickROp.addQuickKey(&_k4));
  _mouse.enableQuickKeys();

  _mouseKempstonMouseOp.toggle([=]() {
    if (_zxSpectrum->mouse()) {
      _zxSpectrum->mouse()->mouseMode(ZxSpectrumMouseModeKempstonMouse);
    }
    _wiz.pop(true);
  });
  _mouseKempstonJoystickOp.toggle([=]() {
    if (_zxSpectrum->mouse()) {
      _zxSpectrum->mouse()->mouseMode(ZxSpectrumMouseModeJoystick);
      _zxSpectrum->mouse()->mode(ZxSpectrumJoystickModeKempston);
    }
    _wiz.pop(true);
  });
  _mouseSinclairJoystickLOp.toggle([=]() {
    if (_zxSpectrum->mouse()) {
      _zxSpectrum->mouse()->mouseMode(ZxSpectrumMouseModeJoystick);
      _zxSpectrum->mouse()->mode(ZxSpectrumJoystickModeSinclairLR);
    }
    _wiz.pop(true);
  });
  _mouseSinclairJoystickROp.toggle([=]() {
    if (_zxSpectrum->mouse()) {
      _zxSpectrum->mouse()->mouseMode(ZxSpectrumMouseModeJoystick);
      _zxSpectrum->mouse()->mode(ZxSpectrumJoystickModeSinclairRL);
    }
    _wiz.pop(true);
  });
  uint audioOutQuickKeyIndex = 0;
#ifdef PICO_PIO_PWM_AUDIO  
_audioOutOptions.addOption(_audioPioPwmOp.addQuickKey(getQuickKey(audioOutQuickKeyIndex++)));
  _audioPioPwmOp.toggle([=]() {
    _zxSpectrum->setAudioDriver(&_zx_spectrum_audio_drivers[zx_spectrum_audio_driver_pio_pwm_index]);
    _wiz.pop(true);
  });
#endif
#ifdef PICO_PWM_AUDIO  
_audioOutOptions.addOption(_audioPwmOp.addQuickKey(getQuickKey(audioOutQuickKeyIndex++)));
  _audioPwmOp.toggle([=]() {
    _zxSpectrum->setAudioDriver(&_zx_spectrum_audio_drivers[zx_spectrum_audio_driver_pwm_index]);
    _wiz.pop(true);
  });
#endif
#ifdef PICO_AUDIO_I2S  
_audioOutOptions.addOption(_audioI2sOp.addQuickKey(getQuickKey(audioOutQuickKeyIndex++)));
  _audioI2sOp.toggle([=]() {
    _zxSpectrum->setAudioDriver(&_zx_spectrum_audio_drivers[zx_spectrum_audio_driver_i2s_index]);
    _wiz.pop(true);
  });
#endif
#ifdef PICO_HDMI_AUDIO  
_audioOutOptions.addOption(_audioHdmiOp.addQuickKey(getQuickKey(audioOutQuickKeyIndex++)));
  _audioHdmiOp.toggle([=]() {
    _zxSpectrum->setAudioDriver(&_zx_spectrum_audio_drivers[zx_spectrum_audio_driver_hdmi_index]);
    _wiz.pop(true);
  });
#endif
  _audioOutOptions.enableQuickKeys();

  _videoOp.toggle([=]() {
    const char *k = videoDriverName();
    const char *m = getZxSpectrumVideoDriver((zx_spectrum_video_driver_enum_t)_videoDriverIndex)->name;
    _wiz.push(
      &_videoOptions, 
      [=](PicoPen *pen){ 
        pen->printAtF(0, 0, false, "Video output [%s,%s]", k,m); 
      }, 
      true);
  });
  uint videoQuickKeyIndex = 0;
#if defined(CVBS_12MHZ) || defined(CVBS_13_5MHZ) || defined(VGA_MODE)
  _videoOptions.addOption(_videoVgaOp.addQuickKey(getQuickKey(videoQuickKeyIndex++)));
  _videoVgaOp.toggle([=]() {
    _videoDriverIndex = (uint8_t)zx_spectrum_video_driver_vga_index;
    _wiz.pop(true);
  });
#endif
#if defined(DVI_DEFAULT_SERIAL_CONFIG) || defined(ZX_HSTX_DVI)
  _videoOptions.addOption(_videoDviOp.addQuickKey(getQuickKey(videoQuickKeyIndex++)));
  _videoDviOp.toggle([=]() {
    _videoDriverIndex = (uint8_t)zx_spectrum_video_driver_dvi_index;
    _wiz.pop(true);
  });
#endif
#if defined(PICO_ST7789_LCD)
  _videoOptions.addOption(_videoLcdOp.addQuickKey(getQuickKey(videoQuickKeyIndex++)));
  _videoLcdOp.toggle([=]() {
    _videoDriverIndex = (uint8_t)zx_spectrum_video_driver_lcd_index;
    _wiz.pop(true);
  });
#endif
  _videoOptions.enableQuickKeys();

  _tapePlayer.addOption(_chooseTapeOp.addQuickKey(&_k1));
  _tapePlayer.addOption(_ejectTapeOp.addQuickKey(&_k2));
  _tapePlayer.addOption(_pauseTapeOp.addQuickKey(&_k3));
  _tapePlayer.addOption(_tapeTrapsOp.addQuickKey(&_k4));
  // The tapes in the flash of the firmware, as a list to put one of them into the tape player
  if (zx_spectrum_builtin_tapes()) {
    _tapePlayer.addOption(_builtinTapesOp.addQuickKey(&_k5));
    for (uint32_t i = 0; i < zx_spectrum_builtin_tapes(); ++i) {
      const ZxSpectrumBuiltinTape* t = zx_spectrum_builtin_tape(i);
      PicoOptionText* op = new PicoOptionText(t->name);
      if (i < 9) op->addQuickKey(getQuickKey(i));
      op->toggle([=]() {
        insertBuiltinTape(t);
        _wiz.pop(true);
      });
      _builtinTapes.addOption(op);
    }
    _builtinTapes.enableQuickKeys();
    _builtinTapesOp.toggle([=]() {
      _wiz.push(
        &_builtinTapes,
        [](PicoPen *pen){ pen->printAt(0, 0, false, "Built-in tapes"); },
        true);
    });
  }
  
  _tapePlayer.enableQuickKeys();

  _chooseTapeOp.toggle([=]() {
    _wiz.push(
      &_chooseTape, 
      [](PicoPen *pen){ 
        pen->printAtF(0, 0, false,"%s  [%s]", "Tapes", 
          SZ_FRAME_COLS < 50 ? "1=DE 2=RN 3=CP 4=PA 5=RF" : "1=DEL 2=REN 3=CPY 4=PST 5=REF"
        );
      },
      true);
  });

  _ejectTapeOp.toggle([=]() {
    ejectTape();
    _wiz.repaint();
  });
  
  _pauseTapeOp.onPaint([=](PicoPen *pen){
    pen->clear();
    pen->printAtF(0, 0, false,"%-*s[ %-*s]", _wizCol1Width, "Motor", _wizCol2Width, _zxSpectrum->tapePaused() ? "off" : "on");
  });
  _pauseTapeOp.toggle([=]() {
    _zxSpectrum->togglePauseTape();
  });

  // SAVE and LOAD of the ROM go to .tap files at once, LOAD "name" finds name.tap in tapes/saved
  _tapeTrapsOp.onPaint([=](PicoPen *pen){
    pen->clear();
    pen->printAtF(0, 0, false,"%-*s[ %-*s]", _wizCol1Width, "SAVE to SD", _wizCol2Width, _zxSpectrum->tapeTraps() ? "on" : "off");
  });
  _tapeTrapsOp.toggle([=]() {
    _zxSpectrum->tapeTraps(!_zxSpectrum->tapeTraps());
  });
  
  _chooseTape.onToggle = [=](FILINFO *finfo, int32_t i, const char* path) {
    ejectTape();
    _tapeName = finfo->fname;
    _tis = new FatFsSpiInputStream(_sdCard, path);
    const char *ext = fext(finfo->fname);
    if (0 == strcmp(ext, "tzx") || 0 == strcmp(ext, "TZX")) {
      _zxSpectrum->loadTzx(_tis);
    }
    else {
      _zxSpectrum->loadTap(_tis); 
    }
    _wiz.pop(true);
  };

  onPaint([](PicoPen *pen) {
#ifdef ZX_PLATFORM
     pen->printAtF(0, 0, false, "ZX Spectrum 48K/128K by fruit-bat on %s", ZX_PLATFORM);
#else
     pen->printAt(0, 0, false, "ZX Spectrum 48K/128K by fruit-bat");
#endif
     pen->printAtF(0, 1, false, "Built for %s on %s",
        PICO_MCU,
        __DATE__
      );

     pen->printAt(0, SZ_FRAME_ROWS-1, false, "F1 to exit menu");
     pen->printAt(SZ_FRAME_COLS-14, SZ_FRAME_ROWS-1, false, "ESC to go back");
   }); 
}

void ZxSpectrumMenu::snapName(const char* name) {
  _snapName = name;
}

void ZxSpectrumMenu::ejectTape() {
  _zxSpectrum->ejectTape();
  _tapeName.clear();
  if (_tis) {
    delete _tis;
    _tis = 0;
  }
}

// The tape files for SAVE and LOAD of the ROM. A header starts a new file with its name, the
// blocks after it go to the end of that file.
bool ZxSpectrumMenu::saveOpen(const char* name) {
  if (!_pathSavedTapes.createFolders(_sdCard)) return false;
  uint32_t mode = FA_WRITE | FA_OPEN_APPEND;
  if (name) {
    strncpy(_saveName, name, sizeof(_saveName) - 1);
    mode = FA_WRITE | FA_CREATE_ALWAYS;
  }
  else if (!_saveName[0]) {
    strcpy(_saveName, "unnamed.tap");
  }
  FatFsFilePath fname(&_pathSavedTapes, _saveName);
  std::string path;
  fname.appendTo(path);
  _saveStream = new FatFsSpiInputStream(_sdCard, path.c_str(), mode);
  if (_saveStream->closed()) {
    saveClose();
    return false;
  }
  if (name) {
    // The explorer shows the new file
    std::string folder;
    _pathSavedTapes.appendTo(folder);
    _chooseTape.folderModified(folder.c_str());
    folder.clear();
    _pathTapes.appendTo(folder);
    _chooseTape.folderModified(folder.c_str());
  }
  return true;
}

bool ZxSpectrumMenu::saveWrite(uint8_t* buffer, uint32_t length) {
  return _saveStream && _saveStream->write(buffer, length) == (int32_t)length;
}

void ZxSpectrumMenu::saveClose() {
  if (_saveStream) {
    delete _saveStream;
    _saveStream = 0;
  }
}

InputStream* ZxSpectrumMenu::openTape(const char* name) {
  FatFsFilePath fname(&_pathSavedTapes, name);
  std::string path;
  fname.appendTo(path);
  FatFsSpiInputStream* is = new FatFsSpiInputStream(_sdCard, path.c_str());
  if (is->closed()) {
    delete is;
    return 0;
  }
  return is;
}

void ZxSpectrumMenu::closeTape(InputStream* is) {
  delete is;
}

bool ZxSpectrumMenu::insertTape(const char* name) {
  FatFsFilePath fname(&_pathSavedTapes, name);
  std::string path;
  fname.appendTo(path);
  ejectTape();
  FatFsSpiInputStream* is = new FatFsSpiInputStream(_sdCard, path.c_str());
  if (is->closed()) {
    delete is;
    return false;
  }
  _tapeName = name;
  _tis = is;
  _zxSpectrum->loadTap(_tis);
  return true;
}

// A tape of the flash: in the tape player as if it had been chosen there
bool ZxSpectrumMenu::insertBuiltinTape(const ZxSpectrumBuiltinTape* tape) {
  ejectTape();
  _tapeName = tape->name;
  _tis = new ZxSpectrumMemInputStream(tape->data, tape->length);
  _zxSpectrum->loadTap(_tis);
  return true;
}

#if ZX_SPECTRUM_NEXT
// The board may want the path of a .nex before it is loaded (the files of its esxDOS calls)
void __attribute__((weak)) zx_next_nex_path(const char*) {}
#endif

#if ZX_SPECTRUM_NEXT
// The type Keys on or off: saved at once when it changes (as "Button B"; the other joystick types
// are saved with Settings, Save)
void ZxSpectrumMenu::padKeysType(bool on) {
  uint8_t t[11];
  if (zx_pad_keys_get(t) == on) return;
  zx_pad_keys_set(on, t);
  savePadKeys();
}

// The type Keys and its table into the settings file (the rest as it is in the file)
void ZxSpectrumMenu::savePadKeys() {
  ZxSpectrumSettingValues settings;
  _zxSpectrumSettings->load(&settings);
  settings.padKeys = zx_pad_keys_get(settings.padKeyTable) ? 1 : 0;
  _zxSpectrumSettings->save(&settings);
}

void ZxSpectrumMenu::padWinPoll(uint16_t controls) {
  if (_padWin.poll(controls)) _wiz.pop(true);
}

bool ZxSpectrumMenu::loadPending() {
  if (_nexPending.empty()) return false;
  std::string path;
  path.swap(_nexPending);
#ifdef ZX_MENU_WIFI
  // A tape from the download window: put in the player, then the menu closes as after a snapshot
  const char* e = fext(path.c_str());
  const bool tape = !strcasecmp(e, "tap") || !strcasecmp(e, "tzx");
  if (loadFile(path.c_str()) && tape && _snapLoadedListener) {
    const char* n = strrchr(path.c_str(), '/');
    _snapLoadedListener(n ? n + 1 : path.c_str());
  }
#else
  loadFile(path.c_str());
#endif
  return true;
}
#endif

#if ZX_SPECTRUM_NEXT || defined(ZX_MENU_LOAD_FILE)
bool ZxSpectrumMenu::loadFile(const char* path) {
  const char* name = strrchr(path, '/');
  name = name ? name + 1 : path;
  const char *ext = fext(name);
#if ZX_SPECTRUM_NEXT
  if (isNex(name)) {
    FatFsSpiInputStream is(_sdCard, path);
    if (is.closed()) return false;
    zx_next_nex_path(path);
    // The 128K starts empty, as in the PC harness (the loader clears only the pages above it).
    // With ZX_NEXT_RAM_PAGES (the Fruit Jam) the 128K are pages 0 to 15 of the page table: without
    // this a game started with what the game before had left there.
#if ZX_NEXT_RAM_PAGES
    for (uint32_t p = 0; p < 16; ++p) {
      uint8_t* m = _zxSpectrum->mmu()->page(p);
      if (m) memset(m, 0, 0x2000);
    }
#else
    for (uint32_t b = 0; b < 8; ++b) memset(_zxSpectrum->memPtr(b), 0, 0x4000);
#endif
    if (!_zxSpectrum->loadNex(&is)) return false;
    snapName(name);
    if (_snapLoadedListener) _snapLoadedListener(name);
    return true;
  }
#endif
  if (isZ80(name)) {
    FatFsSpiInputStream is(_sdCard, path);
    if (is.closed()) return false;
    snapName(name);
    _zxSpectrum->loadZ80(&is);
    if (_snapLoadedListener) _snapLoadedListener(name);
    return true;
  }
  const bool tzx = 0 == strcmp(ext, "tzx") || 0 == strcmp(ext, "TZX");
  const bool tap = 0 == strcmp(ext, "tap") || 0 == strcmp(ext, "TAP");
  if (!tzx && !tap) return false;
  FatFsSpiInputStream* is = new FatFsSpiInputStream(_sdCard, path);
  if (is->closed()) {
    delete is;
    return false;
  }
  ejectTape();
  _tapeName = name;
  _tis = is;
  if (tzx) _zxSpectrum->loadTzx(_tis);
  else _zxSpectrum->loadTap(_tis);
  return true;
}
#endif

void ZxSpectrumMenu::showMessage(std::function<void(PicoPen *pen)> message) {
  _wizUtils.showMessage(message);
}

void ZxSpectrumMenu::refresh(std::function<void()> refresh) {
  _chooseSnap.onRefreshDisplay = refresh;
#if ZX_SPECTRUM_NEXT
  _chooseNex.onRefreshDisplay = refresh;
#endif
  _chooseTape.onRefreshDisplay = refresh;
}

void ZxSpectrumMenu::removeMessage() {
  _wizUtils.removeMessage();
}

void ZxSpectrumMenu::showTzxOptions() {
  _wiz.push(
    &_tzxSelect, 
    [](PicoPen *pen){ pen->printAt(0, 0, false, "Choose TZX tape option"); },
    true);
}

#if ZX_SPECTRUM_NEXT
void ZxSpectrumMenu::tapeTooLong() {
  ejectTape();
  _tzxSelect.deleteOptions();
  addTzxOption("OK");
  _wiz.push(
    &_tzxSelect,
    [](PicoPen *pen){ pen->printAt(0, 0, false, "Tape too long: not enough memory for it"); },
    true);
}
#endif

void ZxSpectrumMenu::clearTzxOptions() {
  _tzxSelect.deleteOptions();
}

void ZxSpectrumMenu::addTzxOption(const char *s) {
  _tzxSelect.addOption(new PicoOptionText(s));
}

#if ZX_SPECTRUM_NEXT
bool ZxSpectrumMenu::isNex(const char* filename) {
    const char *ext = fext(filename);
    return (0 == strcmp(ext, "nex") || 0 == strcmp(ext, "NEX"));
}
#endif

bool ZxSpectrumMenu::isZ80(const char* filename) {
    const char *ext = fext(filename);
    return (0 == strcmp(ext, "z80") || 0 == strcmp(ext, "Z80"));
}

void ZxSpectrumMenu::nextSnap(int d) {
  _chooseSnap.next([](FILINFO* finfo) {
    return !(finfo->fattrib & AM_DIR) && isZ80(finfo->fname);
  }, d);
}

void ZxSpectrumMenu::quickSave(int slot) {

  // Make sure we have a folder for the quick-save
  if (!_pathQuickSaves.createFolders(_sdCard)) return;
  
  {
    char name[32];
    snprintf(name, 32, "Slot %d.z80", slot + 1);

    DBG_PRINTF("ZxSpectrumMenu: Quick save file to save name '%s'\n", name);
    
    FatFsFilePath pname(&_pathQuickSaves, name);
    std::string fullpath;
    pname.appendTo(fullpath);
    
    DBG_PRINTF("ZxSpectrumMenu: Quick save file to save path '%s'\n", fullpath.c_str());
    
    FatFsSpiOutputStream os(_sdCard, fullpath.c_str());
    
    _zxSpectrum->saveZ80(&os);
  }
  
  {
    std::string fullpath;
    _pathQuickSaves.appendTo(fullpath);
    _chooseSnap.folderModified(fullpath.c_str());
  }
}

void ZxSpectrumMenu::quickLoad(int slot) {
  char name[32];
  snprintf(name, 32, "Slot %d.z80", slot + 1);

  DBG_PRINTF("ZxSpectrumMenu: Quick save file to load name '%s'\n", name);
  
  FatFsFilePath pname(&_pathQuickSaves, name);
  std::string fullpath;
  pname.appendTo(fullpath);
  
  DBG_PRINTF("ZxSpectrumMenu: Quick save file to load path '%s'\n", fullpath.c_str());  
  
  FatFsSpiInputStream is(_sdCard, fullpath.c_str());
  
  if (is.closed()) {
    DBG_PRINTF("ZxSpectrumMenu: No quick save in slot '%d' to load\n", slot);  
    return;
  }
  
  _zxSpectrum->loadZ80(&is);
  
  snapName(name);
}

void ZxSpectrumMenu::initialise() {
 
  loadSettings();

  _pathQuickSaves.createFolders(_sdCard);
  _pathTapes.createFolders(_sdCard);

  _chooseTape.load();
  _chooseSnap.load();
#if ZX_SPECTRUM_NEXT
  _pathNex.createFolders(_sdCard);
  _chooseNex.load();
#endif
}

void ZxSpectrumMenu::saveSettings() {
  ZxSpectrumSettingValues settings;
  _zxSpectrumSettings->load(&settings);
  settings.volume = zxSpectrumAudioGetVolume();
  settings.joystickMode = _zxSpectrum->joystick()->mode();
  settings.mouseMode = _zxSpectrum->mouse()->mouseMode();
  settings.mouseJoystickMode = _zxSpectrum->mouse()->mode();
  settings.videoDriverDefault = _videoDriverIndex;
  settings.tapeTraps = _zxSpectrum->tapeTraps() ? 1 : 0;
#if ZX_SPECTRUM_NEXT
  zx_pad_b_to(settings, zx_pad_b_get());
  settings.padJump = zx_pad_jump_get();
  settings.padFire = zx_pad_fire_get();
  settings.padKeys = zx_pad_keys_get(settings.padKeyTable) ? 1 : 0;
#endif
  settings.audioDriverDefault[_videoDriverIndex] = 
    zx_spectrum_audio_driver_index(_zxSpectrum->getAudioDriver());

  _zxSpectrumSettings->save(&settings);
  DBG_PRINTF("ZxSpectrumMenu: Saved volume setting '%ld'\n", settings.volume);
  DBG_PRINTF("ZxSpectrumMenu: Saved joystick setting '%d'\n", settings.joystickMode);  
  DBG_PRINTF("ZxSpectrumMenu: Saved mouse setting '%d'\n", settings.mouseMode);  
  DBG_PRINTF("ZxSpectrumMenu: Saved video driver index '%d'\n", settings.videoDriverDefault);  
}

void ZxSpectrumMenu::loadSettings() {
  ZxSpectrumSettingValues settings;
  _zxSpectrumSettings->load(&settings);
  DBG_PRINTF("ZxSpectrumMenu: Loaded volume setting '%ld'\n", settings.volume);
  DBG_PRINTF("ZxSpectrumMenu: Loaded joystick setting '%d'\n", settings.joystickMode);
  DBG_PRINTF("ZxSpectrumMenu: Loaded mouse setting '%d'\n", settings.mouseMode);
  DBG_PRINTF("ZxSpectrumMenu: Loaded video driver index '%d'\n", settings.videoDriverDefault);
  zxSpectrumAudioSetVolume(settings.volume);
  _zxSpectrum->joystick()->mode(settings.joystickMode);
  _zxSpectrum->mouse()->mouseMode(settings.mouseMode);
  _zxSpectrum->mouse()->mode(settings.mouseJoystickMode);
  _videoDriverIndex = settings.videoDriverDefault;
  _zxSpectrum->tapeTraps(settings.tapeTraps != 0);
#if ZX_SPECTRUM_NEXT
  zx_pad_b_set(zx_pad_b_of(settings));
  zx_pad_jump_set(settings.padJump);
  zx_pad_fire_set(settings.padFire);
  zx_pad_keys_set(settings.padKeys == 1, settings.padKeyTable);
#endif
  _zxSpectrum->setAudioDriver(&_zx_spectrum_audio_drivers[settings.audioDriverDefault[_videoDriverIndex]]);
}
