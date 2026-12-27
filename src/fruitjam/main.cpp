// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// The ZX Spectrum for the Adafruit Fruit Jam (RP2350B): DVI through the HSTX (ZxHstxRenderLoop),
// sound through the TLV320DAC3100 (FruitJamAudio), keyboards and pads on the USB-A ports through
// Pico-PIO-USB, the control port on the USB-C port (FruitJamControl), the SD card on SPI0 and the
// PSRAM (FruitJamPsram). Made from the main.cpp of picovga.

#include <stdio.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/bootrom.h"
#include "PicoCoreVoltage.h"
#include "hardware/clocks.h"
#include "hardware/watchdog.h"
#include "hardware/structs/watchdog.h"
#include "hardware/structs/sio.h"
#include "hardware/dma.h"
#include "hardware/pio.h"
#include "hardware/structs/systick.h"
#include "hardware/structs/scb.h"

#include "PicoCharRendererScanvideo.h"
#include "PicoWinHidKeyboard.h"
#include "PicoDisplay.h"
#include "PicoPen.h"
#include "PicoTextField.h"

#include "ZxSpectrumFatSpiKiosk.h"
#include "ZxSpectrum.h"
#include "ZxSpectrumHidKeyboard.h"
#include "ZxSpectrumHidMouse.h"

#include "tusb.h"
#include "pio_usb.h"
#include "FruitJamClock.h"
#ifdef ZX_NEXT_PROF_Z80
#include "hardware/structs/m33.h"
#endif
#include <pico/printf.h>
#include "SdCardFatFsSpi.h"
#include "QuickSave.h"
#include "ZxSpectrumFileLoop.h"
#include "ZxSpectrumMenu.h"
#include "ZxSpectrumAudio.h"
#include "FatFsDirCache.h"
#include "ZxSpectrumFileSettings.h"
#include "ZxSpectrumDisplay.h"
#include "hid_app.h"
#include "ZxSpectrumAudioDriver.h"
#include "ZxSpectrumVideoDriver.h"
#include "ZxHstxRenderLoop.h"

#include "FruitJamUsb.h"
#include "FruitJamInput.h"
#if FJ_WIFI
#include "FruitJamNet.h"
#endif
#include "FruitJamControl.h"
#include "FruitJamAudio.h"
#include "FruitJamPsram.h"
#if ZX_SPECTRUM_NEXT
#include "FruitJamNext.h"
#include "FruitJamStats.h"
#include "PulseProcRoom.h"
#include "FruitJamNextFiles.h"
#else
#define FJ_PROF_START(v)
#define FJ_PROF_END(i, v)
#endif

#define FJ_LED_PIN 29
#define FJ_BUTTON1_PIN 0     // Also the BOOT button
#define FJ_BUTTON2_PIN 4
#define FJ_BUTTON3_PIN 5
#define FJ_USB_HOST_DP 1     // D- is 2
#define FJ_USB_HOST_VBUS 11
#define FJ_USB_HOST_DMA 11   // A DMA channel for Pico-PIO-USB, high so that it is not taken before

// Restarts by the watchdog one after the other that end in BOOTSEL, so that a broken image can be replaced
#define FJ_BOOT_MAGIC 0x5a580000u
#define FJ_BOOT_LOOPS 3

static SdCardFatFsSpi sdCard0(0);

// ZX Spectrum emulator
static ZxSpectrumFatSpiKiosk zxSpectrumKisok(
  &sdCard0,
  "zxspectrum"
);
static ZxSpectrumFileLoop snapFileLoop;
static QuickSave quickSave;
static ZxSpectrumHidMouse mouse;
static FruitJamJoystick joystick;
static FruitJamKeys keys2;
static ZxSpectrumHidKeyboard keyboard1(
  &snapFileLoop,
  &quickSave,
  &joystick,
  &mouse
);
static ZxSpectrum zxSpectrum(
  &keyboard1,
  &keys2,
  &joystick,
  &mouse
);
#ifndef FJ_SETTINGS_FILE
#define FJ_SETTINGS_FILE ".config"
#endif
static ZxSpectrumFileSettings zxSpectrumSettings(
  &sdCard0,
  "zxspectrum", FJ_SETTINGS_FILE
);
static ZxSpectrumMenu picoRootWin(
  &sdCard0,
  &zxSpectrum,
  &zxSpectrumSettings
);
static PicoDisplay picoDisplay(
  pcw_screen(),
  &picoRootWin
);
static PicoWinHidKeyboard picoWinHidKeyboard(
  &picoDisplay
);

static bool showMenu = true;
static volatile bool toggleMenu = false;
static FruitJamControlContext control;

#if ZX_FRUITJAM_RAM_IN_PSRAM
// For measuring: the RAM of the Spectrum in the PSRAM (cached, 0x11000000). The first call is when
// the ZxSpectrum is made, before main, at the clock of the boot; main sets the timing again for 270 MHz.
// Without PSRAM the emulator does not start (this build is only for the measurements).
uint8_t* __not_in_flash_func(zx_spectrum_ram_bank)(uint32_t bank) {
  static bool ready;
  if (!ready) {
    ready = true;
    if (!fj_psram_init()) panic("no PSRAM");
  }
  return (uint8_t*)FJ_PSRAM_BASE + (bank & (ZX_SPECTRUM_RAM_BANKS - 1)) * ZX_SPECTRUM_RAM_BANK_SIZE;
}
#endif

extern "C" void __not_in_flash_func(process_mouse_report)(hid_mouse_report_t const * report) {
  mouse.xDelta(report->x);
  mouse.yDelta(report->y);
  mouse.wDelta(report->wheel);
  mouse.setButtons(report->buttons);
}

extern "C" void __not_in_flash_func(process_mouse_mount)(uint8_t dev_addr, uint8_t instance) {
  mouse.mount();
}

extern "C" void __not_in_flash_func(process_mouse_unmount)(uint8_t dev_addr, uint8_t instance) {
  mouse.unmount();
}

extern "C" void __not_in_flash_func(process_kbd_mount)(uint8_t dev_addr, uint8_t instance) {
  keyboard1.mount();
}

extern "C" void __not_in_flash_func(process_kbd_unmount)(uint8_t dev_addr, uint8_t instance) {
  keyboard1.unmount();
}

// The real keyboard and the simulated one together (FruitJamInput.h)
static void __not_in_flash_func(fj_kbd)(hid_keyboard_report_t const *report, hid_keyboard_report_t const *prev_report) {
  int r;
  if (showMenu) {
    r = picoWinHidKeyboard.processHidReport(report, prev_report);
  }
  else {
#if ZX_SPECTRUM_NEXT
    fj_stats_key(report, prev_report);
#endif
    r = keyboard1.processHidReport(report, prev_report);
  }
  if (r == 1) {
    toggleMenu = true;
    picoRootWin.repaint();
    picoWinHidKeyboard.cancelRepeat();
  }
}

extern "C" void __not_in_flash_func(process_kbd_report)(hid_keyboard_report_t const *report, hid_keyboard_report_t const *prev_report) {
  fj_input_real_kbd_report(report);
}

// The pad: the menu, and the buttons Start, Select and L
static uint8_t fj_last_extra;

static void __not_in_flash_func(process_joystick)() {
  const uint8_t joy = joystick.joy(0);
  const uint8_t extra = joystick.extra();
  const uint8_t pressed = extra & ~fj_last_extra;
#if ZX_SPECTRUM_NEXT
  // The keys that the pad presses (the type Keys, Select, L) and L and R as page keys in the menu
  fj_last_extra = extra;
  fj_input_pad_update(showMenu);
  // A screen of the menu that has the pad ("Pad test", "Keys"): the pad does not move the menu,
  // and Start does not close it; the screen says when it is to be left
  if (showMenu && picoRootWin.padWinOpen()) {
    // The menu's own pad state follows the pad meanwhile (it acts on nothing here), so a button
    // still held as the screen is left is no press for the menu (A that leaves "Keys" would
    // choose the item again)
    picoWinHidKeyboard.processJoystickMenuEnter((joy & 0x0f) | (joy & (FJ_JOY_FIRE | FJ_JOY_FIRE2) ? FJ_JOY_RIGHT : 0));
    picoRootWin.padWinPoll(fj_input_pad_controls());
    return;
  }
#else
  if (extra != fj_last_extra) {
    fj_last_extra = extra;
    fj_input_pad_keys(extra, showMenu);
  }
#endif
  int r;
  if (showMenu) {
    // A fire button chooses, as right does
    r = picoWinHidKeyboard.processJoystick((joy & 0x0f) | (joy & (FJ_JOY_FIRE | FJ_JOY_FIRE2) ? FJ_JOY_RIGHT : 0));
  }
  else {
    r = picoWinHidKeyboard.processJoystickMenuEnter(joy);
  }
  if (pressed & FJ_PAD_START) r = 1;
  if (r) {
    toggleMenu = true;
    picoRootWin.repaint();
    picoWinHidKeyboard.cancelRepeat();
  }
}

// The three buttons of the board, pressed is low
static uint32_t fj_buttons_last;

static uint32_t fj_buttons() {
  return (!gpio_get(FJ_BUTTON1_PIN) ? 1 : 0) | (!gpio_get(FJ_BUTTON2_PIN) ? 2 : 0) | (!gpio_get(FJ_BUTTON3_PIN) ? 4 : 0);
}

static void fj_buttons_init() {
  const uint pins[3] = { FJ_BUTTON1_PIN, FJ_BUTTON2_PIN, FJ_BUTTON3_PIN };
  for (uint32_t i = 0; i < 3; ++i) {
    gpio_init(pins[i]);
    gpio_set_dir(pins[i], GPIO_IN);
    gpio_pull_up(pins[i]);
  }
  sleep_us(100);
  fj_buttons_last = fj_buttons();
}

// Button 1: the menu, as F1. Button 2: quick save to slot 1. Button 3: quick load from slot 1.
static void fj_buttons_poll() {
  const uint32_t b = fj_buttons();
  const uint32_t pressed = b & ~fj_buttons_last;
  fj_buttons_last = b;
  if (pressed & 1) {
    toggleMenu = true;
    picoRootWin.repaint();
  }
  if (!showMenu) {
    if (pressed & 2) quickSave.save(&zxSpectrum, 0);
    if (pressed & 4) quickSave.load(&zxSpectrum, 0);
  }
}

static volatile uint _frames = 0;

#if ZX_SPECTRUM_NEXT
// The frames of the machine, for the taps of the fire button (FruitJamInput.cpp)
uint32_t __not_in_flash_func(fj_input_machine_frames)() { return zxSpectrum.frames(); }
#endif

void __not_in_flash_func(ZxRenderLoopCallbackLine)(int32_t y) {
}

void __not_in_flash_func(ZxRenderLoopCallbackMenu)(bool state) {
}

void __not_in_flash_func(core1_main)() {
  ZxSpectrumVideoLoop(
    zxSpectrum,
    _frames,
    showMenu,
    toggleMenu,
    picoRootWin
  );
  while (1) __wfi();
  __builtin_unreachable();
}

#define CPU_STEP_LOOP 100

// Where the start got to, in a register of the watchdog that a restart keeps (see README-fruitjam.txt)
#define FJ_STAGE(n) (watchdog_hw->scratch[0] = 0x57a60000u | (n))
static volatile uint32_t fj_loop_count;
#if ZX_SPECTRUM_NEXT
// FruitJamFsGuard.c: a long piece of work in the main loop that goes on (the lists of the menu made
// again) counts as a turn of the loop for the hang note
extern "C" void fj_main_progress(void) { fj_loop_count = fj_loop_count + 1; }
// The longest turn of the main loop since the last reset, and the frame of the Z80 after it (for
// the control port "esx": a long esxDOS call holds the loop that long)
static uint32_t fj_loop_prev_us, fj_loop_max_us, fj_loop_max_frame;
void fj_loop_max(uint32_t* us, uint32_t* frame, bool reset) {
  *us = fj_loop_max_us;
  *frame = fj_loop_max_frame;
  if (reset) fj_loop_prev_us = fj_loop_max_us = fj_loop_max_frame = 0;
}
#endif

void __not_in_flash_func(main_loop)() {
  uint32_t lastInterruptFrame = _frames;
  uint32_t lastFrame = _frames;
  uint32_t frames = 0;
  uint64_t t = 0;
  uint64_t tLast = 0;
  uint32_t loops = 0;
  uint32_t secondFrames = _frames;
  absolute_time_t second = make_timeout_time_ms(1000);
  absolute_time_t bootOk = make_timeout_time_ms(10000);
  bool booted = false;
  uint32_t lastUsbHostTask = 0;
#if ZX_SPECTRUM_NEXT
  uint32_t lastNextFrame = zxSpectrum.frames();
#endif

  while (true) {
    FJ_STAGE(0x101);
    fj_loop_count = fj_loop_count + 1;
    // The USB host task about as often as when the emulator runs, also when it does not
    const uint32_t now = time_us_32();
#if ZX_SPECTRUM_NEXT
    if (fj_loop_prev_us && now - fj_loop_prev_us > fj_loop_max_us) {
      fj_loop_max_us = now - fj_loop_prev_us;
      fj_loop_max_frame = zxSpectrum.frames();
    }
    fj_loop_prev_us = now;
#endif
    FJ_PROF_START(p0);
    if (now - lastUsbHostTask >= 1000) {
      lastUsbHostTask = now;
      tuh_task();
    }
    FJ_PROF_END(FJ_PROF_USB, p0);
    FJ_STAGE(0x102);
    process_joystick();
    FJ_STAGE(0x103);
    fj_buttons_poll();
    FJ_STAGE(0x104);
    FJ_PROF_END(FJ_PROF_INPUT, p0);
    const bool busy = fj_control_poll();
    FJ_PROF_END(FJ_PROF_CONTROL, p0);
#if ZX_SPECTRUM_NEXT
    // (the tape is read while the Z80 runs, long after it was chosen)
    if (pulseProcFull) {
      pulseProcFull = false;
      picoRootWin.tapeTooLong();
      toggleMenu = !showMenu;
    }
    // A .nex chosen in the menu (loaded here, high in the stack), as "load" on the control port
    if (picoRootWin.nexPending()) {
      fj_next_hold(true);
      picoRootWin.loadPending();
      fj_next_hold(false);
    }
#endif
    FJ_STAGE(0x105);
    // A restart asked by picotool (reboot -f): the same as "reboot" on the control port
    if (fj_usb_restart_due()) fj_clock_restart();
    watchdog_update();
    ++loops;

    const uint32_t f = _frames;
    if (f != lastFrame) {
      lastFrame = f;
      fj_input_frame();
    }

#if ZX_SPECTRUM_NEXT
    // The control port can stop the Z80 at the end of a frame (runFrames 0) or let it run a number
    // of frames, for pictures of an exact moment
    const bool run = !showMenu && !busy && control.runFrames != 0;
#else
    const bool run = !showMenu && !busy;
#endif
    fruitJamAudioRunning(run && zxSpectrum.moderate());
#if ZX_SPECTRUM_NEXT
    // Core 1 draws from the lines captured while the Z80 runs, from the machine as it is otherwise
    fj_next_running(run);
    if (!run && !busy) fj_stats_pause();
#endif
    if (run) {
      for (int i = 1; i < CPU_STEP_LOOP; ++i) {
        if (lastInterruptFrame != _frames) {
          lastInterruptFrame = _frames;
          zxSpectrum.vsync();
        }
#ifdef ZX_NEXT_PROF_Z80
        {
          extern volatile uint32_t fj_prof_step_cycles, fj_prof_steps, fj_prof_step_max;
          const uint32_t s0 = m33_hw->dwt_cyccnt;
          t += zxSpectrum.step();
          const uint32_t d = m33_hw->dwt_cyccnt - s0;
          fj_prof_step_cycles += d;
          if (d > fj_prof_step_max) fj_prof_step_max = d;
          fj_prof_steps++;
        }
#else
        t += zxSpectrum.step();
#endif
#if ZX_SPECTRUM_NEXT
        // The pages the Z80 has mapped, and at the end of each frame the pages that move
        // (one call of step() does up to 16 steps of 32 T-states, to the end of a line at most:
        // the core's fused steps; back to the USB and the control port after 1 ms as before)
        if ((i & 7) == 0) {
          FJ_PROF_START(p1);
          fj_next_sample();
          FJ_PROF_END(FJ_PROF_SAMPLE, p1);
          if (time_us_32() - now >= 1000) break;
        }
        const uint32_t nf = zxSpectrum.frames();
        if (nf != lastNextFrame) {
          lastNextFrame = nf;
          FJ_PROF_START(p2);
          fj_next_frame();
          FJ_PROF_END(FJ_PROF_FRAME, p2);
          if (control.runFrames > 0 && --control.runFrames == 0) break;
        }
#endif
      }
    }
    else if (showMenu) {
      FJ_STAGE(0x106);
      picoWinHidKeyboard.processKeyRepeat();
#if ZX_MENU_WIFI
      picoRootWin.downloadPoll();
#endif
      if (frames != _frames) {
        frames = _frames;
        FJ_STAGE(0x107);
        picoDisplay.refresh();
      }
    }
    FJ_STAGE(0x108);

    if (time_reached(second)) {
      second = delayed_by_ms(second, 1000);
      control.tstatesPerSecond = (uint32_t)(t - tLast);
      tLast = t;
      control.tstates = t;
      control.tstatesMs = to_ms_since_boot(get_absolute_time());
      control.framesPerSecond = _frames - secondFrames;
      secondFrames = _frames;
      control.loopsPerSecond = loops;
      loops = 0;
#if ZX_SPECTRUM_NEXT
      fj_next_second();
      if (fj_stats_on) fj_stats_second(control.framesPerSecond, 3500u << (zxSpectrum.speed() & 3), fj_free_ram());
#endif
      gpio_put(FJ_LED_PIN, !gpio_get(FJ_LED_PIN));
    }
    if (!booted && time_reached(bootOk)) {
      // This image runs: no BOOTSEL after the next restarts by the watchdog
      booted = true;
      watchdog_hw->scratch[5] = 0;
      watchdog_hw->scratch[1] = 0;
    }
  }
}

static void fj_boot_loop_check();

// For FruitJamClock.cpp: the card, to read the clock chosen before anything else starts


// Kept over a restart by the watchdog (not in the registers of the watchdog: the boot ROM uses
// its scratch registers 4 to 7 to go to the boot loader)
uint32_t __uninitialized_ram(fj_fault_sp);
uint32_t __uninitialized_ram(fj_low_sp);

// A hard fault leaves the address where it happened, and the core, in the registers of the watchdog
extern "C" void __attribute__((used)) fj_hardfault_c(uint32_t* frame) {
  watchdog_hw->scratch[1] = 0xfa000000u | (sio_hw->cpuid & 1);
  watchdog_hw->scratch[2] = frame[6];
  watchdog_hw->scratch[3] = frame[5];
  fj_fault_sp = (uint32_t)frame;   // the stack at the fault
  while (true) tight_loop_contents();
}

// A check on core 0 that the main loop still runs: if it has not gone round for 3 seconds,
// the place where core 0 is (and the interrupt it is in) goes to the registers of the watchdog,
// for the status command after the restart.
#if ZX_SPECTRUM_NEXT
// At 336 MHz a tick of 60 ms (20,160,000 cycles) does not fit the 24 bits of the SysTick
// (16,777,215 cycles, 49.9 ms): it was cut to 10 ms, so the check fired after 0.5 s (a load of
// a 1.7 MB .nex, about 0.9 s, was noted as a hang). 30 ms ticks, 100 of them: 3 s.
#define FJ_HANG_TICK_MS 30
#define FJ_HANG_TICKS 100
#else
#define FJ_HANG_TICK_MS 60
#define FJ_HANG_TICKS 50
#endif
static uint32_t fj_hang_last, fj_hang_ticks;
uint32_t __uninitialized_ram(fj_hang_info)[16];

extern "C" void __attribute__((used)) fj_systick_c(uint32_t* frame) {
  // The lowest stack of core 0 seen here (every tick), kept over a restart for "status"
  if ((uint32_t)frame < fj_low_sp) fj_low_sp = (uint32_t)frame;
  const uint32_t c = fj_loop_count;
  if (c != fj_hang_last) {
    fj_hang_last = c;
    fj_hang_ticks = 0;
    return;
  }
  if (++fj_hang_ticks == FJ_HANG_TICKS) {
    watchdog_hw->scratch[1] = 0xdd000000u | (frame[7] & 0x1ff);
    watchdog_hw->scratch[2] = frame[6];
    watchdog_hw->scratch[3] = frame[5];
    fj_hang_info[0] = 0x48414e47;
    fj_hang_info[1] = pio0->sm[0].addr;
    fj_hang_info[2] = pio0->flevel;
    fj_hang_info[3] = pio0->fdebug;
    fj_hang_info[4] = pio0->irq;
    fj_hang_info[5] = dma_hw->ch[11].transfer_count;
    fj_hang_info[6] = dma_hw->ch[11].ctrl_trig;
    fj_hang_info[7] = pio0->ctrl;
    fj_hang_info[8] = pio0->sm[0].execctrl;
    fj_hang_info[9] = pio0->sm[0].shiftctrl;
    fj_hang_info[10] = pio0->sm[0].pinctrl;
    fj_hang_info[11] = dma_hw->ch[11].read_addr;
    const uint8_t* b = (const uint8_t*)(dma_hw->ch[11].read_addr - 12);
    for (uint32_t i = 0; i < 16; ++i) ((uint8_t*)&fj_hang_info[12])[i] = b[i];
  }
}

extern "C" void __attribute__((naked)) isr_systick(void) {
  asm volatile(
    "tst lr, #4\n"
    "ite eq\n"
    "mrseq r0, msp\n"
    "mrsne r0, psp\n"
    "b fj_systick_c\n");
}

#if FJ_WIFI
// When the main loop started (ms since the start): "wifi stats", for the check that wifi.cfg does
// not hold up the start
uint32_t fj_main_loop_ms;
#endif

static void fj_hang_check_start() {
  // FJ_HANG_TICK_MS (60 ms: 16,200,000 cycles at 270 MHz), the highest priority
  systick_hw->csr = 0;
  systick_hw->rvr = clock_get_hz(clk_sys) / 1000 * FJ_HANG_TICK_MS - 1;
  systick_hw->cvr = 0;
  scb_hw->shpr[2] = scb_hw->shpr[2] & 0x00ffffffu;
  systick_hw->csr = 7;
}

extern "C" void __attribute__((naked)) isr_hardfault(void) {
  asm volatile(
    "tst lr, #4\n"
    "ite eq\n"
    "mrseq r0, msp\n"
    "mrsne r0, psp\n"
    "b fj_hardfault_c\n");
}

// Before the constructors of the objects above: the check for restarts one after the other, and
// the watchdog, so that a hang anywhere from here on ends in a restart
// What the last start left in the registers of the watchdog, for the status command
uint32_t fj_last_boot[7];

static void __attribute__((constructor(101))) fj_early() {
  fj_last_boot[0] = watchdog_hw->scratch[0];
  fj_last_boot[1] = watchdog_hw->scratch[1];
  fj_last_boot[2] = watchdog_hw->scratch[2];
  fj_last_boot[3] = watchdog_hw->scratch[3];
  fj_last_boot[4] = watchdog_caused_reboot() ? 1 : 0;
  fj_last_boot[5] = fj_fault_sp;
  fj_last_boot[6] = fj_low_sp;
  fj_fault_sp = 0;
  fj_low_sp = 0xffffffffu;
  fj_boot_loop_check();
  watchdog_enable(8000, true);
  FJ_STAGE(1);
}

static void fj_boot_loop_check() {
  // A hard fault or a hang leaves the watchdog to restart; after a few of those one after the
  // other the board goes to BOOTSEL, so that picotool can load another image
  if (watchdog_enable_caused_reboot()) {
    const uint32_t s = watchdog_hw->scratch[5];
    const uint32_t n = (s & 0xffff0000u) == FJ_BOOT_MAGIC ? (s & 0xffff) + 1 : 1;
    if (n >= FJ_BOOT_LOOPS) {
      watchdog_hw->scratch[5] = 0;
      rom_reset_usb_boot_extra(-1, 0, false);
    }
    watchdog_hw->scratch[5] = FJ_BOOT_MAGIC | n;
  }
  else {
    watchdog_hw->scratch[5] = 0;
  }
}

static void fj_usb_host_init() {
  gpio_init(FJ_USB_HOST_VBUS);
  gpio_set_dir(FJ_USB_HOST_VBUS, GPIO_OUT);
  gpio_put(FJ_USB_HOST_VBUS, 1);
  pio_usb_configuration_t cfg = PIO_USB_DEFAULT_CONFIG;
  cfg.pin_dp = FJ_USB_HOST_DP;
  cfg.pinout = PIO_USB_PINOUT_DPDM;
  cfg.tx_ch = FJ_USB_HOST_DMA;
  tuh_configure(BOARD_TUH_RHPORT, TUH_CFGID_RPI_PIO_USB_CONFIGURATION, &cfg);
  tuh_hid_set_default_protocol(HID_PROTOCOL_REPORT);
  tuh_init(BOARD_TUH_RHPORT);
}

// The stack of core 0 is filled with a pattern at the start; "status" finds how deep it went
extern uint32_t __StackBottom, __StackTop, __StackOneBottom, __StackOneTop;

extern "C" uint32_t fj_stack_used(uint32_t core) {
  const uint32_t* p = core ? &__StackOneBottom : &__StackBottom;
  const uint32_t* top = core ? &__StackOneTop : &__StackTop;
  while (p < top && *p == 0x5354434bu) ++p;
  return (uint32_t)((const char*)top - (const char*)p);
}

// (Core 1 has not started yet: its stack is filled too)
static void __attribute__((noinline)) fj_stack_paint() {
  // (up to 256 bytes under the stack now)
  uint32_t sp;
  asm volatile("mov %0, sp" : "=r"(sp));
  for (uint32_t* p = &__StackBottom; (uint32_t)p < sp - 256; ++p) *p = 0x5354434bu;
  for (uint32_t* p = &__StackOneBottom; p < &__StackOneTop; ++p) *p = 0x5354434bu;
}

int main() {
  fj_stack_paint();
  pico_set_core_voltage();
  FJ_STAGE(2);

  // This sets the system clock (270 MHz; 336 MHz in the Next image, FruitJamClock.cpp)
  ZxSpectrumVideoInit();
  FJ_STAGE(3);
  fj_psram_retime();

  fj_usb_device_init();
  FJ_STAGE(4);

  gpio_init(FJ_LED_PIN);
  gpio_set_dir(FJ_LED_PIN, GPIO_OUT);
  gpio_put(FJ_LED_PIN, 1);
  fj_buttons_init();
  FJ_STAGE(5);

  // The PSRAM: found and tested now unless the RAM of the Spectrum is in it already
  if (!fj_psram_info()->found) fj_psram_init();
  if (fj_psram_info()->found) fj_psram_test(2u << 20);
  FJ_STAGE(6);

#if ZX_SPECTRUM_NEXT
  // The pages of the Next from 16 on in the PSRAM, and the line function of the core for the picture
  fj_next_init(&zxSpectrum);
  zxSpectrum.nextFiles(fj_next_files());
  zxSpectrum.reset(ZxSpectrum128k);
  ZxHstxRenderLoopSource(fj_next_line);
  control.runFrames = -1;
#endif

  // The general settings, and the video mode: button 2 held at the start for 720x480, button 3 for
  // 720x576, otherwise as /zxspectrum/fruitjam.cfg has it
  watchdog_update();
  ZxSpectrumSettingValues settings;
  zxSpectrumSettings.load(&settings);
  FJ_STAGE(7);
  watchdog_update();
  uint32_t videoMode = fj_control_saved_video_mode();
  if (fj_buttons_last & 2) videoMode = 1;
  if (fj_buttons_last & 4) videoMode = 0;
  ZxHstxRenderLoopStartMode(videoMode);

  picoRootWin.refresh([&]() { picoDisplay.refresh(); });
  picoRootWin.snapLoaded([&](const char *name) {
      toggleMenu = showMenu;
    }
  );
  // TZX tape option handlers
  zxSpectrum.tzxOptionHandlers(
    [&]() { // Clear options
      picoRootWin.clearTzxOptions();
    },
    [&](const char *s) { // Add option
      picoRootWin.addTzxOption(s);
    },
    [&]() { // Show options
      picoRootWin.showTzxOptions();
      toggleMenu = !showMenu;
    }
  );
  picoRootWin.tzxOption(
    [&](uint32_t option) {
      zxSpectrum.tzxOption(option);
        toggleMenu = showMenu;
    }
  );
  snapFileLoop.set(&picoRootWin);
  quickSave.set(&picoRootWin);

  fj_input_init(&keys2, fj_kbd);
  fj_usb_host_init();
  FJ_STAGE(8);
  watchdog_update();

  // The sound: I2S to the codec, which is set up here (that takes about 150 ms)
  zxSpectrum.setAudioDriver(zxSpectrumAudioInit(zx_spectrum_audio_driver_i2s_index));
  FJ_STAGE(9);

  keyboard1.setZxSpectrum(&zxSpectrum);

  // Initialise the menu renderer
  pcw_init_renderer();

  control.zx = &zxSpectrum;
  control.menu = &picoRootWin;
  control.quickSave = &quickSave;
  control.joystick = &joystick;
  control.toggleMenu = &toggleMenu;
  control.showMenu = &showMenu;
  fj_control_init(&control);

  sleep_ms(10);

  multicore_launch_core1(core1_main);
  FJ_STAGE(10);

  watchdog_update();

  picoRootWin.showMessage([=](PicoPen *pen) {
    pen->printAtF(3, 1, false, "Reading from SD card...");
  });

  picoDisplay.refresh();

  FJ_STAGE(11);
  if (sdCard0.mount()) {
    control.sdMounted = true;

    // Create folders on the SD card if they are missing
    picoRootWin.initialise();

    // The sound outputs as they were chosen
    fj_control_sound_load();
#if FJ_WIFI
    // wifi.cfg: the network is joined later, from the main loop, once the ESP has started
    fj_net_boot();
#endif

    // Load quick save slot 1 if present
    quickSave.load(&zxSpectrum, 0);

    // See if the board is in kiosk mode
    bool isKiosk = zxSpectrumKisok.isKiosk();
    keyboard1.setKiosk(isKiosk);
  }
  watchdog_update();

  showMenu = false;
  picoRootWin.removeMessage();
  FJ_STAGE(12);
  fj_hang_check_start();
#if FJ_WIFI
  fj_main_loop_ms = to_ms_since_boot(get_absolute_time());
#endif
  main_loop();
}
