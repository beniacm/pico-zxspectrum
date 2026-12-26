// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* FruitJamWeb.h: files to the card from a browser, while the control port over WiFi is on
   (FruitJamRemote.h): http://<address of the board>/ shows a page that sends the files one by one.
   This is what a request means; the connection is FruitJamRemote.c, the card FruitJamControl.cpp.

     GET /                                                the page
     GET /ask?dir=D&name=N&size=S&crc=X[&replace=1]       may this file come? 200, or why not
     PUT /up?dir=D&name=N&size=S&crc=X[&replace=1]        the file, as the body: 200, or why not

   Only into /zxspectrum, never a file with settings, and nothing is given out. A request must
   name the board's own address (Host), and one from the page of another site (Origin) is refused. */
#pragma once
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FJ_WEB_PATH 200   // the longest path of a file, with the 0
#define FJ_WEB_PART ".part"   // a file has this after its name until it is whole

enum { FJ_WEB_NO, FJ_WEB_PAGE, FJ_WEB_ASK, FJ_WEB_PUT };
typedef struct {
  uint8_t what;
  bool replace, expect;    // expect: the browser waits for "100 Continue"
  uint16_t code;           // FJ_WEB_NO: the answer, and why
  const char* why;
  uint32_t size, crc, body;
} FjWeb;

// The head of a request (ended with a 0; it is changed); host: "a.b.c.d" and port of the board.
// path gets the file (FJ_WEB_PATH bytes)
void fj_web_request(char* head, const char* host, uint32_t port, char* path, FjWeb* w);
// The whole answer with the page
const char* fj_web_page(uint32_t* n);
// An answer of one line, into out; its length
uint32_t fj_web_answer(char* out, uint32_t max, uint32_t code, const char* text);

#ifdef __cplusplus
}
#endif
