# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
"""Makes .tap files of ZX Spectrum BASIC programs and machine code, and the C header of the
tapes that are built into the firmware.

  zxtap.py tap -o OUT.tap [-s SYMBOLS.txt] ITEM...
      ITEM is one of
        basic:FILE.bas:NAME[:LINE]     a BASIC program, which starts at LINE when it is loaded;
                                       FILE can be A.bas+B.bas..., one program of their lines
        code:FILE.bin:NAME:ADDRESS     bytes, which load at ADDRESS
      The blocks are written in this order, each one with its header.
      With -s, @symbol@ in a BASIC file is the decimal value of the symbol (from zxasm.py -s),
      and ADDRESS can be a symbol.
  zxtap.py list FILE.tap
      Shows the blocks of a .tap file and lists the BASIC programs in it.
  zxtap.py header -o OUT.h TAPE.tap...
      The C header with the bytes of the tapes and a table of them, see ZxSpectrumBuiltinTapes.h.

The BASIC files are text, one line of BASIC on each line:
  - the line number, then the statements, as LIST shows them;
  - keywords in capitals (GO TO, GO SUB, DEF FN, OPEN #, CLOSE # with their space), names of
    variables in small letters, so that they are never read as keywords;
  - outside of strings and REM the spaces do not matter, they are left out (LIST puts them back);
  - in a string \\nnn is the character with the code nnn (3 digits), \\\\ is \\;
  - lines that are empty or start with # are left out.
As the ROM does when a line is typed, a number gets its value in 5 bytes after it (0x0E and the
value), and each parameter of DEF FN gets 0x0E and 5 bytes of room for its value.
"""

import re
import sys

# The keywords of 48 BASIC, from code 165 on
KEYWORDS = [
    "RND", "INKEY$", "PI", "FN", "POINT", "SCREEN$", "ATTR", "AT", "TAB", "VAL$", "CODE", "VAL",
    "LEN", "SIN", "COS", "TAN", "ASN", "ACS", "ATN", "LN", "EXP", "INT", "SQR", "SGN", "ABS",
    "PEEK", "IN", "USR", "STR$", "CHR$", "NOT", "BIN", "OR", "AND", "<=", ">=", "<>", "LINE",
    "THEN", "TO", "STEP", "DEF FN", "CAT", "FORMAT", "MOVE", "ERASE", "OPEN #", "CLOSE #",
    "MERGE", "VERIFY", "BEEP", "CIRCLE", "INK", "PAPER", "FLASH", "BRIGHT", "INVERSE", "OVER",
    "OUT", "LPRINT", "LLIST", "STOP", "READ", "DATA", "RESTORE", "NEW", "BORDER", "CONTINUE",
    "DIM", "REM", "FOR", "GO TO", "GO SUB", "INPUT", "LOAD", "LIST", "LET", "PAUSE", "NEXT",
    "POKE", "PRINT", "PLOT", "RUN", "SAVE", "RANDOMIZE", "IF", "CLS", "DRAW", "CLEAR",
    "RETURN", "COPY",
]
assert len(KEYWORDS) == 91
TOKEN = {k: 165 + i for i, k in enumerate(KEYWORDS)}
# Longest first, so that INKEY$ is not IN and <= is not <
BY_LENGTH = sorted(KEYWORDS, key=len, reverse=True)
TOKEN_REM, TOKEN_BIN, TOKEN_DEF_FN = TOKEN["REM"], TOKEN["BIN"], TOKEN["DEF FN"]


class BasicError(Exception):
    pass


def number5(value):
    """The 5 bytes of a number as BASIC keeps it."""
    if value == int(value) and -65535 <= value <= 65535:
        v = int(value)
        if v < 0:
            return bytes([0, 0xFF, (v + 65536) & 0xFF, (v + 65536) >> 8, 0])
        return bytes([0, 0, v & 0xFF, v >> 8, 0])
    x = abs(float(value))
    e = 0
    while x >= 1:
        x /= 2
        e += 1
    while x < 0.5:
        x *= 2
        e -= 1
    m = int(x * 2 ** 32 + 0.5)
    if m >= 2 ** 32:
        m >>= 1
        e += 1
    if not -127 <= e <= 127:
        raise BasicError("number out of range: %r" % value)
    m &= 0x7FFFFFFF
    if value < 0:
        m |= 0x80000000
    return bytes([e + 128]) + m.to_bytes(4, "big")


NUMBER = re.compile(r"(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?")


def tokenize_line(text, where):
    """The bytes of the statements of a line, without the line number and with the 0x0D at the end."""
    out = bytearray()
    i = 0
    n = len(text)
    name = False      # in the name of a variable, where digits are part of the name
    def_fn = 0        # 1 after DEF FN, 2 in its brackets
    while i < n:
        c = text[i]
        if c == '"':
            # A string, "" is a " in it
            j = i + 1
            out.append(34)
            while True:
                if j >= n:
                    raise BasicError("%s: the string has no end" % where)
                if text[j] == '"':
                    if j + 1 < n and text[j + 1] == '"':
                        out += b'""'
                        j += 2
                        continue
                    break
                if text[j] == "\\":
                    if text[j + 1:j + 2] == "\\":
                        out.append(92)
                        j += 2
                        continue
                    m = re.match(r"\d\d\d", text[j + 1:j + 4])
                    if not m or int(m.group(0)) > 255:
                        raise BasicError("%s: \\ in a string must be \\nnn or \\\\" % where)
                    out.append(int(m.group(0)))
                    j += 4
                    continue
                if ord(text[j]) > 126:
                    raise BasicError("%s: character %r, use \\nnn" % (where, text[j]))
                out.append(ord(text[j]))
                j += 1
            out.append(34)
            i = j + 1
            name = False
            continue
        if c == " ":
            i += 1
            continue
        # A keyword, but not in the middle of the name of a variable (names are in small letters,
        # keywords in capitals: n CODE is n and CODE)
        kw = None
        if not name or not c.isalpha() or c.isupper():
            for k in BY_LENGTH:
                if text.startswith(k, i):
                    # A keyword of letters must not go on with a letter: PRINTa is not PRINT a.
                    # (Names are in small letters, so this only catches mistakes.)
                    end = i + len(k)
                    if k[-1].isalpha() and end < n and text[end].isupper():
                        continue
                    kw = k
                    break
        if kw:
            t = TOKEN[kw]
            out.append(t)
            i += len(kw)
            name = False
            if t == TOKEN_REM:
                # The rest of the line as it is
                rest = text[i:]
                if rest.startswith(" "):
                    rest = rest[1:]
                for ch in rest:
                    if ord(ch) > 126:
                        raise BasicError("%s: character %r in REM" % (where, ch))
                    out.append(ord(ch))
                i = n
            elif t == TOKEN_BIN:
                while i < n and text[i] == " ":
                    i += 1
                m = re.match(r"[01]*", text[i:])
                digits = m.group(0)
                out += digits.encode()
                out.append(0x0E)
                out += number5(int(digits, 2) if digits else 0)
                i += len(digits)
            elif t == TOKEN_DEF_FN:
                def_fn = 1
            continue
        if not name:
            m = NUMBER.match(text, i)
            if m:
                literal = m.group(0)
                out += literal.encode()
                out.append(0x0E)
                out += number5(float(literal) if ("." in literal or "e" in literal.lower()) else int(literal))
                i = m.end()
                continue
        if ord(c) > 126 or ord(c) < 32:
            raise BasicError("%s: character %r" % (where, c))
        out.append(ord(c))
        i += 1
        if c.isalpha():
            if def_fn == 2:
                # A parameter: its name, maybe with $, then room for its value
                if i < n and text[i] == "$":
                    out.append(ord("$"))
                    i += 1
                out.append(0x0E)
                out += bytes(5)
                name = False
                continue
            name = True
        elif c.isdigit() and name:
            pass
        else:
            name = False
        if def_fn == 1 and c == "(":
            def_fn = 2
        elif def_fn == 2 and c == ")":
            def_fn = 0
        elif def_fn and c == ":":
            def_fn = 0
    out.append(0x0D)
    return bytes(out)


def tokenize(source, filename, symbols=None):
    """The bytes of a BASIC program from its text."""
    prog = bytearray()
    last = 0
    for lineno, raw in enumerate(source.splitlines(), 1):
        where = "%s:%d" % (filename, lineno)
        line = raw.rstrip()
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        if symbols is not None:
            def sym(m):
                if m.group(1) not in symbols:
                    raise BasicError("%s: no symbol %s" % (where, m.group(1)))
                return str(symbols[m.group(1)])
            line = re.sub(r"@([A-Za-z_][A-Za-z0-9_.]*)@", sym, line)
        m = re.match(r"\s*(\d+)\s?(.*)$", line)
        if not m:
            raise BasicError("%s: a line must start with its number" % where)
        number = int(m.group(1))
        if not 1 <= number <= 9999 or number <= last:
            raise BasicError("%s: line number %d is not 1 to 9999 and above %d" % (where, number, last))
        last = number
        body = tokenize_line(m.group(2), where)
        prog += bytes([number >> 8, number & 0xFF, len(body) & 0xFF, len(body) >> 8]) + body
    return bytes(prog)


def block(flag, data):
    """A .tap block: the length, the flag, the data and the parity."""
    parity = flag
    for b in data:
        parity ^= b
    body = bytes([flag]) + bytes(data) + bytes([parity])
    return len(body).to_bytes(2, "little") + body


def header(kind, name, length, param1, param2):
    if len(name) > 10:
        raise BasicError("the name %r is longer than 10 characters" % name)
    h = bytes([kind]) + name.ljust(10).encode("ascii") + length.to_bytes(2, "little") + \
        param1.to_bytes(2, "little") + param2.to_bytes(2, "little")
    return block(0, h)


def tap_basic(prog, name, line=None):
    return header(0, name, len(prog), line if line is not None else 32768, len(prog)) + block(0xFF, prog)


def tap_code(data, name, address):
    if address + len(data) > 65536:
        raise BasicError("%s does not fit at %d" % (name, address))
    return header(3, name, len(data), address, 32768) + block(0xFF, data)


def read_symbols(path):
    symbols = {}
    with open(path) as f:
        for line in f:
            parts = line.split()
            if len(parts) == 2:
                symbols[parts[0]] = int(parts[1], 0)
    return symbols


# ---- Listing, to check what was made

def detokenize(prog):
    """The lines of a program as text, the numbers without their 5 bytes."""
    lines = []
    i = 0
    while i + 4 <= len(prog):
        number = (prog[i] << 8) | prog[i + 1]
        length = prog[i + 2] | (prog[i + 3] << 8)
        body = prog[i + 4:i + 4 + length]
        i += 4 + length
        text = ""
        j = 0
        in_string = False
        in_rem = False
        while j < len(body) - 1:
            b = body[j]
            if b == 34 and not in_rem:
                in_string = not in_string
            if b == 0x0E and not in_string and not in_rem:
                j += 6
                continue
            if b >= 165 and not in_string and not in_rem:
                k = KEYWORDS[b - 165]
                text += (" " if text and not text.endswith(" ") else "") + k + " "
                if b == TOKEN_REM:
                    in_rem = True
            elif 32 <= b <= 126:
                text += chr(b)
            else:
                text += "\\%03d" % b
            j += 1
        lines.append("%4d %s" % (number, text.rstrip()))
    return lines


def tap_blocks(data):
    i = 0
    while i + 2 <= len(data):
        n = data[i] | (data[i + 1] << 8)
        yield data[i + 2:i + 2 + n]
        i += 2 + n


def list_tap(path):
    with open(path, "rb") as f:
        data = f.read()
    last = None
    for b in tap_blocks(data):
        parity = 0
        for x in b:
            parity ^= x
        ok = "ok" if parity == 0 else "BAD PARITY"
        if b[0] == 0 and len(b) == 19:
            kind = ["Program", "Number array", "Character array", "Bytes"][b[1]] if b[1] < 4 else "?"
            name = b[2:12].decode("latin-1")
            length = b[12] | (b[13] << 8)
            p1 = b[14] | (b[15] << 8)
            p2 = b[16] | (b[17] << 8)
            print("header %s: %r, %d bytes, %d %d (%s)" % (kind, name, length, p1, p2, ok))
            last = b[1]
        else:
            print("data: %d bytes, flag %d (%s)" % (len(b) - 2, b[0], ok))
            if last == 0:
                for line in detokenize(b[1:-1]):
                    print(line)
            last = None


# ---- The header of the built in tapes

def c_header(out, taps):
    import os
    text = ["// Made by tools/zxtap.py from the tapes of the build, see ZxSpectrumBuiltinTapes.h",
            "#pragma once"]
    table = []
    for k, path in enumerate(taps):
        with open(path, "rb") as f:
            data = f.read()
        name = os.path.basename(path)
        if not re.match(r"^[a-z0-9_]{1,10}\.tap$", name):
            raise BasicError("%s: the name of a built in tape is 1 to 10 small letters, digits or _ and .tap" % path)
        text.append("static const uint8_t zx_builtin_tape_%d[%d] = {" % (k, len(data)))
        for i in range(0, len(data), 16):
            text.append("  " + "".join("0x%02x," % b for b in data[i:i + 16]))
        text.append("};")
        table.append('  { "%s", zx_builtin_tape_%d, %d },' % (name, k, len(data)))
    text.append("#define ZX_SPECTRUM_BUILTIN_TAPE_COUNT %d" % len(taps))
    text.append("static const ZxSpectrumBuiltinTape zx_builtin_tape_table[ZX_SPECTRUM_BUILTIN_TAPE_COUNT ? ZX_SPECTRUM_BUILTIN_TAPE_COUNT : 1] = {")
    text += table if table else ["  { 0, 0, 0 },"]
    text.append("};")
    new = "\n".join(text) + "\n"
    # Only a change makes the code that includes it build again
    try:
        with open(out) as f:
            if f.read() == new:
                return
    except OSError:
        pass
    with open(out, "w") as f:
        f.write(new)


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 1
    cmd = argv[1]
    try:
        if cmd == "tap":
            args = argv[2:]
            out = None
            symbols = None
            items = []
            while args:
                a = args.pop(0)
                if a == "-o":
                    out = args.pop(0)
                elif a == "-s":
                    symbols = read_symbols(args.pop(0))
                else:
                    items.append(a)
            if not out or not items:
                raise BasicError("tap needs -o and items")
            data = bytearray()
            for item in items:
                f = item.split(":")
                if f[0] == "basic" and len(f) in (3, 4):
                    prog = bytearray()
                    last = 0
                    for path in f[1].split("+"):
                        with open(path) as src:
                            part = tokenize(src.read(), path, symbols)
                        if part and part[0] * 256 + part[1] <= last:
                            raise BasicError("%s: its lines must come after line %d" % (path, last))
                        i = 0
                        while i < len(part):
                            last = part[i] * 256 + part[i + 1]
                            i += 4 + part[i + 2] + 256 * part[i + 3]
                        prog += part
                    data += tap_basic(prog, f[2], int(f[3]) if len(f) == 4 else None)
                elif f[0] == "code" and len(f) == 4:
                    with open(f[1], "rb") as src:
                        code = src.read()
                    address = symbols[f[3]] if symbols and f[3] in symbols else int(f[3], 0)
                    data += tap_code(code, f[2], address)
                else:
                    raise BasicError("item %r is not basic:FILE:NAME[:LINE] or code:FILE:NAME:ADDRESS" % item)
            with open(out, "wb") as o:
                o.write(data)
        elif cmd == "list":
            list_tap(argv[2])
        elif cmd == "header":
            if argv[2] != "-o":
                raise BasicError("header needs -o OUT.h")
            c_header(argv[3], argv[4:])
        else:
            print(__doc__)
            return 1
    except (BasicError, OSError, KeyError) as e:
        print("zxtap.py: %s" % e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
