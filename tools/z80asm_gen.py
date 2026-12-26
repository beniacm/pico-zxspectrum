#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-3.0-or-later
# z80asm_gen.py: makes pico-zxspectrum/src/ZxNextZ80Asm.S, the run loop of ZxNextZ80.c in
# Thumb-2 assembly for the Cortex-M33 (ZX_NEXT_Z80_ASM). Each instruction does what the Z80
# library of Manuel Sainz de Baranda y Goñi (Z80 v0.2, sources/Z80.c, Copyright (C) 1999-2026
# Manuel Sainz de Baranda y Goñi, LGPL-3.0-or-later; ZxNextZ80.c is its changed copy) does for
# it: the same registers, flags (bits 3 and 5 too), R, MEMPTR, Q, DATA and cycles, the memory
# and the callbacks in the same order. The instructions are made by family
# from one macro each (the flags of a family come from one place). The opcodes not made here go
# to the library's functions (the fallback). Run it after a change; the .S is not edited by hand.
#
# In the work tree also writes host/out/ophist/asm-set.txt: the opcodes made here ("table
# opcode" lines, the tables of the opcode counts of tools/ophist.py), for the coverage. Needs the
# assembler of the board (arm-none-eabi-, or CROSS=prefix) for the sizes of the handlers.
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
# The source: ../src (the tools of pico-zxspectrum) or ../pico-zxspectrum/src (the work tree)
SRC = os.path.join(HERE, '..', 'src')
if not os.path.exists(os.path.join(SRC, 'ZxNextZ80.c')): SRC = os.path.join(HERE, '..', 'pico-zxspectrum', 'src')
# The opcode counts (HOT=1) and the set for the coverage: in the work tree only
OPH = os.path.join(HERE, '..', 'host', 'out', 'ophist')
out = []
def e(*lines):
    for l in lines: out.append(l)

# Offsets in Z80 (ZxNextZ80.c checks them)
OFF = dict(CYCLES=0, LIMIT=4, CONTEXT=8, IN=28, OUT=32, DATA=80, IX=84, IY=86, PC=88, SP=90,
           XY=92, MEMPTR=94, F=96, A=97, AF=96, AF_=98, C=100, B=101, BC=100, BC_=102, E=104,
           D=105, DE=104, DE_=106, L=108, H=109, HL=108, HL_=110, R=112, I=113, R7=114, IM=115,
           REQUEST=116, RESUME=117, IFF1=118, IFF2=119, Q=120, OPTIONS=121, INT_LINE=122,
           HALT_LINE=123)
R8 = {0: 'B', 1: 'C', 2: 'D', 3: 'E', 4: 'H', 5: 'L', 7: 'A'}
SS = {0: 'BC', 1: 'DE', 2: 'HL', 3: 'SP'}
TT = {0: 'BC', 1: 'DE', 2: 'HL', 3: 'AF'}
SF, ZF, YF, HF, XF, PF, NF, CF = 128, 64, 32, 16, 8, 4, 2, 1

labn = [0]
def L(p='L'):
    labn[0] += 1
    return '.L%s%d' % (p, labn[0])

# The handler tables: name -> 256 labels (None: the fallback)
tables = {'main': [None] * 256, 'cb': [None] * 256, 'ed': [None] * 256, 'xy': [None] * 256, 'xycb': [None] * 256}
bodies = []          # (label, [lines])
def handler(table, ops, lines, name=None):
    lab = name or ('op_%s_%02x' % (table, ops[0]))
    bodies.append((lab, lines))
    for o in ops: tables[table][o] = lab
    return lab

# ---- the traps of the tape routines ----
# While ZxSpectrum catches the tape routines of the 48 BASIC ROM, the first word of the fetch window
# has bit 17 (ZxSpectrum::nextPaceWatch: only when the ROM has these two opcodes there). The fetch at
# the three addresses must then be the callback: the handlers of the three opcodes look at PC first and
# end the loop there, with R as before the fetch, and the C does the instruction. So no other
# instruction pays for the traps. (r1 is free at the start of all; in a,(n) has it for the two
# instructions less that it does not keep the port around the spill)
TRAPS = {0x21: 0x04C2, 0x14: 0x0556, 0xDB: 0x0562}
TRAP_DB_BYTES = 20
def trap(op, lines):
    if op == 0xDB:
        # (longer than a cbz reaches: first the bits that 0x0562 has not, then the address)
        return ['tst.w r6, #0xfa00', 'beq 8f', '7:'] + lines + \
            ['8:', 'subw r1, r6, #0x%04x' % TRAPS[op], 'cmp r1, #0', 'bne 7b', 'ldr r1, [r5, #64]', 'lsls r1, r1, #14', 'bpl 7b', 'subs r9, #1', 'b done']
    return ['subw r1, r6, #0x%04x' % TRAPS[op], 'cbz r1, 8f', '7:'] + lines + \
        ['8:', 'ldr r1, [r5, #64]', 'lsls r1, r1, #14', 'bpl 7b', 'subs r9, #1', 'b done']

# ---- small pieces (lines) ----
def ld(reg, rd, size='b'):
    return ['ldr%s %s, [r4, #%d]' % (size, rd, OFF[reg])]
def st(reg, rs, size='b'):
    return ['str%s %s, [r4, #%d]' % (size, rs, OFF[reg])]
def q0(): return ['movs r11, #0']
def pc_add(k): return ['adds r6, #%d' % k, 'uxth r6, r6']
def read(rd, ra, t='r3'):
    # rd = the byte at the 16-bit address in ra (ra stays)
    return ['lsrs %s, %s, #13' % (t, ra), 'ldr %s, [r5, %s, lsl #2]' % (t, t), 'ldrb %s, [%s, %s]' % (rd, t, ra)]
def write(ra, rv, t='r3'):
    # the byte rv to the 16-bit address ra, if its slot can be written (ra, rv stay)
    l = L('w')
    return ['lsrs %s, %s, #13' % (t, ra), 'adds %s, #8' % t, 'ldr %s, [r5, %s, lsl #2]' % (t, t), 'cbz %s, %s' % (t, l), 'strb %s, [%s, %s]' % (rv, t, ra), '%s:' % l]
def fetchb(rd, k, ta='r1', t='r3'):
    # rd = the byte at PC + k (ta: its address)
    return ['adds %s, r6, #%d' % (ta, k), 'uxth %s, %s' % (ta, ta)] + read(rd, ta, t)
def fetchw(rd, k, ta='r1', t='r3'):
    # rd = the word at PC + k (low byte first); r2 is the page of PC (from the dispatch) when
    # both bytes are in the same 8K slot as PC, else byte by byte
    slow, end = L('fw'), L('fe')
    return ['lsls %s, r6, #19' % ta, 'cmn %s, #%d' % (ta, (k + 1) << 19), 'bcs %s' % slow,
            'add %s, r2, r6' % ta, 'ldrh %s, [%s, #%d]' % (rd, ta, k), 'b %s' % end,
            '%s:' % slow] + fetchw_slow(rd, k, ta, t) + ['%s:' % end]
def fetchw_slow(rd, k, ta, t):
    # the two bytes from two slots (rare: the low one is the last byte of a slot); when rd is
    # also ta, a third register is kept on the stack for the address
    if rd != ta:
        return fetchb(rd, k, ta, t) + ['adds %s, #1' % ta, 'uxth %s, %s' % (ta, ta)] + read(t, ta, t) + ['orr %s, %s, %s, lsl #8' % (rd, rd, t)]
    s = [x for x in ('r0', 'r1', 'r3') if x not in (rd, t)][0]
    return ['push {%s}' % s] + fetchw_slow(rd, k, s, t) + ['pop {%s}' % s]
def read16(rd, ra, t1='r1', t='r3'):
    # rd = the word at ra, ra + 1 (ra stays; t1 is spoiled)
    return read(rd, ra, t) + ['adds %s, %s, #1' % (t1, ra), 'uxth %s, %s' % (t1, t1)] + read(t, t1, t) + ['orr %s, %s, %s, lsl #8' % (rd, rd, t)]
def write16f(ra, rv, t1='r1', t='r3'):
    # low byte to ra, then high byte to ra + 1 (WRITE_16F); rv stays, t1 spoiled, needs r2 free? no
    return write(ra, rv, t) + ['adds %s, %s, #1' % (t1, ra), 'uxth %s, %s' % (t1, t1), 'lsrs r2, %s, #8' % rv] + write(t1, 'r2', t)
def push(rv):
    # PUSH(rv): SP -= 2, high byte to SP + 1 first, then low to SP (WRITE_16B); spoils r0? no: r1, r2, r3
    return ld('SP', 'r1', 'h') + ['subs r1, #1', 'uxth r1, r1', 'lsrs r2, %s, #8' % rv] + write('r1', 'r2') + \
           ['subs r1, #1', 'uxth r1, r1'] + st('SP', 'r1', 'h') + write('r1', rv)
def tbl(rd, ri, which):
    # rd = byte of the flag table which at index ri
    return ['add %s, r10, %s' % (rd, ri), 'ldrb %s, [%s, #%d]' % (rd, rd, TOFF[which])]
TOFF = {'szyxp': 1024, 'inc': 1280, 'dec': 1536}

def nxt(n):
    return ['NEXT %d' % n]

# ---- conditions: (op >> 3) & 7: nz z nc c po pe p m; gives the branch to take when it is FALSE
COND = {0: (ZF, 'ne'), 1: (ZF, 'eq'), 2: (CF, 'ne'), 3: (CF, 'eq'), 4: (PF, 'ne'), 5: (PF, 'eq'), 6: (SF, 'ne'), 7: (SF, 'eq')}
def cond_false(c, lab):
    # branch to lab when condition c is false (spoils r0)
    bit, br = COND[c]
    return ld('F', 'r0') + ['tst r0, #%d' % bit, 'b%s %s' % (br, lab)]

# ======== main table ========
# 00 nop
handler('main', [0x00], q0() + pc_add(1) + nxt(4))
# ld rr,nn
for s in range(4):
    handler('main', [0x01 | s << 4], fetchw('r0', 1) + st(SS[s], 'r0', 'h') + q0() + pc_add(3) + nxt(10))
# ld (bc),a / ld (de),a: MEMPTRL = low + 1, MEMPTRH = A
for s, reg in ((0, 'BC'), (1, 'DE')):
    handler('main', [0x02 | s << 4], q0() + pc_add(1) + ld(reg, 'r1', 'h') + ld('A', 'r0') +
            ['adds r2, r1, #1'] + st('MEMPTR', 'r2') + ['strb r0, [r4, #%d]' % (OFF['MEMPTR'] + 1)] + write('r1', 'r0') + nxt(7))
# ld a,(bc) / ld a,(de): MEMPTR = rr + 1
for s, reg in ((0, 'BC'), (1, 'DE')):
    handler('main', [0x0A | s << 4], q0() + ld(reg, 'r1', 'h') + ['adds r2, r1, #1'] + st('MEMPTR', 'r2', 'h') +
            read('r0', 'r1') + st('A', 'r0') + pc_add(1) + nxt(7))
# inc rr / dec rr
for s in range(4):
    handler('main', [0x03 | s << 4], q0() + ld(SS[s], 'r0', 'h') + ['adds r0, #1'] + st(SS[s], 'r0', 'h') + pc_add(1) + nxt(6))
    handler('main', [0x0B | s << 4], q0() + ld(SS[s], 'r0', 'h') + ['subs r0, #1'] + st(SS[s], 'r0', 'h') + pc_add(1) + nxt(6))
# inc r / dec r: F = table[t] | CF (the table has SF ZF YF HF XF PF NF of the result)
def incdec(dec, rin, rout):
    # rin: the value; rout: the result; F and Q set; spoils r2, r3
    return [('subs' if dec else 'adds') + ' %s, %s, #1' % (rout, rin), 'uxtb %s, %s' % (rout, rout)] + \
           tbl('r2', rout, 'dec' if dec else 'inc') + ld('F', 'r3') + ['and r3, r3, #1', 'orr r11, r2, r3'] + st('F', 'r11')
for j, reg in R8.items():
    handler('main', [0x04 | j << 3], ld(reg, 'r0') + incdec(0, 'r0', 'r1') + st(reg, 'r1') + pc_add(1) + nxt(4))
    handler('main', [0x05 | j << 3], ld(reg, 'r0') + incdec(1, 'r0', 'r1') + st(reg, 'r1') + pc_add(1) + nxt(4))
# inc (hl) / dec (hl): PC++ first, then read, V, write
for dec in (0, 1):
    handler('main', [0x34 | dec], pc_add(1) + ld('HL', 'r1', 'h') + read('r0', 'r1') + incdec(dec, 'r0', 'r0') + write('r1', 'r0') + nxt(11))
# ld r,n / ld (hl),n
for j, reg in R8.items():
    handler('main', [0x06 | j << 3], q0() + fetchb('r0', 1) + st(reg, 'r0') + pc_add(2) + nxt(7))
handler('main', [0x36], q0() + fetchb('r0', 1) + ld('HL', 'r1', 'h') + write('r1', 'r0') + pc_add(2) + nxt(10))
# rlca rrca rla rra: F = SZP kept | YX of A | CF
def rot_a(kind):
    l = ld('A', 'r0') + ld('F', 'r3')
    if kind == 'rlca': l += ['lsls r1, r0, #1', 'orr r1, r1, r0, lsr #7', 'uxtb r1, r1', 'and r2, r1, #%d' % (YF | XF | CF)]
    if kind == 'rrca': l += ['lsrs r1, r0, #1', 'orr r1, r1, r0, lsl #7', 'uxtb r1, r1', 'and r2, r1, #%d' % (YF | XF), 'orr r2, r2, r1, lsr #7']
    if kind == 'rla': l += ['and r2, r3, #1', 'orr r1, r2, r0, lsl #1', 'uxtb r1, r1', 'and r2, r1, #%d' % (YF | XF), 'orr r2, r2, r0, lsr #7']
    if kind == 'rra': l += ['lsrs r1, r0, #1', 'orr r1, r1, r3, lsl #7', 'uxtb r1, r1', 'and r2, r1, #%d' % (YF | XF), 'and r0, r0, #1', 'orr r2, r2, r0']
    l += ['and r3, r3, #%d' % (SF | ZF | PF), 'orr r11, r2, r3'] + st('F', 'r11') + st('A', 'r1') + pc_add(1) + nxt(4)
    return l
for op, kind in ((0x07, 'rlca'), (0x0F, 'rrca'), (0x17, 'rla'), (0x1F, 'rra')):
    handler('main', [op], rot_a(kind))
# ex af,af'
handler('main', [0x08], q0() + ['ldr r0, [r4, #%d]' % OFF['AF'], 'ror r0, r0, #16', 'str r0, [r4, #%d]' % OFF['AF']] + pc_add(1) + nxt(4))
# add hl,rr / add XY,ww (16-bit add): F = SZP kept | YX of the high byte | HF | CF; MEMPTR = lhs + 1
def add16(lhs_reg, rhs_lines):
    # rhs_lines leave the right side in r1
    return rhs_lines + ld(lhs_reg, 'r0', 'h') + ['adds r2, r0, #1'] + st('MEMPTR', 'r2', 'h') + \
        ['add r2, r0, r1', 'eor r3, r0, r1', 'eor r3, r3, r2', 'lsrs r3, r3, #8', 'and r3, r3, #%d' % HF,
         'orr r3, r3, r2, lsr #16', 'lsrs r0, r2, #8', 'and r0, r0, #%d' % (YF | XF), 'orr r3, r3, r0'] + \
        st(lhs_reg, 'r2', 'h') + ld('F', 'r0') + ['and r0, r0, #%d' % (SF | ZF | PF), 'orr r11, r3, r0'] + st('F', 'r11')
for s in range(4):
    handler('main', [0x09 | s << 4], add16('HL', ld(SS[s], 'r1', 'h')) + pc_add(1) + nxt(11))
# djnz / jr / jr cc: the offset is always read; MEMPTR = the new PC when taken
def jr(cond_lines, taken, nottaken, pre=()):
    lab = L('jr')
    return list(pre) + q0() + fetchb('r0', 1) + cond_lines(lab) + \
        ['sxtb r0, r0', 'adds r6, #2', 'add r6, r6, r0', 'uxth r6, r6'] + st('MEMPTR', 'r6', 'h') + nxt(taken) + \
        ['%s:' % lab] + pc_add(2) + nxt(nottaken)
handler('main', [0x10], jr(lambda lab: ld('B', 'r1') + ['subs r1, #1', 'uxtb r1, r1'] + st('B', 'r1') + ['cmp r1, #0', 'beq %s' % lab], 13, 8))
handler('main', [0x18], jr(lambda lab: [], 12, 12))
for c in range(4):
    handler('main', [0x20 | c << 3], jr(lambda lab, c=c: ld('F', 'r1') + ['tst r1, #%d' % COND[c][0], 'b%s %s' % (COND[c][1], lab)], 12, 7))
# ld (nn),hl / ld hl,(nn): MEMPTR = nn + 1
handler('main', [0x22], q0() + fetchw('r0', 1) + ['adds r1, r0, #1'] + st('MEMPTR', 'r1', 'h') + ['mov r12, r0'] +
        ld('HL', 'r0', 'h') + ['mov r2, r12'] + write('r2', 'r0') + ['adds r1, r2, #1', 'uxth r1, r1', 'lsrs r0, r0, #8'] + write('r1', 'r0') +
        ['movs r12, #0x22'] + pc_add(3) + nxt(16))
handler('main', [0x2A], q0() + fetchw('r0', 1) + ['adds r1, r0, #1'] + st('MEMPTR', 'r1', 'h') + ['mov r2, r0'] + read16('r0', 'r2') +
        st('HL', 'r0', 'h') + pc_add(3) + nxt(16))
# cpl: F = SZPC kept | YX of the new A | HF | NF
handler('main', [0x2F], ld('A', 'r0') + ['mvns r0, r0', 'uxtb r0, r0'] + st('A', 'r0') + ld('F', 'r1') +
        ['and r1, r1, #%d' % (SF | ZF | PF | CF), 'and r2, r0, #%d' % (YF | XF), 'orr r1, r1, r2', 'orr r11, r1, #%d' % (HF | NF)] + st('F', 'r11') + pc_add(1) + nxt(4))
# ld (nn),a: MEMPTRL = nn + 1, MEMPTRH = A; ld a,(nn): MEMPTR = nn + 1
handler('main', [0x32], q0() + fetchw('r1', 1) + ld('A', 'r0') + ['adds r2, r1, #1'] + st('MEMPTR', 'r2') +
        ['strb r0, [r4, #%d]' % (OFF['MEMPTR'] + 1)] + write('r1', 'r0') + pc_add(3) + nxt(13))
handler('main', [0x3A], q0() + fetchw('r1', 1) + ['adds r2, r1, #1'] + st('MEMPTR', 'r2', 'h') + read('r0', 'r1') + st('A', 'r0') + pc_add(3) + nxt(13))
# scf / ccf: YF XF from ((F ^ Q) & options | A); Q is the Q before
def xcf(ccf):
    l = ld('F', 'r0') + ld('OPTIONS', 'r1') + ['eor r2, r0, r11', 'and r2, r2, r1'] + ld('A', 'r1') + ['orr r2, r2, r1', 'and r2, r2, #%d' % (YF | XF)]
    if ccf: l += ['and r1, r0, #%d' % (SF | ZF | PF | CF), 'eor r1, r1, #1', 'orr r2, r2, r1', 'and r1, r0, #1', 'orr r2, r2, r1, lsl #4']
    else: l += ['and r1, r0, #%d' % (SF | ZF | PF), 'orr r2, r2, r1', 'orr r2, r2, #1']
    return l + ['mov r11, r2'] + st('F', 'r11') + pc_add(1) + nxt(4)
handler('main', [0x37], xcf(0))
handler('main', [0x3F], xcf(1))
# ld r,r' / ld r,(hl) / ld (hl),r
for j, rj in R8.items():
    for k, rk in R8.items():
        handler('main', [0x40 | j << 3 | k], q0() + ld(rk, 'r0') + st(rj, 'r0') + pc_add(1) + nxt(4))
    handler('main', [0x46 | j << 3], q0() + ld('HL', 'r1', 'h') + read('r0', 'r1') + st(rj, 'r0') + pc_add(1) + nxt(7))
    handler('main', [0x70 | j], q0() + pc_add(1) + ld('HL', 'r1', 'h') + ld(rj, 'r0') + write('r1', 'r0') + nxt(7))

def alu_op(u, src_lines, cycles, pc_inc):
    # A op (the value src_lines leaves in r3); U: 0 add 1 adc 2 sub 3 sbc 4 and 5 xor 6 or 7 cp
    l = list(src_lines) + ld('A', 'r0')
    if u == 4: l += ['ands r0, r0, r3'] + st('A', 'r0') + tbl('r11', 'r0', 'szyxp') + ['orr r11, r11, #%d' % HF]
    elif u == 5: l += ['eors r0, r0, r3'] + st('A', 'r0') + tbl('r11', 'r0', 'szyxp')
    elif u == 6: l += ['orrs r0, r0, r3'] + st('A', 'r0') + tbl('r11', 'r0', 'szyxp')
    else:
        if u == 0: l += ['add r1, r0, r3']
        if u == 1: l += ld('F', 'r2') + ['and r2, r2, #1', 'add r1, r0, r3', 'add r1, r1, r2']
        if u in (2, 7): l += ['sub r1, r0, r3']
        if u == 3: l += ld('F', 'r2') + ['and r2, r2, #1', 'sub r1, r0, r3', 'sub r1, r1, r2']
        # HF = (A ^ rhs ^ t) & HF; CF = bit 8 of t (carry, or borrow as t is negative)
        l += ['eor r2, r0, r3', 'eor r2, r2, r1', 'and r11, r2, #%d' % HF, 'ubfx r2, r1, #8, #1', 'orr r11, r11, r2']
        # PF = overflow: ((A ^ rhs') & (A ^ t)) bit 7, rhs' = ~rhs for add and adc
        if u in (0, 1): l += ['mvn r2, r3', 'eor r2, r2, r0']
        else: l += ['eor r2, r0, r3']
        l += ['eor r0, r0, r1', 'and r2, r2, r0', 'lsrs r2, r2, #5', 'and r2, r2, #%d' % PF, 'orr r11, r11, r2']
        l += ['uxtb r1, r1']
        if u == 7:
            # cp: SF and ZF of t, YF and XF of rhs, NF
            l += ['and r2, r1, #%d' % SF, 'orr r11, r11, r2', 'cmp r1, #0', 'it eq', 'orreq r11, r11, #%d' % ZF,
                  'and r2, r3, #%d' % (YF | XF), 'orr r11, r11, r2', 'orr r11, r11, #%d' % NF]
        else:
            l += st('A', 'r1') + tbl('r2', 'r1', 'szyxp') + ['bic r2, r2, #%d' % PF, 'orr r11, r11, r2']
            if u in (2, 3): l += ['orr r11, r11, #%d' % NF]
    l += st('F', 'r11') + pc_add(pc_inc) + nxt(cycles)
    return l
for u in range(8):
    for k, rk in R8.items():
        handler('main', [0x80 | u << 3 | k], alu_op(u, ld(rk, 'r3'), 4, 1))
    handler('main', [0x86 | u << 3], alu_op(u, ld('HL', 'r1', 'h') + read('r3', 'r1', 'r2'), 7, 1))
    handler('main', [0xC6 | u << 3], alu_op(u, fetchb('r3', 1, 'r1', 'r2'), 7, 2))

# ret / ret cc: MEMPTR = PC = the word at SP; SP += 2
def ret_lines():
    return ld('SP', 'r1', 'h') + read16('r0', 'r1', 'r2') + ['adds r1, #2'] + st('SP', 'r1', 'h') + ['mov r6, r0'] + st('MEMPTR', 'r0', 'h')
handler('main', [0xC9], q0() + ret_lines() + nxt(10))
for c in range(8):
    lab = L('rc')
    handler('main', [0xC0 | c << 3], q0() + cond_false(c, lab) + ret_lines() + nxt(11) + ['%s:' % lab] + pc_add(1) + nxt(5))
# pop / push
for t in range(4):
    handler('main', [0xC1 | t << 4], q0() + ld('SP', 'r1', 'h') + read16('r0', 'r1', 'r2') + st(TT[t], 'r0', 'h') + ['adds r1, #2'] + st('SP', 'r1', 'h') + pc_add(1) + nxt(10))
    handler('main', [0xC5 | t << 4], q0() + pc_add(1) + ld(TT[t], 'r0', 'h') + push('r0') + nxt(11))
# jp / jp cc: MEMPTR = the word always
handler('main', [0xC3], q0() + fetchw('r0', 1) + st('MEMPTR', 'r0', 'h') + ['mov r6, r0'] + nxt(10))
for c in range(8):
    lab = L('jc')
    handler('main', [0xC2 | c << 3], q0() + fetchw('r1', 1) + st('MEMPTR', 'r1', 'h') + cond_false(c, lab) + ['mov r6, r1'] + nxt(10) +
            ['%s:' % lab] + pc_add(3) + nxt(10))
# call / call cc: MEMPTR = PC = the word; push PC + 3
def call_taken():
    return ['adds r0, r6, #3', 'uxth r0, r0', 'mov r6, r12'] + push('r0')
handler('main', [0xCD], q0() + fetchw('r0', 1) + st('MEMPTR', 'r0', 'h') + ['mov r12, r0'] + call_taken() + ['movs r12, #0xCD'] + nxt(17))
for c in range(8):
    lab = L('cc')
    op = 0xC4 | c << 3
    handler('main', [op], q0() + fetchw('r1', 1) + st('MEMPTR', 'r1', 'h') + cond_false(c, lab) + ['mov r12, r1'] + call_taken() +
            ['movs r12, #0x%02X' % op] + nxt(17) + ['%s:' % lab] + pc_add(3) + nxt(10))
# rst: MEMPTR = PC = op & 0x38; push PC + 1
for n in range(8):
    op = 0xC7 | n << 3
    handler('main', [op], q0() + ['adds r0, r6, #1', 'uxth r0, r0', 'movs r6, #0x%02X' % (n << 3)] + st('MEMPTR', 'r6', 'h') + push('r0') + nxt(11))
# exx / ex de,hl / jp (hl) / ld sp,hl
handler('main', [0xD9], q0() + sum([['ldr r0, [r4, #%d]' % OFF[r], 'ror r0, r0, #16', 'str r0, [r4, #%d]' % OFF[r]] for r in ('BC', 'DE', 'HL')], []) + pc_add(1) + nxt(4))
handler('main', [0xEB], q0() + ld('DE', 'r0', 'h') + ld('HL', 'r1', 'h') + st('DE', 'r1', 'h') + st('HL', 'r0', 'h') + pc_add(1) + nxt(4))
handler('main', [0xE9], q0() + ld('HL', 'r6', 'h') + nxt(4))
handler('main', [0xF9], q0() + ld('HL', 'r0', 'h') + st('SP', 'r0', 'h') + pc_add(1) + nxt(6))
# ex (sp),hl: PC++; HL = MEMPTR = the word at SP; the old HL to SP (high byte first)
handler('main', [0xE3], q0() + pc_add(1) + ld('SP', 'r1', 'h') + read16('r0', 'r1', 'r2') + st('MEMPTR', 'r0', 'h') + ld('HL', 'r2', 'h') + st('HL', 'r0', 'h') +
        ['adds r0, r1, #1', 'uxth r0, r0', 'lsrs r12, r2, #8'] + write('r0', 'r12') + write('r1', 'r2') + ['movs r12, #0xE3'] + nxt(19))

# ---- I/O through the callbacks: the state the callback may read goes to self first, and
# what it may change comes back (the limit, the cycles, PC, the fetch window, a request) ----
def spill():
    # (r0 is lost, r1 to r3 stay)
    # (and the lane is marked: the C may change what the mark tests)
    return ['ldr r0, [r4, #L_ON]', 'orr r0, r0, #2', 'str r0, [r4, #L_ON]', 'strb r12, [r4, #%d]' % OFF['DATA'], 'strh r6, [r4, #%d]' % OFF['PC'], 'ldr r0, [r4, #%d]' % OFF['LIMIT'], 'subs r0, r0, r7',
            'str r0, [r4, #%d]' % OFF['CYCLES'], 'strb r9, [r4, #%d]' % OFF['R'], 'strb r11, [r4, #%d]' % OFF['Q']]
def reload():
    return ['RELOAD']
def io_end(n):
    # after the instruction: a request from the callback ends the loop
    lab = L('io')
    end = L('ie')
    return ['ldrb r1, [r4, #%d]' % OFF['REQUEST'], 'cbnz r1, %s' % end, 'ldr r1, [r5, #68]', 'cbnz r1, %s' % lab, '%s:' % end, 'subs r7, #%d' % n, 'b done', '%s:' % lab] + nxt(n)
# out (n),a: MEMPTRL = n + 1, MEMPTRH = A; port A << 8 | n
handler('main', [0xD3], q0() + fetchb('r0', 1) + pc_add(2) + ['adds r1, r0, #1'] + st('MEMPTR', 'r1') + ld('A', 'r2') + ['strb r2, [r4, #%d]' % (OFF['MEMPTR'] + 1),
        'orr r1, r0, r2, lsl #8', 'push {r1, r2}'] + spill() + ['pop {r1, r2}', 'mov r0, r5', 'ldr r3, [r4, #%d]' % OFF['OUT'], 'blx r3'] + reload() + io_end(11))
# in a,(n): MEMPTR = (A << 8 | n) + 1; A = in
handler('main', [0xDB], q0() + fetchb('r0', 1) + pc_add(2) + ld('A', 'r2') + ['orr r1, r0, r2, lsl #8', 'adds r0, r1, #1'] + st('MEMPTR', 'r0', 'h') +
        spill() + ['mov r0, r5', 'ldr r3, [r4, #%d]' % OFF['IN'], 'blx r3'] + reload() + st('A', 'r0') + io_end(11))

# ======== CB ========
# The CB handlers run with PC at the CB, R not yet counted for the second fetch, r0 = the opcode
# after CB; they count R, store DATA[1] and add 2 to PC (as cb_prefix does).
def cb_pre():
    return ['adds r9, #1', 'strb r0, [r4, #%d]' % (OFF['DATA'] + 1)] + pc_add(2)
def rot(g, rin, rout):
    # G of the library on rin -> rout (8 bits), F = SZYXP | CF, Q; spoils r2, r3
    l = []
    if g == 0: l += ['lsls %s, %s, #1' % (rout, rin), 'orr %s, %s, %s, lsr #7' % (rout, rout, rin), 'uxtb %s, %s' % (rout, rout), 'and r3, %s, #1' % rout]
    if g == 1: l += ['and r3, %s, #1' % rin, 'lsrs %s, %s, #1' % (rout, rin), 'orr %s, %s, %s, lsl #7' % (rout, rout, rin), 'uxtb %s, %s' % (rout, rout)]
    if g == 2: l += ['lsrs r3, %s, #7' % rin] + ld('F', 'r2') + ['and r2, r2, #1', 'orr %s, r2, %s, lsl #1' % (rout, rin), 'uxtb %s, %s' % (rout, rout)]
    if g == 3: l += ['and r3, %s, #1' % rin] + ld('F', 'r2') + ['lsls r2, r2, #7', 'orr %s, r2, %s, lsr #1' % (rout, rin), 'uxtb %s, %s' % (rout, rout)]
    if g == 4: l += ['lsrs r3, %s, #7' % rin, 'lsls %s, %s, #1' % (rout, rin), 'uxtb %s, %s' % (rout, rout)]
    if g == 5: l += ['and r3, %s, #1' % rin, 'and %s, %s, #0x80' % (rout, rin), 'orr %s, %s, %s, lsr #1' % (rout, rout, rin)]
    if g == 6: l += ['lsrs r3, %s, #7' % rin, 'lsls %s, %s, #1' % (rout, rin), 'orr %s, %s, #1' % (rout, rout), 'uxtb %s, %s' % (rout, rout)]
    if g == 7: l += ['and r3, %s, #1' % rin, 'lsrs %s, %s, #1' % (rout, rin)]
    return l + tbl('r2', rout, 'szyxp') + ['orr r11, r2, r3'] + st('F', 'r11')
def bitf(n, rv, ryx):
    # F = (t ? t & SF : ZF | PF) | (ryx & YXF) | HF | CF kept, t = rv & 1 << n; spoils r2, r3
    lab = L('bt')
    return ['ands r2, %s, #%d' % (rv, 1 << n), 'and r2, r2, #%d' % SF, 'it eq', 'moveq r2, #%d' % (ZF | PF),
            'and r3, %s, #%d' % (ryx, YF | XF), 'orr r2, r2, r3', 'orr r2, r2, #%d' % HF] + ld('F', 'r3') + ['and r3, r3, #1', 'orr r11, r2, r3'] + st('F', 'r11')
for op in range(256):
    k, n, grp = op & 7, (op >> 3) & 7, op >> 6
    if k != 6:
        rk = R8[k]
        if grp == 0: lines = ld(rk, 'r1') + rot(n, 'r1', 'r0') + st(rk, 'r0')
        elif grp == 1: lines = ld(rk, 'r1') + bitf(n, 'r1', 'r1')
        elif grp == 2: lines = ld(rk, 'r1') + ['bic r1, r1, #%d' % (1 << n)] + st(rk, 'r1') + q0()
        else: lines = ld(rk, 'r1') + ['orr r1, r1, #%d' % (1 << n)] + st(rk, 'r1') + q0()
        handler('cb', [op], cb_pre() + lines + nxt(8))
    else:
        if grp == 0: lines = ld('HL', 'r12', 'h') + read('r1', 'r12') + rot(n, 'r1', 'r0') + write('r12', 'r0'); c = 15
        elif grp == 1: lines = ld('HL', 'r12', 'h') + read('r1', 'r12') + ['ldrb r0, [r4, #%d]' % (OFF['MEMPTR'] + 1)] + bitf(n, 'r1', 'r0'); c = 12
        elif grp == 2: lines = q0() + ld('HL', 'r12', 'h') + read('r1', 'r12') + ['bic r1, r1, #%d' % (1 << n)] + write('r12', 'r1'); c = 15
        else: lines = q0() + ld('HL', 'r12', 'h') + read('r1', 'r12') + ['orr r1, r1, #%d' % (1 << n)] + write('r12', 'r1'); c = 15
        handler('cb', [op], cb_pre() + lines + ['movs r12, #0xCB'] + nxt(c))

# ======== ED ========
# As CB: PC at the ED, r0 the opcode after it; they count R and store DATA[1]; PC as the library
def ed_pre():
    return ['adds r9, #1', 'strb r0, [r4, #%d]' % (OFF['DATA'] + 1)]
# ldi / ldd / ldir / lddr
def ldx(d, rep):
    lab = L('ld')
    l = ed_pre() + ld('HL', 'r1', 'h') + read('r0', 'r1') + ['adds r1, #%d' % d if d > 0 else 'subs r1, #1'] + st('HL', 'r1', 'h') + \
        ld('DE', 'r1', 'h') + write('r1', 'r0') + ['adds r1, #%d' % d if d > 0 else 'subs r1, #1'] + st('DE', 'r1', 'h') + \
        ld('A', 'r1') + ['add r0, r0, r1'] + ld('BC', 'r1', 'h') + ['subs r1, #1', 'uxth r1, r1'] + st('BC', 'r1', 'h') + \
        ld('F', 'r2') + ['and r2, r2, #%d' % (SF | ZF | CF)]
    if rep:
        # BC not 0: again (PC stays), YX from PC high, PF, MEMPTR = PC + 1
        l += ['cbz r1, %s' % lab, 'lsrs r3, r6, #8', 'and r3, r3, #%d' % (YF | XF), 'orr r2, r2, r3', 'orr r11, r2, #%d' % PF] + st('F', 'r11') + \
             ['adds r3, r6, #1'] + st('MEMPTR', 'r3', 'h') + ['movs r12, #0xED'] + nxt(21) + ['%s:' % lab]
    else:
        l += ['cmp r1, #0', 'it ne', 'orrne r2, r2, #%d' % PF]
    l += ['and r3, r0, #2', 'orr r2, r2, r3, lsl #4', 'and r3, r0, #%d' % XF, 'orr r11, r2, r3'] + st('F', 'r11') + pc_add(2) + ['movs r12, #0xED'] + nxt(16)
    return l
handler('ed', [0xA0], ldx(1, 0)); handler('ed', [0xA8], ldx(-1, 0))
handler('ed', [0xB0], ldx(1, 1)); handler('ed', [0xB8], ldx(-1, 1))
# cpi / cpd / cpir / cpdr
def cpx(d, rep):
    lab = L('cp')
    l = ed_pre() + ld('HL', 'r1', 'h') + read('r0', 'r1') + ['adds r1, #1' if d > 0 else 'subs r1, #1'] + st('HL', 'r1', 'h') + \
        ld('A', 'r1') + ['sub r2, r1, r0', 'uxtb r2, r2',                       # t0
                         'eor r3, r1, r0', 'eor r3, r3, r2', 'and r3, r3, #%d' % HF,  # hf
                         'sub r0, r2, r3, lsr #4', 'uxtb r0, r0',                 # t1
                         'and r11, r2, #%d' % SF, 'orr r11, r11, r3', 'cmp r2, #0', 'it eq', 'orreq r11, r11, #%d' % ZF] + \
        ld('F', 'r3') + ['and r3, r3, #1', 'orr r11, r11, r3', 'orr r11, r11, #%d' % NF] + \
        ld('BC', 'r1', 'h') + ['subs r1, #1', 'uxth r1, r1'] + st('BC', 'r1', 'h') + ['cmp r1, #0', 'it ne', 'orrne r11, r11, #%d' % PF]
    if rep:
        # t0 and BC not 0: again
        l += ['cbz r2, %s' % lab, 'cbz r1, %s' % lab, 'lsrs r3, r6, #8', 'and r3, r3, #%d' % (YF | XF), 'orr r11, r11, r3'] + st('F', 'r11') + \
             ['adds r3, r6, #1'] + st('MEMPTR', 'r3', 'h') + ['movs r12, #0xED'] + nxt(21) + ['%s:' % lab]
    l += ['and r3, r0, #2', 'orr r11, r11, r3, lsl #4', 'and r3, r0, #%d' % XF, 'orr r11, r11, r3'] + st('F', 'r11') + \
         ld('MEMPTR', 'r3', 'h') + ['adds r3, #1' if d > 0 else 'subs r3, #1'] + st('MEMPTR', 'r3', 'h') + pc_add(2) + ['movs r12, #0xED'] + nxt(16)
    return l
handler('ed', [0xA1], cpx(1, 0)); handler('ed', [0xA9], cpx(-1, 0))
handler('ed', [0xB1], cpx(1, 1)); handler('ed', [0xB9], cpx(-1, 1))
# neg
handler('ed', [0x44, 0x4C, 0x54, 0x5C, 0x64, 0x6C, 0x74, 0x7C], ed_pre() + ld('A', 'r0') + ['rsbs r1, r0, #0', 'uxtb r1, r1'] + st('A', 'r1') +
        tbl('r2', 'r1', 'szyxp') + ['bic r11, r2, #%d' % PF, 'eor r2, r0, r1', 'and r2, r2, #%d' % HF, 'orr r11, r11, r2', 'cmp r1, #0x80', 'it eq', 'orreq r11, r11, #%d' % PF,
        'cmp r0, #0', 'it ne', 'orrne r11, r11, #1', 'orr r11, r11, #%d' % NF] + st('F', 'r11') + pc_add(2) + ['movs r12, #0xED'] + nxt(8))
# im 0/1/2
for ops, m in (([0x46, 0x4E, 0x66, 0x6E], 0), ([0x56, 0x76], 1), ([0x5E, 0x7E], 2)):
    handler('ed', ops, ed_pre() + q0() + ['movs r0, #%d' % m] + st('IM', 'r0') + pc_add(2) + ['movs r12, #0xED'] + nxt(8))
# adc hl,ss / sbc hl,ss
def adcsbc(s, sbc):
    l = ed_pre() + ld(SS[s], 'r1', 'h') + ld('HL', 'r0', 'h') + ld('F', 'r2') + ['and r2, r2, #1']
    l += (['sub r3, r0, r1', 'sub r3, r3, r2'] if sbc else ['add r3, r0, r1', 'add r3, r3, r2'])   # t (32 bits)
    l += ['lsrs r2, r3, #8', 'and r11, r2, #%d' % (SF | YF | XF),
          'uxth r2, r3', 'cmp r2, #0', 'it eq', 'orreq r11, r11, #%d' % ZF,
          'eor r2, r0, r1', 'eor r2, r2, r3', 'lsrs r2, r2, #8', 'and r2, r2, #%d' % HF, 'orr r11, r11, r2',
          'ubfx r2, r3, #16, #1', 'orr r11, r11, r2']
    # PF = overflow (16 bits): ((HL ^ rhs') & (HL ^ t)) bit 15, rhs' = ~ss (adc), ss (sbc)
    l += (['eor r2, r0, r1'] if sbc else ['mvn r2, r1', 'eor r2, r2, r0'])
    l += ['eor r1, r0, r3', 'and r2, r2, r1', 'lsrs r2, r2, #13', 'and r2, r2, #%d' % PF, 'orr r11, r11, r2']
    if sbc: l += ['orr r11, r11, #%d' % NF]
    l += st('F', 'r11') + ['adds r0, #1'] + st('MEMPTR', 'r0', 'h') + st('HL', 'r3', 'h') + pc_add(2) + ['movs r12, #0xED'] + nxt(15)
    return l
for s in range(4):
    handler('ed', [0x4A | s << 4], adcsbc(s, 0))
    handler('ed', [0x42 | s << 4], adcsbc(s, 1))
# ld (nn),ss / ld ss,(nn): MEMPTR = nn + 1; PC += 4
for s in range(4):
    handler('ed', [0x43 | s << 4], ed_pre() + q0() + fetchw('r0', 2) + ['adds r1, r0, #1'] + st('MEMPTR', 'r1', 'h') + ['mov r12, r0'] +
            ld(SS[s], 'r0', 'h') + ['mov r2, r12'] + write('r2', 'r0') + ['adds r1, r2, #1', 'uxth r1, r1', 'lsrs r0, r0, #8'] + write('r1', 'r0') +
            pc_add(4) + ['movs r12, #0xED'] + nxt(20))
    handler('ed', [0x4B | s << 4], ed_pre() + q0() + fetchw('r0', 2) + ['adds r1, r0, #1'] + st('MEMPTR', 'r1', 'h') + ['mov r2, r0'] + read16('r0', 'r2') +
            st(SS[s], 'r0', 'h') + pc_add(4) + ['movs r12, #0xED'] + nxt(20))
# ld a,i / ld a,r: F = SZYX of A | PF = IFF2 | CF kept
def ldair(r):
    l = ed_pre()
    if r: l += ['and r0, r9, #127'] + ld('R7', 'r1') + ['and r1, r1, #128', 'orr r0, r0, r1']
    else: l += ld('I', 'r0')
    l += st('A', 'r0') + tbl('r1', 'r0', 'szyxp') + ['bic r11, r1, #%d' % PF] + ld('IFF2', 'r1') + ['orr r11, r11, r1, lsl #2'] + ld('F', 'r1') + \
         ['and r1, r1, #1', 'orr r11, r11, r1'] + st('F', 'r11') + pc_add(2) + ['movs r12, #0xED'] + nxt(9)
    return l
handler('ed', [0x57], ldair(0)); handler('ed', [0x5F], ldair(1))
# out (c),r: Q 0, PC += 2, MEMPTR = BC + 1, out(BC, r)
for j, rj in R8.items():
    handler('ed', [0x41 | j << 3], ed_pre() + q0() + pc_add(2) + ld('BC', 'r1', 'h') + ['adds r0, r1, #1'] + st('MEMPTR', 'r0', 'h') + ld(rj, 'r2') +
            ['push {r1, r2}', 'movs r12, #0xED'] + spill() + ['pop {r1, r2}', 'mov r0, r5', 'ldr r3, [r4, #%d]' % OFF['OUT'], 'blx r3'] + reload() + ['movs r12, #0xED'] + io_end(12))
# in r,(c) / in (c): MEMPTR = BC + 1; t = in(BC); F = SZYXP | CF kept; r = t; PC += 2
for j in list(R8) + [6]:
    lines = ed_pre() + ld('BC', 'r1', 'h') + ['adds r0, r1, #1'] + st('MEMPTR', 'r0', 'h') + ['push {r1, r2}', 'movs r12, #0xED'] + spill() + \
        ['pop {r1, r2}', 'mov r0, r5', 'ldr r3, [r4, #%d]' % OFF['IN'], 'blx r3'] + reload() + tbl('r2', 'r0', 'szyxp') + ld('F', 'r1') + \
        ['and r1, r1, #1', 'orr r11, r2, r1'] + st('F', 'r11') + (st(R8[j], 'r0') if j != 6 else []) + pc_add(2) + ['movs r12, #0xED'] + io_end(12)
    handler('ed', [0x40 | j << 3], lines)

# ======== DD / FD (xy) ========
# Run with lr = &IX or &IY (self + 84 or 86), self->xy = that register (as XY_PREFIX), PC at the
# prefix, R counted and DATA[1] stored, 4 cycles of the prefix already off the budget; r0 = the
# opcode after the prefix. They store a changed XY to xy and to the register.
O8 = {0: 'B', 1: 'C', 2: 'D', 3: 'E', 4: 'XYH', 5: 'XYL', 7: 'A'}
OFF['XYL'], OFF['XYH'] = OFF['XY'], OFF['XY'] + 1
def xy_store(rs):
    return st('XY', rs, 'h') + ['strh %s, [lr]' % rs]
def xy_ea(k):
    # r1 = MEMPTR = XY + the signed offset at PC + k
    return fetchb('r0', k, 'r1', 'r3') + ['sxtb r0, r0'] + ld('XY', 'r1', 'h') + ['add r1, r1, r0', 'uxth r1, r1'] + st('MEMPTR', 'r1', 'h')
# ld_O_P writes xy only: the register gets it from xy (index_register = XY)
def xysync():
    return ld('XY', 'r0', 'h') + ['strh r0, [lr]']
handler('xy', [0x00, 0x40, 0x49, 0x52, 0x5B, 0x64, 0x6D, 0x7F], q0() + pc_add(2) + nxt(4))      # nop_nop
for j, rj in O8.items():
    for k, rk in O8.items():
        if j != k:
            handler('xy', [0x40 | j << 3 | k], q0() + ld(rk, 'r0') + st(rj, 'r0') + (xysync() if j in (4, 5) else []) + pc_add(2) + nxt(4))
for j, rj in O8.items():
    # ld O,n
    handler('xy', [0x06 | j << 3], q0() + fetchb('r0', 2) + st(rj, 'r0') + (xysync() if j in (4, 5) else []) + pc_add(3) + nxt(7))
    # inc O / dec O
    handler('xy', [0x04 | j << 3], ld(rj, 'r0') + incdec(0, 'r0', 'r1') + st(rj, 'r1') + (xysync() if j in (4, 5) else []) + pc_add(2) + nxt(4))
    handler('xy', [0x05 | j << 3], ld(rj, 'r0') + incdec(1, 'r0', 'r1') + st(rj, 'r1') + (xysync() if j in (4, 5) else []) + pc_add(2) + nxt(4))
for j, rj in R8.items():
    # ld J,(XY+d): 15; ld (XY+d),K: 15
    handler('xy', [0x46 | j << 3], q0() + xy_ea(2) + read('r0', 'r1') + st(rj, 'r0') + pc_add(3) + nxt(15))
    handler('xy', [0x70 | j], q0() + xy_ea(2) + ld(rj, 'r0') + write('r1', 'r0') + pc_add(3) + nxt(15))
# ld (XY+d),n
handler('xy', [0x36], q0() + xy_ea(2) + fetchb('r0', 3, 'r2', 'r3') + write('r1', 'r0') + pc_add(4) + nxt(15))
# inc / dec (XY+d): 19
for dec in (0, 1):
    handler('xy', [0x34 | dec], xy_ea(2) + read('r0', 'r1') + incdec(dec, 'r0', 'r0') + write('r1', 'r0') + pc_add(3) + nxt(19))
# ALU A,O / A,(XY+d)
for u in range(8):
    for k, rk in O8.items():
        handler('xy', [0x80 | u << 3 | k], alu_op(u, ld(rk, 'r3'), 4, 2))
    handler('xy', [0x86 | u << 3], alu_op(u, xy_ea(2) + read('r3', 'r1', 'r2'), 15, 3))
# add XY,ww
WW = {0: 'BC', 1: 'DE', 2: 'XY', 3: 'SP'}
for s in range(4):
    handler('xy', [0x09 | s << 4], add16('XY', ld(WW[s], 'r1', 'h')) + xysync() + pc_add(2) + nxt(11))
# ld XY,nn / ld (nn),XY / ld XY,(nn) / inc XY / dec XY
handler('xy', [0x21], q0() + fetchw('r0', 2) + xy_store('r0') + pc_add(4) + nxt(10))
handler('xy', [0x22], q0() + fetchw('r0', 2) + ['adds r1, r0, #1'] + st('MEMPTR', 'r1', 'h') + ['mov r12, r0'] + ld('XY', 'r0', 'h') + ['mov r2, r12'] + write('r2', 'r0') +
        ['adds r1, r2, #1', 'uxth r1, r1', 'lsrs r0, r0, #8'] + write('r1', 'r0') + ld('DATA', 'r12') + pc_add(4) + nxt(16))
handler('xy', [0x2A], q0() + fetchw('r0', 2) + ['adds r1, r0, #1'] + st('MEMPTR', 'r1', 'h') + ['mov r2, r0'] + read16('r0', 'r2') + xy_store('r0') + pc_add(4) + nxt(16))
handler('xy', [0x23], q0() + ld('XY', 'r0', 'h') + ['adds r0, #1', 'uxth r0, r0'] + xy_store('r0') + pc_add(2) + nxt(6))
handler('xy', [0x2B], q0() + ld('XY', 'r0', 'h') + ['subs r0, #1', 'uxth r0, r0'] + xy_store('r0') + pc_add(2) + nxt(6))
# pop XY / push XY / jp (XY) / ld sp,XY / ex (sp),XY
handler('xy', [0xE1], q0() + ld('SP', 'r1', 'h') + read16('r0', 'r1', 'r2') + xy_store('r0') + ['adds r1, #2'] + st('SP', 'r1', 'h') + pc_add(2) + nxt(10))
handler('xy', [0xE5], q0() + pc_add(2) + ld('XY', 'r0', 'h') + push('r0') + nxt(11))
handler('xy', [0xE9], q0() + ld('XY', 'r6', 'h') + nxt(4))
handler('xy', [0xF9], q0() + ld('XY', 'r0', 'h') + st('SP', 'r0', 'h') + pc_add(2) + nxt(6))
handler('xy', [0xE3], q0() + pc_add(2) + ld('SP', 'r1', 'h') + read16('r0', 'r1', 'r2') + st('MEMPTR', 'r0', 'h') + ld('XY', 'r2', 'h') + xy_store('r0') +
        ['adds r0, r1, #1', 'uxth r0, r0', 'lsrs r12, r2, #8'] + write('r0', 'r12') + write('r1', 'r2') + ld('DATA', 'r12') + nxt(19))

# ======== DD CB / FD CB (xycb) ========
# Run from the DD CB entry: MEMPTR (r1 too) = XY + d, DATA[3] = r0 = the opcode, PC += 4 done
for op in range(256):
    k, n, grp = op & 7, (op >> 3) & 7, op >> 6
    if grp == 1:
        lines = ['mov lr, r1'] + read('r1', 'lr') + ['ldrb r0, [r4, #%d]' % (OFF['MEMPTR'] + 1)] + bitf(n, 'r1', 'r0') + nxt(16)
    else:
        if grp == 0: body = rot(n, 'r1', 'r0')
        elif grp == 2: body = q0() + ['bic r0, r1, #%d' % (1 << n)]
        else: body = q0() + ['orr r0, r1, #%d' % (1 << n)]
        lines = ['mov lr, r1'] + read('r1', 'lr') + body + write('lr', 'r0') + (st(R8[k], 'r0') if k != 6 else []) + nxt(19)
    handler('xycb', [op], lines)

# ======== the file ========
def emit_tables_inc():
    pass

e('/* SPDX-License-Identifier: LGPL-3.0-or-later',
  '   ZxNextZ80Asm.S: the run loop of the Z80 of ZxNextZ80.c in Thumb-2 assembly, for the Cortex-M33',
  '   of the board (ZX_NEXT_Z80_ASM). MADE BY tools/z80asm_gen.py: change that, not this file.',
  '   Each instruction does what the Z80 library of Manuel Sainz de Baranda y Goñi (Z80 v0.2,',
  '   sources/Z80.c, Copyright (C) 1999-2026 Manuel Sainz de Baranda y Goñi, LGPL-3.0-or-later;',
  '   ZxNextZ80.c is its changed copy) does for it: the same registers, flags, R, MEMPTR, Q, DATA,',
  '   cycles, memory and callbacks. The opcodes not here go to the library\'s functions.',
  '',
  '   void zxn_asm_run(Z80 *self, Insn const *table)',
  '   Runs while the cycles are under the limit, no request is there and the opcode at PC can be',
  '   fetched as a plain read (the window after the page tables of the context, see ZxNextZ80.c).',
  '   Returns with all of the state in self; z80_run goes on from there.',
  '',
  '   Registers: r4 self, r5 the context (the page tables), r6 PC, r7 the cycles left (the limit',
  '   less the cycles), r8 the PC whose fetch is not a plain read (0x10000: none), r9 R (only its',
  '   low 8 bits are kept), r10 the table of the handlers (the flag tables after it), r11 Q, r12',
  '   the opcode (DATA[0] at the end). The handlers use r0 to r3 (r2 is the page of PC at their',
  '   start), and r12 when they set it again before the end; lr is &IX or &IY in the DD/FD ones. */',
  '',
  '\t.syntax unified', '\t.cpu cortex-m33', '\t.thumb', '')
for k, v in OFF.items(): e('\t.equ O_%s, %d' % (k, v))
# After the Z80: ZxNextLane (ZxSpectrum.h), then fields of the ZxSpectrum (ZxSpectrum::nextInit
# checks the places)
LANE = dict(ON=0, SPEEDMARK=4, SPEEDTICKS=8, BZRUN=12, INTHOLD=16, TICKS=20, CYCLE16=24, Q16=28, BZPEND=32, TOTAL=36,
            BUSY=40, CC=44, SLCLIM=48, LEFT=52, STEPBYTES=56, CLOCK16=60, SLC=64, AY=68, INTON=72, PACEON=76, PACEARMED=80)
for k, v in LANE.items(): e('\t.equ L_%s, %d' % (k, 124 + v))
e('\t.equ O_TA32, 212', '\t.equ O_PAS, 220', '\t.equ O_MODERATE, 228')
MARK_T = r'''
/* The end of a run (the cycles are at the limit). When the run is one of nextSteps (L_ON: set by
   z80StepNextBody for its run) and the step that ends and the next one are plain (no request,
   HALT, speed change, beeper change, interrupt pulse, CTC interrupt, pace routine, wait loop or
   DJNZ $ at PC), the step is 32 T-states or more, no AY flush or raster event is due and steps
   are left, this does what z80StepNextBody and nextSteps do at the end of the step and at the
   start of the next one, and the run goes on as the next step; else the run ends here and the C
   does it */
mark:
	ldr r0, [r4, #L_ON]
	tst r0, #1
	beq done
	/* (bit 1 of L_ON: the C has run since the last mark, or the run started; else what the
	   tests up to 5f look at has not changed: it can only change in the C) */
	tst r0, #2
	beq 5f
	ldrb r2, [r4, #O_HALT_LINE]
	cmp r2, #0
	bne done
	ldrh r1, [r4, #O_REQUEST]
	cmp r1, #0
	beq 6f
	/* the step ended after a DD or FD (RESUME_XY, the opcode after it in the next step): on in
	   the next step here when its opcode is a plain fetch and has a handler (see xy_go) */
	cmp r1, #0x200
	bne done
	adds r1, r6, #1
	uxth r1, r1
	cmp r1, r8
	beq done
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	add r3, r10, #%d
	ldr r3, [r3, r0, lsl #2]
	cmp r3, #0
	beq done
6:
	add r3, r4, #L_SPEEDMARK
	ldm r3, {r0-r3}
	orrs r0, r1
	orrs r0, r2
	orrs r0, r3
	bne done
	ldr r1, [r4, #L_INTON]
	ldrb r0, [r1]
	ldr r1, [r4, #L_PACEON]
	ldrb r2, [r1]
	orrs r0, r2
	ldr r1, [r4, #L_PACEARMED]
	ldrb r2, [r1]
	orrs r0, r2
	bne done
5:	lsrs r2, r6, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r0, [r2, r6]
	ldr r1, [r4, #L_STEPBYTES]
	ldrb r0, [r1, r0]
	cbz r0, 9f
	/* (as nextWaitLoop and the DJNZ test: 1 LD A,(nn), the start of a wait loop; 2 DJNZ, with
	   $ after it; 3 CP n, OR A or AND A, with LD A,(nn) 3 before; 4 JR cc, with LD A,(nn) 4 or 5
	   before: else no wait loop or DJNZ $ is here) */
	cmp r0, #2
	blo done
	bne 7f
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	cmp r3, #0xFE
	beq done
	b 9f
7:	cmp r0, #3
	bne 8f
	subs r1, r6, #3
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	cmp r3, #0x3A
	beq done
	b 9f
8:	subs r1, r6, #4
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	cmp r3, #0x3A
	beq done
	subs r1, r6, #5
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	cmp r3, #0x3A
	beq done
9:
	/* r0 the cycles of the step, r1 its sub-clocks, r2 the sub-clocks not yet a T-state with
	   them, r3 its T-states */
	ldr r0, [r4, #O_LIMIT]
	subs r0, r7
	ldr r1, [r4, #L_CYCLE16]
	mul r1, r0, r1
	ldr r2, [r4, #L_TICKS]
	add r2, r1
	lsrs r3, r2, #7
	cmp r3, #32
	blo done
	push {r5, r8, r10, r12}
	/* the sound: lr its 32nds of a microsecond; r12 the AY steps, no flush due */
	ldr lr, [r4, #O_MODERATE]
	mul lr, r3, lr
	movs r12, #230
	mul r12, lr, r12
	ldr r10, [r4, #L_AY]
	ldr r8, [r10]
	add r8, r12
	cmp r8, #0x40000000
	bhs 9f
	/* the raster: r8 the position after the step, under the limit; lr the steps left after it */
	ldr r5, [r4, #L_SLC]
	ldr r8, [r5]
	add r8, r3
	ldr lr, [r4, #L_SLCLIM]
	cmp r8, lr
	bhs 9f
	ldr lr, [r4, #L_LEFT]
	subs lr, #1
	beq 9f
	/* a plain step: its end as the C has it */
	str lr, [r4, #L_LEFT]
	str r8, [r5]
	and r2, r2, #127
	str r2, [r4, #L_TICKS]
	ldm r10, {r2, r5, r8}
	add r2, r12
	add r5, r5, r12, lsr #1
	movs r8, #1
	stm r10, {r2, r5, r8}
	ldr r10, [r4, #L_CLOCK16]
	ldrd r2, r5, [r10]
	adds r2, r1
	adc r5, r5, #0
	strd r2, r5, [r10]
	ldrd r2, r5, [r4, #L_BUSY]
	add r2, r0
	add r5, r0
	strd r2, r5, [r4, #L_BUSY]
	ldrd r2, r5, [r4, #L_BZPEND]
	add r2, r3
	add r5, r3
	strd r2, r5, [r4, #L_BZPEND]
	ldr r2, [r4, #O_MODERATE]
	mul r2, r3, r2
	ldr r5, [r4, #O_TA32]
	add r5, r2
	str r5, [r4, #O_TA32]
	/* the sound samples now due (as nextSteps: zxn_lane_sample, ZxSpectrumNext.cpp) */
	ldr r2, [r4, #O_PAS]
	cmp r5, r2
	blt 1f
	mov r0, r4
	bl zxn_lane_sample
1:
	/* the next step: the speed now, the cycles to 32 T-states on, the run from 0 */
	ldr r2, [r4, #L_Q16]
	str r2, [r4, #L_CYCLE16]
	ldr r1, [r4, #L_TICKS]
	rsb r1, r1, #4096
	add r1, r2
	subs r1, #1
	udiv r7, r1, r2
	str r7, [r4, #O_LIMIT]
	movs r0, #0
	str r0, [r4, #O_CYCLES]
	/* R: bit 7 back from R7 at the end of the run, R7 = R at the start of the next */
	ldrb r0, [r4, #O_R7]
	and r0, r0, #0x80
	and r9, r9, #0x7f
	orr r9, r0
	strb r9, [r4, #O_R7]
	movs r0, #1
	str r0, [r4, #L_ON]
	pop {r5, r8, r10, r12}
	ldrb r0, [r4, #O_RESUME]
	cbnz r0, 4f
	DISPATCH
	/* the rest of the DD or FD instruction (as z80_run at the start of a run, RESUME_XY) */
4:	movs r0, #0
	strb r0, [r4, #O_RESUME]
	tst r12, #0x20
	ite eq
	addeq lr, r4, #O_IX
	addne lr, r4, #O_IY
	lsrs r2, r6, #13
	ldr r2, [r5, r2, lsl #2]
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	add r3, r10, #%d
	ldr r3, [r3, r0, lsl #2]
	b xy_go
9:	pop {r5, r8, r10, r12}
'''
e('',
  '/* The next instruction: its opcode to r12 and its handler (the PC whose fetch is not a plain',
  '   read ends the loop); r2 is the page of PC for the handler */',
  '\t.macro DISPATCH', '\tcmp r6, r8', '\tbeq done', '\tlsrs r2, r6, #13', '\tldr r2, [r5, r2, lsl #2]', '\tldrb r12, [r2, r6]', '\tadds r9, #1', '\tldr pc, [r10, r12, lsl #2]', '\t.endm', '',
  '/* n cycles for this instruction, then the next one if the budget is not used up */',
  '\t.macro NEXT n', '\tsubs r7, #\\n', '\tble mark', '\tDISPATCH', '\t.endm', '',
  '/* The same for the handlers in flash (those that run less often): RAM is too far for a',
  '   branch, so done and mark by their addresses before the table (r10 - 4, r10 - 8) */',
  '\t.macro DISPATCH_C', '\tcmp r6, r8', '\tbne 2f', '\tldr pc, [r10, #-4]', '2:\tlsrs r2, r6, #13', '\tldr r2, [r5, r2, lsl #2]', '\tldrb r12, [r2, r6]', '\tadds r9, #1', '\tldr pc, [r10, r12, lsl #2]', '\t.endm', '',
  '\t.macro NEXT_C n', '\tsubs r7, #\\n', '\tbgt 1f', '\tldr pc, [r10, #-8]', '1:\tDISPATCH_C', '\t.endm', '',
  '/* After a callback: the budget from the limit and the cycles (a callback may end the run or add',
  '   cycles), PC, the opcode (a call does not keep r12), the fetch window; r0 stays */',
  '\t.macro RELOAD', '\tldrb r12, [r4, #O_DATA]', '\tldr r1, [r4, #O_LIMIT]', '\tldr r2, [r4, #O_CYCLES]', '\tsubs r7, r1, r2', '\tldrh r6, [r4, #O_PC]',
  '\tldr r1, [r5, #68]', '\tmov r8, #0x10000', '\tcmp r1, r8', '\tit lo', '\tldrlo r8, [r5, #64]', '\t.endm', '',
  '#if PICO_ON_DEVICE || defined(NEXHOST_RAM_SECTIONS)', '\t.section .time_critical.zxn_asm_run, "ax", %progbits', '#else',
  '\t.section .text.zxn_asm_run, "ax", %progbits', '#endif',
  '\t.global zxn_asm_run', '\t.type zxn_asm_run, %function', '\t.thumb_func',
  'zxn_asm_run:',
  '\tpush {r4-r11, lr}', '\tsub sp, #12', '\tstr r1, [sp]', '\tmov r4, r0', '\tldr r5, [r4, #O_CONTEXT]',
  '\t/* The fetch window: always plain (mask 0x1FFFF): no PC is 0x10000; plain but at the head',
  '\t   (mask 0xFFFF): r8 the head; else nothing here */',
  '\tldrd r0, r1, [r5, #64]', '\tmov r8, #0x10000', '\tcmp r1, r8', '\tbhs 1f', '\tmov r8, r0', '\tmovw r0, #0xFFFF', '\tcmp r1, r0', '\tbne 2f',
  '1:\tldrb r0, [r4, #O_REQUEST]', '\tcbnz r0, 2f', '\tldrh r6, [r4, #O_PC]', '\tldr r7, [r4, #O_LIMIT]', '\tldr r0, [r4, #O_CYCLES]', '\tsubs r7, r0', '\tble 2f',
  '\tldr r0, [r4, #L_ON]', '\torr r0, r0, #2', '\tstr r0, [r4, #L_ON]',
  '\tldrb r9, [r4, #O_R]', '\tldrb r11, [r4, #O_Q]', '\tldrb r12, [r4, #O_DATA]', '\tmovw r10, #:lower16:handlers', '\tmovt r10, #:upper16:handlers', '\tDISPATCH',
  '2:\tadd sp, #12', '\tpop {r4-r11, pc}', '',
  '/* The opcodes not here: the library\'s function (with the state in self), then the state back */',
  'other:',
  '\tldr r0, [r4, #L_ON]', '\torr r0, r0, #2', '\tstr r0, [r4, #L_ON]',
  '\tstrb r12, [r4, #O_DATA]', '\tstrh r6, [r4, #O_PC]', '\tldr r0, [r4, #O_LIMIT]', '\tsubs r0, r7', '\tstr r0, [r4, #O_CYCLES]',
  '\tstrb r9, [r4, #O_R]', '\tstrb r11, [r4, #O_Q]', '\tldr r1, [sp]', '\tldr r1, [r1, r12, lsl #2]', '\tmov r0, r4', '\tblx r1',
  '\tldr r1, [r4, #O_CYCLES]', '\tadd r1, r0', '\tstr r1, [r4, #O_CYCLES]', '\tldr r7, [r4, #O_LIMIT]', '\tsubs r7, r1',
  '\tldrh r6, [r4, #O_PC]', '\tldrb r9, [r4, #O_R]', '\tldrb r11, [r4, #O_Q]', '\tldrb r12, [r4, #O_DATA]',
  '\tldr r0, [r5, #68]', '\tmov r8, #0x10000', '\tcmp r0, r8', '\tit lo', '\tldrlo r8, [r5, #64]', '\tmovw r1, #0xFFFF', '\tcmp r0, r1', '\tblo 3f',
  '\tldrb r0, [r4, #O_REQUEST]', '\tcbnz r0, 3f', '\tcmp r7, #0', '\tble mark', '\tDISPATCH',
  '3:\tadd sp, #12', '\tpop {r4-r11, pc}', '',
  )
# The tables of the prefixes after the main one (at r10 + these)
TB = {'cb': 1792, 'ed': 2816, 'xy': 3840, 'xycb': 4864}
MARK = MARK_T.replace('add r3, r10, #%d', 'movw r3, #:lower16:xy_handlers\n\tmovt r3, #:upper16:xy_handlers')
e(*MARK.split('\n'))
e('done:',
  '\tstrb r12, [r4, #O_DATA]', '\tstrh r6, [r4, #O_PC]', '\tldr r0, [r4, #O_LIMIT]', '\tsubs r0, r7', '\tstr r0, [r4, #O_CYCLES]',
  '\tstrb r9, [r4, #O_R]', '\tstrb r11, [r4, #O_Q]', '\tadd sp, #12', '\tpop {r4-r11, pc}', '')
# The prefixes: the byte after the prefix, unless its address is the one with the callback
# (then the library does it all); R and PC are not yet changed
e('/* CB, ED: the opcode after the prefix (an M1 fetch: through the library when its address is',
  '   the one of the callback); its handler, or the library for the whole instruction */',
  'pre_cb:', '\tadds r1, r6, #1', '\tuxth r1, r1', '\tcmp r1, r8', '\tbeq other', '\tlsrs r3, r1, #13', '\tldr r3, [r5, r3, lsl #2]', '\tldrb r0, [r3, r1]',
  '\tmovw r3, #:lower16:cb_handlers', '\tmovt r3, #:upper16:cb_handlers', '\tldr pc, [r3, r0, lsl #2]', '',
  'pre_ed:', '\tadds r1, r6, #1', '\tuxth r1, r1', '\tcmp r1, r8', '\tbeq other', '\tlsrs r3, r1, #13', '\tldr r3, [r5, r3, lsl #2]', '\tldrb r0, [r3, r1]',
  '\tmovw r3, #:lower16:ed_handlers', '\tmovt r3, #:upper16:ed_handlers', '\tldr pc, [r3, r0, lsl #2]', '',
  '/* DD, FD: as XY_PREFIX: 4 cycles (the library does it all when they are the last of the',
  '   budget, or the opcode after it is not here), R, XY = the register, DATA; then the handler',
  '   with lr = the register */',
  'pre_dd:', '\tadd lr, r4, #O_IX', '\tb 1f',
  'pre_fd:', '\tadd lr, r4, #O_IY',
  '1:\tcmp r7, #4', '\tble other', '\tadds r1, r6, #1', '\tuxth r1, r1', '\tcmp r1, r8', '\tbeq other', '\tlsrs r3, r1, #13', '\tldr r3, [r5, r3, lsl #2]', '\tldrb r0, [r3, r1]',
  '\tmovw r3, #:lower16:xy_handlers', '\tmovt r3, #:upper16:xy_handlers', '\tldr r3, [r3, r0, lsl #2]', '\tcmp r3, #0', '\tbeq other',
  '\tsubs r7, #4', 'xy_go:', '\tadds r9, #1', '\tstrb r12, [r4, #O_DATA]', '\tstrb r0, [r4, #O_DATA + 1]', '\tldrh r1, [lr]', '\tstrh r1, [r4, #O_XY]', '\tbx r3',
  '/* DD or FD before an opcode without XY (xy_illegal): the opcode as if alone, DATA[0] = it */',
  'xy_main:', '\tadds r6, #1', '\tuxth r6, r6', '\tmov r12, r0', '\tlsrs r2, r6, #13', '\tldr r2, [r5, r2, lsl #2]', '\tldr pc, [r10, r12, lsl #2]',
  '/* DD CB d op: MEMPTR = XY + d, DATA[3] = op, PC += 4 (the offset and op are plain reads) */',
  'xy_cb:', '\tadds r1, r6, #2', '\tuxth r1, r1', '\tlsrs r3, r1, #13', '\tldr r3, [r5, r3, lsl #2]', '\tldrb r0, [r3, r1]', '\tsxtb r0, r0',
  '\tldrh r2, [r4, #O_XY]', '\tadd r2, r2, r0', '\tuxth r2, r2', '\tstrh r2, [r4, #O_MEMPTR]',
  '\tadds r1, r6, #3', '\tuxth r1, r1', '\tlsrs r3, r1, #13', '\tldr r3, [r5, r3, lsl #2]', '\tldrb r0, [r3, r1]', '\tstrb r0, [r4, #O_DATA + 3]',
  '\tadds r6, #4', '\tuxth r6, r6', '\tmov r1, r2', '\tmovw r3, #:lower16:xycb_handlers', '\tmovt r3, #:upper16:xycb_handlers', '\tldr pc, [r3, r0, lsl #2]', '')
# The library's DD/FD table: xy_illegal -> as alone, xy_cb_prefix -> xy_cb, other names -> the library
import re as _re
_c = open(os.path.join(SRC, 'ZxNextZ80.c')).read()
_t = _c[_c.index('static Insn const xy_insn_table[256] = {'):]
_t = _t[:_t.index('};')]
_names = _re.findall(r'[a-zA-Z_][a-zA-Z_0-9]*', _re.sub(r'/\*.*?\*/', '', _t[_t.index('{') + 1:], flags=_re.S))
assert len(_names) == 256, len(_names)
for o in range(256):
    if not tables['xy'][o]:
        if _names[o] == 'xy_illegal': tables['xy'][o] = 'xy_main'
        elif _names[o] == 'xy_cb_prefix': tables['xy'][o] = 'xy_cb'
tables['main'][0xCB] = 'pre_cb'; tables['main'][0xED] = 'pre_ed'; tables['main'][0xDD] = 'pre_dd'; tables['main'][0xFD] = 'pre_fd'
for i, (lab, lines) in enumerate(bodies):
    if lab in ('op_main_21', 'op_main_14', 'op_main_db'): bodies[i] = (lab, trap(int(lab[-2:], 16), lines))
# ---- the handlers in RAM and in flash ----
# In the section of the loop (RAM on the board) only the handlers that run most, by the opcode
# counts (tools/z80asm_hot.txt, from host/out/ophist of tools/ophist.py: half the mean of all
# the games, each the same, half the mean of the heavy games below), up to a size: the loop, the
# main table, the flag tables and those handlers in at most 13, 15 or 17 KB (ZX_NEXT_Z80_ASM_RAM,
# see LEVELS). The other handlers and the tables of the prefixes go to flash. The size of each handler comes from the assembler (a first pass with
# each handler in its own section). The choice changes only where the code is, not what it does.
# The share of each handler in the instructions of one count file of tools/ophist.py
def share1(path, raw=False):
    tn = {'-': 'main', 'CB': 'cb', 'ED': 'ed', 'DD': 'xy', 'FD': 'xy', 'XYCB': 'xycb'}
    h, r = {}, {}
    for l in open(path):
        p = l.split()
        if len(p) == 3 and p[2].isdigit(): h[(p[0], p[1])] = int(p[2])
    for k in (('-', 'CB'), ('-', 'ED'), ('-', 'DD'), ('-', 'FD'), ('DD', 'CB'), ('FD', 'CB')): h.pop(k, None)
    sm = 1 if raw else (sum(h.values()) or 1)
    for (t, o), v in h.items():
        if t not in tn: continue
        lab = tables[tn[t]][int(o, 16)]
        if lab == 'xy_main': lab = tables['main'][int(o, 16)]
        if lab: r[lab] = r.get(lab, 0) + v / sm
    return r
# The heavy games (the windows of host/m33/z80four.sh and Chase H.Q.): half of the share, so
# that a smaller RAM part keeps them covered (see README-speed.txt 8g)
HEAVY = [os.path.join(OPH, 'win', f) for f in ('nzs.txt', 'rt.txt', 'a8.txt', 'd1.txt.h', 'roadO.txt', 'mart.txt')] + \
    [os.path.join(OPH, 'all', 'Chase_H_Q_1989_Ocean_128K__Orig_pace.txt')]
# Shown with the sizes too (not in the share): the road of Chase H.Q. and Martianoids E in play
REPORT = HEAVY + [os.path.join(OPH, 'win', f) for f in ('roadO.txt', 'roadS.txt', 'mart.txt')]
def share():
    d = os.path.join(OPH, 'all')
    tot, n = {}, 0
    for f in sorted(os.listdir(d)) if os.path.isdir(d) else []:
        if not f.endswith('.txt'): continue
        n += 1
        for k, v in share1(os.path.join(d, f)).items(): tot[k] = tot.get(k, 0) + v
    hv = {}
    for f in HEAVY:
        for k, v in share1(f).items(): hv[k] = hv.get(k, 0) + v
    keys = set(tot) | set(hv)
    return {k: 0.5 * tot.get(k, 0) / max(n, 1) + 0.5 * hv.get(k, 0) / len(HEAVY) for k in keys}, n
TOOL = os.environ.get('CROSS', 'arm-none-eabi-')     # the assembler for the sizes
def sizes(text):
    import subprocess, tempfile
    with tempfile.TemporaryDirectory() as t:
        open(t + '/a.S', 'w').write(text)
        subprocess.run([TOOL + 'gcc', '-mcpu=cortex-m33', '-mthumb', '-c', t + '/a.S', '-o', t + '/a.o'], check=True)
        r = subprocess.run([TOOL + 'size', '-A', t + '/a.o'], capture_output=True, text=True, check=True).stdout
    return {l.split()[0]: int(l.split()[1]) for l in r.split('\n') if l.startswith('.')}
head = list(out)
def body(lab, lines, cold):
    r = ['%s:' % lab]
    for l in lines:
        if cold:
            l = l.replace('NEXT ', 'NEXT_C ').replace('DISPATCH', 'DISPATCH_C')
            if l == 'b done': l = 'ldr pc, [r10, #-4]'
            assert not _re.match(r'(b|b[a-z][a-z]|cbn?z|bl)(\.w)?\s.*\b(done|mark|other)\b', l), l
        r.append(l if l.endswith(':') else '\t' + l)
    return r + ['']
def tables_main():
    r = ['\t.align 2', '\t.word mark + 1', '\t.word done + 1', 'handlers:']
    for o in range(256): r.append('\t.word %s + 1' % (tables['main'][o] or 'other'))
    # The flag tables at handlers + 1024 (szyxp), + 1280 (inc), + 1536 (dec)
    def szyxp(v): return (v & (SF | YF | XF)) | (ZF if v == 0 else 0) | (PF if bin(v).count('1') % 2 == 0 else 0)
    inc = [(t & (SF | YF | XF)) | (ZF if t == 0 else 0) | (HF if t & 15 == 0 else 0) | (PF if t == 0x80 else 0) for t in range(256)]
    dec = [(t & (SF | YF | XF)) | (ZF if t == 0 else 0) | (HF if t & 15 == 15 else 0) | (PF if t == 0x7F else 0) | NF for t in range(256)]
    for name, vals in (('szyxp', [szyxp(v) for v in range(256)]), ('inc', inc), ('dec', dec)):
        for i in range(0, 256, 16): r.append('\t.byte ' + ', '.join('0x%02x' % x for x in vals[i:i + 16]))
    return r
def tables_pre():
    r = ['\t.align 2']
    for name in ('cb', 'ed', 'xy', 'xycb'):
        r.append('%s_handlers:' % name)
        for o in range(256):
            if name == 'xy': r.append('\t.word %s' % (('%s + 1' % tables['xy'][o]) if tables['xy'][o] else '0'))
            else: r.append('\t.word %s + 1' % (tables[name][o] or 'other'))
    return r
# First pass: the size of each handler
m = list(head)
for i, (lab, lines) in enumerate(bodies):
    m += ['\t.section .text.b%d, "ax", %%progbits' % i] + body(lab, lines, True)
m += ['\t.section .text.zxn_asm_run, "ax", %progbits'] + tables_main() + tables_pre()
sz = sizes('\n'.join(m).replace('#if PICO_ON_DEVICE || defined(NEXHOST_RAM_SECTIONS)', '#if 0'))
bsize = {lab: sz.get('.text.b%d' % i, 0) for i, (lab, lines) in enumerate(bodies)}
# (the bytes that the trap at 0x0562 costs in a,(n) do not count in the choice: the set in RAM stays as
# it was on the board)
bsize['op_main_db'] -= TRAP_DB_BYTES
fixed = sz['.text.zxn_asm_run'] - 4 * 256 * 4     # the loop and the main and flag tables
# The shares are kept in tools/z80asm_hot.txt (made again from the counts with HOT=1)
HOTF = os.path.join(HERE, 'z80asm_hot.txt')
if os.environ.get('HOT') == '1':
    sh, ngames = share()
    with open(HOTF, 'w') as f:
        f.write('# The share of each handler in the Z80 instructions run, the mean of %d games and of the heavy games (tools/z80asm_gen.py HOT=1)\n' % ngames)
        for k in sorted(sh, key=lambda k: -sh[k]): f.write('%s %.9f\n' % (k, sh[k]))
sh = {}
for l in open(HOTF):
    if l.startswith('#'): ngames = int(l.split('mean of ')[1].split()[0]); continue
    k, v = l.split(); sh[k] = float(v)
# Three sizes of the RAM part, for the switch ZX_NEXT_Z80_ASM_RAM (13, 15 or 17 KB; 17 by
# default): the handlers of the smaller size are in the larger ones too (each size goes on from
# the one below it by the same order), so a handler is in RAM from one size up
LEVELS = [(13, 13312), (15, 15360), (17, 17408), (19, 19456), (21, 21504)]
DEFAULT_LEVEL = 17
order = sorted(bsize, key=lambda k: -sh.get(k, 0) / max(bsize[k], 1))
level, hot, used = {}, set(), 0
_all = os.path.join(OPH, 'all')
_allf = [os.path.join(_all, f) for f in sorted(os.listdir(_all)) if f.endswith('.txt')] if os.path.isdir(_all) else []
_sh = {f: share1(f) for f in _allf + [f for f in REPORT if os.path.exists(f)]}
report = []
for lv, size in LEVELS:
    for lab in order:
        if lab not in hot and sh.get(lab, 0) and used + bsize[lab] <= size - fixed:
            hot.add(lab); used += bsize[lab]; level[lab] = lv
    cov = sum(sum(v for k, v in _sh[f].items() if k in hot) for f in _allf) / max(len(_allf), 1)
    hc = [(os.path.basename(f).split('.')[0], sum(v for k, v in _sh[f].items() if k in hot),
           sum(v for k, v in share1(f, True).items() if k not in hot),
           max((v, k) for k, v in share1(f, True).items() if k not in hot)) for f in REPORT if f in _sh]
    report.append((lv, len(hot), fixed + used + (TRAP_DB_BYTES if 'op_main_db' in hot else 0), cov, hc))
# The file: the handlers in RAM (each under the size from which it is there), then the others
# in their own section (flash): a handler is in one of the two for any size
out = list(head)
e('#ifndef ZX_NEXT_Z80_ASM_RAM', '#define ZX_NEXT_Z80_ASM_RAM %d' % DEFAULT_LEVEL, '#endif')
for lab, lines in bodies:
    if lab in level:
        if level[lab] > LEVELS[0][0]: e('#if ZX_NEXT_Z80_ASM_RAM >= %d' % level[lab])
        e(*body(lab, lines, False))
        if level[lab] > LEVELS[0][0]: e('#endif')
e('\t.section .text.zxn_asm_cold, "ax", %progbits')
for lab, lines in bodies:
    if lab not in level: e(*body(lab, lines, True))
    elif level[lab] > LEVELS[0][0]:
        e('#if ZX_NEXT_Z80_ASM_RAM < %d' % level[lab])
        e(*body(lab, lines, True))
        e('#endif')
e('#if PICO_ON_DEVICE || defined(NEXHOST_RAM_SECTIONS)', '\t.section .time_critical.zxn_asm_tab, "a", %progbits',
  '#else', '\t.section .text.zxn_asm_tab, "a", %progbits', '#endif')
e(*tables_main())
e('\t.section .rodata.zxn_asm_pre, "a", %progbits')
e(*tables_pre())
e('#if PICO_ON_DEVICE || defined(NEXHOST_RAM_SECTIONS)', '\t.section .time_critical.zxn_asm_run, "ax", %progbits',
  '#else', '\t.section .text.zxn_asm_run, "ax", %progbits', '#endif')
e('', '\t.size zxn_asm_run, . - zxn_asm_run', '')
for lv, n, ram, cov, hc in report:
    print('ZX_NEXT_Z80_ASM_RAM %d: %d handlers in RAM (%.2f %% of the instructions of %d games), %d in flash; RAM at most %d bytes (the loop, the main and flag tables, those handlers)' %
          (lv, n, 100 * cov, ngames, len(bodies) - n, ram))
    if hc: print('  in RAM for the heavy games (the Z80 instructions of their window from flash; the handler of most of them): ' + ', '.join('%s %.2f %% (%d; %s %d)' % (f, 100 * c, n, m[1], m[0]) for f, c, n, m in hc))
open(os.path.join(SRC, 'ZxNextZ80Asm.S'), 'w').write('\n'.join(out))
# The set made here, for the coverage (tools/ophist.py SET=)
names = {'main': '-', 'cb': 'CB', 'ed': 'ED', 'xycb': 'XYCB'}
if os.path.isdir(os.path.join(HERE, '..', 'host')):
    setf = os.path.join(OPH, 'asm-set.txt')
    os.makedirs(os.path.dirname(setf), exist_ok=True)
    with open(setf, 'w') as f:
        for t, n in names.items():
            for o in range(256):
                if tables[t][o] and not tables[t][o].startswith('pre_'): f.write('%s %02X\n' % (n, o))
        for o in range(256):
            if tables['xy'][o] and (tables['xy'][o] != 'xy_main' or tables['main'][o]): f.write('DD %02X\nFD %02X\n' % (o, o))
print('handlers: main %d, cb %d, ed %d, xy %d, xycb %d' % tuple(sum(1 for x in tables[t] if x) for t in ('main', 'cb', 'ed', 'xy', 'xycb')))
