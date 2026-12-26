#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
"""remote_test.py <build folder> [web|quick]: the control port over WiFi, from the PC's tool
(tools/jamctl.py) to the code of the image (board.cpp), on 127.0.0.1. Needs pyserial for the USB
side. All names and addresses are made up."""
import atexit
import importlib.util
import os
import random
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time
import zlib
from urllib.parse import quote

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
T = os.path.abspath(sys.argv[1])
WEB = sys.argv[2:] == ['web']      # only the part of the browser
QUICK = sys.argv[2:] == ['quick']  # only the slow card and the error bytes
spec = importlib.util.spec_from_file_location('jamctl', os.path.join(HERE, '../../tools/jamctl.py'))
J = importlib.util.module_from_spec(spec)
spec.loader.exec_module(J)
bad = good = 0


def check(ok, what):
    global bad, good
    if ok:
        good += 1
    else:
        bad += 1
    print('%s %s' % ('ok  ' if ok else 'FAIL', what), flush=True)


def fails(f, text=''):
    """The text of the error f ends with; '' when it does not fail."""
    try:
        f()
    except (RuntimeError, OSError, TimeoutError) as e:
        return str(e) or type(e).__name__
    return ''


def free_port():
    s = socket.socket()
    s.bind(('127.0.0.1', 0))
    p = s.getsockname()[1]
    s.close()
    return p


class Board:
    def __init__(self, cfg='remote=on\nport=%d\nhttp=0\n', **env):
        self.port = free_port()
        self.dir = tempfile.mkdtemp(dir=T)
        os.mkdir(self.dir + '/zxspectrum')
        if cfg is not None:
            self.put('remote.cfg', (cfg % self.port) if '%' in cfg else cfg)
        self.put('wifi.cfg', 'ssid=MyNetwork\npass=my-network-password\n')
        e = dict(os.environ, **{k: str(v) for k, v in env.items()})
        self.p = subprocess.Popen([T + '/board', self.dir], stdout=subprocess.PIPE, text=True, env=e)
        atexit.register(self.p.kill)   # (when a test ends with an error)
        self.tty = self.p.stdout.readline().strip()

    def menu(self):
        """The lines of the menu so far ('' when the board has not written one)."""
        try:
            with open(self.dir + '/menu.txt') as f:
                return f.read()
        except FileNotFoundError:
            return ''

    def put(self, name, data):
        with open('%s/zxspectrum/%s' % (self.dir, name), 'wb') as f:
            f.write(data.encode() if isinstance(data, str) else data)

    def get(self, name):
        with open('%s/zxspectrum/%s' % (self.dir, name), 'rb') as f:
            return f.read()

    def usb(self, timeout=10):
        return J.Jam(self.tty, timeout=timeout)

    def far(self, timeout=10, wait=8):
        """A session, once the board listens."""
        end = time.monotonic() + wait
        while True:
            try:
                return J.Jam(host='127.0.0.1:%d' % self.port, timeout=timeout)
            except ConnectionError:   # (not listening yet, or a restart while it connected)
                if time.monotonic() > end:
                    raise
                time.sleep(0.05)

    def raw(self):
        return socket.create_connection(('127.0.0.1', self.port), timeout=8)

    def end(self):
        self.p.send_signal(signal.SIGTERM)
        out = self.p.stdout.read().strip()
        rc = self.p.wait(20)
        check(rc == 0, 'the board ends well (%d): %s' % (rc, out))
        return out


def until(f, secs=8):
    end = time.monotonic() + secs
    while time.monotonic() < end:
        if f():
            return True
        time.sleep(0.05)
    return False


def connect():
    b = Board()
    u = b.usb()
    check(until(lambda: '192.0.2.10:%d' % b.port in u.cmd('remote')[0]), 'remote says the address and port')
    j = b.far()
    check(len(j.cmd('status')) == 31, 'a session, status')
    check('session open' in u.cmd('remote')[0], 'USB works at the same time and sees the session')
    k = b.far()
    check(len(k.cmd('status')) == 31, 'a new connection takes the place of an idle one')
    check(fails(lambda: j.cmd('status')) != '', 'the old one is closed')
    k.s.close()
    check(until(lambda: 'session none' in u.cmd('remote')[0]), 'a closed session is seen')
    # What is not the program
    for name, text in (('a page of a browser', b'POST / HTTP/1.1\r\nHost: 192.0.2.10\r\n\r\nJAM-REMOTE 1\nmkdir /zxspectrum/web\n'),
                       ('a long line', b'x' * 500), ('another version', b'JAM-REMOTE 2\n'), ('an empty line', b'\n')):
        s = b.raw()
        s.sendall(text)
        d = b''
        try:
            while True:
                x = s.recv(1000)
                if not x:
                    break
                d += x
        except ConnectionResetError:
            pass
        except socket.timeout:
            d = b'timeout'
        check((d == b'' or d.startswith(b'ERR')) and not os.path.exists(b.dir + '/zxspectrum/web'), '%s: closed (%r)' % (name, d[:48]))
        s.close()
    s = b.raw()
    t0 = time.monotonic()
    check(s.recv(100) == b'' and 4 < time.monotonic() - t0 < 7, 'a connection that says nothing is closed after 5 s')
    s.close()
    # As from nc: all at once, with CR LF
    s = b.raw()
    s.sendall(b'JAM-REMOTE 1\r\nmkdir /zxspectrum/nc\r\nls /zxspectrum/nc\r\n')
    d = b''
    while d.count(b'OK\n') < 2:
        d += s.recv(1000)
    check(d == b'JAM-REMOTE 1 ready\nOK\nOK\n', 'lines sent at once: %r' % d)
    s.close()
    s = b.raw()
    s.sendall(b'JAM-REMOTE 1\nmkdir /zxspectrum/last\n')
    s.shutdown(socket.SHUT_WR)
    check(until(lambda: os.path.exists(b.dir + '/zxspectrum/last')), 'the last line of a PC that closes is done')
    s.close()
    j = b.far()
    j.s.write(b'z' * 3000)
    l = j.s.readline()
    check(l == b'ERR line too long\n' and fails(lambda: j.s.readline() or 1 / 0) != '', 'an endless line ends the session: %r' % l)
    j = b.far()
    j.s.write(b'mkdir "/zxspectrum/' + b'a' * 610 + b'"\n')
    check(j.line() in ('OK', 'ERR cannot'), 'a line of 630 characters')
    j.s.close()
    u.s.close()
    b.end()


def refused():
    b = Board()
    j = b.far()
    u = b.usb()
    for c in ('wifi join MyNetwork x', 'wifi join', 'wifi leave', 'wifi abort', 'wifi scan', '"wifi" "scan"', 'wifi raw', 'wifi pins',
              'bootsel', '"bootsel"', 'rm "/zxspectrum/wifi.cfg."', 'upload /zxspectrum/WIFI.CFG/ 5 00000000',
              'upload "/zxspectrum\\\\wifi.cfg" 5 00000000', 'upload "/zxspectrum/x\\\\wifi.cfg" 5 00000000'):
        e = fails(lambda: j.cmd(c))
        check('ERR not over WiFi' in e or 'only inside' in e, 'over WiFi: %s' % e)
    for q in (j, u):
        for n in ('wifi.cfg', 'WiFi.CFG', 'wifi.cfg.', 'wifi.cfg . ', 'wifi.cfg/', 'wifi.cfg//', 'x/../wifi.cfg'):
            e = fails(lambda: q.download('"/zxspectrum/%s"' % n))
            check('private' in e, 'download %s (%s): %s' % (n, 'WiFi' if q is j else 'USB', e))
        e = fails(lambda: q.download('"/zxspectrum\\\\wifi.cfg"'))
        check('private' in e, 'download with \\: %s' % e)
        e = fails(lambda: q.download('0:wifi.cfg'))
        check('private' in e, 'download 0:wifi.cfg: %s' % e)
    s = j.cmd('wifi status')[0]
    check('MyNetwork' not in s and 'not shown' in s, 'wifi status over WiFi: %s' % s)
    check('MyNetwork' in u.cmd('wifi status')[0], 'wifi status over USB has the name')
    check(b.get('wifi.cfg').startswith(b'ssid='), 'wifi.cfg is as it was')
    u.upload(b'ssid=MyNetwork\npass=x\n', '/zxspectrum/wifi.cfg')
    check(b.get('wifi.cfg') == b'ssid=MyNetwork\npass=x\n', 'USB can write wifi.cfg')
    check(j.cmd('remote off') != [], 'remote off over WiFi is answered')
    check(fails(lambda: j.cmd('status')) != '', '... and the session ends')
    check(fails(lambda: b.far()) != '', '... and nobody comes in')
    check('(not saved)' in u.cmd('remote')[0] and b'remote=on' in b.get('remote.cfg'), '... for this run only')
    u.cmd('remote on')
    j = b.far()
    check(len(j.cmd('status')) == 31, 'remote on (USB): in again')
    j.cmd('reboot')
    check(True, 'reboot is answered before the restart')
    j = b.far()
    check(j.cmd('status')[-1] == 'restarts 1', 'after the restart the port listens again')
    u.cmd('remote off save')
    check(b.get('remote.cfg') == b'remote=off\nport=%d\nhttp=0\n' % b.port, 'remote off save writes remote.cfg')
    b.end()
    # Off: nothing listens
    for cfg, what in ((None, 'no remote.cfg'), ('port=1\n', 'no remote= line'), ('remote=off\n', 'remote=off')):
        b = Board(cfg)
        time.sleep(3.5)
        u = b.usb()
        r = u.cmd('remote')[0]
        check('remote off' in r, '%s: %s' % (what, r))
        if cfg is None:
            u.cmd('remote on %d save' % b.port)
            check(len(b.far().cmd('status')) == 31, 'remote on <port>: a session')
            check(b.get('remote.cfg') == b'remote=on\nport=%d\nhttp=80\n' % b.port, '... and save')
            b.end()
        else:
            check(' avail 0 ' in b.end(), '%s: no listener, nothing asked of the ESP' % what)


def transfers(name, size=36 << 20, **env):
    b = Board(**env)
    u = b.usb()
    j = b.far(timeout=20)
    rnd = random.Random(2)
    big = rnd.randbytes(size)
    b.put('big.bin', big)
    t0 = time.monotonic()
    check(j.download('/zxspectrum/big.bin') == big, '%s: a download of %d bytes, %.1f s' % (name, size, time.monotonic() - t0))
    lost = 0
    for n in (0, 1, 2, 3, 4095, 4096, 4097, 8193, 100001, 3 << 20):
        d = big[:n]
        for t in range(1, 6):
            try:
                j.upload(d, '/zxspectrum/up/f%d.bin' % n)
                break
            except (RuntimeError, OSError, TimeoutError) as e:
                lost += 1
                check(b.get('up/f%d.bin' % n) == b'', '%s: an upload that failed (%s) leaves an empty file' % (name, e))
                j.s.close()
                j = b.far(timeout=20)
        check(b.get('up/f%d.bin' % n) == d, '%s: an upload of %d bytes, try %d' % (name, n, t))
    w, h, rows = j.dump()
    check((w, h) == (720, 288) and rows[3][5] == (5 * 3) & 511, '%s: a dump' % name)
    # Both links at once
    stop = []
    err = []

    def usb():
        while not stop:
            if len(u.cmd('status')) != 31:
                err.append('status')
            u.upload(big[:5000], '/zxspectrum/u.bin')
            if u.download('/zxspectrum/u.bin') != big[:5000]:
                err.append('data')
            n[0] += 1
    n = [0]
    th = threading.Thread(target=usb)
    th.start()
    for i in range(8):
        d = big[i * 1000:i * 1000 + 300000]
        for _ in range(5):
            try:
                j.upload(d, '/zxspectrum/w.bin')
                break
            except (RuntimeError, OSError, TimeoutError):
                lost += 1
                j.s.close()
                j = b.far(timeout=20)
        if j.download('/zxspectrum/w.bin') != d or len(j.cmd('status')) != 31:
            err.append('far')
    stop.append(1)
    th.join()
    check(not err and n[0] > 3, '%s: USB (%d rounds) and WiFi at the same time %s' % (name, n[0], err))
    j.s.close()
    u.s.close()
    b.end()
    return lost


def dropped():
    b = Board()
    u = b.usb()
    b.put('big.bin', os.urandom(8 << 20))
    # The PC goes in the middle of a download, with and without reading on
    for how in ('closed', 'reset'):
        j = b.far()
        j.s.write(b'download /zxspectrum/big.bin\n')
        j.line()
        j.read_exact(100000)
        if how == 'reset':
            j.s.k.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, b'\1\0\0\0\0\0\0\0')
        j.s.close()
        t0 = time.monotonic()
        check(len(u.cmd('status')) == 31, 'a download %s by the PC: USB answers after %.1f s' % (how, time.monotonic() - t0))
        j = b.far()
        check(len(j.cmd('status')) == 31, '... and a new session')
        j.s.close()
    # ... of an upload
    j = b.far()
    j.s.write(b'upload /zxspectrum/part.bin 1000000 12345678\n')
    check(j.line() == 'READY', 'an upload starts')
    j.s.write(b'x' * 300000)
    j.s.close()
    t0 = time.monotonic()
    check(len(u.cmd('status')) == 31 and time.monotonic() - t0 < 2.5, '... the PC goes: USB answers after %.1f s' % (time.monotonic() - t0))
    check(b.get('part.bin') == b'', '... the part that came is not left as the file')
    # An upload that stands still
    j = b.far()
    j.s.write(b'upload /zxspectrum/part.bin 1000 12345678\n')
    j.line()
    j.s.write(b'x' * 500)
    check(j.line() == 'ERR upload timed out', 'an upload that stands still ends')
    check(fails(lambda: j.s.readline() or 1 / 0) != '', '... with its session')
    # The WiFi goes in the middle, and comes back
    j = b.far()
    j.s.write(b'download /zxspectrum/big.bin\n')
    j.line()
    b.p.send_signal(signal.SIGUSR1)
    time.sleep(1)
    b.p.send_signal(signal.SIGUSR1)
    j.s.close()
    j = b.far()
    check(len(j.cmd('status')) == 31, 'the WiFi went and came back: a new session')
    # The ESP is reset: the listener is made again
    b.p.send_signal(signal.SIGUSR2)
    time.sleep(0.5)
    check(fails(lambda: j.cmd('status')) != '', 'the ESP was reset: the session is gone')
    j = b.far(wait=15)
    check(len(j.cmd('status')) == 31, '... and the port listens again')
    # Ctrl-C (the stop byte)
    j.s.write(b'download /zxspectrum/big.bin\n')
    j.line()
    j.read_exact(50000)
    t0 = time.monotonic()
    check(j.stop() and len(j.cmd('status')) == 31, 'a stopped download: status after %.1f s, same session' % (time.monotonic() - t0))
    # The PC does not read for 13 s
    j.s.write(b'download /zxspectrum/big.bin\n')
    j.line()
    time.sleep(13)
    t0 = time.monotonic()
    check(len(u.cmd('status')) == 31, 'a PC that does not read: ended after at most 13 s (USB waits %.1f s more)' % (time.monotonic() - t0))
    j.s.close()
    # Someone else while a transfer runs
    j = b.far()
    j.s.write(b'download /zxspectrum/big.bin\n')
    j.line()
    e = []
    th = threading.Thread(target=lambda: e.append(fails(lambda: b.far())))
    th.start()
    d = j.read_exact(8 << 20)
    th.join()
    check('ERR busy' in e[0], 'a second connection during a transfer is told so: %r' % e)
    check(len(d) == 8 << 20, '... and the transfer goes on to its end')
    b.end()


def jobs():
    """Jobs of the network from a session, and the end of the session while one runs."""
    web = socket.socket()
    web.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    web.bind(('127.0.0.1', 0))
    web.listen(4)
    port = web.getsockname()[1]
    body = random.Random(3).randbytes(400000)

    def serve():
        while True:
            try:
                c, _ = web.accept()
            except OSError:
                return
            q = b''
            while b'\r\n\r\n' not in q:
                q += c.recv(2000)
            try:
                if b'/slow' in q:
                    c.sendall(b'HTTP/1.1 200 OK\r\nContent-Length: 1000\r\n\r\nabc')
                    held.append(c)
                    continue
                c.sendall(b'HTTP/1.1 200 OK\r\nContent-Length: %d\r\n\r\n' % len(body) + body)
            except OSError:
                pass
            c.close()
    held = []
    threading.Thread(target=serve, daemon=True).start()
    b = Board()
    j = b.far()
    u = b.usb()
    r = j.cmd('wifi get 127.0.0.1:%d /f /zxspectrum/got.bin' % port)
    check(any('bytes 400000' in l for l in r) and b.get('got.bin') == body, 'wifi get from a session')
    j.s.write(b'wifi get 127.0.0.1:%d /slow\n' % port)
    check(until(lambda: held), 'a slow one runs')
    check('ERR busy' in fails(lambda: u.cmd('status')), 'USB is told that the network is busy')
    j.s.write(b'\x18')
    l = j.line()
    while l.startswith('get '):
        l = j.line()
    check(l == 'ERR stopped', 'the stop byte ends the job: %s' % l)
    held.clear()
    j.s.write(b'wifi get 127.0.0.1:%d /slow\n' % port)
    until(lambda: held)
    j.s.close()
    check(until(lambda: not fails(lambda: u.cmd('status')), 5), 'the PC goes: the job is stopped')
    j = b.far()
    check(len(j.cmd('status')) == 31, 'a new session gets nothing of the old job')
    r = u.cmd('wifi get 127.0.0.1:%d /f' % port)
    check(any('bytes 400000' in l for l in r) and len(j.cmd('status')) == 31, 'a job of USB, the session stays')
    web.close()
    b.end()


def full():
    b = Board(FAKE_FULL=100000)
    j = b.far()
    e = fails(lambda: j.upload(b'x' * 200000, '/zxspectrum/f.bin'))
    check('cannot write' in e and b.get('f.bin') == b'', 'the card is full: %s' % e)
    check(len(j.cmd('status')) == 31, '... and the session goes on')
    b.end()


def idle():
    """What a session costs with the times of the board's SPI."""
    b = Board()
    u = b.usb()
    j = b.far()
    for what, act in (('open and idle', lambda: time.sleep(5)), ('a download', lambda: j.download('/zxspectrum/big.bin')),
                      ('an upload', lambda: j.upload(bytes(2 << 20), '/zxspectrum/up.bin'))):
        b.put('big.bin', bytes(2 << 20))
        time.sleep(1.5)
        a = u.cmd('wifi stats reset')[0].split()
        t0 = time.monotonic()
        act()
        t = time.monotonic() - t0
        z = u.cmd('wifi stats')[0].split()
        n = int(z[z.index('spi_commands') + 1]) - int(a[a.index('spi_commands') + 1])
        print('     %s: %.1f s, %d commands to the ESP a second, poll_max_us %s' % (what, t, n / t, z[z.index('poll_max_us') + 1]))
    b.end()


def tool():
    """The tool as it is called."""
    b = Board()
    b.far().s.close()
    def run(*a, tool='jamctl.py'):
        # (a copy with another name: what looks for programs that use the board by their name does not find this one)
        t = os.path.join(T, 'tool')
        os.makedirs(t, exist_ok=True)
        for f, to in (('jamctl.py', 'ctl.py'), ('jamnet.py', 'net.py')):
            with open(os.path.join(HERE, '../../tools', f)) as i, open(os.path.join(t, to), 'w') as o:
                o.write(i.read().replace('from jamctl import', 'from ctl import'))
        r = subprocess.run([sys.executable, os.path.join(t, {'jamctl.py': 'ctl.py', 'jamnet.py': 'net.py'}[tool]), *a], capture_output=True, text=True, timeout=30)
        return r.returncode, r.stdout + r.stderr
    host = '--host=127.0.0.1:%d' % b.port
    rc, o = run('--host', '127.0.0.1:%d' % b.port, 'status', '--', 'remote')
    check(rc == 0 and 'session open' in o, 'jamctl.py --host, two commands')
    rc, o = run(host, 'wifi', 'status', tool='jamnet.py')
    check(rc == 0 and 'not shown' in o or '<network>' in o, 'jamnet.py --host')
    rc, o = run('--host', '127.0.0.1:%d' % free_port(), 'status')
    check(rc and 'no connection' in o and 'Traceback' not in o, 'nobody there: %s' % o.strip())
    b.end()


def menu():
    """The network line on the first page of the menu."""
    b = Board()
    b.far().s.close()
    line = lambda: b.menu().rstrip('\n').split('\n')[-1]
    u = b.usb()
    on = 'WiFi 192.0.2.10:%d' % b.port
    check(until(lambda: line() == on), 'the menu, on: %s' % line())
    u.cmd('remote off')
    check(until(lambda: line() == 'WiFi 192.0.2.10, control off'), 'the menu, off: %s' % line())
    b.p.send_signal(signal.SIGUSR1)
    check(until(lambda: line() == 'WiFi: not joined'), 'the menu, no WiFi: %s' % line())
    b.p.send_signal(signal.SIGUSR1)
    check(until(lambda: line() == 'WiFi 192.0.2.10, control off'), '... and back')
    check('MyNetwork' not in open(b.dir + '/menu.txt').read(), 'never the name of the network')
    u.s.close()
    b.end()
    b = Board(None)
    check(until(lambda: line() == 'WiFi 192.0.2.10, control off'), 'never switched on: %s' % line())
    b.end()
    b = Board('remote=on\nport=%d\nhttp=8080\n')
    p = free_port()
    b.end()
    b = Board('remote=on\nport=%%d\nhttp=%d\n' % p)
    check(until(lambda: line() == 'WiFi 192.0.2.10:%d  files: http://192.0.2.10:%d' % (b.port, p)), 'with the page: %s' % line())
    b.end()


class Web(Board):
    def __init__(self, **env):
        self.http = free_port()
        super().__init__('remote=on\nport=%%d\nhttp=%d\n' % self.http, **env)
        self.host = '192.0.2.10:%d' % self.http
        self.far().s.close()
        until(lambda: 'files:' in self.menu())

    def open(self):
        return socket.create_connection(('127.0.0.1', self.http), timeout=20)

    def send(self, head, body=b'', s=None, wait=False):
        """The code and the text of the answer."""
        s = s or self.open()
        s.sendall(head.encode())
        got = b''
        if wait:
            got = s.recv(1000)
            if not got.startswith(b'HTTP/1.1 100 '):
                return int(got.split()[1]), got.split(b'\r\n\r\n', 1)[1].decode()
            got = b''
        try:
            s.sendall(body)
        except OSError:
            pass
        try:
            while True:
                d = s.recv(65536)
                if not d:
                    break
                got += d
        except OSError:
            pass
        s.close()
        if not got:
            return 0, ''
        return int(got.split()[1]), got.split(b'\r\n\r\n', 1)[1].decode()

    def get(self, name):
        return super().get(name)

    def request(self, m, target, body=b'', host=None, more='', **k):
        n = 'Content-Length: %d\r\n' % len(body) if m == 'PUT' and 'Content-Length' not in more and 'chunked' not in more else ''
        # (as long as the ones of the browsers are)
        return self.send('%s %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: Mozilla/5.0 %s\r\nAccept: */*\r\n%s%s\r\n' %
                         (m, target, host or self.host, 'x' * 400, n, more), body, **k)

    def ask(self, name, data, d='/zxspectrum/tapes', more='', crc=None):
        return '?dir=%s&name=%s&size=%d&crc=%x%s' % (quote(d, ''), quote(name, ''), len(data), zlib.crc32(data) if crc is None else crc, more)

    def files(self):
        return sorted(os.path.relpath(os.path.join(r, f), self.dir + '/zxspectrum') for r, _, n in os.walk(self.dir) for f in n if f not in ('menu.txt', 'keys.txt'))


def polls():
    """The main loop asks seldom while the machine runs: answers come at once all the same, and what is refused ends."""
    d = random.Random(5).randbytes(300000)
    for us in (200, 4000, 9000):
        b = Web(FAKE_POLL=us)
        u = b.usb()
        j = b.far()
        time.sleep(1.5)
        t0 = time.monotonic()
        for _ in range(10):
            j.cmd('remote')
        t = (time.monotonic() - t0) / 10
        # (a round of 9 ms: the question, its reply, the answer and its reply, each may wait for one of a new connection)
        check(t < 0.02 + us * 12e-6, 'a poll every %d us: a command takes %.3f s' % (us, t))
        # A key that is let go of late repeats in the machine
        for _ in range(5):
            j.cmd('zxkey a down')
            j.cmd('zxkey a up')
        j.s.write(b'zxkey a down\nzxkey a up\n')
        check([j.line(), j.line()] == ['OK', 'OK'], 'two lines at once')
        with open(b.dir + '/keys.txt') as f:
            k = [l.split() for l in f]
        held = [(int(x[1]) - int(w[1])) / 1000 for w, x in zip(k[::2], k[1::2])]
        check([x[0] for x in k] == ['down', 'up'] * 6 and max(held[:5]) < 20 + us * 12e-3 and held[5] < 10 + us * 3e-3, 'keys are held for %s ms' % ' '.join('%.0f' % h for h in held))
        t0 = time.monotonic()
        check(b.request('GET', '/')[0] == 200, 'the page')
        t = time.monotonic() - t0
        check(t < 0.4 + us * 60e-6, '... in %.2f s' % t)
        b.put('there.tap', b'old')
        q = b.ask('there.tap', d, d='/zxspectrum')
        for n in (1, 2):
            s = b.open()
            s.settimeout(6)
            t0 = time.monotonic()
            r = fails(lambda: check(b.request('PUT', '/up' + q, d, s=s)[0] == 409, 'refused with 300 KB on their way: the answer comes'))
            t = time.monotonic() - t0
            check(not r and t < 5, '... after %.1f s %s' % (t, r))
        # A sender that never ends, and one that stands still with all of it unread
        s = b.open()
        s.settimeout(6)
        s.sendall(('PUT /up%s HTTP/1.1\r\nHost: %s\r\nContent-Length: %d\r\n\r\n' % (q, b.host, len(d))).encode())
        end = time.monotonic() + 8
        t0 = time.monotonic()
        def pour():
            while time.monotonic() < end:
                s.sendall(d[:1000])
        check(fails(pour) != '' and time.monotonic() - t0 < 6, 'who sends on and on is cut off after %.1f s' % (time.monotonic() - t0))
        s = b.open()
        s.sendall(('PUT /up%s HTTP/1.1\r\nHost: %s\r\nContent-Length: %d\r\n\r\n' % (q, b.host, len(d))).encode() + d[:4000])
        check(fails(lambda: check(b.request('GET', '/')[0] == 200, 'the page is there for others')) == '', '... at once')
        s.close()
        check(b.get('there.tap') == b'old' and fails(lambda: len(j.cmd('status'))) == '' and len(u.cmd('status')) == 31, '... and the session and USB work')
        u.s.close()
        b.end()


def garbled():
    """The ESP has given out a connection, but its number was lost: who waits there is let go."""
    b = Web(FAKE_GARBLE=3)
    j = b.far()
    t0 = time.monotonic()
    s = b.open()
    s.settimeout(8)
    r = fails(lambda: check(b.request('GET', '/', s=s)[0] == 0, 'the connection is closed'))
    check(not r and time.monotonic() - t0 < 3, '... after %.1f s %s' % (time.monotonic() - t0, r))
    check(b.request('GET', '/')[0] == 200 and len(j.cmd('status')) == 31, '... the next one and the session are as always')
    j.s.close()
    b.end()


def web():
    b = Web()
    u = b.usb()
    start = b.files()
    c, page = b.request('GET', '/')
    check(c == 200 and page.startswith('<!doctype html>') and page.endswith('</script>') and '//' not in page.replace('http://', ''), 'the page, %d bytes' % len(page))
    check(b.request('GET', '/favicon.ico')[0] == 404, 'another address: 404')
    d = random.Random(5).randbytes(300001)
    for n in (0, 1, 3000, 4096, 5000, 300001):
        q = b.ask('A game %d.tap' % n, d[:n])
        check(b.request('GET', '/ask' + q) == (200, 'ready'), 'ask for a file of %d bytes' % n)
        r = b.request('PUT', '/up' + q, d[:n])
        check(r == (200, 'done, %d bytes, crc %08x' % (n, zlib.crc32(d[:n]))) and b.get('tapes/A game %d.tap' % n) == d[:n], '... and sent: %s' % (r,))
    q = b.ask('A game 3000.tap', d[:50])
    check(b.request('GET', '/ask' + q)[0] == 409 and b.request('PUT', '/up' + q, d[:50])[0] == 409 and b.get('tapes/A game 3000.tap') == d[:3000],
          'a file that is there is not written over')
    check(b.request('PUT', '/up' + q + '&replace=1', d[:50])[0] == 200 and b.get('tapes/A game 3000.tap') == d[:50], '... but with replace=1')
    r = b.request('PUT', '/up' + b.ask('A game 1.tap', d, crc=1, more='&replace=1'), d)
    check(r[0] == 422 and b.get('tapes/A game 1.tap') == d[:1], 'a wrong CRC: %s, the old file stays' % (r,))
    check(b.request('PUT', '/up' + b.ask('new.tap', d, d='/zxspectrum/a/b c'), d)[0] == 200 and b.get('a/b c/new.tap') == d, 'a new folder is made')
    s = b.open()
    q = b.ask('wait.bin', d)
    check(b.request('PUT', '/up' + q, d, more='Expect: 100-continue\r\n', s=s, wait=True)[0] == 200 and b.get('tapes/wait.bin') == d, 'Expect: 100-continue')
    check(b.request('PUT', '/up' + b.ask('c.bin', d[:5]), b'5\r\nabcde\r\n0\r\n\r\n', more='Transfer-Encoding: chunked\r\n')[0] == 411, 'chunks: 411')
    check(b.request('PUT', '/up' + b.ask('c.bin', d[:5]), d[:6])[0] == 400, 'size is not the length: 400')
    check(b.send('PUT /up%s HTTP/1.1\r\nHost: %s\r\n\r\n' % (b.ask('c.bin', d[:5]), b.host))[0] == 411, 'no length: 411')
    check(b.request('GET', '/' + 'x' * 5000)[0] == 431, 'a request that is too long: 431')
    check(b.request('GET', '/up' + q)[0] == 405 and b.request('POST', '/up' + q)[0] == 405 and b.request('OPTIONS', '/up' + q)[0] == 405, 'GET, POST, OPTIONS of /up: 405')
    for q in ('', '?dir=/zxspectrum', '?dir=/zxspectrum&name=x&size=x&crc=0', '?dir=/zxspectrum&name=x&size=1&crc=', '?dir=/zxspectrum&name=x&size=-1&crc=0',
              '?dir=/zxspectrum&name=x&size=99999999999&crc=0'):
        check(b.request('GET', '/ask' + q)[0] == 400, 'not whole: %r' % q)
    check(b.send('hello\r\n\r\n')[0] == 400 and b.send('GET /\r\n\r\n')[0] == 400, 'not HTTP: 400')
    # Who asks: only a page of the board itself
    e = d[:5]
    for h in ('example.org', '192.0.2.11:%d' % b.http, '192.0.2.10', '192.0.2.10:%d.example.org' % b.http, '192.0.2.10.example.org:%d' % b.http, '192.0.2.100:%d' % b.http):
        check(b.request('PUT', '/up' + b.ask('h.bin', e), e, host=h)[0] == 403 and b.request('GET', '/', host=h)[0] == 403, 'Host %s: 403' % h)
    for o in ('http://example.org', 'https://' + b.host, 'null', 'http://192.0.2.10'):
        check(b.request('PUT', '/up' + b.ask('h.bin', e), e, more='Origin: %s\r\n' % o)[0] == 403, 'Origin %s: 403' % o)
    check(b.send('GET / HTTP/1.0\r\n\r\n')[0] == 403, 'no Host: 403')
    check(b.request('PUT', '/up' + b.ask('h.bin', e), e, more='Origin: http://%s\r\n' % b.host)[0] == 200, 'its own Origin: taken')
    # Where to, and the names that are not for it
    was = {n: b.get(n) for n in ('wifi.cfg', 'remote.cfg')}
    for q in ('/', '/other', '/zxspectrumx', 'zxspectrum', '/zxspectrum/..', '/zxspectrum/../x', '/zxspectrum/./x', '/zxspectrum/x.', '/zxspectrum/x ', '/zxspectrum/ x',
              '0:/zxspectrum', '/zxspectrum\\x', '/zxspectrum/a\\..\\..', '/zxspectrum/.config', '/zxspectrum/CONFIG~1', '/zxspectrum/' + 'd' * 190, '/zxspectrum/\xe9', '/zxspectrum/a\0b'):
        r = b.request('PUT', '/up' + b.ask('g.bin', e, d=q), e)
        check(r[0] == 403, 'folder %.40r: %d' % (q, r[0]))
    for n in ('wifi.cfg', 'WiFi.CFG', 'wifi.cfg.', 'wifi.cfg ', ' wifi.cfg', 'wifi.cfg/', '/wifi.cfg', 'x/../wifi.cfg', '.\\wifi.cfg', 'wifi.cfg:x', '0:wifi.cfg', 'WIFI~1.CFG', 'wifi.cfg\0.tap',
              'remote.cfg', 'REMOTE.cfg', 'fruitjam.cfg', 'FruitJam.Cfg.', '.config', '.dcache', '.', '..', '', 'a/b', 'a*', 'x' * 101, 'a\nb',
              'wifi.cfg.part', 'a.tap.PART'):
        for more in ('', '&replace=1'):
            r = b.request('PUT', '/up' + b.ask(n, e, d='/zxspectrum', more=more), e)
            if r[0] != 403:
                break
        check(r[0] == 403, 'name %.30r: %d' % (n, r[0]))
    check(b.request('PUT', '/up' + b.ask('tapes', e, d='/zxspectrum', more='&replace=1'), e)[0] == 403 and os.path.isdir(b.dir + '/zxspectrum/tapes'), 'a folder is not replaced')
    b.put('tapes/left.tap.part', bytes(400000))
    check(b.request('PUT', '/up' + b.ask('left.tap', d), d)[0] == 200 and b.get('tapes/left.tap') == d and 'tapes/left.tap.part' not in b.files(), 'a part left on the card is written over')
    check(b.request('GET', '/ask?dir=/zxspectrum&name=wifi%2ecfg&size=1&crc=0&replace=1')[0] == 403, 'name wifi%2ecfg: 403')
    check(b.request('GET', '/ask?dir=/zxspectrum&name=wifi%252ecfg&size=1&crc=0')[0] == 200, '(wifi%252ecfg is a name with a %)')
    check(all(b.get(n) == was[n] for n in was), 'the settings are as they were')
    check(b.request('GET', '/zxspectrum/wifi.cfg')[0] == 404 and b.request('GET', '/ask?dir=/zxspectrum&name=wifi.cfg&size=1&crc=0')[0] == 403, 'nothing is given out')
    # A session of the tool stays through it
    j = b.far()
    for i in range(5):
        check(b.request('PUT', '/up' + b.ask('s%d.bin' % i, d), d)[0] == 200 and len(j.cmd('status')) == 31, 'the session of jamctl.py stays (%d)' % i)
    # Connections a browser opens ahead do not hold the next one up for long
    idle = [b.open(), b.open()]
    t0 = time.monotonic()
    check(b.request('GET', '/')[0] == 200 and time.monotonic() - t0 < 5, 'two idle connections, then a request: %.1f s' % (time.monotonic() - t0))
    s = b.open()
    time.sleep(1)
    check(b.request('GET', '/')[0] == 200 and b.request('GET', '/', s=s)[0] == 200, 'one opened ahead and used later')
    for s in idle:
        s.close()
    # The browser goes, or stands still, in the middle
    for how in ('closed', 'reset', 'silent'):
        s = b.open()
        s.sendall(('PUT /up%s HTTP/1.1\r\nHost: %s\r\nContent-Length: %d\r\n\r\n' % (b.ask('part.bin', d), b.host, len(d))).encode() + d[:100000])
        check(until(lambda: 'tapes/part.bin.part' in b.files()), 'an upload runs')
        if how == 'silent':
            check(s.recv(1000).startswith(b'HTTP/1.1 408'), '... stands still: 408')
        elif how == 'reset':
            s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, b'\1\0\0\0\0\0\0\0')
        s.close()
        check(until(lambda: not [f for f in b.files() if 'part.bin' in f]), '... %s: nothing of it stays' % how)
        check(len(u.cmd('status')) == 31 and len(j.cmd('status')) == 31, '... and USB and the session work')
    # Busy, both ways
    b.put('big.bin', bytes(20 << 20))
    j.s.write(b'download /zxspectrum/big.bin\n')
    j.line()
    got = []
    # (read all the time: the ESP waits 10 s for a PC that does not, and then the session ends)
    th = threading.Thread(target=lambda: got.append(j.read_exact(20 << 20)))
    th.start()
    r = [b.request('GET', '/'), b.request('PUT', '/up' + b.ask('busy.bin', e), e)]
    runs = th.is_alive()
    th.join()
    check(runs and [x[0] for x in r] == [503, 503], 'while a transfer of the session runs: %s' % r)
    check(got == [bytes(20 << 20)] and j.stop() is not None, '... which goes on to its end')
    j = b.far()
    s = b.open()
    s.sendall(('PUT /up%s HTTP/1.1\r\nHost: %s\r\nContent-Length: %d\r\n\r\n' % (b.ask('slow.bin', d), b.host, len(d))).encode() + d[:100000])
    until(lambda: 'tapes/slow.bin.part' in b.files())
    check(b.request('GET', '/')[0] == 503, 'a second browser during an upload: 503')
    check('ERR busy' in fails(lambda: b.far()), 'jamctl.py during an upload: ERR busy')
    s.sendall(d[100000:])
    check(s.recv(1000).startswith(b'HTTP/1.1 200') and b.get('tapes/slow.bin') == d, '... which goes on to its end')
    u.cmd('remote off')
    check(b.request('GET', '/')[0] == 0, 'switched off: no page')
    u.cmd('remote on')
    check(until(lambda: b.request('GET', '/')[0] == 200), '... and on again')
    b.p.send_signal(signal.SIGUSR2)
    time.sleep(0.5)

    def page_there():
        try:
            return b.request('GET', '/')[0] == 200
        except OSError:
            return False
    check(until(page_there, 15), 'after a reset of the ESP too')
    check(not [f for f in b.files() if f.endswith('.part') or f.split('/')[-1] in ('g.bin', 'busy.bin')] and len(b.files()) > len(start), 'no parts and nothing refused on the card: %s' % b.files())
    b.end()
    b = Web(FAKE_NOPACE=1, FAKE_ERR=997)
    big = random.Random(6).randbytes(36 << 20)
    t0 = time.monotonic()
    r = b.request('PUT', '/up' + b.ask('big.bin', big), big)
    check(r[0] == 200 and b.get('tapes/big.bin') == big, '36 MB: %s, %.1f s' % (r[1], time.monotonic() - t0))
    b.end()
    b = Web(FAKE_FULL=100000)
    r = b.request('PUT', '/up' + b.ask('big.bin', d), d)
    check(r[0] == 507 and not [f for f in b.files() if 'big' in f], 'the card is full: %s' % (r,))
    b.end()
    b = Web(FAKE_LOSE_AT=20)
    r = b.request('PUT', '/up' + b.ask('l.bin', d), d)
    check(r[0] == 408 and not [f for f in b.files() if 'l.bin' in f], 'a lost piece: %s' % (r,))
    check(b.request('PUT', '/up' + b.ask('l.bin', d), d)[0] == 200 and b.get('tapes/l.bin') == d, '... and sent again')
    b.end()
    b = Web(FAKE_NINA='3.1.0', FAKE_LOSE=1)
    for i in range(1, 6):
        if b.request('PUT', '/up' + b.ask('l.bin', d), d)[0] == 200:
            break
    check(b.get('tapes/l.bin') == d, 'NINA 3.1.0: try %d' % i)
    b.end()
    # What it costs, with the times of the SPI
    b = Web()
    u = b.usb()
    two = bytes(2 << 20)
    a = u.cmd('wifi stats reset')[0].split()
    t0 = time.monotonic()
    b.request('PUT', '/up' + b.ask('two.bin', two), two)
    t = time.monotonic() - t0
    z = u.cmd('wifi stats')[0].split()
    n = int(z[z.index('spi_commands') + 1]) - int(a[a.index('spi_commands') + 1])
    print('     an upload of 2 MB from a browser: %.1f s, %d commands to the ESP a second, poll_max_us %s' % (t, n / t, z[z.index('poll_max_us') + 1]))
    b.end()


def script():
    """The script of the page, run by node (if it is there) with a page made of a few objects."""
    node = shutil.which('node') or shutil.which('nodejs')
    if not node:
        print('     (no node: the script of the page is not run)')
        return
    b = Web()
    with open(T + '/page.js', 'w') as f:
        f.write(open(HERE + '/page.js').read())
    d = random.Random(7).randbytes(2500000)
    with open(T + '/in.bin', 'wb') as f:
        f.write(d)
    b.put('there.tap', b'old')
    os.makedirs(b.dir + '/zxspectrum/tapes')
    b.put('tapes/there.tap', b'old')
    try:
        r = subprocess.run([node, T + '/page.js', str(b.http), b.host, T + '/in.bin'], capture_output=True, text=True, timeout=120)
    except subprocess.TimeoutExpired as e:
        print(e.stdout, e.stderr, b.menu(), b.files(), b.request('GET', '/')[0], b.usb().cmd('remote'), flush=True)
        raise
    print(r.stdout + r.stderr, end='')
    # A question that never gets an answer: the page asks again after 5 s
    page = b.send('GET / HTTP/1.1\r\nHost: %s\r\n\r\n' % b.host)[1].encode()
    srv = socket.create_server(('127.0.0.1', 0))
    held, seen = [], []

    def serve(c):
        q = b''
        while b'\r\n\r\n' not in q:
            q += c.recv(2000)
        head, body = q.split(b'\r\n\r\n', 1)
        what = head.split(b'?')[0]
        for l in head.split(b'\r\n'):
            if l.lower().startswith(b'content-length:'):
                while len(body) < int(l[15:]):
                    body += c.recv(65536)
        seen.append(what)
        if seen.count(b'GET /ask') == 1 and what == b'GET /ask':
            held.append(c)
            return
        t = page if what.startswith(b'GET / ') else b'done, x' if what == b'PUT /up' else b'ready'
        c.sendall(b'HTTP/1.1 200 OK\r\nContent-Length: %d\r\nConnection: close\r\n\r\n' % len(t) + t)
        c.close()

    def accept():
        while True:
            try:
                c = srv.accept()[0]
            except OSError:
                return
            threading.Thread(target=serve, args=(c,), daemon=True).start()
    threading.Thread(target=accept, daemon=True).start()
    t0 = time.monotonic()
    q = subprocess.run([node, T + '/page.js', str(srv.getsockname()[1]), b.host, T + '/in.bin'], capture_output=True, text=True, timeout=120)
    t = time.monotonic() - t0
    check(q.returncode == 0 and held and 5 < t < 25, 'no answer to a question: the page asks again (%.1f s) %s' % (t, q.stderr))
    srv.close()
    check(r.returncode == 0 and b.get('tapes/new _ file.tap') == d and b.get('tapes/there.tap') == d and b.get('tapes/empty.tap') == b'', 'the script of the page sends three files')
    b.end()


if sys.argv[2:] == ['polls']:
    script()
    garbled()
    polls()
    sys.exit(1 if bad else 0)
if WEB:
    web()
    script()
    print('web: %d checks passed, %d failed' % (good, bad))
    sys.exit(1 if bad else 0)
if not QUICK:
    menu()
    garbled()
    polls()
    web()
    script()
    connect()
    refused()


def lost():
    """A piece of an upload that never comes (what NINA 3.1.0 can do): an error, never a wrong file."""
    b = Board(FAKE_LOSE_AT=20)
    j = b.far()
    e = fails(lambda: j.upload(bytes(100000), '/zxspectrum/f.bin'))
    check('timed out' in e and b.get('f.bin') == b'', 'a segment lost in an upload: %s' % e)
    j = b.far()
    j.upload(bytes(100000), '/zxspectrum/f.bin')
    check(b.get('f.bin') == bytes(100000), '... and sent again')
    b.end()


def slow():
    """What a real card and a real ESP do (seen on a board): a file takes a while to open for
    writing, so "READY" is still to be sent when the upload has begun; error bytes for commands."""
    b = Board(FAKE_SLOW=30)
    d = os.urandom(300000)
    j = b.far()
    ok = 0
    for i in range(6):
        try:
            j.upload(d, '/zxspectrum/f.bin')
            ok += j.download('/zxspectrum/f.bin') == d
        except (RuntimeError, OSError, TimeoutError) as e:
            print('     try %d: %s' % (i, e))
            j.s.close()
            j = b.far()
    check(ok == 6, 'a card that is slow to open a file: %d of 6 uploads and downloads in one session' % ok)
    b.end()
    b = Board(FAKE_ERR=23, FAKE_NOPACE=1)
    j = b.far()
    ok = 0
    for i in range(6):
        try:
            j.upload(d, '/zxspectrum/f.bin')
            ok += j.download('/zxspectrum/f.bin') == d
        except (RuntimeError, OSError, TimeoutError) as e:
            print('     try %d: %s' % (i, e))
            j.s.close()
            j = b.far()
    f = j.cmd('remote')[1].split()
    check(int(f[f.index('sent_again') + 1]) > 20, 'the figures: %s' % ' '.join(f))
    check(ok == 6 and len(j.cmd('status')) == 31, 'an error byte for one of 23 commands: %d of 6, the session stays' % ok)
    b.end()


slow()
if QUICK:
    sys.exit(1 if bad else 0)
lost()
transfers('NINA 3.4.0', FAKE_NOPACE=1, FAKE_ERR=997)
n = transfers('NINA 3.1.0', 2 << 20, FAKE_NINA='3.1.0', FAKE_LOSE=1)
print('     NINA 3.1.0: %d uploads had to be sent again' % n)
dropped()
jobs()
full()
tool()
idle()
print('remote: %d checks passed, %d failed' % (good, bad))
sys.exit(1 if bad else 0)
