// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* FruitJamRemote.h: the control port over WiFi (FJ_WIFI): one TCP port of the ESP, one session at
   a time. What a session carries is what the USB port carries: command lines, their answers,
   uploads, downloads and dumps (FruitJamControl.cpp reads and writes it with the calls below).
   Off unless /zxspectrum/remote.cfg says "remote=on", or it is switched on in the menu or with
   "remote on". There is no password and no encryption: while it is on, everybody in the same
   network can use it (docs/next/fruitjam.md).

   A connection starts with the line "JAM-REMOTE 1" from the PC; the board answers
   "JAM-REMOTE 1 ready", or "ERR ..." and the close. After that all is as on USB.

   While it is on there is also a page for a browser on port 80 (the line "http=80" of remote.cfg,
   0: none) that sends files to the card, see FruitJamWeb.h. One request of it is a session of its
   own; an idle session of the control port waits meanwhile. */
#pragma once
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FJ_REMOTE_CFG "/zxspectrum/remote.cfg"
#define FJ_REMOTE_PORT 2350
// The longest command line over WiFi
#define FJ_REMOTE_LINE 640

// ---- For the control port and the menu

// Read remote.cfg (after the card is mounted)
void fj_remote_boot(void);
bool fj_remote_is_on(void);
// Now, not saved. port: 0 as it is (a port already open stays until the ESP is reset)
void fj_remote_switch(bool on, uint16_t port);
// Write remote.cfg: on or off as it is now, and the port
bool fj_remote_save(void);
bool fj_remote_unsaved(void);
// "off", "waits for WiFi", "192.0.2.10:2350", ... for the menu and "remote"
void fj_remote_text(char* out, uint32_t max);
// "WiFi 192.0.2.10:2350", "WiFi 192.0.2.10, control off", "WiFi: not joined": from what is known,
// nothing is asked for it
void fj_remote_net_text(char* out, uint32_t max);
// Sessions so far, a session open now
void fj_remote_stats(uint32_t* sessions, bool* open);
// Since the start: bytes from and to the PC, reads that gave less than was there, commands sent
// again after an error byte of the ESP, the longest time without data in an upload (ms)
void fj_remote_figures(uint32_t* in, uint32_t* out, uint32_t* shorts, uint32_t* again, uint32_t* gapMax);

// May this command (and its first word, may be 0) come over WiFi?
bool fj_remote_allows(const char* cmd, const char* word);
// A path of wifi.cfg, which holds a password, however it is written
bool fj_private_file(const char* path);
// Above 0: the code that runs may open it (FruitJamFsGuard.c asks)
extern int fj_private_ok;

// ---- The session as FruitJamControl.cpp uses it

// The next command line; 0 if there is none. It stays until
// fj_remote_line_done; the answers up to there are sent in few pieces.
char* fj_remote_line(void);
void fj_remote_line_done(void);
// A number for the session of the last line; whether that session is still there
uint32_t fj_remote_session(void);
bool fj_remote_connected(void);
uint32_t fj_remote_drops(void);
// Waits at most 3 s (then the session is closed: never a gap in what the PC gets)
bool fj_remote_out(const uint8_t* p, uint32_t n);
// A big piece without a wait: only when fj_remote_space() is not 0; p must stay as it is until
// it is not 0 again
uint32_t fj_remote_space(void);
void fj_remote_send(const uint8_t* p, uint32_t n);
void fj_remote_clear(void);
// The next byte from the PC, -1 if there is none; and take it
int fj_remote_peek(void);
void fj_remote_take(void);
// Bytes of an upload, at most n; room: the bytes that may be written from buf on; front: the 2
// bytes before buf may be used for a moment
uint32_t fj_remote_read(uint8_t* buf, uint32_t n, uint32_t room, bool front);
// Each round: a transfer or a job of the session runs (no other session takes its place);
// raw: it is an upload; taken: something runs, of the session or not: no request of a browser now
void fj_remote_busy(bool busy, bool raw, bool taken);
// A request of a browser has come and is the session now (true once for each)
bool fj_remote_web(void);
// The board as the browser must name it (out: 16 bytes); the port
uint32_t fj_remote_web_host(char* out);
// The buffer of the command lines (FJ_REMOTE_LINE bytes), free while a request runs
char* fj_remote_web_buf(void);
void fj_remote_close(void);
// Close it once all that was said has left; and wait for that (a restart follows)
void fj_remote_end(void);
// The same for a request whose file was refused: what still comes of it is read for 3 s at most, else
// the browser would see a broken connection in place of the answer
void fj_remote_end_rest(void);
void fj_remote_flush(void);

// ---- For FruitJamNet.c, which owns the ESP

// A step: at most one command to the ESP or one reply from it
void fj_remote_step(void);
// Wait at most us for the reply of a command of this file; false: it did not come
bool fj_remote_settle(uint32_t us);
bool fj_remote_waits(void);
// A network was joined: its state is of interest, also when the port is off
void fj_remote_look(void);
// The ESP was reset: its sockets are gone
void fj_remote_esp_reset(void);

#ifdef __cplusplus
}
#endif
