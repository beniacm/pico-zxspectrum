// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

// The USB device of the Fruit Jam (USB-C): the serial port of the control port, see FruitJamUsb.c

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Start the device; its task runs in an interrupt from then on
void fj_usb_device_init(void);

// A program on the PC has the serial port open
bool fj_usb_connected(void);

// Bytes that came in, up to n; 0 if there are none
uint32_t fj_usb_read(uint8_t* buf, uint32_t n);

// Send up to n bytes, as many as there is room for; gives how many
uint32_t fj_usb_write(const uint8_t* buf, uint32_t n);

// Room to send
uint32_t fj_usb_write_space(void);

void fj_usb_flush(void);

// The next byte that fj_usb_read would give, -1 if there is none
int fj_usb_peek(void);

// Throw away what waits to be sent
void fj_usb_write_clear(void);

// How often a program on the PC closed the port since the start
uint32_t fj_usb_drops(void);

// picotool asked for a restart (the reset interface) and its time has come: the main loop restarts
bool fj_usb_restart_due(void);

#ifdef __cplusplus
}
#endif
