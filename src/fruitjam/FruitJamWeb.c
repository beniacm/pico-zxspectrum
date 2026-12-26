// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* FruitJamWeb.c: the requests of a browser, see FruitJamWeb.h */
#include "FruitJamWeb.h"
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>

#ifndef FJ_WEB_FOLDERS
#define FJ_WEB_FOLDERS "<option>/zxspectrum/tapes<option>/zxspectrum/snapshots<option>/zxspectrum/nex"
#endif

// The page works out the CRC-32 of a file (a browser has it only for https), asks whether the
// file may come, sends it, and tries again when a piece was lost or the board is busy
static const char fj_page[] =
  "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n"
  "<!doctype html><meta name=viewport content='width=device-width'><title>Files to the card</title>"
  "<style>body{font:16px sans-serif;max-width:40em;margin:1em auto;padding:0 1em}#z{border:2px dashed #888;padding:2em}</style>"
  "<h3>Files to the card</h3>Folder <input id=d list=l size=30 value=/zxspectrum/tapes><datalist id=l>" FJ_WEB_FOLDERS "</datalist>"
  "<p id=z>Drop files here, or <input type=file multiple id=f><div id=o></div><script>"
  "let $=i=>document.getElementById(i),T=[],Q=Promise.resolve(),W=t=>new Promise(r=>setTimeout(r,t));"
  "for(let i=0;i<256;i++){let c=i;for(let k=8;k--;)c=c&1?c>>>1^0xedb88320:c>>>1;T[i]=c}"
  "async function C(f){let c=-1;for(let p=0;p<f.size;p+=1<<20)for(let x of new Uint8Array(await f.slice(p,p+(1<<20)).arrayBuffer()))c=c>>>8^T[(c^x)&255];"
  "return((c^-1)>>>0).toString(16)}"
  // (no answer for 5 s, or a file that does not go on for 30 s: once more. A browser alone would wait for minutes)
  "let R=(m,u,b,g)=>new Promise(r=>{let x=new XMLHttpRequest,k,w=()=>{clearTimeout(k);k=setTimeout(()=>x.abort(),b?3e4:5e3)},"
  "z=v=>{clearTimeout(k);r(v)};x.open(m,u);if(g)x.upload.onprogress=e=>{w();g(e.loaded)};x.onload=()=>z([x.status,x.responseText]);"
  "x.onerror=()=>z([0,'no connection']);x.onabort=()=>z([0,'no answer']);w();x.send(b)});"
  "async function U(f,d,l){let S=t=>l.textContent=f.name+': '+t,r,e=encodeURIComponent;S('reading');"
  "let q='?dir='+e(d)+'&name='+e(f.name.replace(/[^ -~]|[\\\\/:*?\"<>|]/g,'_'))+'&size='+f.size+'&crc='+await C(f);"
  "for(let t=0,b=0;t<4&&b<60;){r=await R('GET','/ask'+q);"
  "if(r[0]==409&&confirm(f.name+' is there already. Replace it?')){q+='&replace=1';continue}"
  "if(r[0]==200)r=await R('PUT','/up'+q,f,n=>S((f.size?n*100/f.size|0:0)+' %'));"
  "S(r[1]);if(r[0]==503){b++;await W(2e3)}else if(r[0]==0||r[0]==422||r[0]==408){t++;await W(1e3)}else break}}"
  "function A(s){for(let f of[...s]){let l=$('o').appendChild(document.createElement('p')),d=$('d').value;l.textContent=f.name;Q=Q.then(()=>U(f,d,l))}}"
  "$('f').onchange=e=>{A(e.target.files);e.target.value=''};document.ondragover=e=>e.preventDefault();"
  "document.ondrop=e=>{e.preventDefault();A(e.dataTransfer.files)}</script>";

const char* fj_web_page(uint32_t* n) { *n = sizeof(fj_page) - 1; return fj_page; }

uint32_t fj_web_answer(char* out, uint32_t max, uint32_t code, const char* text) {
  return (uint32_t)snprintf(out, max, "HTTP/1.1 %u %s\r\nContent-Type: text/plain\r\nContent-Length: %u\r\nConnection: close\r\n\r\n%s",
    (unsigned)code, code == 200 ? "OK" : "No", (unsigned)strlen(text), text);
}

static void no(FjWeb* w, uint16_t code, const char* why) {
  w->what = FJ_WEB_NO;
  w->code = code;
  w->why = why;
}

static int hex(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }

// %xx to bytes, in place; false: not well formed, or a byte that is no plain character
static bool decode(char* s) {
  char* o = s;
  for (; *s; ++s) {
    int c = (uint8_t)*s;
    if (c == '%') {
      const int a = hex(s[1]), b = a < 0 ? -1 : hex(s[2]);
      if (b < 0) return false;
      c = a * 16 + b;
      s += 2;
    }
    if (c < 32 || c > 126) return false;
    *o++ = (char)c;
  }
  *o = 0;
  return true;
}

// A decimal or hex number and nothing else
static bool number(const char* s, int base, uint32_t* v) {
  if (!s || hex(*s) < 0) return false;
  char* e;
  const unsigned long long n = strtoull(s, &e, base);
  *v = (uint32_t)n;
  return !*e && n <= 0xffffffffull;
}

// One name of a path. What FatFs reads as another name is refused, not cleaned: '\', a drive,
// dots and spaces at an end, the short name of a long one (NAME~1). Names that start with a dot
// are the emulator's own (.config, .dcache)
static bool name_ok(const char* b, uint32_t n) {
  static const char* const own[] = { "wifi.cfg", "remote.cfg", "fruitjam.cfg" };
  if (!n || b[0] == '.' || b[0] == ' ' || b[n - 1] == '.' || b[n - 1] == ' ') return false;
  for (uint32_t i = 0; i < n; ++i) {
    if (strchr("\\/:*?\"<>|", b[i]) || (b[i] == '~' && i + 1 < n && b[i + 1] >= '0' && b[i + 1] <= '9')) return false;
  }
  for (uint32_t i = 0; i < sizeof(own) / sizeof(own[0]); ++i) if (strlen(own[i]) == n && !strncasecmp(b, own[i], n)) return false;
  return true;
}

// dir and name to path
static bool make_path(const char* dir, const char* name, char* path) {
  static const char root[] = "/zxspectrum";
  if (strncasecmp(dir, root, sizeof(root) - 1)) return false;
  const char* d = dir + sizeof(root) - 1;
  uint32_t o = sizeof(root) - 1;
  if (*d && *d != '/') return false;
  memcpy(path, root, o);
  for (;;) {
    while (*d == '/') ++d;
    if (!*d) break;
    const uint32_t n = (uint32_t)strcspn(d, "/");
    if (!name_ok(d, n) || o + n + 2 > FJ_WEB_PATH) return false;
    path[o++] = '/';
    memcpy(path + o, d, n);
    o += n;
    d += n;
  }
  const uint32_t n = (uint32_t)strlen(name);
  // (room for FJ_WEB_PART)
  // (a name that ends as a file on its way does is not taken: also wifi.cfg.part is nobody's)
  const uint32_t e = sizeof(FJ_WEB_PART) - 1;
  if (n >= e && !strcasecmp(name + n - e, FJ_WEB_PART)) return false;
  if (!name_ok(name, n) || n > 100 || o + n + 2 + sizeof(FJ_WEB_PART) > FJ_WEB_PATH) return false;
  path[o++] = '/';
  memcpy(path + o, name, n + 1);
  return true;
}

// Is v (a Host, or an Origin without its http://) the board?
static bool is_board(const char* v, const char* host, uint32_t port) {
  const size_t n = strlen(host);
  if (strncmp(v, host, n)) return false;
  uint32_t p;
  if (!v[n]) return port == 80;
  return v[n] == ':' && number(v + n + 1, 10, &p) && p == port;
}

void fj_web_request(char* head, const char* host, uint32_t port, char* path, FjWeb* w) {
  memset(w, 0, sizeof(*w));
  char* l = strstr(head, "\r\n");
  if (!l) { no(w, 400, "not a request"); return; }
  *l = 0;
  l += 2;
  // GET <target> HTTP/1.x
  char* target = strchr(head, ' ');
  char* v = target ? strchr(target + 1, ' ') : 0;
  if (!v || strncmp(v + 1, "HTTP/1.", 7)) { no(w, 400, "not a request"); return; }
  *target++ = 0;
  *v = 0;
  bool here = false, foreign = false, chunked = false, length = false;
  while (*l) {
    char* e = strstr(l, "\r\n");
    if (e) *e = 0;
    char* c = strchr(l, ':');
    if (c) {
      *c++ = 0;
      while (*c == ' ' || *c == '\t') ++c;
      for (char* z = c + strlen(c); z > c && (z[-1] == ' ' || z[-1] == '\t'); ) *--z = 0;
      if (!strcasecmp(l, "Host")) { if (is_board(c, host, port)) here = true; else foreign = true; }
      else if (!strcasecmp(l, "Origin")) { if (strncmp(c, "http://", 7) || !is_board(c + 7, host, port)) foreign = true; }
      else if (!strcasecmp(l, "Transfer-Encoding")) chunked = true;
      else if (!strcasecmp(l, "Expect")) w->expect = true;
      else if (!strcasecmp(l, "Content-Length")) {
        if (length || !number(c, 10, &w->body)) { no(w, 400, "a bad Content-Length"); return; }
        length = true;
      }
    }
    if (!e) break;
    l = e + 2;
  }
  if (!here || foreign) { no(w, 403, "only for the page of the board, at its address"); return; }
  if (chunked) { no(w, 411, "the length is needed (no chunks)"); return; }
  char* q = strchr(target, '?');
  if (q) *q++ = 0;
  const bool get = !strcmp(head, "GET"), put = !strcmp(head, "PUT");
  const bool ask = !strcmp(target, "/ask"), up = !strcmp(target, "/up");
  if (!strcmp(target, "/") && get) { w->what = FJ_WEB_PAGE; return; }
  if (!ask && !up) { no(w, 404, "not here"); return; }
  if (!(ask && get) && !(up && put)) { no(w, 405, "GET /ask or PUT /up"); return; }
  char* dir = 0, *name = 0, *size = 0, *crc = 0;
  while (q && *q) {
    char* e = strchr(q, '&');
    if (e) *e++ = 0;
    char* a = strchr(q, '=');
    if (a) {
      *a++ = 0;
      if (!strcmp(q, "dir")) dir = a;
      else if (!strcmp(q, "name")) name = a;
      else if (!strcmp(q, "size")) size = a;
      else if (!strcmp(q, "crc")) crc = a;
      else if (!strcmp(q, "replace")) w->replace = !strcmp(a, "1");
    }
    q = e;
  }
  if (!dir || !name || !number(size, 10, &w->size) || !number(crc, 16, &w->crc)) { no(w, 400, "dir, name, size and crc are needed"); return; }
  if (!decode(dir) || !decode(name) || !make_path(dir, name, path)) { no(w, 403, "not that name or folder (inside /zxspectrum, plain characters, no settings)"); return; }
  if (up && !length) { no(w, 411, "the length is needed"); return; }
  if (up && w->body != w->size) { no(w, 400, "size is not the length"); return; }
  w->what = up ? FJ_WEB_PUT : FJ_WEB_ASK;
}
