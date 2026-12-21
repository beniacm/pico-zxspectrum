// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* FruitJamHttp.c: the reply of an HTTP server read as it comes in (Content-Length, chunked, or
   up to the close), the result lines of the zxdb-dl service, and the names of downloads. No
   library calls besides string.h, so test/net/run.sh tests the same file on the PC. */
#include "FruitJamHttp.h"
#include <string.h>

// ---- HTTP replies

enum { S_STATUS, S_HEAD, S_BODY, S_CLOSE, S_CSIZE, S_CDATA, S_CEND, S_TRAILER, S_DONE, S_ERR };

void fj_http_init(FjHttp* h, FjHttpSink sink, FjHttpHeader header, void* ctx, uint32_t maxBody) {
  memset(h, 0, sizeof(*h));
  h->st = S_STATUS;
  h->length = -1;
  h->sink = sink;
  h->header = header;
  h->ctx = ctx;
  h->maxBody = maxBody;
}

static char fj_lower(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

// The line starts with name (any case, name in lower case)
static const char* fj_http_is(const char* line, const char* name) {
  while (*name) {
    if (fj_lower(*line++) != *name++) return 0;
  }
  while (*line == ' ' || *line == '\t') ++line;
  return line;
}

static int fj_http_fail(FjHttp* h, int e) {
  h->st = S_ERR;
  return e;
}

// A whole header line (or status line, or chunk size line)
static int fj_http_line(FjHttp* h) {
  const char* l = h->line;
  const char* v;
  switch (h->st) {
    case S_STATUS:
      if (!l[0]) return FJ_HTTP_MORE;   // blank lines before the status line
      if (h->header) h->header(h->ctx, l);
      if (strncmp(l, "HTTP/1.", 7) || l[8] != ' ' || l[9] < '1' || l[9] > '5') return fj_http_fail(h, FJ_HTTP_ESTATUS);
      h->status = (int16_t)((l[9] - '0') * 100 + (l[10] - '0') * 10 + (l[11] - '0'));
      if (h->status != 200) return fj_http_fail(h, FJ_HTTP_ESTATUS);
      h->st = S_HEAD;
      return FJ_HTTP_MORE;
    case S_HEAD:
      if (l[0]) {
        if (h->header) h->header(h->ctx, l);
        if ((v = fj_http_is(l, "content-length:"))) {
          if (*v < '0' || *v > '9') return fj_http_fail(h, FJ_HTTP_EHEAD);
          uint32_t n = 0;
          while (*v >= '0' && *v <= '9') {
            if (n > 100000000u) return fj_http_fail(h, FJ_HTTP_ETOOBIG);
            n = n * 10 + (*v++ - '0');
          }
          h->length = (int32_t)n;
        }
        else if ((v = fj_http_is(l, "transfer-encoding:"))) {
          // Only "chunked" is known (it is the last coding when there are more)
          for (const char* s = v; *s; ++s) {
            if (fj_http_is(s, "chunked")) h->chunked = 1;
          }
          if (!h->chunked) return fj_http_fail(h, FJ_HTTP_EHEAD);
        }
        return FJ_HTTP_MORE;
      }
      // The end of the headers
      if (h->chunked) {
        h->st = S_CSIZE;
        return FJ_HTTP_MORE;
      }
      if (h->length >= 0) {
        if (h->maxBody && (uint32_t)h->length > h->maxBody) return fj_http_fail(h, FJ_HTTP_ETOOBIG);
        h->left = (uint32_t)h->length;
        h->st = h->left ? S_BODY : S_DONE;
        return h->left ? FJ_HTTP_MORE : FJ_HTTP_DONE;
      }
      h->st = S_CLOSE;
      return FJ_HTTP_MORE;
    case S_CSIZE: {
      uint32_t n = 0;
      int digits = 0;
      for (; *l; ++l) {
        const char c = fj_lower(*l);
        int d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else break;
        if (++digits > 7) return fj_http_fail(h, FJ_HTTP_ECHUNK);
        n = (n << 4) | (uint32_t)d;
      }
      if (!digits || (*l && *l != ';' && *l != ' ' && *l != '\t')) return fj_http_fail(h, FJ_HTTP_ECHUNK);
      if (n == 0) {
        h->st = S_TRAILER;
        return FJ_HTTP_MORE;
      }
      if (h->maxBody && h->body + n > h->maxBody) return fj_http_fail(h, FJ_HTTP_ETOOBIG);
      h->left = n;
      h->st = S_CDATA;
      return FJ_HTTP_MORE;
    }
    case S_CEND:
      // The line end after the data of a chunk
      if (l[0]) return fj_http_fail(h, FJ_HTTP_ECHUNK);
      h->st = S_CSIZE;
      return FJ_HTTP_MORE;
    case S_TRAILER:
      if (l[0]) return FJ_HTTP_MORE;
      h->st = S_DONE;
      return FJ_HTTP_DONE;
    default:
      return fj_http_fail(h, FJ_HTTP_EHEAD);
  }
}

static int fj_http_give(FjHttp* h, const uint8_t* p, uint32_t n) {
  if (h->maxBody && h->body + n > h->maxBody) return fj_http_fail(h, FJ_HTTP_ETOOBIG);
  h->body += n;
  if (h->sink && h->sink(h->ctx, p, n) < 0) return fj_http_fail(h, FJ_HTTP_ESINK);
  return FJ_HTTP_MORE;
}

int fj_http_feed(FjHttp* h, const uint8_t* p, uint32_t n) {
  while (n) {
    switch (h->st) {
      case S_DONE: return FJ_HTTP_DONE;   // bytes after the end are not used
      case S_ERR: return FJ_HTTP_EHEAD;
      case S_BODY:
      case S_CDATA: {
        const uint32_t m = n < h->left ? n : h->left;
        const int r = fj_http_give(h, p, m);
        if (r < 0) return r;
        p += m;
        n -= m;
        h->left -= m;
        if (!h->left) {
          if (h->st == S_BODY) {
            h->st = S_DONE;
            return FJ_HTTP_DONE;
          }
          h->st = S_CEND;
        }
        break;
      }
      case S_CLOSE: {
        const int r = fj_http_give(h, p, n);
        if (r < 0) return r;
        n = 0;
        break;
      }
      default: {
        // A line
        const char c = (char)*p++;
        --n;
        if (c == '\r') break;
        if (c != '\n') {
          if (h->ln < sizeof(h->line) - 1) h->line[h->ln++] = c;
          break;
        }
        h->line[h->ln] = 0;
        h->ln = 0;
        const int r = fj_http_line(h);
        if (r != FJ_HTTP_MORE) return r;
        break;
      }
    }
  }
  return h->st == S_DONE ? FJ_HTTP_DONE : FJ_HTTP_MORE;
}

int fj_http_end(FjHttp* h) {
  if (h->st == S_DONE) return FJ_HTTP_DONE;
  if (h->st == S_CLOSE) {
    h->st = S_DONE;
    return FJ_HTTP_DONE;
  }
  if (h->st == S_ERR) return FJ_HTTP_EHEAD;
  h->st = S_ERR;
  return FJ_HTTP_ESHORT;
}

const char* fj_http_error(int e) {
  switch (e) {
    case FJ_HTTP_DONE: return "done";
    case FJ_HTTP_ESTATUS: return "the server did not send the file";
    case FJ_HTTP_EHEAD: return "a bad reply";
    case FJ_HTTP_ECHUNK: return "a bad chunk";
    case FJ_HTTP_ESHORT: return "the connection closed too early";
    case FJ_HTTP_ESINK: return "cannot write";
    case FJ_HTTP_ETOOBIG: return "too big";
    default: return "error";
  }
}

// ---- zxdb-dl result lines

void fj_zxdb_init(FjZxdb* z) {
  memset(z, 0, sizeof(*z));
}

// A line has ended: the item counts if it has an id
static void fj_zxdb_line(FjZxdb* z) {
  if (z->field != 0xff && z->field >= 7) {
    if (z->n < FJ_ZXDB_PAGE) {
      if (z->item[z->n].id) ++z->n;
    }
    else if (z->more < 255) {
      ++z->more;
    }
  }
  z->field = 0;
  z->pos = 0;
}

int fj_zxdb_feed(void* ctx, const uint8_t* p, uint32_t n) {
  FjZxdb* z = (FjZxdb*)ctx;
  // Lines after the 10th are read into a spare item (the 10th again) only to be counted
  while (n--) {
    const uint8_t c = *p++;
    if (c == '\n' || c == '\r') {
      fj_zxdb_line(z);
      continue;
    }
    if (z->field == 0xff) continue;
    FjZxdbItem* it = &z->item[z->n < FJ_ZXDB_PAGE ? z->n : FJ_ZXDB_PAGE - 1];
    if (z->n >= FJ_ZXDB_PAGE) it = 0;
    if (z->field == 0) {
      if (c != '^') {
        z->field = 0xff;
        continue;
      }
      z->field = 1;
      z->pos = 0;
      if (it) {
        memset(it, 0, sizeof(*it));
        it->machine = '?';
      }
      continue;
    }
    if (c == '^') {
      if (z->field < 9) ++z->field;
      z->pos = 0;
      continue;
    }
    if (!it) continue;
    switch (z->field) {
      case 1:
        if (c >= '0' && c <= '9' && it->id < 100000000u) it->id = it->id * 10 + (c - '0');
        else z->field = 0xff;
        break;
      case 2:
      case 3: {
        char* t = z->field == 2 ? it->title : it->file;
        const uint32_t room = z->field == 2 ? FJ_ZXDB_TITLE - 1 : FJ_ZXDB_FILE - 1;
        // Not ASCII: one '?' for the first byte of a UTF-8 character, nothing for the others
        char ch = (char)c;
        if (c >= 0x80 && c < 0xc0) break;
        if (c >= 0xc0 || c < 32 || c == 127) ch = '?';
        if (z->pos < room) {
          t[z->pos++] = ch;
          t[z->pos] = 0;
        }
        break;
      }
      case 4:
        if (c >= '0' && c <= '9' && it->size < 100000000u) it->size = it->size * 10 + (c - '0');
        break;
      case 6:
        if (c >= '0' && c <= '9' && it->year < 10000) it->year = (uint16_t)(it->year * 10 + (c - '0'));
        break;
      case 7:
        if (z->pos++ == 0) it->machine = (c == '1' || c == '4') ? (char)c : '?';
        break;
      default:
        break;
    }
  }
  return 0;
}

void fj_zxdb_end(FjZxdb* z) {
  if (z->field) fj_zxdb_line(z);
}

void fj_zxdb_term(const char* term, char* out, uint32_t max) {
  uint32_t o = 0;
  if (!max) return;
  // Words joined by single '*' (zxdb-dl sends a space as '*'), nothing that needs escaping
  int gap = 0;
  for (; *term && o + 1 < max; ++term) {
    const char c = *term;
    const int ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_';
    if (!ok) {
      gap = 1;
      continue;
    }
    if (gap && o) out[o++] = '*';
    gap = 0;
    if (o + 1 < max) out[o++] = c;
  }
  out[o] = 0;
}

// ---- Names of downloads

static int fj_name_char(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
    c == '(' || c == ')' || c == '!' || c == '_' || c == '.' || c == '-';
}

void fj_safe_name(const char* name, char* out, uint32_t max) {
  // The last part of the path
  const char* base = name;
  for (const char* s = name; *s; ++s) {
    if (*s == '/' || *s == '\\' || *s == ':') base = s + 1;
  }
  // The extension: after the last '.', when it is not the first character
  const char* dot = 0;
  for (const char* s = base + 1; *base && *s; ++s) {
    if (*s == '.') dot = s;
  }
  const char* end = dot ? dot : base + strlen(base);
  uint32_t o = 0;
  const uint32_t stemMax = max > 12 ? (max - 12 < 48 ? max - 12 : 48) : 1;
  for (const char* s = base; s < end && o < stemMax; ++s) {
    const char c = *s;
    if (!fj_name_char(c)) continue;
    // No '.' at the start, never two together
    if (c == '.' && (o == 0 || out[o - 1] == '.')) continue;
    out[o++] = c;
  }
  while (o && out[o - 1] == '.') --o;
  if (!o) {
    memcpy(out, "file", 4);
    o = 4;
  }
  if (dot) {
    uint32_t e = 0;
    char ext[5];
    for (const char* s = dot + 1; *s && e < 4; ++s) {
      char c = fj_lower(*s);
      if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) ext[e++] = c;
    }
    if (e) {
      out[o++] = '.';
      memcpy(out + o, ext, e);
      o += e;
    }
  }
  out[o] = 0;
}

void fj_numbered_name(const char* name, uint32_t number, char* out, uint32_t max) {
  const char* dot = strrchr(name, '.');
  const uint32_t stem = dot ? (uint32_t)(dot - name) : (uint32_t)strlen(name);
  char num[12];
  uint32_t k = 0;
  char rev[11];
  uint32_t r = 0;
  do {
    rev[r++] = (char)('0' + number % 10);
    number /= 10;
  } while (number && r < sizeof(rev));
  num[k++] = '_';
  while (r) num[k++] = rev[--r];
  const uint32_t ext = dot ? (uint32_t)strlen(dot) : 0;
  uint32_t s = stem;
  if (s + k + ext + 1 > max) s = max > k + ext + 1 ? max - k - ext - 1 : 0;
  memcpy(out, name, s);
  memcpy(out + s, num, k);
  if (ext) memcpy(out + s + k, dot, ext);
  out[s + k + ext] = 0;
}
