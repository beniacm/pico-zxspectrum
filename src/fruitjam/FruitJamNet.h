// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* FruitJamNet.h: WiFi and downloads in the Next image (FJ_WIFI). The work runs in steps from the
   main loop (fj_net_poll), never waiting long, and uses the file and the 4K buffer of the control
   port while that is idle (FruitJamControl.cpp). */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "FruitJamHttp.h"

#ifdef __cplusplus
extern "C" {
#endif

// What a job is
enum { FJ_NET_NONE, FJ_NET_JOIN, FJ_NET_SCAN, FJ_NET_RESOLVE, FJ_NET_GET };
// Where the body of a GET goes
enum { FJ_NET_COUNT, FJ_NET_FILE, FJ_NET_LIST };

typedef struct {
  uint8_t kind;      // the job that ended
  int8_t err;        // 0 or below 0
  int16_t status;    // HTTP status
  uint8_t chunked;
  uint8_t scanCount; // networks found (the list is in the buffer of the control port)
  uint8_t sink;      // FJ_NET_COUNT, FJ_NET_FILE or FJ_NET_LIST
  const char* why;   // a short text when err is not 0
  int32_t length;    // Content-Length, -1 when not given
  uint32_t bytes;    // body bytes
  uint32_t crc;      // CRC-32 of the body
  uint32_t ip;       // the address of the host (first byte lowest)
  uint32_t ms;       // time from the start of the job
  uint8_t tries;     // of a GET: 1, or more when it was sent again (see FJ_NET_TRIES)
} FjNetResult;

// A GET whose body ends short (or a bad chunk) is sent again from the start, at most this many
// tries in all: NINA 3.1.0 can lose a piece of the data (see fj_net_recv)
#define FJ_NET_TRIES 3

// After the card is mounted: reads wifi.cfg; the join (if there is an ssid) comes in the poll
void fj_net_boot(void);
// Once each round of the main loop
void fj_net_poll(void);
// The longest fj_net_poll in microseconds (since the last reset)
uint32_t fj_net_poll_max(bool reset);
bool fj_net_busy(void);
// A job that stops the emulator meanwhile (all but the join)
bool fj_net_holds(void);
// A job ended since the last call (the result stays until the next job)
bool fj_net_ended(void);
const FjNetResult* fj_net_result(void);

// Jobs (false with *why when one cannot start)
bool fj_net_join(const char* ssid, const char* pass, const char** why);
bool fj_net_scan(const char** why);
// Join the network of wifi.cfg again (the password is read from the card, not shown)
bool fj_net_join_cfg(const char** why);
bool fj_net_resolve(const char* host, const char** why);
// path starts with '/'; file 0 for only counting; header gets the header lines (may be 0)
bool fj_net_get(const char* host, uint16_t port, const char* path, const char* file, FjHttpHeader header, const char** why);
// The zxdb-dl service (the host of wifi.cfg or "dl host")
bool fj_net_search(const char* term, uint32_t page, const char** why);
// Download item id; name 0: the file name of the item in the last list. The card path is in
// fj_net_saved() when it ended well.
bool fj_net_download(uint32_t id, const char* name, const char** why);
// Stop the job (the partial file is removed)
void fj_net_abort(void);
// Leave the network (when a job runs: at its next step)
void fj_net_leave(void);

const FjZxdb* fj_net_list(void);
uint32_t fj_net_list_page(void);
const char* fj_net_list_term(void);
const char* fj_net_saved(void);
void fj_net_progress(uint32_t* bytes, int32_t* total);
// The try of the GET running (1 to FJ_NET_TRIES)
uint8_t fj_net_try(void);

// The service host and port
const char* fj_net_host(void);
uint16_t fj_net_port(void);
void fj_net_set_host(const char* host, uint16_t port);
// Write wifi.cfg: the given ssid and password (0: keep those in the file), the host and port.
// 0 or an FRESULT.
int fj_net_save(const char* ssid, const char* pass);
bool fj_net_configured(void);

// Quick questions to the ESP (false when a job is waiting for it, or no answer)
bool fj_net_version(char* out, uint32_t max);
// The NINA version as major * 100 + minor (304 for 3.4.0), 0 while not known (taken as old)
uint32_t fj_net_nina_num(void);
// Error replies of the ESP to the count or state question of a GET that were asked again
uint32_t fj_net_reasks(void);
bool fj_net_mac(uint8_t mac[6]);
// state (FJ_WL_*), ssid (out, may be 0), ip, rssi
bool fj_net_status(uint8_t* state, char* ssid, uint32_t ssidMax, uint32_t* ip, int32_t* rssi);
// Network i of the last scan
const char* fj_net_scan_ssid(int i, int32_t* rssi, uint32_t* len);
// A short text for the state
const char* fj_net_state_name(uint8_t state);
// Counts for "wifi stats": jobs, errors of the SPI, bytes
void fj_net_stats(uint32_t* jobs, uint32_t* spiCmds, uint32_t* spiErrors, int* spiLast, uint32_t* bytes);

// From FruitJamControl.cpp: its 4K buffer and its file, when the control port is idle (0 when not)
uint8_t* fj_control_net_buffer(uint32_t* size);
void* fj_control_net_file(void);
uint32_t fj_control_crc(uint32_t crc, const uint8_t* p, uint32_t n);

#ifdef __cplusplus
}
#endif
