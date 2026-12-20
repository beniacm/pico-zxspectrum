#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
"""check.py FILE [--ref DIR] [--mute|--tone] [--flip LINE,WORD,BIT]: decodes what hdmitest wrote, as a sink would, from the HSTX words.

For every line: the HSTX commands expanded into 864 pixels of three 10 bit symbols; the counts
(pixels a line, lines a frame); the sync levels of lane 0 pixel by pixel against the plain DVI
stream of FruitJamHstx.c (hsync pulse at pixels 12-75, vsync on lines 0-4); the control periods,
preambles and guard bands HDMI wants; the island decoded (TERC4, the five BCH syndromes, D3,
the sync bits); the packets parsed (ACR N/CTS, InfoFrame checksums and fields, audio sample
parities, IEC 60958 blocks of 192 frames and their channel status); the samples against the
ring, in order. --flip: one bit of the file turned over first, to see that the check finds it.
--ref DIR: the packets also go through the decoder of the Neo6502 hires-lab/audio
ref.py (decode_packet, parse_packet), a second one written apart."""
import struct, sys

TERC4 = [0x29c, 0x263, 0x2e4, 0x2e2, 0x171, 0x11e, 0x18e, 0x13c, 0x2cc, 0x139, 0x19c, 0x2c6, 0x28e, 0x271, 0x163, 0x2c3]
TERC4_INV = {s: i for i, s in enumerate(TERC4)}
CTRL = [0x354, 0x0ab, 0x154, 0x2ab]          # C1 C0 = 00, 01, 10, 11
CTRL_INV = {s: i for i, s in enumerate(CTRL)}
GUARD12, VGUARD = 0x133, [0x2cc, 0x133, 0x2cc]
TMDS = 'T'                                   # a pixel of the picture (the TMDS encoder's)
FRONT, SYNC, BACK, ACTIVE, TOTAL = 12, 64, 68, 720, 864
VSYNC_LINES, ACTIVE_FIRST, ACTIVE_LAST, LINES = 5, 44, 620, 625


class Bad(Exception): pass


def poly_ecc(data):
    """BCH parity by the shift register of the generator x^8 + x^7 + x^6 + 1, LSB first."""
    e = 0
    for b in data:
        for i in range(8):
            fb = (e ^ (b >> i)) & 1
            e >>= 1
            if fb: e ^= 0x83
    return e


def expand(words):
    """HSTX words -> [(lane0, lane1, lane2)] a pixel; the TMDS command gives TMDS pixels."""
    px, i = [], 0
    while i < len(words):
        w = words[i]; cmd, n = w >> 12, w & 0xfff; i += 1
        if cmd == 0:                                   # RAW: n words
            for k in range(n):
                v = words[i + k]
                if v >> 30: raise Bad('raw word with bits above 29')
                px.append((v & 1023, v >> 10 & 1023, v >> 20 & 1023))
            i += n
        elif cmd == 1:                                 # RAW_REPEAT: one word n times
            v = words[i]; i += 1
            px += [(v & 1023, v >> 10 & 1023, v >> 20 & 1023)] * n
        elif cmd == 2:                                 # TMDS: n pixels from the next DMA entry
            px += [(TMDS, TMDS, TMDS)] * n
        elif cmd == 0xf: pass
        else: raise Bad('command %x' % cmd)
    return px


def dvi_sync(v, x):
    """The levels (hsync, vsync; 1 = no pulse) of the plain DVI stream at line v, pixel x."""
    return (0 if FRONT <= x < FRONT + SYNC else 1), (0 if v < VSYNC_LINES else 1)


def decode_packet(p, vs, hs):
    hb, sb = [0] * 4, [[0] * 8 for _ in range(4)]
    for n in range(32):
        try: d = [TERC4_INV[p[n][l]] for l in range(3)]
        except KeyError: raise Bad('packet pixel %d: not TERC4' % n)
        if d[0] & 3 != (hs | vs << 1): raise Bad('packet pixel %d: sync bits' % n)
        if d[0] >> 3 != (0 if n == 0 else 1): raise Bad('packet pixel %d: D3' % n)
        hb[n >> 3] |= (d[0] >> 2 & 1) << (n & 7)
        for k in range(4):
            sb[k][n >> 2] |= (d[1] >> k & 1) << (2 * n & 7) | (d[2] >> k & 1) << ((2 * n & 7) + 1)
    if poly_ecc(hb[:3]) != hb[3]: raise Bad('header parity')
    for k in range(4):
        if poly_ecc(sb[k][:7]) != sb[k][7]: raise Bad('subpacket %d parity' % k)
    return hb[:3], [s[:7] for s in sb]


def parity(x): return bin(x).count('1') & 1


def channel_status(right):
    return 0x04 | (2 if right else 1) << 20 | 2 << 24 | 2 << 32    # PCM, channel, 48 kHz, 16 bits


def main():
    path = sys.argv[1]
    ref = None
    if '--ref' in sys.argv:
        sys.dont_write_bytecode = True; sys.path.insert(0, sys.argv[sys.argv.index('--ref') + 1]); import ref as ref_mod; ref = ref_mod
    data = open(path, 'rb').read()
    flip = [int(x) for x in sys.argv[sys.argv.index('--flip') + 1].split(',')] if '--flip' in sys.argv else None
    rd0 = struct.unpack_from('<I', data, 0)[0]
    ring = struct.unpack_from('<2048I', data, 4)
    pos = 4 + 4 * 2048
    samples, acr, info, kinds = [], [], {}, {'null': 0, 'acr': 0, 'info': 0, 'audio1': 0, 'audio2': 0}
    frame_no, cs, blocks = None, [0, 0], 0
    line = 0
    while pos < len(data):
        kind, n = struct.unpack_from('<II', data, pos); pos += 8
        words = list(struct.unpack_from('<%dI' % n, data, pos)); pos += 4 * n
        if flip and flip[0] == line: words[flip[1]] ^= 1 << flip[2]
        v = line % LINES
        want = 2 if v < VSYNC_LINES else 0 if ACTIVE_FIRST <= v < ACTIVE_LAST else 1
        if kind != want: raise Bad('line %d: kind %d' % (line, kind))
        px = expand(words)
        if len(px) != TOTAL: raise Bad('line %d: %d pixels' % (line, len(px)))
        hs_v = None
        vs = 0 if v < VSYNC_LINES else 1
        # the periods: control, island preamble, island, control, video preamble and guard, video
        for x, (a, b, c) in enumerate(px):
            if a == TMDS:
                if not (kind == 0 and x >= FRONT + SYNC + BACK): raise Bad('line %d: picture at pixel %d' % (line, x))
                continue
            h, vv = dvi_sync(v, x)
            if 16 <= x < 52:                                           # the island: sync levels in TERC4
                d = TERC4_INV.get(a)
                if d is None or (d & 1) != h or (d >> 1 & 1) != vv: raise Bad('line %d pixel %d: island sync' % (line, x))
                continue
            if kind == 0 and x in (142, 143):
                if (a, b, c) != tuple(VGUARD): raise Bad('line %d pixel %d: video guard band' % (line, x))
                continue
            cc = CTRL_INV.get(a)
            if cc is None or (cc & 1) != h or (cc >> 1) != vv: raise Bad('line %d pixel %d: lane 0 sync %r' % (line, x, a))
            if 8 <= x < 16: wanted = (CTRL[1], CTRL[1])                 # island preamble: CTL0..3 = 1010
            elif kind == 0 and 134 <= x < 142: wanted = (CTRL[1], CTRL[0])   # video preamble: 1000
            else: wanted = (CTRL[0], CTRL[0])
            if (b, c) != wanted: raise Bad('line %d pixel %d: lanes 1, 2 %r' % (line, x, (b, c)))
        # control period before the island (after the video of the line before): 16 pixels, the
        # last 8 of them the preamble; after it 82 pixels of control to the video preamble
        g = [TERC4[0xC | vs << 1], GUARD12, GUARD12]
        for x in (16, 17, 50, 51):
            if list(px[x]) != g: raise Bad('line %d pixel %d: island guard band' % (line, x))
        packet = px[18:50]
        hb, sb = decode_packet(packet, vs, 0)
        if ref:
            p = ref.decode_packet([[q[l] for q in packet] for l in range(3)], vs, 0, True, True)
            if p.header != hb or p.subs != sb: raise Bad('line %d: ref.py decodes otherwise' % line)
            ref.parse_packet(p)
        t = hb[0]
        if t == 0:
            if any(hb) or any(any(s) for s in sb): raise Bad('null packet not zero')
            kinds['null'] += 1
        elif t == 1:
            if any(s != sb[0] for s in sb): raise Bad('ACR subpackets differ')
            s = sb[0]; cts = (s[1] & 15) << 16 | s[2] << 8 | s[3]; nn = (s[4] & 15) << 16 | s[5] << 8 | s[6]
            if (nn, cts) != (6144, 27000) or hb[1] or hb[2]: raise Bad('ACR %d %d' % (nn, cts))
            acr.append(line); kinds['acr'] += 1
        elif t == 2:
            present, b = hb[1], hb[2] >> 4
            if present not in (1, 3) or hb[2] & 15: raise Bad('audio header %r' % hb)
            kinds['audio%d' % (2 if present == 3 else 1)] += 1
            for i in range(4):
                s = sb[i]
                if not present >> i & 1:
                    if any(s): raise Bad('unused subpacket not zero')
                    continue
                if b >> i & 1:                                      # frame 0 of a block
                    if frame_no is not None:
                        if frame_no != 192: raise Bad('block of %d frames' % frame_no)
                        for ch in (0, 1):
                            if cs[ch] != channel_status(ch): raise Bad('channel status %d: %#x' % (ch, cs[ch]))
                        blocks += 1
                    frame_no, cs = 0, [0, 0]
                pair = []
                for ch in (0, 1):
                    w = s[3 * ch] | s[3 * ch + 1] << 8 | s[3 * ch + 2] << 16
                    fl = s[6] >> (4 * ch) & 15
                    if parity(w) ^ parity(fl): raise Bad('sample parity')
                    if w & 255 or fl & 3: raise Bad('low bits, V or U')
                    pair.append(w >> 8)
                    if frame_no is not None: cs[ch] |= (fl >> 2 & 1) << frame_no
                if frame_no is not None: frame_no += 1
                samples.append(pair[0] << 16 | pair[1])
        elif t & 0x80:
            pb = [x for s in sb for x in s]
            if (sum(hb) + sum(pb)) & 255: raise Bad('InfoFrame checksum')
            if any(pb[hb[2] + 1:]): raise Bad('InfoFrame bytes after its length')
            info.setdefault(t & 0x7f, []).append((line, hb[1], pb[1:hb[2] + 1])); kinds['info'] += 1
        else: raise Bad('packet type %#x' % t)
        line += 1
    frames = line // LINES
    # the samples: the ring in order from where the reader started
    import math
    tone = [round(8192 * math.sin(2 * math.pi * i / 48)) & 0xffff for i in range(48)]
    if '--mute' in sys.argv: want = [0] * len(samples)
    elif '--tone' in sys.argv: want = [tone[i % 48] * 0x10001 for i in range(len(samples))]
    else: want = [ring[(rd0 + i) % 2048] for i in range(len(samples))]
    if samples != want: raise Bad('samples differ from the ring (first at %d)' % next(i for i in range(len(want)) if samples[i] != want[i]))
    print('lines %d (%d frames of %d), each %d pixels; sync levels as the DVI stream on every pixel' % (line, frames, LINES, TOTAL))
    print('packets: %r; samples %d (%.3f a line, %d a frame), the ring in order' % (kinds, len(samples), len(samples) / line, len(samples) // frames))
    print('ACR %d (%.1f a frame, N 6144 CTS 27000); IEC 60958 blocks of 192 checked %d, channel status 48 kHz 16 bit L/R' % (len(acr), len(acr) / frames, blocks))
    if info:
        avi = info[2][0]
        print('AVI v%d %s (every %d lines)' % (avi[1], bytes(avi[2]).hex(), info[2][1][0] - info[2][0][0]) +
              ('; Audio InfoFrame v%d %s' % (info[4][0][1], bytes(info[4][0][2]).hex()) if 4 in info else '; no Audio InfoFrame'))
    print('decoder of ref.py: same packets' if ref else 'ref.py not given')


if __name__ == '__main__':
    try: main()
    except Bad as e: print('BAD:', e); sys.exit(1)
