#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
"""
zxasm.py - a small two-pass Z80 assembler (Python 3, standard library only).

Command line:
    python3 zxasm.py SOURCE.asm -o OUT.bin [-l LISTING.txt] [-s SYMBOLS.txt]

As a module:
    origin, data, symbols = assemble(text, filename="<src>")

Pass 1 works out the size of every line and the address of every label.
Pass 2 evaluates all expressions (forward references are fine there) and
produces the bytes.  The size of a Z80 instruction depends only on its
form, never on the value of its operands, so both passes always agree.

The output is one block of bytes, from the lowest address that got a byte
up to the highest one.  Gaps between ORG blocks are filled with zero.
An ORG that goes back over bytes that were already written is an error.

Syntax summary (a common subset of sjasmplus / pasmo):
    ; comment
    label:  ld a,(hl)       labels start at column 0, ':' is optional
    .loop   djnz .loop      local label, really "label.loop"
    NAME    equ 1+2         also "NAME = 1+2"
            org/defb/db/byte/defw/dw/word/defs/ds/defm/assert/include
Numbers: 123  0x1F  $1F  #1F  1Fh  %1010  0b1010  'a'
Operators (C precedence): unary - + ~ !   * / %   + -   << >>
    < > <= >=   == !=   &   ^   |   &&   ||   and low(x), high(x).
"""

import argparse
import os
import re
import sys


# ---------------------------------------------------------------------------
# Errors
# ---------------------------------------------------------------------------

class LineError(Exception):
    """An error in the line that is being processed right now."""


class Undefined(LineError):
    """A symbol that has no value (yet)."""

    def __init__(self, name):
        LineError.__init__(self, "undefined symbol '%s'" % name)
        self.name = name


class AsmError(Exception):
    """Raised by assemble(). Holds a list of (file, line, message)."""

    def __init__(self, errors):
        self.errors = errors
        text = "\n".join("%s:%d: %s" % e for e in errors)
        Exception.__init__(self, text)


# ---------------------------------------------------------------------------
# Small text helpers
# ---------------------------------------------------------------------------

def is_char_const(text, i):
    """True if text[i] starts a 'c' character constant (3 characters)."""
    return text[i] == "'" and i + 2 < len(text) and text[i + 2] == "'"


def scan(text):
    """
    Walk through text and yield (index, char, plain) where plain is True
    when the character is outside of strings and character constants.
    A single quote that is not part of 'c' (like in af') is plain.
    """
    i = 0
    n = len(text)
    while i < n:
        c = text[i]
        if c == '"':
            j = text.find('"', i + 1)
            if j < 0:
                j = n - 1
            for k in range(i, j + 1):
                yield k, text[k], False
            i = j + 1
        elif is_char_const(text, i):
            for k in range(i, i + 3):
                yield k, text[k], False
            i += 3
        else:
            yield i, c, True
            i += 1


def strip_comment(text):
    for i, c, plain in scan(text):
        if plain and c == ';':
            return text[:i]
    return text


def split_operands(text):
    """Split an operand list at commas that are not inside () or quotes."""
    parts = []
    depth = 0
    start = 0
    for i, c, plain in scan(text):
        if not plain:
            continue
        if c == '(':
            depth += 1
        elif c == ')':
            depth -= 1
        elif c == ',' and depth == 0:
            parts.append(text[start:i].strip())
            start = i + 1
    parts.append(text[start:].strip())
    if len(parts) == 1 and parts[0] == "":
        return []
    return parts


def fully_enclosed(text):
    """True if text is one pair of matching parentheses around everything."""
    if len(text) < 2 or text[0] != '(' or text[-1] != ')':
        return False
    depth = 0
    for i, c, plain in scan(text):
        if not plain:
            continue
        if c == '(':
            depth += 1
        elif c == ')':
            depth -= 1
            if depth == 0:
                return i == len(text) - 1
    return False


def string_literal(text):
    """Return the contents of a "..." operand, or None if it is not one."""
    if len(text) >= 2 and text[0] == '"' and text[-1] == '"' \
            and '"' not in text[1:-1]:
        return text[1:-1]
    return None


# ---------------------------------------------------------------------------
# Expressions
# ---------------------------------------------------------------------------

NAME_RE = re.compile(r"[A-Za-z_.][A-Za-z0-9_.]*")
NUMBER_RE = re.compile(r"[0-9][0-9A-Za-z_]*")
HEX_RE = re.compile(r"[0-9A-Fa-f]+")
BIN_RE = re.compile(r"[01]+")
OPERATORS = ["<<", ">>", "<=", ">=", "==", "!=", "&&", "||",
             "+", "-", "*", "/", "%", "&", "|", "^", "~", "!", "<", ">",
             "(", ")", ","]


def parse_number(text):
    low = text.lower().replace("_", "")
    try:
        if low.startswith("0x"):
            return int(low[2:], 16)
        if low.endswith("h"):
            return int(low[:-1], 16)
        if low.startswith("0b") and len(low) > 2 and BIN_RE.fullmatch(low[2:]):
            return int(low[2:], 2)
        if low.endswith("b") and BIN_RE.fullmatch(low[:-1]):
            return int(low[:-1], 2)
        if low.isdigit():
            return int(low, 10)
    except ValueError:
        pass
    raise LineError("bad number '%s'" % text)


def tokenize(text):
    """Turn an expression into a list of (kind, value) tokens.
    kind is 'num', 'name', 'pc' or 'op'."""
    tokens = []
    i = 0
    n = len(text)
    while i < n:
        c = text[i]
        # After a value or ')' we expect an operator, otherwise a value.
        want_value = not tokens or (tokens[-1][0] == 'op'
                                    and tokens[-1][1] != ')')
        if c.isspace():
            i += 1
        elif c.isdigit():
            m = NUMBER_RE.match(text, i)
            tokens.append(('num', parse_number(m.group())))
            i = m.end()
        elif c == '$':
            m = HEX_RE.match(text, i + 1)
            if m:
                tokens.append(('num', int(m.group(), 16)))
                i = m.end()
            else:
                tokens.append(('pc', None))
                i += 1
        elif c == '#':
            m = HEX_RE.match(text, i + 1)
            if not m:
                raise LineError("bad hex number after '#'")
            tokens.append(('num', int(m.group(), 16)))
            i = m.end()
        elif c == '%' and want_value:
            m = BIN_RE.match(text, i + 1)
            if not m:
                raise LineError("bad binary number after '%'")
            tokens.append(('num', int(m.group(), 2)))
            i = m.end()
        elif c == "'":
            if not is_char_const(text, i):
                raise LineError("bad character constant")
            tokens.append(('num', ord(text[i + 1])))
            i += 3
        elif c == '"':
            j = text.find('"', i + 1)
            if j < 0:
                raise LineError("missing closing quote")
            if j != i + 2:
                raise LineError("a string is not allowed in an expression")
            tokens.append(('num', ord(text[i + 1])))
            i = j + 1
        elif c.isalpha() or c in "_.":
            m = NAME_RE.match(text, i)
            tokens.append(('name', m.group()))
            i = m.end()
        else:
            for op in OPERATORS:
                if text.startswith(op, i):
                    tokens.append(('op', op))
                    i += len(op)
                    break
            else:
                raise LineError("unexpected character '%s' in expression" % c)
    return tokens


# Binary operators from lowest to highest precedence (like C).
BINARY_LEVELS = [
    ["||"],
    ["&&"],
    ["|"],
    ["^"],
    ["&"],
    ["==", "!="],
    ["<", ">", "<=", ">="],
    ["<<", ">>"],
    ["+", "-"],
    ["*", "/", "%"],
]


def c_divide(a, b):
    """Integer division that rounds toward zero, like C."""
    if b == 0:
        raise LineError("division by zero")
    q = abs(a) // abs(b)
    if (a < 0) != (b < 0):
        q = -q
    return q


def apply_binary(op, a, b):
    if op == "+":
        return a + b
    if op == "-":
        return a - b
    if op == "*":
        return a * b
    if op == "/":
        return c_divide(a, b)
    if op == "%":
        return a - b * c_divide(a, b)
    if op == "<<" or op == ">>":
        if b < 0:
            raise LineError("negative shift count")
        return a << b if op == "<<" else a >> b
    if op == "&":
        return a & b
    if op == "|":
        return a | b
    if op == "^":
        return a ^ b
    if op == "==":
        return int(a == b)
    if op == "!=":
        return int(a != b)
    if op == "<":
        return int(a < b)
    if op == ">":
        return int(a > b)
    if op == "<=":
        return int(a <= b)
    if op == ">=":
        return int(a >= b)
    if op == "&&":
        return int(bool(a) and bool(b))
    if op == "||":
        return int(bool(a) or bool(b))
    raise LineError("unknown operator '%s'" % op)


class ExprParser:
    """Recursive descent parser that evaluates while it parses.
    lookup(name) gives the value of a symbol, pc is the value of '$'."""

    def __init__(self, text, lookup, pc):
        if text.strip() == "":
            raise LineError("missing expression")
        self.tokens = tokenize(text)
        self.pos = 0
        self.lookup = lookup
        self.pc = pc

    def peek(self):
        if self.pos < len(self.tokens):
            return self.tokens[self.pos]
        return (None, None)

    def take(self):
        tok = self.peek()
        self.pos += 1
        return tok

    def expect(self, op):
        tok = self.take()
        if tok != ('op', op):
            raise LineError("expected '%s' in expression" % op)

    def parse(self):
        value = self.binary(0)
        if self.pos != len(self.tokens):
            raise LineError("unexpected text in expression")
        return value

    def binary(self, level):
        if level == len(BINARY_LEVELS):
            return self.unary()
        value = self.binary(level + 1)
        while True:
            kind, op = self.peek()
            if kind == 'op' and op in BINARY_LEVELS[level]:
                self.take()
                right = self.binary(level + 1)
                value = apply_binary(op, value, right)
            else:
                return value

    def unary(self):
        kind, val = self.peek()
        if kind == 'op' and val in ("-", "+", "~", "!"):
            self.take()
            x = self.unary()
            if val == "-":
                return -x
            if val == "+":
                return x
            if val == "~":
                return ~x
            return int(x == 0)
        return self.primary()

    def primary(self):
        kind, val = self.take()
        if kind == 'num':
            return val
        if kind == 'pc':
            if self.pc is None:
                raise LineError("'$' has no value here")
            return self.pc
        if kind == 'op' and val == "(":
            value = self.binary(0)
            self.expect(")")
            return value
        if kind == 'name':
            func = val.lower()
            if func in ("low", "high") and self.peek() == ('op', '('):
                self.take()
                x = self.binary(0)
                self.expect(")")
                return x & 0xFF if func == "low" else (x >> 8) & 0xFF
            return self.lookup(val)
        if kind is None:
            raise LineError("expression ends too early")
        raise LineError("unexpected '%s' in expression" % val)


# ---------------------------------------------------------------------------
# Operands
# ---------------------------------------------------------------------------

REG8 = {'b': 0, 'c': 1, 'd': 2, 'e': 3, 'h': 4, 'l': 5, 'a': 7}
HALVES = {'ixh': (0xDD, 4), 'ixl': (0xDD, 5),
          'iyh': (0xFD, 4), 'iyl': (0xFD, 5)}
INDEX = {'ix': 0xDD, 'iy': 0xFD}
REGNAMES = set(REG8) | set(HALVES) | set(INDEX) | \
    {'i', 'r', 'af', "af'", 'bc', 'de', 'hl', 'sp'}
PAIRS = {'bc': 0, 'de': 1, 'hl': 2, 'sp': 3}
COND = {'nz': 0, 'z': 1, 'nc': 2, 'c': 3, 'po': 4, 'pe': 5, 'p': 6, 'm': 7}
INDEX_RE = re.compile(r"(ix|iy)(?![A-Za-z0-9_])(.*)$", re.I | re.S)


class Operand:
    """One parsed operand.
    kind 'reg'  name = register name (lower case)
         'ind'  name = hl, bc, de, sp or c  for (hl) (bc) (de) (sp) (c)
         'idx'  name = ix or iy, expr = displacement text or None
         'mem'  expr = address expression, for (nn)
         'imm'  expr = value expression
    """

    def __init__(self, kind, text, name=None, expr=None):
        self.kind = kind
        self.text = text
        self.name = name
        self.expr = expr

    def is_reg(self, *names):
        return self.kind == 'reg' and (not names or self.name in names)


def parse_operand(text):
    t = text.strip()
    if t == "":
        raise LineError("empty operand")
    low = t.lower()
    if low in REGNAMES:
        return Operand('reg', t, name=low)
    if fully_enclosed(t):
        inner = t[1:-1].strip()
        il = inner.lower()
        if il in ('hl', 'bc', 'de', 'sp', 'c'):
            return Operand('ind', t, name=il)
        m = INDEX_RE.match(inner)
        if m:
            rest = m.group(2).strip()
            if rest == "":
                return Operand('idx', t, name=m.group(1).lower(), expr=None)
            if rest[0] in "+-":
                return Operand('idx', t, name=m.group(1).lower(), expr=rest)
        return Operand('mem', t, expr=inner)
    return Operand('imm', t, expr=t)


# ---------------------------------------------------------------------------
# Source reading
# ---------------------------------------------------------------------------

LABEL_RE = re.compile(r"([A-Za-z_.][A-Za-z0-9_.]*)(:?)")
WORD_RE = re.compile(r"[^\s=]+")


class Statement:
    """One source line, split into its parts."""

    def __init__(self, filename, lineno, text):
        self.filename = filename
        self.lineno = lineno
        self.text = text
        self.label = None      # label defined on this line
        self.op = None         # mnemonic or directive, lower case
        self.args = []         # operand texts
        self.equ_name = None   # for NAME EQU expr / NAME = expr
        self.equ_expr = None


def parse_line(st):
    """Fill in the parts of a Statement from its text."""
    line = strip_comment(st.text).rstrip()
    rest = line
    if line and not line[0].isspace():
        m = LABEL_RE.match(line)
        if not m:
            raise LineError("bad label")
        st.label = m.group(1)
        rest = line[m.end():]
        if not m.group(2) and rest and not rest[0].isspace() \
                and rest[0] != '=':
            raise LineError("bad label")
    rest = rest.strip()
    if rest == "":
        return
    # NAME = expr directly after a label
    if st.label is not None and rest.startswith("="):
        st.equ_name, st.label = st.label, None
        st.equ_expr = rest[1:].strip()
        return
    m = WORD_RE.match(rest)
    word = m.group()
    after = rest[m.end():].strip()
    if word.lower() == "equ":
        if st.label is None:
            raise LineError("EQU needs a name")
        st.equ_name, st.label = st.label, None
        st.equ_expr = after
        return
    # Indented "NAME equ expr" or "NAME = expr"
    if st.label is None:
        if after.startswith("="):
            st.equ_name = word
            st.equ_expr = after[1:].strip()
            return
        m2 = WORD_RE.match(after)
        if m2 and m2.group().lower() == "equ":
            st.equ_name = word
            st.equ_expr = after[m2.end():].strip()
            return
    st.op = word.lower()
    st.args = split_operands(after)


def read_source(text, filename, statements, errors, depth=0):
    """Split text into Statements, following INCLUDE directives."""
    if depth > 32:
        raise LineError("INCLUDE nested too deep")
    for lineno, line in enumerate(text.splitlines(), 1):
        st = Statement(filename, lineno, line)
        try:
            parse_line(st)
            if st.equ_name is not None and not NAME_RE.fullmatch(st.equ_name):
                raise LineError("bad name '%s'" % st.equ_name)
        except LineError as e:
            errors.append((filename, lineno, str(e)))
            continue
        if st.op == "include":
            if st.label is not None:
                label_only = Statement(filename, lineno, line)
                label_only.label = st.label
                statements.append(label_only)
            try:
                if len(st.args) != 1 or string_literal(st.args[0]) is None:
                    raise LineError('INCLUDE needs one "file name"')
                name = string_literal(st.args[0])
                if filename.startswith("<"):
                    base = os.getcwd()
                else:
                    base = os.path.dirname(os.path.abspath(filename))
                path = os.path.join(base, name)
                try:
                    with open(path, encoding="latin-1") as f:
                        sub = f.read()
                except OSError as e:
                    raise LineError("cannot read include file '%s': %s"
                                    % (name, e.strerror))
                read_source(sub, path, statements, errors, depth + 1)
            except LineError as e:
                errors.append((filename, lineno, str(e)))
            continue
        statements.append(st)


# ---------------------------------------------------------------------------
# The assembler
# ---------------------------------------------------------------------------

# Instructions without operands.
IMPLIED = {
    'nop': [0x00], 'halt': [0x76], 'di': [0xF3], 'ei': [0xFB],
    'exx': [0xD9], 'daa': [0x27], 'cpl': [0x2F], 'scf': [0x37],
    'ccf': [0x3F], 'rlca': [0x07], 'rrca': [0x0F], 'rla': [0x17],
    'rra': [0x1F],
    'neg': [0xED, 0x44], 'retn': [0xED, 0x45], 'reti': [0xED, 0x4D],
    'rrd': [0xED, 0x67], 'rld': [0xED, 0x6F],
    'ldi': [0xED, 0xA0], 'cpi': [0xED, 0xA1], 'ini': [0xED, 0xA2],
    'outi': [0xED, 0xA3], 'ldd': [0xED, 0xA8], 'cpd': [0xED, 0xA9],
    'ind': [0xED, 0xAA], 'outd': [0xED, 0xAB],
    'ldir': [0xED, 0xB0], 'cpir': [0xED, 0xB1], 'inir': [0xED, 0xB2],
    'otir': [0xED, 0xB3], 'lddr': [0xED, 0xB8], 'cpdr': [0xED, 0xB9],
    'indr': [0xED, 0xBA], 'otdr': [0xED, 0xBB],
}

ALU = {'add': 0, 'adc': 1, 'sub': 2, 'sbc': 3,
       'and': 4, 'xor': 5, 'or': 6, 'cp': 7}
ROTATE = {'rlc': 0, 'rrc': 1, 'rl': 2, 'rr': 3,
          'sla': 4, 'sra': 5, 'sll': 6, 'srl': 7}
BITOPS = {'bit': 0x40, 'res': 0x80, 'set': 0xC0}

DIRECTIVES = {'org', 'defb', 'db', 'byte', 'defw', 'dw', 'word', 'defs',
              'ds', 'defm', 'assert', 'include'}


class Assembler:

    def __init__(self):
        self.labels = {}      # name -> address
        self.equs = {}        # name -> (expr, pc, scope)
        self.values = {}      # resolved EQU values
        self.resolving = set()
        self.errors = []
        self.listing = []     # (address, bytes, statement) from pass 2

    # ----- symbols and expressions -------------------------------------

    def full_name(self, name, scope):
        if name.startswith('.'):
            return scope + name
        return name

    def lookup(self, name):
        full = self.full_name(name, self.scope)
        if full in self.labels:
            return self.labels[full]
        if full in self.values:
            return self.values[full]
        if full in self.equs:
            if full in self.resolving:
                raise LineError("circular definition of '%s'" % full)
            expr, pc, scope = self.equs[full]
            saved = (self.cur_pc, self.scope)
            self.cur_pc, self.scope = pc, scope
            self.resolving.add(full)
            try:
                value = ExprParser(expr, self.lookup, pc).parse()
            finally:
                self.resolving.discard(full)
                self.cur_pc, self.scope = saved
            self.values[full] = value
            return value
        raise Undefined(full)

    def ev(self, expr):
        """Evaluate an expression. In pass 1 an unknown symbol gives 0."""
        try:
            return ExprParser(expr, self.lookup, self.cur_pc).parse()
        except Undefined:
            if self.pass_no == 1:
                return 0
            raise

    def ev_now(self, expr, what):
        """Evaluate an expression that must be known already in pass 1."""
        try:
            return ExprParser(expr, self.lookup, self.cur_pc).parse()
        except Undefined as e:
            raise LineError("%s: '%s' must be defined before this line"
                            % (what, e.name))

    def check(self, value, lo, hi, what):
        if self.pass_no == 2 and not lo <= value <= hi:
            raise LineError("%s out of range (%d, allowed %d..%d)"
                            % (what, value, lo, hi))
        return value

    def imm8(self, expr):
        return self.check(self.ev(expr), -128, 255, "8-bit value") & 0xFF

    def imm16(self, expr):
        v = self.check(self.ev(expr), -32768, 65535, "16-bit value") & 0xFFFF
        return [v & 0xFF, v >> 8]

    def disp(self, op):
        """Index displacement byte for (ix+d)."""
        if op.expr is None:
            return 0
        v = self.check(self.ev(op.expr), -128, 127, "index displacement")
        return v & 0xFF

    def rel(self, expr):
        """Relative jump displacement, counted from the next instruction."""
        target = self.ev(expr)
        d = target - (self.cur_pc + 2)
        if self.pass_no == 2 and not -128 <= d <= 127:
            raise LineError("relative jump out of range (%d, allowed "
                            "-128..127)" % d)
        return d & 0xFF

    # ----- operand helpers ---------------------------------------------

    def r8(self, op):
        """8-bit operand: returns (prefix list, code, displacement list)
        or None.  Covers a..l, (hl), (ix+d), (iy+d), ixh, ixl, iyh, iyl."""
        if op.kind == 'reg' and op.name in REG8:
            return [], REG8[op.name], []
        if op.kind == 'reg' and op.name in HALVES:
            prefix, code = HALVES[op.name]
            return [prefix], code, []
        if op.kind == 'ind' and op.name == 'hl':
            return [], 6, []
        if op.kind == 'idx':
            return [INDEX[op.name]], 6, [self.disp(op)]
        return None

    def r8_no_halves(self, op):
        if op.kind == 'reg' and op.name in HALVES:
            return None
        return self.r8(op)

    def pair(self, op, last='sp'):
        """16-bit register: returns (prefix list, code) or None.
        last is 'sp' (most instructions) or 'af' (push/pop)."""
        if op.kind != 'reg':
            return None
        if op.name in INDEX:
            return [INDEX[op.name]], 2
        table = {'bc': 0, 'de': 1, 'hl': 2, last: 3}
        if op.name in table:
            return [], table[op.name]
        return None

    def cond(self, op, allowed=COND):
        if op.kind in ('reg', 'imm') and op.text.lower() in allowed:
            return allowed[op.text.lower()]
        return None

    # ----- instruction encoders ----------------------------------------

    def bad(self):
        raise LineError("invalid operands for %s" % self.cur_op.upper())

    def nargs(self, ops, *counts):
        if len(ops) not in counts:
            raise LineError("wrong number of operands for %s"
                            % self.cur_op.upper())

    def enc_ld(self, ops):
        self.nargs(ops, 2)
        dst, src = ops
        rd = self.r8(dst)
        rs = self.r8(src)
        # 8-bit register / memory to register / memory
        if rd and rs:
            mem_d = dst.kind in ('ind', 'idx')
            mem_s = src.kind in ('ind', 'idx')
            if mem_d and mem_s:
                self.bad()
            if dst.kind == 'idx' or src.kind == 'idx':
                other = src if dst.kind == 'idx' else dst
                if not other.is_reg(*REG8):
                    self.bad()
                prefix = (rd if dst.kind == 'idx' else rs)[0]
            elif rd[0] or rs[0]:
                # ixh/ixl/iyh/iyl: the other side can not be h, l or (hl)
                for op in (dst, src):
                    if op.kind == 'ind' or op.is_reg('h', 'l'):
                        self.bad()
                if rd[0] and rs[0] and rd[0] != rs[0]:
                    self.bad()
                prefix = rd[0] or rs[0]
            else:
                prefix = []
            return prefix + [0x40 | rd[1] << 3 | rs[1]] + rd[2] + rs[2]
        # 8-bit immediate
        if rd and src.kind == 'imm':
            return rd[0] + [0x06 | rd[1] << 3] + rd[2] + [self.imm8(src.expr)]
        # Accumulator special forms
        if dst.is_reg('a'):
            if src.kind == 'ind' and src.name == 'bc':
                return [0x0A]
            if src.kind == 'ind' and src.name == 'de':
                return [0x1A]
            if src.kind == 'mem':
                return [0x3A] + self.imm16(src.expr)
            if src.is_reg('i'):
                return [0xED, 0x57]
            if src.is_reg('r'):
                return [0xED, 0x5F]
        if src.is_reg('a'):
            if dst.kind == 'ind' and dst.name == 'bc':
                return [0x02]
            if dst.kind == 'ind' and dst.name == 'de':
                return [0x12]
            if dst.kind == 'mem':
                return [0x32] + self.imm16(dst.expr)
            if dst.is_reg('i'):
                return [0xED, 0x47]
            if dst.is_reg('r'):
                return [0xED, 0x4F]
        # 16-bit loads
        pd = self.pair(dst)
        if pd:
            prefix, code = pd
            if src.kind == 'imm':
                return prefix + [0x01 | code << 4] + self.imm16(src.expr)
            if src.kind == 'mem':
                if code == 2:
                    return prefix + [0x2A] + self.imm16(src.expr)
                return [0xED, 0x4B | code << 4] + self.imm16(src.expr)
            if dst.is_reg('sp') and src.is_reg('hl', 'ix', 'iy'):
                return self.pair(src)[0] + [0xF9]
        if dst.kind == 'mem':
            ps = self.pair(src)
            if ps:
                prefix, code = ps
                if code == 2:
                    return prefix + [0x22] + self.imm16(dst.expr)
                return [0xED, 0x43 | code << 4] + self.imm16(dst.expr)
        self.bad()

    def enc_alu(self, ops):
        code = ALU[self.cur_op]
        self.nargs(ops, 1, 2)
        if len(ops) == 2 and ops[0].is_reg('hl', 'ix', 'iy'):
            return self.enc_alu16(ops)
        if len(ops) == 2:
            if not ops[0].is_reg('a'):
                self.bad()
            src = ops[1]
        else:
            src = ops[0]
        r = self.r8(src)
        if r:
            return r[0] + [0x80 | code << 3 | r[1]] + r[2]
        if src.kind == 'imm':
            return [0xC6 | code << 3, self.imm8(src.expr)]
        self.bad()

    def enc_alu16(self, ops):
        dst, src = ops
        op = self.cur_op
        if op not in ('add', 'adc', 'sbc'):
            self.bad()
        ps = self.pair(src)
        if not ps:
            self.bad()
        if dst.name == 'hl':
            if ps[0]:
                self.bad()
            if op == 'add':
                return [0x09 | ps[1] << 4]
            if op == 'adc':
                return [0xED, 0x4A | ps[1] << 4]
            return [0xED, 0x42 | ps[1] << 4]
        # add ix,rr / add iy,rr : rr is bc, de, sp or the same index reg
        if op != 'add':
            self.bad()
        if src.is_reg('hl') or (ps[0] and src.name != dst.name):
            self.bad()
        return [INDEX[dst.name], 0x09 | ps[1] << 4]

    def enc_incdec(self, ops):
        self.nargs(ops, 1)
        op = ops[0]
        dec = self.cur_op == 'dec'
        r = self.r8(op)
        if r:
            return r[0] + [(0x05 if dec else 0x04) | r[1] << 3] + r[2]
        p = self.pair(op)
        if p:
            return p[0] + [(0x0B if dec else 0x03) | p[1] << 4]
        self.bad()

    def enc_pushpop(self, ops):
        self.nargs(ops, 1)
        p = self.pair(ops[0], last='af')
        if not p:
            self.bad()
        base = 0xC5 if self.cur_op == 'push' else 0xC1
        return p[0] + [base | p[1] << 4]

    def enc_rotate(self, ops):
        self.nargs(ops, 1)
        r = self.r8_no_halves(ops[0])
        if not r:
            self.bad()
        code = ROTATE[self.cur_op] << 3 | r[1]
        if r[0]:
            return r[0] + [0xCB] + r[2] + [code]
        return [0xCB, code]

    def enc_bitop(self, ops):
        self.nargs(ops, 2)
        if ops[0].kind != 'imm':
            self.bad()
        bit = self.check(self.ev(ops[0].expr), 0, 7, "bit number") & 7
        r = self.r8_no_halves(ops[1])
        if not r:
            self.bad()
        code = BITOPS[self.cur_op] | bit << 3 | r[1]
        if r[0]:
            return r[0] + [0xCB] + r[2] + [code]
        return [0xCB, code]

    def enc_jp(self, ops):
        self.nargs(ops, 1, 2)
        if len(ops) == 1:
            op = ops[0]
            if op.kind == 'ind' and op.name == 'hl':
                return [0xE9]
            if op.kind == 'idx' and op.expr is None:
                return [INDEX[op.name], 0xE9]
            if op.kind == 'imm':
                return [0xC3] + self.imm16(op.expr)
            self.bad()
        cc = self.cond(ops[0])
        if cc is None or ops[1].kind != 'imm':
            self.bad()
        return [0xC2 | cc << 3] + self.imm16(ops[1].expr)

    def enc_call(self, ops):
        self.nargs(ops, 1, 2)
        if len(ops) == 1:
            if ops[0].kind != 'imm':
                self.bad()
            return [0xCD] + self.imm16(ops[0].expr)
        cc = self.cond(ops[0])
        if cc is None or ops[1].kind != 'imm':
            self.bad()
        return [0xC4 | cc << 3] + self.imm16(ops[1].expr)

    def enc_ret(self, ops):
        self.nargs(ops, 0, 1)
        if not ops:
            return [0xC9]
        cc = self.cond(ops[0])
        if cc is None:
            self.bad()
        return [0xC0 | cc << 3]

    def enc_jr(self, ops):
        self.nargs(ops, 1, 2)
        if len(ops) == 1:
            if ops[0].kind != 'imm':
                self.bad()
            return [0x18, self.rel(ops[0].expr)]
        short = {'nz': 0, 'z': 1, 'nc': 2, 'c': 3}
        cc = self.cond(ops[0], short)
        if cc is None or ops[1].kind != 'imm':
            self.bad()
        return [0x20 | cc << 3, self.rel(ops[1].expr)]

    def enc_djnz(self, ops):
        self.nargs(ops, 1)
        if ops[0].kind != 'imm':
            self.bad()
        return [0x10, self.rel(ops[0].expr)]

    def enc_rst(self, ops):
        self.nargs(ops, 1)
        if ops[0].kind != 'imm':
            self.bad()
        v = self.ev(ops[0].expr)
        if self.pass_no == 2 and v not in range(0, 0x40, 8):
            raise LineError("invalid RST address %d (allowed 0, 8, 10h, "
                            "18h, 20h, 28h, 30h, 38h)" % v)
        return [0xC7 | (v & 0x38)]

    def enc_im(self, ops):
        self.nargs(ops, 1)
        if ops[0].kind != 'imm':
            self.bad()
        v = self.check(self.ev(ops[0].expr), 0, 2, "interrupt mode")
        return [0xED, [0x46, 0x56, 0x5E][v if v in (0, 1, 2) else 0]]

    def enc_ex(self, ops):
        self.nargs(ops, 2)
        a, b = ops
        if a.is_reg('de') and b.is_reg('hl'):
            return [0xEB]
        if a.is_reg('af') and b.is_reg("af'", 'af'):
            return [0x08]
        if a.kind == 'ind' and a.name == 'sp' and b.is_reg('hl', 'ix', 'iy'):
            return self.pair(b)[0] + [0xE3]
        self.bad()

    def enc_in(self, ops):
        self.nargs(ops, 1, 2)
        if len(ops) == 1:
            if ops[0].kind == 'ind' and ops[0].name == 'c':
                return [0xED, 0x70]
            self.bad()
        dst, src = ops
        if src.kind == 'ind' and src.name == 'c':
            if dst.is_reg(*REG8):
                return [0xED, 0x40 | REG8[dst.name] << 3]
            if dst.kind == 'imm' and dst.text.lower() == 'f':
                return [0xED, 0x70]
            self.bad()
        if dst.is_reg('a') and src.kind == 'mem':
            return [0xDB, self.imm8(src.expr)]
        self.bad()

    def enc_out(self, ops):
        self.nargs(ops, 2)
        dst, src = ops
        if dst.kind == 'ind' and dst.name == 'c':
            if src.is_reg(*REG8):
                return [0xED, 0x41 | REG8[src.name] << 3]
            if src.kind == 'imm' and self.ev(src.expr) == 0:
                return [0xED, 0x71]
            self.bad()
        if dst.kind == 'mem' and src.is_reg('a'):
            return [0xD3, self.imm8(dst.expr)]
        self.bad()

    ENCODERS = {
        'ld': enc_ld, 'inc': enc_incdec, 'dec': enc_incdec,
        'push': enc_pushpop, 'pop': enc_pushpop,
        'bit': enc_bitop, 'res': enc_bitop, 'set': enc_bitop,
        'jp': enc_jp, 'call': enc_call, 'ret': enc_ret, 'jr': enc_jr,
        'djnz': enc_djnz, 'rst': enc_rst, 'im': enc_im, 'ex': enc_ex,
        'in': enc_in, 'out': enc_out,
    }

    def encode(self, op, args):
        self.cur_op = op
        # "rrd (hl)" / "rld (hl)" is another common spelling
        if op in ('rrd', 'rld') and len(args) == 1 \
                and args[0].replace(" ", "").lower() == "(hl)":
            args = []
        if op in IMPLIED:
            if args:
                raise LineError("%s takes no operands" % op.upper())
            return list(IMPLIED[op])
        ops = [parse_operand(a) for a in args]
        if op in ALU:
            return self.enc_alu(ops)
        if op in ROTATE:
            return self.enc_rotate(ops)
        if op in self.ENCODERS:
            return self.ENCODERS[op](self, ops)
        raise LineError("unknown instruction '%s'" % op)

    # ----- directives ---------------------------------------------------

    def directive(self, op, args):
        if op == 'org':
            if len(args) != 1:
                raise LineError("ORG needs one value")
            v = self.ev_now(args[0], "ORG")
            if not 0 <= v <= 0xFFFF:
                raise LineError("ORG address out of range (%d)" % v)
            self.pc = v
            self.orgs.append(v)
            return []
        if op in ('defb', 'db', 'byte', 'defm'):
            if not args:
                raise LineError("%s needs at least one value" % op.upper())
            out = []
            for a in args:
                s = string_literal(a)
                if s is not None:
                    for ch in s:
                        if ord(ch) > 255:
                            raise LineError("character out of range")
                        out.append(ord(ch))
                else:
                    out.append(self.imm8(a))
            return out
        if op in ('defw', 'dw', 'word'):
            if not args:
                raise LineError("%s needs at least one value" % op.upper())
            out = []
            for a in args:
                out += self.imm16(a)
            return out
        if op in ('defs', 'ds'):
            if len(args) not in (1, 2):
                raise LineError("%s needs count[,fill]" % op.upper())
            count = self.ev_now(args[0], op.upper())
            if not 0 <= count <= 0x10000:
                raise LineError("%s count out of range (%d)"
                                % (op.upper(), count))
            fill = self.imm8(args[1]) if len(args) == 2 else 0
            return [fill] * count
        if op == 'assert':
            if len(args) not in (1, 2):
                raise LineError('ASSERT needs expr[, "message"]')
            if self.pass_no == 2 and self.ev(args[0]) == 0:
                msg = args[0]
                if len(args) == 2:
                    msg = string_literal(args[1])
                    if msg is None:
                        msg = args[1]
                raise LineError("assertion failed: %s" % msg)
            return []
        raise LineError("unknown directive '%s'" % op)

    # ----- the passes ---------------------------------------------------

    def emit(self, data):
        if self.pass_no == 2:
            for k, b in enumerate(data):
                addr = self.pc + k
                if addr > 0xFFFF:
                    raise LineError("code goes past address $FFFF")
                if addr in self.memory:
                    raise LineError("address $%04X is already used "
                                    "(ORG goes back over earlier code)"
                                    % addr)
                self.memory[addr] = b
        elif self.pc + len(data) > 0x10000:
            raise LineError("code goes past address $FFFF")
        self.pc += len(data)

    def define_label(self, st):
        name = st.label
        if not name.startswith('.'):
            self.scope = name
        full = self.full_name(name, self.scope)
        if self.pass_no == 1:
            if full in self.labels or full in self.equs:
                raise LineError("symbol '%s' is already defined" % full)
            self.labels[full] = self.pc

    def define_equ(self, st):
        full = self.full_name(st.equ_name, self.scope)
        if self.pass_no == 1:
            if full in self.labels or full in self.equs:
                raise LineError("symbol '%s' is already defined" % full)
            if st.equ_expr.strip() == "":
                raise LineError("missing value for '%s'" % full)
            self.equs[full] = (st.equ_expr, self.pc, self.scope)
            # Try now, so that later ORG / DEFS lines can use it.
            try:
                self.lookup(st.equ_name)
            except Undefined:
                pass
        else:
            value = self.lookup(st.equ_name)
            return value
        return None

    def run_pass(self, statements, pass_no):
        self.pass_no = pass_no
        self.pc = 0
        self.scope = ""
        self.orgs = []
        self.memory = {}
        for st in statements:
            self.cur_pc = self.pc
            start = self.pc
            data = []
            note = None
            try:
                if st.label is not None:
                    self.define_label(st)
                if st.equ_name is not None:
                    value = self.define_equ(st)
                    if value is not None:
                        note = value
                elif st.op is not None:
                    if st.op in DIRECTIVES:
                        data = self.directive(st.op, st.args)
                        if st.op == 'org':
                            start = self.pc
                    else:
                        data = self.encode(st.op, st.args)
                    self.emit(data)
            except LineError as e:
                self.errors.append((st.filename, st.lineno, str(e)))
                data = []
            if pass_no == 2:
                self.listing.append((start, data, note, st))
            if len(self.errors) >= 100:
                break

    def symbols(self):
        result = dict(self.labels)
        for name in self.equs:
            result[name] = self.values[name]
        return result


def assemble_full(text, filename="<src>"):
    """Assemble and return the Assembler object (for listings)."""
    errors = []
    statements = []
    read_source(text, filename, statements, errors)
    if errors:
        raise AsmError(errors)
    asm = Assembler()
    asm.run_pass(statements, 1)
    if asm.errors:
        raise AsmError(asm.errors)
    asm.listing = []
    asm.run_pass(statements, 2)
    if asm.errors:
        raise AsmError(asm.errors)
    if asm.memory:
        lo = min(asm.memory)
        hi = max(asm.memory)
        data = bytes(asm.memory.get(a, 0) for a in range(lo, hi + 1))
    else:
        lo = min(asm.orgs) if asm.orgs else 0
        data = b""
    asm.origin = lo
    asm.data = data
    return asm


def assemble(text, filename="<src>"):
    """Assemble source text. Returns (origin, bytes, symbols dict).
    Raises AsmError with "file:line: message" lines on any error."""
    asm = assemble_full(text, filename)
    return asm.origin, asm.data, asm.symbols()


def format_listing(asm):
    lines = []
    for addr, data, note, st in asm.listing:
        if data:
            for k in range(0, len(data), 4):
                if k >= 16:
                    lines.append("%04X  ...  (%d bytes in all)"
                                 % (addr + k, len(data)))
                    break
                chunk = " ".join("%02X" % b for b in data[k:k + 4])
                text = st.text if k == 0 else ""
                lines.append("%04X  %-12s %s"
                             % ((addr + k) & 0xFFFF, chunk, text))
        elif note is not None:
            lines.append("      =%-11X %s" % (note & 0xFFFF, st.text))
        elif st.op is not None or st.label is not None:
            lines.append("%04X  %-12s %s" % (addr & 0xFFFF, "", st.text))
        else:
            lines.append("      %-12s %s" % ("", st.text))
    return "\n".join(line.rstrip() for line in lines) + "\n"


def main(argv=None):
    ap = argparse.ArgumentParser(description="Small two-pass Z80 assembler")
    ap.add_argument("source")
    ap.add_argument("-o", "--output", required=True, help="binary output")
    ap.add_argument("-l", "--listing", help="listing file")
    ap.add_argument("-s", "--symbols", help="symbols file (NAME VALUE)")
    args = ap.parse_args(argv)
    try:
        with open(args.source, encoding="latin-1") as f:
            text = f.read()
    except OSError as e:
        print("%s: cannot read: %s" % (args.source, e.strerror),
              file=sys.stderr)
        return 1
    try:
        asm = assemble_full(text, args.source)
    except AsmError as e:
        for err in e.errors:
            print("%s:%d: %s" % err, file=sys.stderr)
        return 1
    with open(args.output, "wb") as f:
        f.write(asm.data)
    if args.listing:
        with open(args.listing, "w") as f:
            f.write(format_listing(asm))
    if args.symbols:
        syms = asm.symbols()
        with open(args.symbols, "w") as f:
            for name in sorted(syms):
                f.write("%s %d\n" % (name, syms[name]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
