#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
"""mkboard.py <FruitJamControl.cpp> <out.inc>: the parts of the control port that board.cpp runs,
taken from the source of the image as they are (the output, the transfers, the WiFi commands, the
poll). Of the commands of fj_command only some are kept: the others need the emulator."""
import re
import sys

s = open(sys.argv[1]).read()


def part(a, b):
    i = s.index(a)
    return s[i:s.index(b, i)]


def command():
    """fj_command with these commands only."""
    f = part('static void fj_command(char* s) {', '\n}\n') + '\n'
    out = f[:f.index('  if (!strcmp(cmd, "help")')]
    first = True
    for name in ('upload', 'wifi', 'dl', 'remote', 'download', 'mkdir', 'rm', 'ls', 'dump', 'zxkey', 'bootsel', 'reboot'):
        i = f.index('  else if (!strcmp(cmd, "%s"))' % name)
        b = f[i:]
        j = re.search(r'\n  else |\n#endif\n  else |\n#if[^\n]*\n  else |\n#ifdef[^\n]*\n  else ', b[7:])
        b = b[:j.start() + 7]
        out += (b.replace('  else if', '  if', 1) if first else b) + '\n'
        first = False
    return out + '  else if (!strcmp(cmd, "status")) { test_status(); fj_ok(); }\n  else fj_err("unknown command, try help");\n}\n'


o = part('#if FJ_WIFI\n// Who the command came from', '// Byte o (0 to 0x3fff)')
o += part('static uint32_t fj_buf_n;', 'static uint32_t fj_hex_bytes(')
o += part('static void fj_cmd_ls(', 'static void fj_cmd_peek(')
o += part('#if FJ_WIFI\n// ---- WiFi and downloads', 'static void fj_command(')
o += part('static void fj_cmd_zxkey(', 'static void fj_cmd_joy(')
o += command()
o += s[s.index('// ---- The transfers, a piece at a time'):]
open(sys.argv[2], 'w').write(o)
