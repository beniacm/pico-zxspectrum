#!/usr/bin/python3
# SPDX-License-Identifier: MIT
# Origin: written for this project (pico-zxspectrum Fruit Jam Next image)
"""wavgaps: the gaps in a recorded sound (HDMI capture): runs of samples that do not change
(both channels) of at least MIN_MS, where the sound before and after them is not still.

    wavgaps.py <file.wav> [min_ms] [seconds from] [seconds to]
"""
import struct
import sys
import wave


def main():
    w = wave.open(sys.argv[1])
    min_ms = float(sys.argv[2]) if len(sys.argv) > 2 else 3.0
    t0 = float(sys.argv[3]) if len(sys.argv) > 3 else 0.0
    t1 = float(sys.argv[4]) if len(sys.argv) > 4 else 1e9
    rate, ch = w.getframerate(), w.getnchannels()
    d = w.readframes(w.getnframes())
    s = struct.unpack('<%dh' % (len(d) // 2), d)
    n = len(s) // ch
    fr = [tuple(s[i * ch:(i + 1) * ch]) for i in range(n)]
    minlen = int(rate * min_ms / 1000)
    gaps = []
    i = int(t0 * rate)
    end = min(n, int(t1 * rate))
    while i < end:
        j = i
        while j + 1 < n and fr[j + 1] == fr[i]:
            j += 1
        if j - i + 1 >= minlen and i > 0 and j + 1 < n:
            # Still before and after: a quiet part of the game, not a gap
            before = len(set(fr[max(0, i - 480):i]))
            after = len(set(fr[j + 1:j + 481]))
            if before > 4 and after > 4:
                gaps.append((i / rate, (j - i + 1) * 1000.0 / rate))
        i = j + 1
    peak = max(abs(x) for x in s) if s else 0
    print('%s: %.1f s, peak %d, gaps of %.0f ms or more with sound on both sides: %d' % (sys.argv[1], n / rate, peak, min_ms, len(gaps)))
    for t, ms in gaps:
        print('  at %.3f s: %.1f ms' % (t, ms))


if __name__ == '__main__':
    main()
