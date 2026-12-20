// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#ifndef _TUSB_CONFIG_H_
#define _TUSB_CONFIG_H_

// TinyUSB for the Adafruit Fruit Jam: the USB-C port is a device (a serial port for the control
// port, and the reset interface of the Pico SDK for picotool), the two USB-A ports are a host
// through Pico-PIO-USB on GPIO 1 and 2, behind the hub chip of the board.
// This file is found before the tusb_config.h of pico-hid-host.

#ifdef __cplusplus
 extern "C" {
#endif

#ifndef CFG_TUSB_MCU
#error CFG_TUSB_MCU must be defined
#endif

#ifndef CFG_TUSB_OS
#define CFG_TUSB_OS                 OPT_OS_NONE
#endif
#define CFG_TUSB_DEBUG              0
#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN          __attribute__ ((aligned(4)))

// ---- Device on the USB of the RP2350 (root hub port 0)
#define CFG_TUD_ENABLED             1
#define BOARD_TUD_RHPORT            0
#define CFG_TUD_MAX_SPEED           OPT_MODE_FULL_SPEED
#define CFG_TUD_ENDPOINT0_SIZE      64
#define CFG_TUD_CDC                 1
#define CFG_TUD_MSC                 0
#define CFG_TUD_HID                 0
#define CFG_TUD_MIDI                0
#define CFG_TUD_VENDOR              0
#define CFG_TUD_CDC_RX_BUFSIZE      2048
#define CFG_TUD_CDC_TX_BUFSIZE      2048
#define CFG_TUD_CDC_EP_BUFSIZE      64

// ---- Host on Pico-PIO-USB (root hub port 1)
#define CFG_TUH_ENABLED             1
#define CFG_TUH_RPI_PIO_USB         1
#define BOARD_TUH_RHPORT            1
#define CFG_TUH_MAX_SPEED           OPT_MODE_FULL_SPEED
#define CFG_TUH_ENUMERATION_BUFSIZE 512
#define CFG_TUH_HUB                 1
#define CFG_TUH_DEVICE_MAX          (CFG_TUH_HUB ? 4 : 1)
#define CFG_TUH_HID                 8
#define CFG_TUH_XINPUT              2
#define CFG_TUH_CDC                 0
#define CFG_TUH_MSC                 0
#define CFG_TUH_VENDOR              0
#define CFG_TUH_HID_EPIN_BUFSIZE    64
#define CFG_TUH_HID_EPOUT_BUFSIZE   64

#ifndef __not_in_flash_func
#define __not_in_flash_func(X) X
#endif

#ifdef __cplusplus
 }
#endif

#endif
