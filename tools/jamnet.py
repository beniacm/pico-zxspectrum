#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
"""Network commands on the Fruit Jam control port, with a long timeout.

    jamnet.py [-t secs] [-show] <command words...>     e.g.  jamnet.py dl search dizzy

The answer is printed with network names hidden ("ssid <name>" and the names of a scan),
so the output can be kept in logs. -show prints them. Never put a password on the command line
of a script that is kept: "wifi join" is typed by hand once, with "save".
"""
import re
import sys
import time

sys.path.insert(0, __import__('os').path.dirname(__file__))
from jamctl import Jam  # noqa: E402


def hide(line):
    line = re.sub(r'\bssid \S+', 'ssid <network>', line)
    m = re.match(r'^net (-?\d+) (.*)$', line)
    if m:
        line = 'net %s <network, %d characters>' % (m.group(1), len(m.group(2)))
    return line


def main(argv):
    t = 60
    show = False
    while argv and argv[0].startswith('-'):
        if argv[0] == '-t':
            t = float(argv[1])
            argv = argv[2:]
        elif argv[0] == '-show':
            show = True
            argv = argv[1:]
        else:
            break
    text = ' '.join(argv)
    if text.startswith('wifi join'):
        sys.exit('type "wifi join" by hand (jamctl.py), it is not run from here')
    j = Jam(timeout=t)
    t0 = time.time()
    j.s.write((text + '\n').encode())
    rc = 0
    while True:
        l = j.line()
        print(l if show else hide(l))
        if l == 'OK':
            break
        if l.startswith('ERR'):
            rc = 1
            break
    print('# %.2f s' % (time.time() - t0))
    return rc


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
