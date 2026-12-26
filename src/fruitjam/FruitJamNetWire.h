// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* FruitJamNetWire.h: what FruitJamNet.c, which owns the way to the ESP, gives FruitJamRemote.c. */
#pragma once
#include "FruitJamWifi.h"

// No reply of a job is awaited or to be dropped
bool fj_net_wire_free(void);
// Reads a reply that came too late, if there is one
void fj_net_wire_pump(void);
// The reply of cmd did not come: to be read and dropped
void fj_net_wire_late(uint8_t cmd);
// A command and its reply, waiting at most us
int fj_net_wire(uint8_t cmd, const FjNinaParam* in, int nin, uint8_t* out, uint32_t max, uint32_t flags, uint32_t us);
// The sockets of the ESP that somebody else has (a bit each)
uint32_t fj_net_wire_socks(void);
// This NINA version is read only when nothing comes in
bool fj_net_wire_paced(void);
// The lines "key=value" of a .cfg file
char* fj_net_cfg_value(char* t, const char* key);
void fj_net_copy_line(char* out, uint32_t max, const char* v);
