#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
"""The file lists of the menu on the board (Next image), by injected keys of a USB keyboard (the
same path as a real one: hidkey puts the HID usage into the keyboard report):

  1. the list of /zxspectrum/nex (a small folder): PgUp at the top and PgDn at the end stay there,
     two PgDn from the top stop at the last entry, PgDn then PgUp comes back (the index wrapped
     before: the cursor went a few lines the wrong way);
  2. the biggest folder (/zxspectrum/nex/all, 255 entries): Enter opens it; "5" (refresh) makes its
     .dcache again: the board must not restart, the list must be made once (no key repeat after
     it), sorted, in a few seconds, with no temporary files left; opening it again is fast; the
     same page keys at both ends; Home and End;
  3. a letter (L) jumps to the first entry with that letter; Enter loads it.

It starts with a reboot of the board (the menu then opens at its first page). It never sends the
digit 1 (DEL in the lists); "5" only in a file list. Run: menucheck.py [folder name, default all]
The folder is /zxspectrum/nex/<name>, a big one (a few hundred .nex files, one of them starting
with L); /zxspectrum/nex holds about 20 entries, the first of them that folder. Needs pyserial
and tools/jamctl.py; the board runs the Next image (next-jam-5 or later for the "dcache" figures).
"""
import os
import re
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools'))
import jamctl  # noqa: E402
from jamctl import Jam  # noqa: E402

GAP = 0.35
FAILS = []


def check(ok, what):
    print('%s %s' % ('PASS' if ok else 'FAIL', what), flush=True)
    if not ok:
        FAILS.append(what)


class Board:
    def __init__(self):
        self.j = Jam(timeout=30)

    def status(self):
        return self.j.cmd('status')

    def field(self, name):
        for l in self.status():
            if l.startswith(name):
                return l
        return ''

    def uptime(self):
        m = re.search(r'uptime_ms (\d+)', self.field('free_ram'))
        return int(m.group(1)) if m else -1

    def dcache(self):
        # (an image before next5 has no "dcache": all zero then)
        try:
            l = self.j.cmd('dcache')[0]
        except RuntimeError:
            return dict(made=0, entries=0, reads=0, ms=0, ok=0, too_big=0, feed_ended=0)
        return dict(zip(l.split()[1::2], [int(v) for v in l.split()[2::2]]))

    def again(self):
        # After the board went away (a restart): wait and connect again
        for _ in range(40):
            time.sleep(1)
            try:
                self.j = Jam(timeout=30)
                self.status()
                return
            except Exception:
                pass
        raise RuntimeError('the board does not come back')

    def tap(self, name, wait=GAP):
        if name == '1':
            raise RuntimeError('1 is DEL in the lists: never sent')
        self.j.cmd('hidkey %d tap' % jamctl.key_usage(name))
        time.sleep(wait)

    def shown(self):
        return self.field('menu ').split()[1:2] == ['shown']

    def lst(self):
        # The rows of the list only (the lines above show the supply voltage, which changes)
        w, h, rows = self.j.dump()
        return tuple(tuple(r) for r in rows[95:245])

    def reboot(self):
        try:
            self.j.cmd('reboot')
        except Exception:
            pass
        time.sleep(17)
        for _ in range(20):
            try:
                self.j = Jam(timeout=30)
                self.status()
                return
            except Exception:
                time.sleep(1)
        raise RuntimeError('the board does not answer after the reboot')


def ends(b, where):
    b.tap('home')
    top = b.lst()
    b.tap('pageup')
    check(b.lst() == top, '%s: PgUp at the first entry stays there' % where)
    b.tap('pagedown')
    b.tap('pageup')
    check(b.lst() == top, '%s: PgDn then PgUp comes back to the first entry' % where)
    b.tap('end')
    last = b.lst()
    check(last != top, '%s: End moves to the last entry' % where)
    b.tap('pagedown')
    check(b.lst() == last, '%s: PgDn at the last entry stays there' % where)
    return top, last


def main(argv):
    folder = argv[0] if argv else 'all'
    b = Board()
    b.reboot()
    start = b.field('last_start')
    if b.shown():
        b.tap('esc')
    b.tap('f1', 0.8)
    check(b.shown(), 'the menu opens with F1')
    b.tap('n', 1.0)

    # 1. the small folder (its first entry is the folder 'all', the rest are .nex files)
    top, last = ends(b, 'nex list')
    b.tap('home')
    b.tap('pagedown')
    b.tap('pagedown')
    check(b.lst() == last, 'nex list: two PgDn in 21 entries stop at the last one')

    # 2. the biggest folder: open it, make its list again, open it again. The cursor goes to it by
    # its letter ('all' is the only entry with an a; an image before next5 has no Home key)
    b.tap('a')
    t = time.time()
    b.tap('enter', 0)
    open1 = time.time() - t
    time.sleep(1)
    before = b.dcache()
    up0 = b.uptime()
    t = time.time()
    try:
        b.j.cmd('hidkey %d tap' % jamctl.key_usage('5'))     # refresh (5): only in a file list
    except Exception as e:
        print('no answer to the key (%s): waiting for the board' % str(e)[:40])
        b.again()
    made_s = time.time() - t
    time.sleep(2)
    d = b.dcache()
    up1 = b.uptime()
    print('dcache %s; the key took %.2f s' % (d, made_s))
    restarted = not (up1 > up0 and b.field('last_start') == start)
    check(not restarted, '%s: no restart while the list is made' % folder)
    if restarted:
        print('last_start: %s' % b.field('last_start'))
        print('%d failed (stopped: the board restarted)' % len(FAILS))
        return 1
    check(d['made'] == before['made'] + 1, '%s: the list is made once (no key repeat after it)' % folder)
    check(d['ok'] == 1 and d['too_big'] == 0 and d['feed_ended'] == 0, '%s: sorted, within the time it may feed the watchdog' % folder)
    check(d['ms'] < 5000, '%s: made in %d ms (under 5 s)' % (folder, d['ms']))
    names = b.j.cmd('ls /zxspectrum/nex/%s' % folder)
    dc = [l for l in names if l.endswith(' .dcache')]
    n = len([l for l in names if l[:2] in ('F ', 'D ') and not l.split(' ', 2)[2].startswith('.')])
    check(any(l.split(' ', 2)[2] in ('.dcache.tmp', '.dcache.srt') for l in names) is False, '%s: no temporary files left' % folder)
    check(len(dc) == 1 and int(dc[0].split()[1]) == n * 288, '%s: .dcache holds all %d entries' % (folder, n))
    hl = b.field('hang ')
    print('stack: %s' % b.field('stack used'))
    top2, last2 = ends(b, folder)
    b.tap('esc', 0.8)
    t = time.time()
    b.tap('enter', 0)
    open2 = time.time() - t
    time.sleep(1)
    check(b.dcache()['made'] == d['made'], '%s: opened again from its .dcache (%.2f s, first open %.2f s)' % (folder, open2, open1))
    check(open2 < 1.5, '%s: opening it again is fast' % folder)

    # 3. a letter jumps, Enter loads (the folder needs a .nex whose name starts with L)
    b.tap('home')
    b.tap('l')
    b.tap('enter', 6)
    check(not b.shown() and b.field('last_start') == start, 'L then Enter loads a game, no restart')
    check(b.field('hang ') == hl, 'no new hang note')
    b.j.cmd('reset 128')
    print('%d failed' % len(FAILS))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
