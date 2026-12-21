// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* FruitJamHttp.h: the parts of the downloader that do not need the board (also built on the PC
   by test/net/run.sh): the reply of an HTTP server read as it comes in, the result lines of the
   zxdb-dl service, and the name a download is saved under. */
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// ---- HTTP replies

// Takes the bytes of the body; below 0 stops the reply (an error)
typedef int (*FjHttpSink)(void* ctx, const uint8_t* p, uint32_t n);
// Gets each header line (the first 63 characters), the status line too; may be 0
typedef void (*FjHttpHeader)(void* ctx, const char* line);

enum {
  FJ_HTTP_MORE = 0,       // more bytes are wanted
  FJ_HTTP_DONE = 1,       // the whole body was given to the sink
  FJ_HTTP_ESTATUS = -10,  // not "HTTP/1.x 200"
  FJ_HTTP_EHEAD = -11,    // a header that cannot be read
  FJ_HTTP_ECHUNK = -12,   // a chunk size that cannot be read
  FJ_HTTP_ESHORT = -13,   // the connection closed before the end of the body
  FJ_HTTP_ESINK = -14,    // the sink stopped (for example the card is full)
  FJ_HTTP_ETOOBIG = -15,  // more than maxBody bytes
};

typedef struct {
  uint8_t st;        // where the reader is (status line, headers, body, chunk size...)
  uint8_t chunked;   // Transfer-Encoding: chunked
  uint8_t ln;        // characters in line
  uint8_t pad;
  int16_t status;    // the HTTP status code (0 before the status line)
  int32_t length;    // Content-Length, -1 when not given
  uint32_t left;     // bytes left in the body or in the chunk
  uint32_t body;     // bytes given to the sink
  uint32_t maxBody;  // 0: no limit
  FjHttpSink sink;
  FjHttpHeader header;
  void* ctx;
  char line[64];
} FjHttp;

void fj_http_init(FjHttp* h, FjHttpSink sink, FjHttpHeader header, void* ctx, uint32_t maxBody);
// The next bytes of the reply: FJ_HTTP_MORE, FJ_HTTP_DONE or an error
int fj_http_feed(FjHttp* h, const uint8_t* p, uint32_t n);
// The server closed the connection: FJ_HTTP_DONE (the body was complete, or it ends at the
// close) or an error
int fj_http_end(FjHttp* h);
// A short text for a result
const char* fj_http_error(int e);

// ---- The result lines of zxdb-dl: ^id^title^file^size^1^year^machine^

#define FJ_ZXDB_PAGE 10
#define FJ_ZXDB_TITLE 41
#define FJ_ZXDB_FILE 49

typedef struct {
  uint32_t id;
  uint32_t size;
  uint16_t year;
  char machine;   // '1' 128K, '4' 48K, '?' not known
  char title[FJ_ZXDB_TITLE];
  char file[FJ_ZXDB_FILE];
} FjZxdbItem;

typedef struct {
  FjZxdbItem item[FJ_ZXDB_PAGE];
  uint8_t n;      // items in the list
  uint8_t field;  // the field of the line being read (0: at the start, 0xff: a line skipped)
  uint8_t pos;    // characters in the text field being read
  uint8_t more;   // lines after the 10th (there should be none)
} FjZxdb;

void fj_zxdb_init(FjZxdb* z);
// An FjHttpSink (ctx is the FjZxdb)
int fj_zxdb_feed(void* ctx, const uint8_t* p, uint32_t n);
// After the body: a last line without a line end
void fj_zxdb_end(FjZxdb* z);
// The search term for the query: spaces as '*', only letters, digits and a few safe characters,
// at most max-1 characters
void fj_zxdb_term(const char* term, char* out, uint32_t max);

// ---- The name a download is saved under

// The last part of name (no folders), only A-Z a-z 0-9 ( ) ! _ . -, no spaces, no ".", at most 48
// characters before the extension, the extension in lower case (at most 4 letters or digits);
// "file" if nothing is left. out has room for at least 60 characters.
void fj_safe_name(const char* name, char* out, uint32_t max);
// The same name with a number: "Name.tap", 2 -> "Name_2.tap"
void fj_numbered_name(const char* name, uint32_t number, char* out, uint32_t max);

#ifdef __cplusplus
}
#endif
