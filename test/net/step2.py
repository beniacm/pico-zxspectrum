#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
"""The HTTP checks of the downloader on the board, against test/net/server.py on the PC.

    step2.py <pc address:port>

The board must have joined a network that reaches the PC (wifi.cfg, or the menu). Uses
tools/jamctl.py of this repository for the control port.
"""
import os
import re
import sys
import time
import zlib

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(here, '..', '..', 'tools'))
sys.path.insert(0, here)
from jamctl import Jam  # noqa: E402
from server import data  # noqa: E402

srv = sys.argv[1]
j = Jam(timeout=60)
# A hang record stays in the RAM until power-off: cleared first, so one from before is not counted here
j.cmd('hangclear')
fails = 0


def run(text):
    j.s.write((text + '\n').encode())
    out = []
    t0 = time.time()
    while True:
        l = j.line()
        out.append(l)
        if l == 'OK' or l.startswith('ERR'):
            return out, time.time() - t0


def get_line(out):
    for l in out:
        if l.startswith('get '):
            return dict(zip(l.split()[1::2], l.split()[2::2]))
    return {}


def check(name, ok, info):
    global fails
    fails += 0 if ok else 1
    print('%-34s %s  %s' % (name, 'PASS' if ok else 'FAIL', info))


def loops():
    out, _ = run('status')
    m = re.search(r'main_loops_per_second (\d+)', ' '.join(out))
    hang = [l for l in out if l.startswith('hang ')]
    return (int(m.group(1)) if m else -1), hang


# Bodies the PC knows
for kind, n in (('len', 100000), ('chunked', 100000), ('close', 50000), ('len', 0), ('chunked', 1)):
    out, t = run('wifi get %s /t/%s/%d' % (srv, kind, n))
    g = get_line(out)
    want = '%08x' % zlib.crc32(data(n))
    check('%s %d' % (kind, n), out[-1] == 'OK' and g.get('bytes') == str(n) and g.get('crc') == want,
          'bytes %s crc %s want %s chunked %s %.2f s' % (g.get('bytes'), g.get('crc'), want, g.get('chunked'), t))

# Errors
for name, text, why in (
        ('short body', 'wifi get %s /t/short/20000' % srv, 'closed too early'),
        ('404', 'wifi get %s /t/404' % srv, 'did not send'),
        ('stall 15 s', 'wifi get %s /t/stall/20000' % srv, 'no data'),
        ('no such host', 'wifi get no-such-host.invalid /x', 'cannot find'),
        ('closed port', 'wifi get %s:8799 /x' % srv.split(':')[0], 'cannot connect'),
        ('no route', 'wifi get 10.255.255.1 /x', 'cannot connect'),
):
    out, t = run(text)
    check(name, out[-1].startswith('ERR') and why in out[-1], '%s (%.1f s)' % (out[-1], t))
    lp, hang = loops()
    check('  main loop after ' + name, lp > 0 and not hang, 'loops/s %d %s' % (lp, hang))

# To the card, then back over the port
n = 60000
out, t = run('wifi get %s /t/chunked/%d /zxspectrum/downloads/t60k.bin' % (srv, n))
g = get_line(out)
out2, _ = run('ls /zxspectrum/downloads')
names = [l.split()[2] for l in out2 if l.startswith('F ')]
saved = [x for x in names if x.startswith('t60k')]
ok = out[-1] == 'OK' and saved
if ok:
    b = j.download('/zxspectrum/downloads/' + saved[-1])
    ok = b == data(n)
check('to the card %d' % n, bool(ok), 'saved %s (%.2f s)' % (saved[-1:] if saved else None, t))

# A failing download leaves no file
before = set(names)
out, t = run('wifi get %s /t/short/30000 /zxspectrum/downloads/tshort.bin' % srv)
out2, _ = run('ls /zxspectrum/downloads')
after = set(l.split()[2] for l in out2 if l.startswith('F '))
check('partial file removed', out[-1].startswith('ERR') and after == before, '%s new %s' % (out[-1], sorted(after - before)))

print('fails', fails)
sys.exit(1 if fails else 0)
