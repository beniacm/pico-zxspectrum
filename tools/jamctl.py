#!/usr/bin/python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
"""jamctl: control the ZX Spectrum emulator on the Adafruit Fruit Jam over its USB-C serial port.

The board shows up as USB id 2e8a:0009; only that serial port is opened.
Needs pyserial. PNG files are written with zlib only (no other modules).

Examples
  jamctl.py status
  jamctl.py type "10 PRINT \"HELLO\"\n"          (typed on the Spectrum keyboard, see the escapes below)
  jamctl.py key f1 tap | key esc | key a down | key a up
  jamctl.py pad "left fire" 2                   (hold left and fire for 2 seconds)
  jamctl.py pad raw 7f 7f 00 80 80 0f 00 00     (a DragonRise report, through the same path as a real pad)
  jamctl.py upload game.tap /zxspectrum/tapes/game.tap
  jamctl.py download /zxspectrum/fruitjam.cfg out.cfg
  jamctl.py dump screen.png
  jamctl.py load /zxspectrum/tapes/game.tap
  jamctl.py cmd "peek 0x5c00 16"                (any control port command)
Escapes in typed text: \\n ENTER, \\b DELETE, \\e EDIT, \\g GRAPHICS, \\x EXTEND MODE, \\k BREAK,
  \\c CAPS LOCK, \\L \\D \\U \\R cursor left, down, up, right, \\w a short pause, \\" and \\\\ themselves.
Several commands can be given in one call, split by "--":
  jamctl.py reset 48 -- wait 3 -- type "PRINT 1\n" -- wait 2 -- dump a.png

Over WiFi instead of USB (switched on on the board first, see docs/next/fruitjam.md):
  jamctl.py --host 192.0.2.10 status            (or --host ADDRESS:PORT; the port is 2350 if not given)
There is no password: while it is on, everybody in the same network can do this.
"""

import glob
import os
import socket
import struct
import sys
import time
import zlib

USB_ID = ('2e8a', '0009')

# USB HID usage codes of the keys of a PC keyboard
HID_KEYS = {
    **{chr(ord('a') + i): 4 + i for i in range(26)},
    '1': 30, '2': 31, '3': 32, '4': 33, '5': 34, '6': 35, '7': 36, '8': 37, '9': 38, '0': 39,
    'enter': 40, 'return': 40, 'esc': 41, 'escape': 41, 'backspace': 42, 'tab': 43, 'space': 44,
    'minus': 45, 'equal': 46, 'leftbracket': 47, 'rightbracket': 48, 'backslash': 49,
    'semicolon': 51, 'quote': 52, 'grave': 53, 'comma': 54, 'period': 55, 'slash': 56, 'capslock': 57,
    **{'f%d' % (i + 1): 58 + i for i in range(12)},
    'printscreen': 70, 'scrolllock': 71, 'pause': 72, 'insert': 73, 'home': 74, 'pageup': 75,
    'delete': 76, 'end': 77, 'pagedown': 78, 'right': 79, 'left': 80, 'down': 81, 'up': 82,
}
# Modifier keys are bits of the first byte of the report
HID_MODS = {
    'lctrl': 0x01, 'ctrl': 0x01, 'lshift': 0x02, 'shift': 0x02, 'lalt': 0x04, 'alt': 0x04, 'lgui': 0x08,
    'rctrl': 0x10, 'rshift': 0x20, 'ralt': 0x40, 'altgr': 0x40, 'rgui': 0x80,
}


def find_port():
    for t in sorted(glob.glob('/sys/class/tty/ttyACM*')):
        d = os.path.realpath(t + '/device/..')
        try:
            vid = open(d + '/idVendor').read().strip()
            pid = open(d + '/idProduct').read().strip()
        except OSError:
            continue
        if (vid, pid) == USB_ID:
            return '/dev/' + os.path.basename(t)
    return None


REMOTE_PORT = 2350


class RemoteLink:
    """The control port over WiFi (src/fruitjam/FruitJamRemote.h): the calls of serial.Serial that
    Jam uses, on a TCP connection."""

    def __init__(self, host, timeout=10):
        # ADDRESS, ADDRESS:PORT or NAME:PORT
        name, _, port = host.partition(':')
        self.timeout = timeout
        self.buf = b''
        self.k = socket.create_connection((name, int(port) if port else REMOTE_PORT), timeout=10)
        self.k.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self.write(b'JAM-REMOTE 1\n')
        l = self.readline().decode(errors='replace').strip()
        if l != 'JAM-REMOTE 1 ready':
            self.close()
            raise RuntimeError(l if l.startswith('ERR') else 'no answer from the board (is the control over WiFi on?)')

    def write(self, data):
        # Not longer than a transfer may stand still on the board
        self.k.settimeout(20)
        self.k.sendall(data)

    def _more(self, end):
        left = end - time.monotonic()
        if left <= 0:
            return False
        self.k.settimeout(left)
        try:
            d = self.k.recv(65536)
        except socket.timeout:
            return False
        if not d:
            raise ConnectionError('the board closed the connection')
        self.buf += d
        return True

    def read(self, n):
        end = time.monotonic() + self.timeout
        while not self.buf and self._more(end):
            pass
        d, self.buf = self.buf[:n], self.buf[n:]
        return d

    def readline(self):
        end = time.monotonic() + self.timeout
        while b'\n' not in self.buf:
            if not self._more(end):
                return b''
        d, _, self.buf = self.buf.partition(b'\n')
        return d + b'\n'

    def reset_input_buffer(self):
        self.buf = b''

    def close(self):
        self.k.close()


def take_host(argv):
    """The host of --host ADDRESS[:PORT] at the start of argv (None without it) and the rest."""
    if argv and argv[0].startswith('--host='):
        return argv[0][7:], argv[1:]
    if argv and argv[0] == '--host':
        if len(argv) < 2:
            sys.exit('--host ADDRESS[:PORT]')
        return argv[1], argv[2:]
    return None, argv


class Jam:
    def __init__(self, port=None, timeout=10, host=None):
        if host:
            self.s = RemoteLink(host, timeout)
            return
        import serial   # (not needed over WiFi)
        port = port or find_port()
        if not port:
            sys.exit('no Fruit Jam found (USB id 2e8a:0009)')
        self.s = serial.Serial(port, 115200, timeout=timeout)
        time.sleep(0.05)
        self.s.reset_input_buffer()

    def line(self):
        b = self.s.readline()
        if not b:
            raise TimeoutError('no answer from the board')
        return b.decode(errors='replace').rstrip('\r\n')

    def cmd(self, text, echo=False):
        """Send one command line; return the lines of the answer. Raises on ERR."""
        self.s.write((text + '\n').encode())
        out = []
        while True:
            l = self.line()
            if l == 'OK':
                return out
            if l.startswith('ERR'):
                raise RuntimeError('%s: %s' % (text, l))
            out.append(l)
            if echo:
                print(l)

    def read_exact(self, n):
        b = bytearray()
        while len(b) < n:
            c = self.s.read(n - len(b))
            if not c:
                raise TimeoutError('the data stopped after %d of %d bytes' % (len(b), n))
            b += c
        return bytes(b)

    def read_data(self, n):
        """The data of a download or a dump. Ctrl-C and a timeout stop the transfer on the board too."""
        try:
            return self.read_exact(n)
        except (KeyboardInterrupt, TimeoutError):
            self.stop()
            raise

    def stop(self, wait=3):
        """Stop a transfer from the board (images since next-jam-18). True: the board has stopped."""
        old = self.s.timeout
        self.s.timeout = 0.2
        try:
            self.s.write(b'\x18\n')
            tail = b''
            end = time.monotonic() + wait
            while time.monotonic() < end:
                tail = (tail + self.s.read(4096))[-64:]
                if tail.endswith(b'\nERR transfer stopped\n'):
                    return True
            return False
        finally:
            self.s.timeout = old

    def upload(self, data, path):
        crc = zlib.crc32(data) & 0xffffffff
        self.s.write(('upload %s %d %08x\n' % (path, len(data), crc)).encode())
        l = self.line()
        if l != 'READY':
            raise RuntimeError(l)
        for i in range(0, len(data), 4096):
            self.s.write(data[i:i + 4096])
        out = []
        while True:
            l = self.line()
            if l == 'OK':
                return out
            if l.startswith('ERR'):
                raise RuntimeError(l)
            out.append(l)

    def download(self, path):
        self.s.write(('download %s\n' % path).encode())
        l = self.line()
        if not l.startswith('DATA '):
            raise RuntimeError(l)
        n = int(l.split()[1])
        data = self.read_data(n)
        self.line()  # The end of the data
        l = self.line()
        crc = int(l.split()[1], 16)
        if self.line() != 'OK':
            raise RuntimeError('no OK after the data')
        if crc != zlib.crc32(data) & 0xffffffff:
            raise RuntimeError('CRC does not match')
        return data

    def dump(self):
        """The picture that is sent to the screen: (width, height, list of rows of RGB333 values)."""
        self.s.write(b'dump\n')
        l = self.line()
        if not l.startswith('DUMP '):
            raise RuntimeError(l)
        w, h, _, n = l.split()[1:5]
        w, h, n = int(w), int(h), int(n)
        data = self.read_data(n)
        self.line()
        crc = int(self.line().split()[1], 16)
        if self.line() != 'OK':
            raise RuntimeError('no OK after the picture')
        if crc != zlib.crc32(data) & 0xffffffff:
            raise RuntimeError('CRC of the picture does not match')
        px = struct.unpack('<%dH' % (w * h), data)
        return w, h, [px[y * w:(y + 1) * w] for y in range(h)]


def c8(c):
    return (c << 5) | (c << 2) | (c >> 1)


def write_png(path, w, h, rows, scale_y=2):
    """RGB333 rows to a PNG file. Each line is shown twice on the screen, so it is written twice."""
    raw = bytearray()
    for r in rows:
        line = bytearray([0])
        for p in r:
            line += bytes((c8((p >> 6) & 7), c8((p >> 3) & 7), c8(p & 7)))
        for _ in range(scale_y):
            raw += line

    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h * scale_y, 8, 2, 0, 0, 0))
    png += chunk(b'IDAT', zlib.compress(bytes(raw), 9)) + chunk(b'IEND', b'')
    open(path, 'wb').write(png)


def key_usage(name):
    n = name.lower()
    if n in HID_KEYS:
        return HID_KEYS[n]
    if n.startswith('0x') or n.isdigit() and len(n) > 1:
        return int(n, 0)
    raise SystemExit('unknown key %s' % name)


def run(j, args):
    c = args[0]
    a = args[1:]
    if c == 'wait':
        time.sleep(float(a[0]))
    elif c == 'type':
        # The text goes as one quoted word; the board handles the escapes
        text = ' '.join(a).replace('"', '\\"')
        j.cmd('type "%s"' % text)
    elif c == 'typewait':
        # Type and wait until all of it has been typed
        text = ' '.join(a).replace('"', '\\"')
        j.cmd('type "%s"' % text)
        while True:
            st = j.cmd('status')
            pend = [l for l in st if l.startswith('type_pending')]
            if pend and pend[0].split()[1] == '0':
                break
            time.sleep(0.2)
    elif c == 'key':
        name = a[0].lower()
        how = a[1] if len(a) > 1 else 'tap'
        if name in HID_MODS:
            if how == 'tap':
                j.cmd('hidmod %d down' % HID_MODS[name])
                time.sleep(0.12)
                j.cmd('hidmod %d up' % HID_MODS[name])
            else:
                j.cmd('hidmod %d %s' % (HID_MODS[name], how))
        else:
            j.cmd('hidkey %d %s' % (key_usage(name), how))
    elif c == 'pad':
        if a and a[0] == 'raw':
            j.cmd('hid pad ' + ' '.join(a[1:]))
        else:
            pad = ''
            if a and a[0] in ('0', '1') and len(a) > 1 and not a[1].replace('.', '').isdigit():
                pad = 'pad %s ' % a[0]
                a = a[1:]
            names = '+'.join(a[0].split()) if a and a[0] else '0'
            secs = float(a[1]) if len(a) > 1 else 0.3
            j.cmd('joy %s%s %d' % (pad, names, int(secs * 1000)))
            time.sleep(secs)
    elif c == 'upload':
        data = open(a[0], 'rb').read()
        for l in j.upload(data, a[1]):
            print(l)
    elif c == 'download':
        data = j.download(a[0])
        if len(a) > 1:
            open(a[1], 'wb').write(data)
            print('%d bytes to %s' % (len(data), a[1]))
        else:
            sys.stdout.buffer.write(data)
    elif c == 'dump':
        w, h, rows = j.dump()
        out = a[0] if a else 'dump.png'
        write_png(out, w, h, rows)
        print('%dx%d to %s' % (w, h, out))
    elif c == 'cmd':
        j.cmd(' '.join(a), echo=True)
    else:
        # Any other command goes to the board as it is
        line = ' '.join(args)
        j.cmd(line, echo=True)


def main():
    host, argv = take_host(sys.argv[1:])
    if not argv or argv[0] in ('-h', '--help'):
        print(__doc__)
        return
    groups, cur = [], []
    for x in argv:
        if x == '--':
            if cur:
                groups.append(cur)
            cur = []
        else:
            cur.append(x)
    if cur:
        groups.append(cur)
    try:
        j = Jam(host=host)
    except (OSError, RuntimeError) as e:
        sys.exit('no connection: %s' % e)
    for g in groups:
        run(j, g)


if __name__ == '__main__':
    try:
        main()
    except KeyboardInterrupt:
        sys.exit('stopped')
