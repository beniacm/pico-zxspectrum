#!/usr/bin/python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
"""mkcombined.py <out.uf2> <FruitJamChooser.bin> [next=<bin>] [element=<bin>] [classic=<bin>] [sam=<bin>]

One .uf2 for the boot chooser with its partition table and the images in their partitions, all at
their flash addresses (family "absolute", one count of blocks). The places come from
src/fruitjam/chooser/pt.json. What is not named is not written."""
import json
import os
import struct
import sys

PT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src/fruitjam/chooser/pt.json')
ABSOLUTE = 0xe48bff57


def main(argv):
    parts = {p['name']: (int(p['start'][:-1]) * 1024, int(p['size'][:-1]) * 1024) for p in json.load(open(PT))['partitions']}
    parts['chooser'] = (0, min(s for s, _ in parts.values()))
    pages = []
    for name, path in [('chooser', argv[1])] + [a.split('=', 1) for a in argv[2:]]:
        start, size = parts[name]
        d = open(path, 'rb').read()
        if len(d) > size:
            sys.exit('%s: %d bytes do not fit into %d' % (name, len(d), size))
        d += b'\xff' * (-len(d) % 4096)      # whole sectors: nothing of an older image stays in them
        pages += [(0x10000000 + start + i, d[i:i + 256]) for i in range(0, len(d), 256)]
    with open(argv[0], 'wb') as f:
        for n, (addr, d) in enumerate(pages):
            f.write(struct.pack('<8I', 0x0a324655, 0x9e5d5157, 0x2000, addr, 256, n, len(pages), ABSOLUTE) +
                    d.ljust(476, b'\0') + struct.pack('<I', 0x0ab16f30))
    print('%s: %d blocks' % (os.path.basename(argv[0]), len(pages)))


if __name__ == '__main__':
    main(sys.argv[1:])
