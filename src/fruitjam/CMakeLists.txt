# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
########################################################################
# Adafruit Fruit Jam (RP2350B): DVI through the HSTX, I2S to a TLV320DAC3100,
# USB host on the USB-A ports through Pico-PIO-USB, the control port on USB-C
# cmake -DPICO_PLATFORM=rp2350-arm-s -DPICO_BOARD=adafruit_fruit_jam -DPICO_PIO_USB_PATH=<Pico-PIO-USB> ..
########################################################################

if (NOT TARGET tinyusb_pico_pio_usb)
  # Only a warning when the board is the Fruit Jam; the other RP2350 builds do not need it
  if (PICO_BOARD STREQUAL "adafruit_fruit_jam")
    message(WARNING "The Fruit Jam image needs Pico-PIO-USB: set PICO_PIO_USB_PATH")
  else()
    message(STATUS "No Fruit Jam image (no Pico-PIO-USB)")
  endif()
  return()
endif()

set(ZxSpectrumFruitJam_defines
  PICO_CORE1_STACK_SIZE=0x800
  # Tell FATFS we want to find files
  FF_USE_FIND=1
  # The SD card on SPI0
  SDCARD_SPI_BUS=spi0
  SDCARD_PIN_SPI0_CS=39
  SDCARD_PIN_SPI0_SCK=34
  SDCARD_PIN_SPI0_MOSI=35
  SDCARD_PIN_SPI0_MISO=36
  # The menu: 80 x 30 characters, white on black in the 9 bits of the Next
  # The menu has "Sound out" (speaker, headphones, both, off), see FruitJamControl.cpp
  ZX_MENU_SOUND_OUT=1
  # The control port loads files by their path (ZxSpectrumMenu::loadFile)
  ZX_MENU_LOAD_FILE=1
  PCS_COLS=80
  PCS_ROWS=30
  PICO_MENU_BACKGROUND_COLOR=0x000
  PICO_MENU_FOREGROUND_COLOR=0x1ff
  # The lines of the Spectrum are made by the code of the VGA renderer, as RRRGGGBBB
  VGA_ENC_RGB_333=1
  DISPLAY_WIDTH_PIXELS=640
  DISPLAY_HEIGHT_PIXELS=480
  ZX_HSTX_DVI=1
  # The sound is I2S (FruitJamAudio.cpp)
  PICO_AUDIO_I2S=1
  ZX_PLATFORM="Adafruit Fruit Jam"
  PICO_SCANVIDEO_MAX_SCANLINE_BUFFER_WORDS=1024
  # The 128K of the Spectrum come from zx_spectrum_ram_bank (ZxSpectrumRam.h)
  ZX_SPECTRUM_RAM_FROM_PLATFORM=1
)

set(zxspectrum_fruitjam_common_src ${zxspectrum_common_src})
list(REMOVE_ITEM zxspectrum_fruitjam_common_src ${CMAKE_CURRENT_LIST_DIR}/../ZxSpectrumAudioI2s.cpp)
list(FILTER zxspectrum_fruitjam_common_src EXCLUDE REGEX "ZxSpectrumAudioI2s\\.cpp$")

option(FJ_BOOT_MENU "Images for the partitions of the boot chooser" OFF)
foreach(target
  ZxSpectrumFruitJam_720x576x50Hz
  ZxSpectrumFruitJam_720x576x50Hz_psram
  ZxSpectrumFruitJam_720x576x50Hz_next
)
  add_executable(${target}
    ${zxspectrum_fruitjam_common_src}
    ${CMAKE_CURRENT_LIST_DIR}/../ZxSpectrumPrepareScanvideoScanline.cpp
    ${CMAKE_CURRENT_LIST_DIR}/../ZxHstxRenderLoop.cpp
    FruitJamHstx.c
    FruitJamAudio.cpp
    FruitJamPsram.c
    FruitJamInput.cpp
    FruitJamControl.cpp
    FruitJamClock.cpp
    usb/FruitJamUsb.c
    main.cpp
  )

  zxspectrum_generate_pio_headers(${target})

  # Our tusb_config.h comes before the one of pico-hid-host
  target_include_directories(${target} BEFORE PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/usb
    ${CMAKE_CURRENT_LIST_DIR}
  )
  # Only the header of pico_scanvideo_dpi, for the structure of a line of tokens
  target_include_directories(${target} PRIVATE ${PICO_EXTRAS_PATH}/src/rp2_common/pico_scanvideo_dpi/include)

  target_link_libraries(${target}
    ${zxspectrum_common_libs}
    pico_emu_utils
    pico_scanvideo_menu
    pico_scanvideo
    tinyusb_device
    tinyusb_host
    tinyusb_board
    tinyusb_pico_pio_usb
    pico_unique_id
    pico_usb_reset_interface_headers
    hardware_pio
    hardware_dma
    hardware_i2c
    hardware_irq
    hardware_adc
    hardware_xip_cache
  )

  target_compile_definitions(${target} PRIVATE ${ZxSpectrumFruitJam_defines})
  # The input of the board reads every HID report first (pico-hid-host, src/hid_app.c)
  target_compile_definitions(${target} PRIVATE HID_APP_REPORT_HOOK=1)
  # Of several X or Y in one item of a HID descriptor the first one counts (pico-hid-host, src/hid_host_joy.c)
  target_compile_definitions(${target} PRIVATE HID_JOY_FIRST_XY=1)

  # FJ_BOOT_MENU (default OFF): the image for a flash partition of the boot chooser (chooser/), with
  # "machine" on the control port and the other machines in the menu (System). OFF: the image as before.
  if (FJ_BOOT_MENU)
    target_compile_definitions(${target} PRIVATE ZX_MENU_MACHINE=1)
  endif()

  pico_enable_stdio_usb(${target} 0)
  pico_enable_stdio_uart(${target} 0)

  pico_add_extra_outputs(${target})
endforeach()

# The interrupt of the Z80 comes with each frame of the display, 50 Hz at 720x576
# These keep 270 MHz (their speed comes from the sound, whose rate is exact only at 270 and 288)
target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz PRIVATE ZX_SPECTRUM_INT_SRC=SyncToDisplay VREG_VSEL=VREG_VOLTAGE_1_20)
target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz_psram PRIVATE ZX_SPECTRUM_INT_SRC=SyncToDisplay ZX_FRUITJAM_RAM_IN_PSRAM=1 VREG_VSEL=VREG_VOLTAGE_1_20)

if (FJ_BOOT_MENU)
  # The plain image can go into another partition than the Next image, to try the chooser with two: so it
  # has its own settings file (their sizes differ)
  target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz PRIVATE FJ_SETTINGS_FILE=".config-standin")
  add_subdirectory(chooser)
endif()

# The Next tier (ZX_SPECTRUM_NEXT=1, see README-core.txt and README-next-jam.txt): the hardware of the
# ZX Spectrum Next, .nex files, the pages of the Next in the PSRAM with a cache of pages in the RAM
# (FruitJamNext.cpp). The interrupt of the Z80 comes from the T-states of the frame (as on the PC
# harness), the speed from the sound.
target_sources(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/../ZxSpectrumNext.cpp
  ${CMAKE_CURRENT_LIST_DIR}/../ZxSpectrumNex.cpp
  ${CMAKE_CURRENT_LIST_DIR}/../ZxNextLine.cpp
  # (speed9) the rare parts of the lines, from the flash: not in fj_core_in_ram
  ${CMAKE_CURRENT_LIST_DIR}/../ZxNextLineRare.cpp
  ${CMAKE_CURRENT_LIST_DIR}/../ZxNextSprites.cpp
  ${CMAKE_CURRENT_LIST_DIR}/../ZxNextTilemap.cpp
  ${CMAKE_CURRENT_LIST_DIR}/../ZxNextDma.cpp
  FruitJamNext.cpp
  FruitJamNextFiles.cpp
)
# The Z80 of the Next image: ZxNextZ80.c, a marked copy of the library's Z80.c (LGPL-3.0-or-later,
# see the file and README-next-jam.txt) with memory through the page tables and the hot opcodes in
# the run loop. It defines every symbol of the library's Z80.c, so that object of libZ80.a is not
# linked into this image. The plain images and the Pico 1 images use the library as it is.
target_sources(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../ZxNextZ80.c)
# FJ_NEXT_Z80_ASM ON (the default since it passed on the board): the run loop in assembly (ZxNextZ80Asm.S, made
# by tools/z80asm_gen.py, LGPL-3.0-or-later as ZxNextZ80.c; its hot handlers and tables go to the
# RAM by their .time_critical sections, the others stay in flash). It needs ZX_NEXT_Z80_DIRECT,
# turns ZX_NEXT_Z80_FAST off, and the whole target needs ZX_NEXT_Z80_ASM. OFF (-DFJ_NEXT_Z80_ASM=OFF): the C run loop.
option(FJ_NEXT_Z80_ASM "The Z80 run loop of the Next image in assembly" ON)
if (FJ_NEXT_Z80_ASM)
  target_sources(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../ZxNextZ80Asm.S)
  target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE ZX_NEXT_Z80_ASM=1)
  set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/../ZxNextZ80.c PROPERTIES COMPILE_DEFINITIONS
    "Z80_WITH_Q=1;Z80_WITH_ZILOG_NMOS_LD_A_IR_BUG=1;ZX_NEXT_Z80_DIRECT=1")
else()
  set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/../ZxNextZ80.c PROPERTIES COMPILE_DEFINITIONS
    "Z80_WITH_Q=1;Z80_WITH_ZILOG_NMOS_LD_A_IR_BUG=1;ZX_NEXT_Z80_DIRECT=1;ZX_NEXT_Z80_FAST=1")
endif()
# The card: writes only inside /zxspectrum, and the .dcache of the menu's lists made again when the
# folder changed (FruitJamFsGuard.c, by wrapping the FatFs calls that write)
target_sources(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE FruitJamFsGuard.c)
# The menu's screens "Pad test" and "Keys" (the joystick type Keys) in one window (next9, MIT)
target_sources(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE FruitJamPadWin.cpp)
# The statistics line below the picture (next17, MIT): F7, the menu (System) or "stats" on the control port
target_sources(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE FruitJamStats.cpp ${CMAKE_CURRENT_LIST_DIR}/../ZxStatsLine.cpp)
target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE ZX_HSTX_OVERLAY=1 ZX_MENU_STATS=1)
# The sound in the HDMI signal (FruitJamHdmiAudio.c, MIT, from the core job; switched on and off in
# the menu, off by default): data islands in the blanking of each line (FruitJamHstx.c), and the
# I2S at exactly 48,000 samples a second (audio_i2s128.pio)
target_sources(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE FruitJamHdmiAudio.c)
pico_generate_pio_header(ZxSpectrumFruitJam_720x576x50Hz_next ${CMAKE_CURRENT_LIST_DIR}/audio_i2s128.pio)
target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE FJ_HDMI_AUDIO=1 ZX_MENU_HDMI_AUDIO=1)
# FJ_WIFI (default ON): WiFi through the ESP32-C6 of the board (FruitJamWifi.c, the NINA SPI
# commands, MIT, after pimoroni-pico's esp32spi), the jobs and the zxdb-dl downloader
# (FruitJamNet.c, FruitJamHttp.c, MIT), "wifi" and "dl" on the control port and "Download (WiFi)"
# in the menu; the control port over WiFi, off by default (FruitJamRemote.c, MIT).
# Only in the Next image. OFF: the Next image without them.
option(FJ_WIFI "WiFi and the downloader in the Next image" ON)
if (FJ_WIFI)
  target_sources(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE FruitJamWifi.c FruitJamNet.c FruitJamHttp.c FruitJamDownloadWin.cpp FruitJamRemote.c FruitJamWeb.c)
  target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE FJ_WIFI=1 ZX_MENU_WIFI=1)
  target_link_libraries(ZxSpectrumFruitJam_720x576x50Hz_next hardware_spi)
endif()
target_link_options(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE
  -Wl,--wrap=f_open -Wl,--wrap=f_unlink -Wl,--wrap=f_rename -Wl,--wrap=f_mkdir)

# FJ_NEXT_LINE_ASM (speed8): the busiest loops of the line function in assembly (ZxNextLineAsm.S,
# MIT, its functions in .time_critical sections, so in the RAM). OFF: the C of ZxNextLine.cpp.
option(FJ_NEXT_LINE_ASM "The busiest loops of the Next lines in assembly" OFF)
if (FJ_NEXT_LINE_ASM)
  target_sources(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../ZxNextLineAsm.S)
  target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE ZX_NEXT_LINE_ASM=1)
endif()
target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE
  ZX_SPECTRUM_NEXT=1
  # The volume at the start (192, see ZxSpectrumSettings::defaults; the other images 256)
  INITIAL_VOL=0xC0
  # The stack of core 0: all of scratch Y (4K; the spare HDMI line is in the main RAM). Loading a
  # .nex from the menu goes about 4K deep; with 2K it ran into the stack of core 1 (a hard fault)
  PICO_STACK_SIZE=0x1000
  # The stack limit of the cores (MSPLIM): a stack that runs over is a hard fault (a restart at
  # the safe clock), not a stack of the other core written over
  PICO_USE_STACK_GUARDS=1
  ZX_SPECTRUM_INT_SRC=SyncToCpu
  # All pages (the 128K too) come from the page cache of FruitJamNext.cpp
  ZX_NEXT_RAM_PAGES=1
  # The line function gives the lines as they are sent: RGB565, 360 or 720 pixels with the border
  ZX_NEXT_OUT_RGB565=1
  ZX_NEXT_OUT_PAD=20
  # Counts of the zxnDMA (bytes, time, bytes in the PSRAM), see fj_next_dma in FruitJamNext.cpp
  ZX_NEXT_DMA_HOOK=fj_next_dma
  # The system clock: one clock, 336 MHz at 1.30 V (FruitJamClock.h); the start sets 1.30 V too, and
  # the menu shows it
  ZX_HSTX_CLOCK_INIT=fj_clock_init
  VREG_VSEL=VREG_VOLTAGE_1_30
)
# Only for a measurement (cmake -DFJ_PROF_Z80=1): the cycles of z80_run and of the rest of the
# steps ("z80prof" on the control port)
if (FJ_PROF_Z80)
  target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE ZX_NEXT_PROF_Z80=1)
endif()
# cmake -DFJ_STRETCH_FLASH=1: the core's nextStretch (speed7) in flash in place of RAM (about
# 540 bytes more free RAM)
if (FJ_STRETCH_FLASH)
  target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE FJ_STRETCH_FLASH=1)
endif()
# Only for tests (cmake -DFJ_TEST_AHEAD=n): the lines core 0 may run ahead of the display
if (FJ_TEST_AHEAD)
  target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE FJ_RING_AHEAD=${FJ_TEST_AHEAD})
endif()
# FJ_LINE_COPY=0: core 1 reads the ULA's bytes of a line when it draws it, as up to next11 (FruitJamNext.cpp)
if (DEFINED FJ_LINE_COPY)
  target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE FJ_LINE_COPY=${FJ_LINE_COPY})
endif()
# Only for a test (cmake -DFJ_PORT_LOG=1): the log of the port reads ("portlog")
if (FJ_PORT_LOG)
  target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE ZX_PORT_LOG=1)
endif()
# Only for a measurement (cmake -DFJ_STAY_FRAMES=n): the frames a page that came in keeps its place
# FJ_CAP_CONTROLLER=0: the Next image without the automatic speed cap (FruitJamNext.cpp)
if (DEFINED FJ_CAP_CONTROLLER)
  target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE FJ_CAP_CONTROLLER=${FJ_CAP_CONTROLLER})
endif()
if (FJ_STAY_FRAMES)
  target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE FJ_STAY_FRAMES=${FJ_STAY_FRAMES})
endif()
# Only for a measurement (cmake -DFJ_CAP_LOG=1): the log of the cap frame by frame ("nexcaplog")
if (FJ_CAP_LOG)
  target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE FJ_CAP_LOG=1)
endif()
# Only for a measurement (cmake -DFJ_CAP_NOFREE=1): the automatic cap without its tries without a cap
if (FJ_CAP_NOFREE)
  target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE FJ_CAP_FREE=0)
endif()
# The code that runs for every line of the picture and for every instruction of the Z80 is put
# into the RAM: the flash and the PSRAM share the QMI bus and the 16K cache, so code in the flash
# waits while pages move. The code of these files is left out of the flash section of the SDK linker
# script, so it goes to the RAM (their constants stay in the flash).
# The core puts its functions in RAM by its own marks (ZX_NEXT_RAM_LEVEL, see ZxNextConfig.h;
# cmake option FJ_NEXT_RAM_LEVEL, default 1: the run loop of the Z80, the 21 opcode functions that
# run most of the others, the Next registers, the beeper and the CTC; level 0 left the registers
# and the beeper in flash, where they wait for the QMI while pages move). The
# picture code of core 1 (line, sprites, tilemap) is all in RAM besides (FJ_NEXT_LINES_IN_RAM,
# default ON): in flash its rare paths wait for the QMI while pages move, and core 0 then waits
# for the lines. FJ_NEXT_RAM_LEVEL "files": the Next and DMA files whole in RAM as well.
if (NOT DEFINED FJ_NEXT_RAM_LEVEL)
  set(FJ_NEXT_RAM_LEVEL 1)
endif()
if (NOT DEFINED FJ_NEXT_LINES_IN_RAM)
  set(FJ_NEXT_LINES_IN_RAM ON)
endif()
set(fj_core_in_ram "")
if (FJ_NEXT_LINES_IN_RAM)
  set(fj_core_in_ram "*ZxNextLine.cpp.o *ZxNextSprites.cpp.o *ZxNextTilemap.cpp.o")
endif()
if (FJ_NEXT_RAM_LEVEL STREQUAL "files")
  set(fj_core_in_ram "${fj_core_in_ram} *ZxSpectrumNext.cpp.o *ZxNextDma.cpp.o")
  target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE ZX_NEXT_RAM_LEVEL=0)
else()
  target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE ZX_NEXT_RAM_LEVEL=${FJ_NEXT_RAM_LEVEL})
endif()
set(fj_next_in_ram "${fj_core_in_ram} *ZxHstxRenderLoop.cpp.o *FruitJamNext.cpp.o *libc.a:libc_a-memset.o *libc.a:libc_a-memcpy.o *libc.a:libc_a-memmove.o *libg.a:libc_a-memset.o *libg.a:libc_a-memcpy.o *libg.a:libc_a-memmove.o")
file(READ ${PICO_SDK_PATH}/src/rp2_common/pico_crt0/rp2350/memmap_default.ld fj_ld)
# Code that is not needed fast in the Next image stays in the flash (the first rule that matches a
# section places it): the line path of the plain Spectrum and the unwinder of libgcc
set(fj_next_in_flash "*ZxSpectrumPrepareScanvideoScanline.cpp.o(.time_critical*) *libgcc.a:unwind-arm.o(.text*) *libgcc.a:pr-support.o(.text*)")
string(REPLACE "*(EXCLUDE_FILE(*libgcc.a: *libc.a:*lib_a-mem*.o *libm.a:) .text*)"
  "${fj_next_in_flash}\n        *(EXCLUDE_FILE(*libgcc.a: *libc.a:*lib_a-mem*.o *libm.a: ${fj_next_in_ram}) .text*)" fj_ld "${fj_ld}")
# The sound ring (8K, aligned to 8K for the DMA ring) at the top of the RAM, below the end of the
# heap: in .bss its alignment left up to 8K unused (FruitJamAudio.cpp)
string(REPLACE "    __HeapLimit = ORIGIN(RAM) + LENGTH(RAM);"
  "    .fj_ring_top (ORIGIN(RAM) + LENGTH(RAM) - 8192) (NOLOAD) : { KEEP(*(.fj_ring_top*)) } > RAM\n    __HeapLimit = ORIGIN(RAM) + LENGTH(RAM) - 8192;" fj_ld "${fj_ld}")
string(REPLACE "    __StackLimit = ORIGIN(RAM) + LENGTH(RAM);" "    __StackLimit = ORIGIN(RAM) + LENGTH(RAM) - 8192;" fj_ld "${fj_ld}")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/fruitjam_next.ld "${fj_ld}")
target_compile_definitions(ZxSpectrumFruitJam_720x576x50Hz_next PRIVATE FJ_RING_TOP=1)
pico_set_linker_script(ZxSpectrumFruitJam_720x576x50Hz_next ${CMAKE_CURRENT_BINARY_DIR}/fruitjam_next.ld)
