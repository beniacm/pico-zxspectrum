// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// Copyright (c) 2021 Pimoroni Ltd (the order of the SPI steps, see FruitJamWifi.c)
/* FruitJamWifi.h: the ESP32-C6 of the Fruit Jam with the NINA firmware of Adafruit, over SPI1.
   Only the Next image has it (FJ_WIFI, see CMakeLists.txt). */
#pragma once
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// The commands of the NINA firmware that are used here
enum {
  FJ_NINA_SET_NET = 0x10,
  FJ_NINA_SET_PASSPHRASE = 0x11,
  FJ_NINA_GET_CONN_STATUS = 0x20,
  FJ_NINA_GET_IPADDR = 0x21,
  FJ_NINA_GET_MACADDR = 0x22,
  FJ_NINA_GET_CURR_SSID = 0x23,
  FJ_NINA_GET_CURR_RSSI = 0x25,
  FJ_NINA_SCAN_NETWORKS = 0x27,
  FJ_NINA_START_SERVER_TCP = 0x28,
  FJ_NINA_GET_STATE_TCP = 0x29,
  FJ_NINA_DATA_SENT_TCP = 0x2a,
  FJ_NINA_AVAIL_DATA_TCP = 0x2b,
  FJ_NINA_START_CLIENT_TCP = 0x2d,
  FJ_NINA_STOP_CLIENT_TCP = 0x2e,
  FJ_NINA_GET_CLIENT_STATE_TCP = 0x2f,
  FJ_NINA_DISCONNECT = 0x30,
  FJ_NINA_GET_IDX_RSSI = 0x32,
  FJ_NINA_REQ_HOST_BY_NAME = 0x34,
  FJ_NINA_GET_HOST_BY_NAME = 0x35,
  FJ_NINA_START_SCAN_NETWORKS = 0x36,
  FJ_NINA_GET_FW_VERSION = 0x37,
  FJ_NINA_GET_SOCKET = 0x3f,
  FJ_NINA_SEND_DATA_TCP = 0x44,
  FJ_NINA_GET_DATABUF_TCP = 0x45,
};

// The errors (all below 0)
enum {
  FJ_NINA_EBUSY = -1,    // the ESP did not get ready (or did not answer the select)
  FJ_NINA_ESTART = -2,   // no start byte in the reply
  FJ_NINA_ECMD = -3,     // the reply is for another command
  FJ_NINA_EEND = -4,     // no end byte
  FJ_NINA_EERR = -5,     // the ESP sent its error byte
  FJ_NINA_EFAIL = -6,    // the command failed in the ESP (no parameters, a count of 0xfe or 0xff)
};

// The connection states of GET_CONN_STATUS
enum {
  FJ_WL_IDLE = 0, FJ_WL_NO_SSID = 1, FJ_WL_SCAN_DONE = 2, FJ_WL_CONNECTED = 3,
  FJ_WL_CONNECT_FAILED = 4, FJ_WL_CONNECTION_LOST = 5, FJ_WL_DISCONNECTED = 6,
  FJ_WL_NO_MODULE = 255
};

typedef struct {
  const void* p;
  uint16_t n;
} FjNinaParam;

// Flags of the calls
#define FJ_NINA_IN16 1    // the lengths of the parameters sent are 16 bits
#define FJ_NINA_OUT16 2   // the lengths of the parameters in the reply are 16 bits

// The SPI and the pins, once (the ESP is not reset here: the codec init resets it, see
// FruitJamAudio.cpp)
void fj_nina_init(void);
// The ESP waits for the next transfer (its ready line is low)
bool fj_nina_ready(void);
// Send a command; waits at most waitUs for the ESP to be ready. 0 or an error.
int fj_nina_send(uint8_t cmd, const FjNinaParam* in, int nin, uint32_t flags, uint32_t waitUs);
// Read the reply of a command; waits at most waitUs for it. The parameters go to out one after the
// other, each as 2 bytes of length (low first) and its bytes; what does not fit is skipped.
// The number of parameters or an error.
int fj_nina_recv(uint8_t cmd, uint8_t* out, uint32_t max, uint32_t flags, uint32_t waitUs);
// Both, for the commands the ESP answers at once
int fj_nina_cmd(uint8_t cmd, const FjNinaParam* in, int nin, uint8_t* out, uint32_t max, uint32_t flags, uint32_t waitUs);
// Parameter i of a reply in out (0 if there is no such parameter)
const uint8_t* fj_nina_param(const uint8_t* out, int count, int i, uint32_t* len);
// The counts since the start: commands, errors, the last error
// For finding faults: the levels of the pins (12 values, see FruitJamWifi.c)
void fj_nina_pins(uint32_t* r);
// The command and the first bytes of the last reply read; the number of bytes read
uint32_t fj_nina_last_raw(uint8_t* cmd, uint8_t* out, uint32_t max);
void fj_nina_stats(uint32_t* cmds, uint32_t* errors, int* last);
// Replies that could not be NINA's (longer than its buffer, or read for more than 250 ms), and
// the longest time one reply took to read after its start byte (reset: from now on)
void fj_nina_reply_stats(uint32_t* misframed, uint32_t* longestUs, bool reset);

#ifdef __cplusplus
}
#endif
