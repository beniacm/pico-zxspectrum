#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
"""Make the test files of test/net (folder lib): small .tap files written here (no games), a .dsk and a .zip.

    maketaps.py [folder]
"""
import os
import sys


def block(flag, data):
    b = bytes([flag]) + data
    x = 0
    for c in b:
        x ^= c
    b += bytes([x])
    return len(b).to_bytes(2, "little") + b


def header(kind, name, length, p1, p2):
    n = name.encode()[:10].ljust(10, b" ")
    return block(0, bytes([kind]) + n + length.to_bytes(2, "little") + p1.to_bytes(2, "little") + p2.to_bytes(2, "little"))


def basic(lines):
    out = b""
    for num, body in lines:
        b = body + b"\r"
        out += num.to_bytes(2, "big") + len(b).to_bytes(2, "little") + b
    return out


def program(name, text):
    # 10 PRINT "text": 20 GO TO 20 is not needed; PRINT is token 0xf5
    prog = basic([(10, b"\xf5\"" + text.encode() + b"\"")])
    return header(0, name, len(prog), 10, len(prog)) + block(0xff, prog)


def code(name, n, start=32768):
    d = bytes((i * 7 + (i >> 8)) & 0xff for i in range(n))
    return header(3, name, n, start, 32768) + block(0xff, d)


def main(argv):
    root = argv[1] if len(argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "lib")
    os.makedirs(root, exist_ok=True)
    files = {
        "Hello Jam (2026)(Test)[48K].tap": program("hellojam", "HELLO FROM THE PC"),
        "Jam Test Big (2026)(Test)[128K].tap": program("bigtest", "BIG TEST") + code("bigcode", 48000),
        "Jam Test Small (2026)(Test).tap": program("small", "SMALL"),
    }
    # Types the emulator cannot load (shown in [brackets] and only saved, step 6): the start of a
    # disk image, and a .zip with a file of 1024 bytes
    files["Jam Test Disk (2026)(Test).dsk"] = b"MV - CPCEMU Disk-File\r\n".ljust(1023, b"\0")
    for name, b in files.items():
        with open(os.path.join(root, name), "wb") as f:
            f.write(b)
        print(len(b), name)
    import zipfile
    name = "Jam Test Packed (2026)(Test).zip"
    with zipfile.ZipFile(os.path.join(root, name), "w", zipfile.ZIP_STORED) as z:
        z.writestr(zipfile.ZipInfo("JamTestPacked.tap", (2026, 1, 1, 0, 0, 0)), bytes(range(256)) * 4)
    print(os.path.getsize(os.path.join(root, name)), name)


if __name__ == "__main__":
    main(sys.argv)
