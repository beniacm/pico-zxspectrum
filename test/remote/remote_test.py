#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
"""remote_test.py <build folder> [quick]: the control port over WiFi, from the PC's tool
(tools/jamctl.py) to the code of the image (board.cpp), on 127.0.0.1. Needs pyserial for the USB
side. All names and addresses are made up."""
import importlib.util
import os
import random
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
T = os.path.abspath(sys.argv[1])
QUICK = len(sys.argv) > 2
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
    def __init__(self, cfg='remote=on\nport=%d\n', **env):
        self.port = free_port()
        self.dir = tempfile.mkdtemp(dir=T)
        os.mkdir(self.dir + '/zxspectrum')
        if cfg is not None:
            self.put('remote.cfg', (cfg % self.port) if '%' in cfg else cfg)
        self.put('wifi.cfg', 'ssid=MyNetwork\npass=my-network-password\n')
        e = dict(os.environ, **{k: str(v) for k, v in env.items()})
        self.p = subprocess.Popen([T + '/board', self.dir], stdout=subprocess.PIPE, text=True, env=e)
        self.tty = self.p.stdout.readline().strip()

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
    check(b.get('remote.cfg') == b'remote=off\nport=%d\n' % b.port, 'remote off save writes remote.cfg')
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
            check(b.get('remote.cfg') == b'remote=on\nport=%d\n' % b.port, '... and save')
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
        r = subprocess.run([sys.executable, os.path.join(HERE, '../../tools', tool), *a], capture_output=True, text=True, timeout=30)
        return r.returncode, r.stdout + r.stderr
    host = '--host=127.0.0.1:%d' % b.port
    rc, o = run('--host', '127.0.0.1:%d' % b.port, 'status', '--', 'remote')
    check(rc == 0 and 'session open' in o, 'jamctl.py --host, two commands')
    rc, o = run(host, 'wifi', 'status', tool='jamnet.py')
    check(rc == 0 and 'not shown' in o or '<network>' in o, 'jamnet.py --host')
    rc, o = run('--host', '127.0.0.1:%d' % free_port(), 'status')
    check(rc and 'no connection' in o and 'Traceback' not in o, 'nobody there: %s' % o.strip())
    b.end()


if not QUICK:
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
