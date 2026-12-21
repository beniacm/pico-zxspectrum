#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
"""A test server for the downloader of the Fruit Jam (on the PC, port 8790 by default).

    server.py [port] [folder]      (default: 8790, the folder lib next to this file)

/v2/?s=<term>&p=<page> and /v2/get/<id> answer as a zxdb-dl server does, from the files in the
folder only (TestLibrary below; maketaps.py makes the test files, no games and no requests to
the internet). Test paths:
    /t/len/<n>      n bytes with Content-Length
    /t/chunked/<n>  n bytes in chunks of 1 to 3000 bytes (Transfer-Encoding: chunked)
    /t/close/<n>    n bytes, no length, the end of the body is the close
    /t/short/<n>    Content-Length n, but only n/2 bytes, then the close
    /t/stall/<n>    Content-Length n, n/2 bytes, then nothing for 30 s
    /t/slow/<n>     n bytes, 1000 bytes every 50 ms
    /t/404          a 404
A search for slow<term> answers as for <term> after 4 s, and the downloads after it come at
20 KB/s (until the next search): for the checks of Esc and F1 during a job on the board.
KEEPALIVE=1 in the environment keeps HTTP/1.1 connections open after a reply, as nginx does;
LINGER=1 closes the server's side at once after the reply.
The bytes of /t/... are those of data(n): the PC knows their CRC (see data()).
"""
import os
import random
import re
import socket
import sys
import threading
import time
import urllib.parse
import zipfile
import zlib


class TestLibrary:
    """The zxdb-dl API over the files of one folder, for the test.

    Result lines: ^id^title^file^size^1^year^machine^ (machine 1 = 128K, 4 = 48K, ? = not known;
    file: the title with no spaces, only letters, digits and ( ) ! _ . -, as zxdb-dl names files),
    10 a page; ids from 900000 in the order of the file names. A search matches the files whose
    name holds every word of the term ('*' and spaces split the words), letters and digits only,
    small or capital letters alike. "No results" is a single line end, as zxdb-dl sends it."""
    PAGE = 10
    BASE = 900000

    def __init__(self, root):
        self.root = root
        self.entries = []

    @staticmethod
    def norm(text):
        return " ".join(re.sub(r"[^a-z0-9]+", " ", text.lower()).split())

    def scan(self, force=False):
        names = sorted(n for n in os.listdir(self.root) if os.path.isfile(os.path.join(self.root, n)))
        self.entries = []
        for i, n in enumerate(names):
            stem = os.path.splitext(n)[0]
            m = re.search(r"\((\d{4})\)", stem)
            year = m.group(1) if m else "?"
            machine = "1" if "[128K]" in stem else "4" if "[48K]" in stem else "?"
            title = stem.split(" (")[0].replace("^", " ")
            ext, inner = os.path.splitext(n)[1].lower(), None
            size = os.path.getsize(os.path.join(self.root, n))
            if ext == ".zip":
                # The service unpacks a zip and serves the file inside: so does the test
                with zipfile.ZipFile(os.path.join(self.root, n)) as z:
                    inner = z.namelist()[0]
                    size = z.getinfo(inner).file_size
                ext = os.path.splitext(inner)[1].lower()
            served = (re.sub(r"[^A-Za-z0-9()!_.-]+", "", title)[:48] or "file") + ext
            self.entries.append({"id": self.BASE + i, "path": n, "inner": inner, "file": served, "title": title, "year": year,
                                 "machine": machine, "norm": self.norm(stem),
                                 "size": size})

    def handle(self, method, target):
        url = urllib.parse.urlsplit(target)
        if url.path.rstrip("/") in ("/v2", ""):
            q = urllib.parse.parse_qs(url.query, keep_blank_values=True)
            words = self.norm(q.get("s", [""])[0].replace("*", " ")).split()
            try:
                page = max(0, int(q.get("p", ["0"])[0] or 0))
            except ValueError:
                page = 0
            hits = [e for e in self.entries if words and all(w in e["norm"] for w in words)]
            # Titles that start with the term first, as zxdb-dl does
            phrase = " ".join(words)
            hits.sort(key=lambda e: (not e["norm"].startswith(phrase), e["norm"], e["file"]))
            hits = hits[page * self.PAGE:page * self.PAGE + self.PAGE]
            lines = ["^%(id)d^%(title)s^%(file)s^%(size)d^1^%(year)s^%(machine)s^" % e for e in hits]
            return 200, ("\n".join(lines) + "\n").encode("latin-1", "replace")
        m = re.fullmatch(r"/v2/get/(\d+)", url.path)
        if m:
            for e in self.entries:
                if e["id"] == int(m.group(1)):
                    if e["inner"]:
                        with zipfile.ZipFile(os.path.join(self.root, e["path"])) as z:
                            return 200, z.read(e["inner"])
                    with open(os.path.join(self.root, e["path"]), "rb") as f:
                        return 200, f.read()
        return 404, b""


def data(n):
    """n bytes that are the same every time (a simple generator, seed n)."""
    out = bytearray(n)
    x = (n * 2654435761 + 12345) & 0xffffffff
    for i in range(n):
        x = (x * 1103515245 + 12345) & 0xffffffff
        out[i] = (x >> 16) & 0xff
    return bytes(out)


def reply(conn, status, body, extra=b"", keep=False):
    reason = {200: b"OK", 404: b"Not Found"}.get(status, b"Error")
    conn.sendall(b"HTTP/1.1 %d %s\r\nServer: fj-test\r\nContent-Length: %d\r\n%s%s\r\n"
                 % (status, reason, len(body), extra, b"" if keep else b"Connection: close\r\n") + body)


SLOW = [False]


def serve(lib, conn, addr, log):
    conn.settimeout(20)
    buf = b""
    keep = [False]   # keep the connection open after the reply (set below)
    try:
        while b"\r\n\r\n" not in buf:
            c = conn.recv(4096)
            if not c:
                return
            buf += c
        line = buf.split(b"\r\n", 1)[0].decode("latin-1")
        parts = line.split()
        target = parts[1] if len(parts) > 1 else "/"
        # KEEPALIVE=1 in the environment: HTTP/1.1 without "Connection: close" is kept open after
        # the reply, as nginx does (not for the replies that end at the close)
        keep[0] = (bool(os.environ.get("KEEPALIVE")) and b"HTTP/1.1" in buf.split(b"\r\n", 1)[0]
                   and b"connection: close" not in buf.lower())
        log("%s %s" % (addr[0], target))
        p = target.split("/")
        if target.startswith("/t/"):
            kind = p[2]
            n = int(p[3]) if len(p) > 3 and p[3].isdigit() else 0
            d = data(n)
            if kind == "len":
                reply(conn, 200, d, keep=keep[0])
            elif kind == "chunked":
                head = b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n%s\r\n" % (b"" if keep[0] else b"Connection: close\r\n")
                out = bytearray(head)
                rnd = random.Random(n)
                i = 0
                while i < n:
                    k = min(n - i, rnd.randint(1, 3000))
                    out += b"%x;ext=1\r\n" % k + d[i:i + k] + b"\r\n"
                    i += k
                out += b"0\r\nX-Trailer: 1\r\n\r\n"
                # Sent in odd pieces, so the chunk lines are split between reads
                j = 0
                while j < len(out):
                    k = rnd.randint(1, 1500)
                    conn.sendall(out[j:j + k])
                    j += k
            elif kind == "close":
                keep[0] = False
                conn.sendall(b"HTTP/1.0 200 OK\r\nServer: fj-test\r\n\r\n" + d)
            elif kind == "short":
                keep[0] = False
                conn.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: %d\r\n\r\n" % n + d[:n // 2])
            elif kind == "stall":
                conn.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: %d\r\n\r\n" % n + d[:n // 2])
                time.sleep(30)
            elif kind == "slow":
                conn.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: %d\r\n\r\n" % n)
                for i in range(0, n, 1000):
                    conn.sendall(d[i:i + 1000])
                    time.sleep(0.05)
            else:
                reply(conn, 404, b"", keep=keep[0])
            return
        if "s=slow" in target:
            SLOW[0] = True
            time.sleep(4)
            target = target.replace("s=slow", "s=")
        elif "?s=" in target:
            SLOW[0] = False
        status, body = lib.handle("GET", target)
        if SLOW[0] and target.startswith("/v2/get/") and status == 200:
            keep[0] = False
            conn.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: %d\r\nConnection: close\r\n\r\n" % len(body))
            for i in range(0, len(body), 1000):
                conn.sendall(body[i:i + 1000])
                time.sleep(0.05)
            return
        reply(conn, status, body, keep=keep[0])
    except OSError as e:
        log("%s error %s" % (addr[0], e))
    finally:
        try:
            if keep[0]:
                # HTTP/1.1 keep-alive as nginx does it: the connection stays open after a reply
                # with a length (or chunked) until the client closes it (or 15 s)
                conn.settimeout(15)
                while conn.recv(4096):
                    pass
            elif os.environ.get("LINGER"):
                # Test: the server's close at once after the reply, then wait for the client
                conn.shutdown(socket.SHUT_WR)
                conn.settimeout(10)
                while conn.recv(4096):
                    pass
        except OSError:
            pass
        try:
            conn.close()
        except OSError:
            pass


def main(argv):
    port = int(argv[1]) if len(argv) > 1 else 8790
    root = argv[2] if len(argv) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "lib")
    lib = TestLibrary(root)
    lib.scan(force=True)
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("0.0.0.0", port))
    s.listen(8)

    def log(m):
        print(time.strftime("%H:%M:%S"), m, flush=True)

    log("port %d library %s (%d files)" % (port, root, len(lib.entries)))
    while True:
        c, a = s.accept()
        threading.Thread(target=serve, args=(lib, c, a, log), daemon=True).start()


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "crc":
        d = data(int(sys.argv[2]))
        print(len(d), "%08x" % zlib.crc32(d))
    else:
        main(sys.argv)
