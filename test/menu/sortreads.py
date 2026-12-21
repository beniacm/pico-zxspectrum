#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
"""Counts the card reads of the menu's folder sort (FatFsDirCacheSorter, pico-emu-utils) on the PC:
upstream's pivot (the last entry) against the median of three of the Next image. Each read is one
entry of 288 bytes read from .dcache.tmp. Also checks that the result is sorted and how deep the
stack of spans went.

    sortreads.py                 the table for sorted, reverse, random and equal-prefix names
    sortreads.py <ls output>     the names of a folder as listed by "jamctl.py ls"

The sort is a model of FatFsDirCacheSorter: upstream's, and the one of
patches/pico-emu-utils-fruitjam.patch (Next image). It stops with an error if a result is not
sorted.
"""
import random
import sys


def sort_reads(names, median):
    idx = list(range(len(names)))
    reads = 0
    key = [n.lower() for n in names]

    def rd(i):
        nonlocal reads
        reads += 1
        return key[idx[i]]

    stack = [(0, len(names) - 1)] if names else []
    deepest = 1
    while stack:
        lo, hi = stack.pop()
        span = hi - lo
        if span >= 2:
            if median:
                mid = lo + span // 2
                a = rd(lo); p = rd(mid)
                low_first = a <= p
                a = rd(hi)
                mid_first = p <= a
                m = mid
                if low_first != mid_first:
                    p = rd(lo)
                    low_before_high = p <= a
                    m = hi if (low_before_high if low_first else not low_before_high) else lo
                    if m == hi:
                        p = a
                if m != hi:
                    idx[m], idx[hi] = idx[hi], idx[m]
                pv = p
            else:
                pv = rd(hi)
            pi = lo
            for j in range(lo, hi):
                if rd(j) < pv:
                    idx[pi], idx[j] = idx[j], idx[pi]
                    pi += 1
            idx[pi], idx[hi] = idx[hi], idx[pi]
            left, right = (lo, max(lo, pi - 1)), (min(pi + 1, hi), hi)
            if median and not (pi - lo > hi - pi):
                stack += [right, left]
            else:
                stack += [left, right]
            deepest = max(deepest, len(stack))
        elif span == 1:
            a = rd(lo); b = rd(hi)
            if a > b:
                idx[lo], idx[hi] = idx[hi], idx[lo]
    out = [key[i] for i in idx]
    assert out == sorted(key), 'not sorted'
    return reads + len(names), deepest   # + the flush: each entry read once more


def sets(n):
    rnd = random.Random(1)
    base = ['%s_%05d_%s.nex' % (rnd.choice(['Apple', 'Berry', 'Cherry', 'Damson', 'Elder']), i, 'x') for i in range(n)]
    s = sorted(base, key=str.lower)
    r = s[::-1]
    m = s[:]
    rnd.shuffle(m)
    p = ['The_Very_Long_Collection_Name_Of_Games_%05d.nex' % i for i in range(n)]
    rnd.shuffle(p)
    return [('sorted', s), ('reverse', r), ('random', m), ('equal prefix', p)]


def main(argv):
    if argv:
        names = [l.rstrip('\n').split(' ', 2)[2] for l in open(argv[0]) if l[:2] in ('F ', 'D ')]
        names = [n for n in names if not n.startswith('.')]
        for med in (False, True):
            r, d = sort_reads(names, med)
            print('%-22s %5d entries: %6d reads, stack %d spans' % ('median of three' if med else 'last entry (upstream)', len(names), r, d))
        return 0
    print('%-13s %6s %22s %22s' % ('names', 'n', 'upstream reads/spans', 'Next image reads/spans'))
    for n in (255, 1000, 3000):
        for name, ns in sets(n):
            a, da = sort_reads(ns, False)
            b, db = sort_reads(ns, True)
            print('%-13s %6d %15d / %4d %15d / %4d' % (name, n, a, da, b, db))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
