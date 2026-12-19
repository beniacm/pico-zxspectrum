; SPDX-License-Identifier: MIT
; Copyright (c) 2026 pico-zxspectrum contributors
;
; nextlib: the screen modes of the ZX Spectrum Next for Spectrum BASIC.
; Assembled by tools/zxasm.py (the syntax is the common part of sjasmplus and pasmo too).
; The manual for BASIC is nextlib.txt. In short:
;
;   RANDOMIZE USR 61440        set-up (the loader does it): the memory below, the palettes,
;                              the standard screen, PRINT #4
;   RANDOMIZE USR 61443        finish: the memory and the registers as they were before the set-up
; and with DEF FN (the loader nextlib.bas has the lines), for example RANDOMIZE FN p(10,20,2):
;   FN m(n,i)        mode n: 0 standard, 1 Timex hi-colour, 2 Timex hi-res (ink i), 3 LoRes,
;                    4 Radastan, 5 Layer 2; it clears the picture
;   FN c(c)          clear the picture with colour c
;   FN p(x,y,c)      plot, FN l(x1,y1,x2,y2,c) line, FN r(x,y,w,h,c) filled rectangle
;   FN k(i,c)        palette entry i, 8 bit colour RRRGGGBB; FN j(i,c) 9 bits RRRGGGBBB (+512 priority)
;   FN q(w,s)        which palette is written (0 ULA, 1 Layer 2, 2 and 3 the second ones),
;                    which are shown (+1 the second ULA one, +2 the second Layer 2 one)
;   FN u(n)          ULAplus palette on (1) or off (0)
;   FN o(n)          the order: 0 Layer 2 in front, 1 the ULA in front, 2 added up, 3 added up - 5
;   FN s(x,y)        scroll the picture of the mode, FN w(x1,x2,y1,y2) its clip window
;   FN g(n)          puts 8K of a hidden picture at 40960 for LOAD and SAVE ... CODE
;   FN n(r)          the value of a Next register, FN x(r,v) writes one
; Coordinates have 0,0 at the top left. Every call but FN n gives the seed of RND, so that
; RANDOMIZE FN ... does not change what RND gives.
;
; Only the Z80 and the Next registers (ports 0x243B and 0x253B) are used, no other port, so the
; same code runs on a ZX Spectrum Next (in its 48K or 128K mode) and on the emulator.
;
; The memory, 8K pages of the 128K (bank n is the pages 2n and 2n+1):
;   page 10      0x4000  the screen, the system variables, the start of BASIC (slot 2, as always)
;   page 11              the second screen of the Timex modes and of LoRes: only shown, BASIC
;                        does not see it after the set-up. The set-up copies it to page 14.
;   page 14      0x6000  BASIC in slot 3
;   pages 12,13  0x8000  BASIC in the slots 4 and 5 (copied from the pages 4 and 5)
;   pages 0,1    0xC000  bank 0: BASIC up to RAMTOP, then this library at 0xF000 (61440)
;   pages 4-9            Layer 2, the banks 2, 3 and 4 (register 0x12 = 2)
; The library draws with the interrupt off and the page it draws into in slot 0 or 1
; (0x0000-0x3FFF, where the ROM is): pages 10 and 11 for the screen modes, two pages of Layer 2.
; The ROM is put back (MMU0 = MMU1 = 255) before it returns.

CHARS   equ 23606               ; the character set - 256
UDG     equ 23675
DEFADD  equ 23563               ; the arguments of the FN that is evaluated
ATTR_P  equ 23693
RAMTOP  equ 23730
SEED    equ 23670
CHANS   equ 23631
STRM4   equ 23568 + (4 + 3) * 2 ; the offset of the channel of stream 4

NREG    equ 0x243B              ; the register port, the data port is 0x253B

PG_SCR  equ 10                  ; the page of the screen
PG_SCR2 equ 11                  ; and of the second screen
PG_B3   equ 14                  ; BASIC in slot 3
PG_B4   equ 12                  ; and in the slots 4 and 5
PG_B5   equ 13
L2BANK  equ 2                   ; the first 16K bank of Layer 2
WINTOP  equ 40960               ; FN g needs RAMTOP below this

        org 61440
nl_base:
v_setup:  jp setup
v_finish: jp finish
v_mode:   jp f_mode
v_cls:    jp f_cls
v_plot:   jp f_plot
v_line:   jp f_line
v_rect:   jp f_rect
v_pal8:   jp f_pal8
v_pal9:   jp f_pal9
v_palsel: jp f_palsel
v_ulap:   jp f_ulap
v_order:  jp f_order
v_scroll: jp f_scroll
v_clip:   jp f_clip
v_window: jp f_window
v_rdreg:  jp f_rdreg
v_wrreg:  jp f_wrreg

; ---- Next registers

; Write E to register A. Uses BC.
nreg:   ld bc,NREG
        out (c),a
        inc b
        out (c),e
        ret

; Read register A into A. Uses BC.
rreg:   ld bc,NREG
        out (c),a
        inc b
        in a,(c)
        ret

; Read the registers of the list of register, value pairs at HL into its values
saveregs:
        ld a,(hl)
        inc a
        ret z
        dec a
        inc hl
        call rreg
        ld (hl),a
        inc hl
        jr saveregs

; Write the list of register, value pairs at HL, up to 255
nregs:  ld a,(hl)
        inc a
        ret z
        dec a
        inc hl
        ld e,(hl)
        inc hl
        call nreg
        jr nregs

; ---- The arguments of DEF FN, into args (5 words)

getargs:
        ld hl,(DEFADD)
        ld a,h
        or l
        ret z                   ; not called from FN
        ld de,args
        ld b,5
.next:  ld a,(hl)
        cp ')'
        ret z
        inc hl
        cp 0x0E                 ; the 5 bytes of a value follow
        jr nz,.next
        push bc
        push de
        call number             ; HL to after them, DE = value
        ld a,e
        ld b,d
        pop de
        ld (de),a
        inc de
        ld a,b
        ld (de),a
        inc de
        pop bc
        djnz .next
        ret

; The number of the 5 bytes at HL as a 16 bit integer in DE, rounded as the ROM does (a half
; away from 0). HL to after them.
number: ld a,(hl)
        or a
        jr nz,.float
        inc hl                  ; small integer: 0, sign, low, high, 0
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        inc hl
        ret
.float: inc hl
        ld c,(hl)               ; the sign and the top of the mantissa
        inc hl
        ld d,(hl)
        inc hl
        ld e,(hl)
        inc hl
        inc hl
        push hl
        sub 128                 ; the number of bits before the point
        jr c,.zero              ; below 0.5
        cp 17
        jr nc,.big
        ld b,a
        ld a,24
        sub b
        ld b,a                  ; 24 - bits: 8 to 24 shifts
        ld a,c
        or 0x80
        ld h,d
        ld l,e                  ; A H L = 0.mantissa
.shift: srl a
        rr h
        rr l
        djnz .shift
        ld de,0
        ex de,hl
        adc hl,de               ; + the last bit that went out: rounded
        jr .sign
.big:   ld hl,0xFFFF
.sign:  bit 7,c
        jr z,.done
        ex de,hl
        ld hl,0
        or a
        sbc hl,de
.done:  ex de,hl
        pop hl
        ret
.zero:  ld de,0
        pop hl
        ret

; ---- Entry and exit of the calls

; Read the arguments, interrupt off, the screen pages in slot 0 and 1
enter:  call getargs
map:    di
        ld a,0x50
        ld e,PG_SCR
        call nreg
        ld a,0x51
        ld e,PG_SCR2
        call nreg
        ld a,0xFF
        ld (l2map),a
        ret

; The ROM back, interrupt on, the seed of RND as the result
leave:  ld bc,(SEED)
leavebc:
        push bc
        call unmap
        pop bc
        ret

unmap:  ld a,0x50
        ld e,0xFF
        call nreg
        ld a,0x51
        ld e,0xFF
        call nreg
        ei
        ret

; A BASIC error after the ROM is back: B Integer out of range, 4 Out of memory
errB:   call unmap
        rst 8
        db 10
err4:   call unmap
        rst 8
        db 3

; ---- Set-up and finish

; Copy page A to page E, with them in slot 0 and 1. The ROM is not there after it.
copypage:
        push de
        ld e,a
        ld a,0x50
        call nreg
        pop de
        ld a,0x51
        call nreg
        ld hl,0
        ld de,0x2000
        ld bc,0x2000
        ldir
        ret

; No Next registers: a BASIC error, nothing written
nonext: ei
        rst 8
        db 0x12                 ; J Invalid I/O device

setup:  ; First a look at the memory map, without writing anything: on a machine without the Next
        ; registers (a Spectrum, an emulator without them) the set-up stops with
        ; "J Invalid I/O device". On a Next and on the emulator slot 2 has page 10 and the slots 4
        ; and 5 the pages 4 and 5 (12 and 13 after the set-up). Elsewhere the port gives 255 or
        ; what is on the bus. With the interrupt off, so that no interrupt routine (NextZXOS or
        ; one of a program) can select another register between the select and the read.
        di
        ld a,0x52
        call rreg
        cp PG_SCR
        jr nz,nonext
        ld a,0x54
        call rreg
        and 0xF7                ; 4 or 12 -> 4
        cp L2BANK * 2
        jr nz,nonext
        ld a,0x55
        call rreg
        and 0xF7                ; 5 or 13 -> 5
        cp L2BANK * 2 + 1
        jr nz,nonext
        ld (savesp),sp          ; the stack can be in a slot that changes
        ld sp,stack
        ld a,0x53
        call rreg
        cp PG_B3
        jr z,.m3
        ld a,PG_SCR2
        ld e,PG_B3
        call copypage
        ld a,0x53
        ld e,PG_B3
        call nreg
.m3:    ld a,0x54
        call rreg
        cp PG_B4
        jr z,.m4
        ld hl,saved             ; the registers the library changes, for the finish
        call saveregs
        ld a,L2BANK * 2
        ld e,PG_B4
        call copypage
        ld a,L2BANK * 2 + 1
        ld e,PG_B5
        call copypage
        ld a,0x54
        ld e,PG_B4
        call nreg
        ld a,0x55
        ld e,PG_B5
        call nreg
.m4:    ; The first ULA palette: 0-31 the colours of the Spectrum (ink, paper), then RRRGGGBB n
        ; (LoRes and the ULAplus palette 192-255)
        ld hl,setregs
        call nregs
        ld bc,NREG
        ld a,0x41
        out (c),a
        inc b
        ld d,0
.ula:   ld a,d
        cp 32
        jr nc,.ula2             ; from 32 on colour n is RRRGGGBB n, for LoRes
        and 15
        ld hl,stdcols
        add a,l
        ld l,a
        jr nc,.ula1
        inc h
.ula1:  ld a,(hl)
.ula2:  out (c),a
        inc d
        jr nz,.ula
        ; The first Layer 2 palette: colour n is RRRGGGBB n
        ld hl,setregs2
        call nregs
        ld bc,NREG
        ld a,0x41
        out (c),a
        inc b
.l2:    out (c),d
        inc d
        jr nz,.l2
        ld a,0x43
        ld e,0
        call nreg
        ; The standard screen, as it is
        xor a
        call setmode
        ; PRINT #4 goes to the channel of the library
        ld hl,(CHANS)
        ex de,hl
        ld hl,channel + 1
        or a
        sbc hl,de
        ld (STRM4),hl
        ld sp,(savesp)
        call unmap
        ld bc,0
        ret

finish: di
        ld (savesp),sp
        ld sp,stack
        xor a
        call setmode
        ld a,0x53
        call rreg
        cp PG_B3
        jr nz,.m3
        ld a,PG_B3
        ld e,PG_SCR2
        call copypage
        ld a,0x53
        ld e,PG_SCR2
        call nreg
.m3:    ld a,0x54
        call rreg
        cp PG_B4
        jr nz,.m4
        ld a,PG_B4
        ld e,L2BANK * 2
        call copypage
        ld a,PG_B5
        ld e,L2BANK * 2 + 1
        call copypage
        ld a,0x54
        ld e,L2BANK * 2
        call nreg
        ld a,0x55
        ld e,L2BANK * 2 + 1
        call nreg
        ld hl,saved             ; and the registers as they were before the set-up
        call nregs
.m4:    ld hl,0
        ld (STRM4),hl
        ld sp,(savesp)
        call unmap
        ld bc,0
        ret

; ---- Modes

; The registers of the standard screen, register 0x69 apart
regs0:  db 0x15,0, 0x6A,0, 0x68,0, 0x6B,0, 0x70,0, 0x16,0, 0x17,0, 0x71,0
        db 0x26,0, 0x27,0, 0x32,0, 0x33,0, 0x1C,0x0F
        db 0x18,0, 0x18,255, 0x18,0, 0x18,191, 0x1A,0, 0x1A,255, 0x1A,0, 0x1A,191
        db 0x12,L2BANK, 0xFF
; and of the set-up, before the palettes
setregs:
        db 0x14,0xE3, 0x4A,0, 0x42,7, 0x43,0, 0x40,0, 0xFF
setregs2:
        db 0x43,0x10, 0x40,0, 0xFF

; The colours of the Next ULA palette after a reset, entry n < 32 is stdcols[n & 15]
stdcols:
        db 0x00,0x02,0xA0,0xA2,0x14,0x16,0xB4,0xB6
        db 0x00,0x03,0xE0,0xE7,0x1C,0x1F,0xFC,0xFF

; For each mode: columns and rows of PRINT, bits of register 0x69, register 0x15, register 0x6A,
; ink and paper (0xFF: from ATTR_P), plot, character and clear routines
MODESZ  equ 13
modetab:
        db 32,24, 0x00,0x00,0x00, 0xFF,0xFF
        dw p_ula, g_ula, c_ula
        db 32,24, 0x02,0x00,0x00, 0xFF,0xFF
        dw p_hic, g_hic, c_hic
        db 64,24, 0x06,0x00,0x00, 0,0
        dw p_hir, g_hir, c_hir
        db 16,12, 0x00,0x80,0x00, 0,7
        dw p_lor, g_pix, c_lor
        db 16,12, 0x00,0x80,0x20, 0,7
        dw p_rad, g_pix, c_rad
        db 32,24, 0x80,0x00,0x00, 0,227
        dw p_l2, g_pix, c_l2

; Mode A, with the ink of hi-res in hiink: the registers and the state of PRINT, no clear
setmode:
        ld (mode),a
        ld hl,regs0
        call nregs
        ld a,(mode)
        ld hl,modetab
        or a
        jr z,.found
        ld b,a
        ld de,MODESZ
.find:  add hl,de
        djnz .find
.found: ld de,cols
        ldi                     ; cols
        ldi                     ; rows
        ld a,0x69               ; Display Control 1: Layer 2 and the Timex modes, keep the shadow screen
        push hl
        call rreg
        pop hl
        and 0x40
        or (hl)
        ld e,a
        ld a,(mode)
        cp 2
        jr nz,.r69
        ld a,(hiink)
        and 7
        rlca
        rlca
        rlca
        or e
        ld e,a
.r69:   inc hl
        ld a,0x69
        push hl
        call nreg
        pop hl
        ld e,(hl)
        inc hl
        ld a,0x15
        push hl
        call nreg
        pop hl
        ld e,(hl)
        inc hl
        ld a,0x6A
        push hl
        call nreg
        pop hl
        ld a,(hl)               ; ink
        inc hl
        inc a
        jr nz,.ink
        ld a,(ATTR_P)
        call attrcols
        inc hl
        jr .plot
.ink:   dec a
        ld (ink),a
        ld a,(hl)
        ld (paper),a
        inc hl
        xor a
        ld (bright),a
        ld (flash),a
.plot:  ld de,plotv
        ld bc,6
        ldir
        xor a
        ld (prow),a
        ld (pcol),a
        ld (ctl),a
        ld (inverse),a
        dec a
        ld (l2map),a
        ret

; The ink, paper, bright and flash of PRINT from the attribute A. Uses B.
attrcols:
        ld b,a
        and 7
        ld (ink),a
        ld a,b
        rrca
        rrca
        rrca
        and 7
        ld (paper),a
        ld a,b
        rlca
        rlca
        and 1
        ld (bright),a
        ld a,b
        rlca
        and 1
        ld (flash),a
        ret

; The attribute of PRINT in A. Uses B.
curattr:
        ld a,(flash)
        rrca
        and 0x80
        ld b,a
        ld a,(bright)
        rrca
        rrca
        and 0x40
        or b
        ld b,a
        ld a,(paper)
        and 7
        rlca
        rlca
        rlca
        or b
        ld b,a
        ld a,(ink)
        and 7
        or b
        ret

; FN m(n,i)
f_mode: call enter
        ld a,(args)
        cp 6
        jp nc,errB
        ld a,(args + 2)
        ld (hiink),a
        ld a,(args)
        call setmode
        ld a,(mode)
        cp 5
        ld a,(ATTR_P)
        call z,c_ula            ; Layer 2: the ULA behind it is clear too
        ld a,(mode)
        cp 2
        ld a,(ATTR_P)
        jr c,.clr
        ld a,(paper)
.clr:   call clear
        jp leave

; Clear the picture with colour A (an attribute in the ULA modes)
clear:  ld hl,(clearv)
        jp (hl)

; FN c(c): also the colours of PRINT, and PRINT starts at the top left again
f_cls:  call enter
        ld a,(mode)
        cp 2
        ld a,(args)
        jr nc,.pap
        call attrcols
        jr .clr
.pap:   ld (paper),a
.clr:   ld a,(args)
        call clear
        xor a
        ld (prow),a
        ld (pcol),a
        jp leave

; Fill BC bytes from HL with A. Uses DE.
fill:   ld (hl),a
        dec bc
        ld a,b
        or c
        ret z
        ld d,h
        ld e,l
        inc de
        ldir
        ret

c_ula:  push af
        call clrpix
        pop af
        ld hl,0x1800
        ld bc,0x300
        jr fill
c_hic:  push af
        call clrpix
        pop af
        jr fill2
c_hir:  call clrpix
        xor a
fill2:  ld hl,0x2000
        ld bc,0x1800
        jr fill
c_lor:  push af
        ld hl,0
        ld bc,0x1800
        call fill
        pop af
        jr fill2
c_rad:  and 15
        ld b,a
        rlca
        rlca
        rlca
        rlca
        or b
        ld hl,0
        ld bc,0x1800
        jr fill
c_l2:   ld b,3
.third: push bc
        push af
        ld a,b
        dec a
        call l2set
        pop af
        push af
        ld hl,0
        ld bc,0x4000
        call fill
        pop af
        pop bc
        djnz .third
        ret
clrpix: ld hl,0
        ld bc,0x1800
        xor a
        jr fill

; Third A of Layer 2 into slot 0 and 1. Keeps BC, DE, HL.
l2set:  ld (l2map),a
        push hl
        push de
        push bc
        add a,a
        add a,L2BANK * 2
        ld e,a
        ld a,0x50
        call nreg
        inc e
        ld a,0x51
        call nreg
        pop bc
        pop de
        pop hl
        ret

; ---- Plot: HL = x, DE = y, C = colour. Nothing out of the picture. Keeps IX.

plot:   ld ix,(plotv)
        jp (ix)

; The address in the screen of pixel L, E (with the screen at 0) in HL, its bit in A. Uses D.
pixaddr:
        ld a,l
        and 7
        ld d,a
        ld a,e
        and 7
        ld h,a
        ld a,e
        rra
        rra
        rra
        and 0x18
        or h
        ld h,a
        ld a,l
        rrca
        rrca
        rrca
        and 0x1F
        ld l,a
        ld a,e
        rla
        rla
        and 0xE0
        or l
        ld l,a
        inc d
        ld a,1
.mask:  rrca
        dec d
        jr nz,.mask
        ret

; The attribute of the screen byte at HL (H is 000TTSSS)
attrof: ld a,h
        rrca
        rrca
        rrca
        and 3
        or 0x18
        ld h,a
        ret

; Standard screen and hi-colour: colour 0-7 is the ink of the cell (or of the 8x1 cell),
; 8 keeps the colours, 255 clears the pixel
p_hic:  ld b,0x20
        jr p_ulac
p_ula:  ld b,0
p_ulac: ld a,h
        or d
        ret nz
        ld a,e
        cp 192
        ret nc
        call pixaddr
        ld d,a
        ld a,c
        inc a
        jr z,.clr
        ld a,(hl)
        or d
        ld (hl),a
        ld a,c
        cp 8
        ret nc
        ld a,b
        or a
        jr nz,.hic
        call attrof
        jr .ink
.hic:   ld a,h
        add a,b
        ld h,a
.ink:   ld a,(hl)
        and 0xF8
        or c
        ld (hl),a
        ret
.clr:   ld a,d
        cpl
        and (hl)
        ld (hl),a
        ret

; Hi-res, 512 x 192: 255 clears the pixel, every other colour sets it
p_hir:  ld a,d
        or a
        ret nz
        ld a,e
        cp 192
        ret nc
        ld a,h
        cp 2
        ret nc
        ld b,l
        srl h
        rr l                    ; x / 2: the column of the byte pair
        call pixaddr
        ld a,b
        bit 3,a
        jr z,.s0
        set 5,h                 ; the odd bytes are in the second screen
.s0:    and 7
        inc a
        ld d,a
        ld a,1
.mask:  rrca
        dec d
        jr nz,.mask
        ld d,a
        ld a,c
        inc a
        jr z,.clr
        ld a,(hl)
        or d
        ld (hl),a
        ret
.clr:   ld a,d
        cpl
        and (hl)
        ld (hl),a
        ret

; LoRes, 128 x 96, a byte for each pixel: lines 0-47 from 0x4000, 48-95 from 0x6000
p_lor:  ld a,h
        or d
        ret nz
        ld a,l
        cp 128
        ret nc
        ld a,e
        cp 96
        ret nc
        ld b,0
        cp 48
        jr c,.top
        sub 48
        ld b,0x20
.top:   srl a
        jr nc,.even
        set 7,l
.even:  add a,b
        ld h,a
        ld (hl),c
        ret

; Radastan, 128 x 96, a nibble for each pixel, the left one high, 64 bytes a line
p_rad:  ld a,h
        or d
        ret nz
        ld a,l
        cp 128
        ret nc
        ld a,e
        cp 96
        ret nc
        srl l                   ; carry: the right pixel
        ld a,0
        rla
        ld d,a
        ld a,e
        and 3
        rrca
        rrca
        or l
        ld l,a
        ld a,e
        srl a
        srl a
        ld h,a
        ld a,c
        and 15
        ld c,a
        ld a,d
        or a
        ld a,(hl)
        jr nz,.right
        and 0x0F
        ld b,a
        ld a,c
        rlca
        rlca
        rlca
        rlca
        or b
        ld (hl),a
        ret
.right: and 0xF0
        or c
        ld (hl),a
        ret

; Layer 2, 256 x 192, a byte for each pixel
p_l2:   ld a,h
        or d
        ret nz
        ld a,e
        cp 192
        ret nc
        rlca
        rlca
        and 3
        ld b,a
        ld a,(l2map)
        cp b
        ld a,b
        call nz,l2set
        ld a,e
        and 63
        ld h,a
        ld (hl),c
        ret

; FN p(x,y,c)
f_plot: call enter
        ld hl,(args)
        ld de,(args + 2)
        ld a,(args + 4)
        ld c,a
        call plot
        jp leave

; FN l(x1,y1,x2,y2,c): a line from x1,y1 to x2,y2, both ends in it
f_line: call enter
        ld hl,(args + 4)
        ld de,(args)
        call sdiff
        ld (ldx),hl
        ld (lsx),de
        ld hl,(args + 6)
        ld de,(args + 2)
        call sdiff
        ld (ldy),hl
        ld (lsy),de
        ld hl,(ldx)
        ld de,(ldy)
        or a
        sbc hl,de
        ld (lerr),hl            ; err = dx - dy
.loop:  ld hl,(args)
        ld de,(args + 2)
        ld a,(args + 8)
        ld c,a
        call plot
        ld hl,(args)
        ld de,(args + 4)
        or a
        sbc hl,de
        jr nz,.go
        ld hl,(args + 2)
        ld de,(args + 6)
        or a
        sbc hl,de
        jr z,.done
.go:    ld hl,(lerr)
        add hl,hl
        ld (le2),hl             ; e2 = 2 * err
        ld de,(ldy)
        add hl,de               ; e2 > -dy: a step in x
        ld a,h
        or l
        jr z,.nox
        bit 7,h
        jr nz,.nox
        ld hl,(lerr)
        or a
        sbc hl,de
        ld (lerr),hl
        ld hl,(args)
        ld de,(lsx)
        add hl,de
        ld (args),hl
.nox:   ld hl,(le2)             ; e2 < dx: a step in y
        ld de,(ldx)
        or a
        sbc hl,de
        bit 7,h
        jr z,.loop
        ld hl,(lerr)
        add hl,de
        ld (lerr),hl
        ld hl,(args + 2)
        ld de,(lsy)
        add hl,de
        ld (args + 2),hl
        jr .loop
.done:  jp leave

; HL = |HL - DE|, DE = 1 or -1, the sign of HL - DE
sdiff:  or a
        sbc hl,de
        ld de,1
        ret p
        ld de,0
        ex de,hl
        or a
        sbc hl,de
        ld de,0xFFFF
        ret

; FN r(x,y,w,h,c): w x h pixels from x,y on, the part in the picture
f_rect: call enter
        ld a,(cols)
        ld hl,args
        call .clip              ; x0 in args, x1 in args + 4
        ld a,(rows)
        ld hl,args + 2
        call .clip              ; y0 in args + 2, y1 in args + 6
        ld hl,(args + 4)
        ld de,(args)
        or a
        sbc hl,de
        jr z,.done
        bit 7,h
        jr nz,.done
        ld (rn),hl              ; the width
.row:   ld hl,(args + 6)
        ld de,(args + 2)
        or a
        sbc hl,de
        jr z,.done
        bit 7,h
        jr nz,.done
        ld hl,(args)
        ld (rx),hl
        ld a,(mode)
        cp 3
        jr z,.bytes
        cp 5
        jr z,.bytes
        ld bc,(rn)
.col:   push bc
        ld hl,(rx)
        call .plot
        ld hl,(rx)
        inc hl
        ld (rx),hl
        pop bc
        dec bc
        ld a,b
        or c
        jr nz,.col
.next:  ld hl,(args + 2)
        inc hl
        ld (args + 2),hl
        jr .row
.bytes: call .plot              ; LoRes and Layer 2: the line is bytes from HL on
        ld bc,(rn)
        dec bc
        ld a,b
        or c
        jr z,.next
        ld d,h
        ld e,l
        inc de
        ldir
        jr .next
.done:  jp leave
.plot:  ld de,(args + 2)
        ld a,(args + 8)
        ld c,a
        jp plot

; The range of (HL) to (HL) + (HL + 4) into the picture, 0 to A * 8: from (HL) to (HL + 4)
.clip:  push hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        inc hl
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)               ; DE = start, BC = length
        ex de,hl
        push hl
        add hl,bc
        ex de,hl                ; DE = end
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        ld b,h
        ld c,l                  ; the size of the picture
        call .min
        pop hl
        push de
        ex de,hl
        ld bc,0
        call .max
        pop bc
        pop hl
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        inc hl
        inc hl
        ld (hl),c
        inc hl
        ld (hl),b
        ret
; DE = min(DE, BC), DE = max(DE, BC), signed. Keep HL.
.min:   call .cmp
        ret c
.bc:    ld d,b
        ld e,c
        ret
.max:   call .cmp
        ret nc
        jr .bc
; Carry when DE < BC, signed
.cmp:   push hl
        ld a,d
        xor 0x80
        ld h,a
        ld a,b
        xor 0x80
        ld l,a
        ld a,h
        cp l
        jr nz,.cmp2
        ld a,e
        cp c
.cmp2:  pop hl
        ret

; ---- Palettes and the other registers

; FN k(i,c)
f_pal8: call enter
        call palidx
        ld a,0x41
        ld e,(hl)
        call nreg
        jp leave

; FN j(i,c): c is RRRGGGBBB, 512 more for the priority of a Layer 2 colour
f_pal9: call enter
        call palidx
        ld e,(hl)
        inc hl
        ld d,(hl)
        srl d
        rr e                    ; RRRGGGBB
        ld a,0
        rla                     ; the lowest blue bit
        srl d                   ; bit 9 of c: the priority
        jr nc,.np
        or 0x80
.np:    push af
        ld a,0x44
        call nreg
        pop af
        ld e,a
        ld a,0x44
        call nreg
        jp leave

; Register 0x40 = the first argument, HL to the second
palidx: ld a,(args)
        ld e,a
        ld a,0x40
        call nreg
        ld hl,args + 2
        ret

; FN q(w,s)
f_palsel:
        call enter
        ld a,(args)
        and 3
        ld hl,palw
        add a,l
        ld l,a
        jr nc,.w
        inc h
.w:     ld a,(args + 2)
        and 3
        add a,a
        or (hl)
        ld e,a
        ld a,0x43
        call nreg
        jp leave
palw:   db 0x00,0x10,0x40,0x50

; FN u(n)
f_ulap: call enter
        ld a,0x68
        call rreg
        and 0xF7
        ld e,a
        ld a,(args)
        or a
        jr z,.off
        set 3,e
.off:   ld a,0x68
        call nreg
        jp leave

; FN o(n)
f_order:
        call enter
        ld a,(args)
        and 3
        ld hl,orders
        add a,l
        ld l,a
        jr nc,.o
        inc h
.o:     ld a,0x15
        call rreg
        and 0x80
        or (hl)
        ld e,a
        ld a,0x15
        call nreg
        jp leave
orders: db 0x00,0x08,0x18,0x1C

; FN s(x,y): Layer 2, LoRes or the ULA, by the mode
f_scroll:
        call enter
        ld a,(mode)
        ld d,0x26
        cp 3
        jr c,.s
        ld d,0x32
        cp 5
        jr c,.s
        ld d,0x16
.s:     ld a,(args)
        ld e,a
        ld a,d
        call nreg
        ld a,(args + 2)
        ld e,a
        ld a,d
        inc a
        call nreg
        jp leave

; FN w(x1,x2,y1,y2)
f_clip: call enter
        ld a,(mode)
        ld de,0x1A04
        cp 5
        jr nz,.c
        ld de,0x1801
.c:     push de
        ld a,0x1C
        call nreg
        pop de
        ld hl,args
        ld b,4
.w:     push bc
        ld a,(hl)
        inc hl
        inc hl
        push de
        ld e,a
        ld a,d
        call nreg
        pop de
        pop bc
        djnz .w
        jp leave

; FN g(n): 0 BASIC again, 1 to 6 the 8K of Layer 2 from line 32*(n-1) on, 7 the second screen
f_window:
        call enter
        ld a,(args)
        ld e,PG_B5
        or a
        jr z,.set
        cp 8
        jp nc,errB
        ld hl,(RAMTOP)
        ld bc,WINTOP
        or a
        sbc hl,bc
        jp nc,err4
        ld e,PG_SCR2
        cp 7
        jr z,.set
        add a,L2BANK * 2 - 1
        ld e,a
.set:   ld a,0x55
        call nreg
        jp leave

; FN n(r)
f_rdreg:
        call enter
        ld a,(args)
        call rreg
        ld c,a
        ld b,0
        jp leavebc

; FN x(r,v)
f_wrreg:
        call enter
        ld a,(args + 2)
        ld e,a
        ld a,(args)
        call nreg
        jp leave

; ---- PRINT #4

; The character A into glyph, with the ROM there
getglyph:
        cp 128
        jr c,.ascii
        cp 144
        jr c,.block
        cp 165
        jr nc,.token
        sub 144
        ld hl,(UDG)
        jr .copy
.token: ld a,'?'
.ascii: ld hl,(CHARS)
.copy:  ld e,a
        ld d,0
        ex de,hl
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,de
        ld de,glyph
        ld bc,8
        ldir
        ret
.block: ld c,a                  ; the bits of the 4 quarters
        ld hl,glyph
        call .half
        srl c
        srl c
.half:  xor a
        bit 1,c
        jr z,.r
        or 0xF0
.r:     bit 0,c
        jr z,.h
        or 0x0F
.h:     ld b,4
.h4:    ld (hl),a
        inc hl
        djnz .h4
        ret

; The output routine of the channel
chout:  push bc
        push de
        push hl
        push ix
        ld c,a
        ld a,(ctl)
        or a
        jr nz,.param
        ld a,c
        cp 32
        jr c,.control
        call getglyph
        ld a,(cols)
        ld b,a
        ld a,(pcol)
        cp b
        call nc,newline
        call map
        ld a,(prow)
        ld b,a
        ld a,(pcol)
        ld c,a
        ld hl,(glyphv)
        call .call
        call unmap
        ld hl,pcol
        inc (hl)
.ret:   or a                    ; NC: the ROM takes carry as "not a colour item" after INK etc.
        pop ix
        pop hl
        pop de
        pop bc
        ret
.call:  jp (hl)
.control:
        cp 13
        jr nz,.c6
.nl:    call newline
        jr .ret
.c6:    cp 6
        jr nz,.c8
        ld a,(cols)
        srl a
        ld b,a
        ld a,(pcol)
        cp b
        jr nc,.nl
        ld a,b
        ld (pcol),a
        jr .ret
.c8:    cp 8
        jr nz,.c16
        ld hl,pcol
        ld a,(hl)
        or a
        jr z,.ret
        dec (hl)
        jr .ret
.c16:   cp 16
        jr c,.ret
        cp 24
        jr nc,.ret
        ld (ctl),a
        ld b,1
        cp 22
        jr c,.n
        ld b,2
.n:     ld a,b
        ld (ctln),a
        jr .ret
.param: ld hl,ctln
        dec (hl)
        jr z,.last
        ld a,c
        ld (ctlp),a
        jp .ret
.last:  ld b,a
        xor a
        ld (ctl),a
        ld a,b
        cp 22
        jr z,.at
        cp 23
        jr z,.tab
        sub 16                  ; INK, PAPER, FLASH, BRIGHT, INVERSE, OVER: kept as they come
        ld e,a
        ld d,0
        ld hl,ink
        add hl,de
        ld (hl),c
        jp .ret
.at:    ld a,(ctlp)
        ld hl,rows
        call modulo
        ld (prow),a
        ld a,c
.tab2:  ld hl,cols
        call modulo
        ld (pcol),a
        jp .ret
.tab:   ld a,(ctlp)
        jr .tab2

; A mod (HL)
modulo: cp (hl)
        ret c
        sub (hl)
        jr modulo

newline:
        xor a
        ld (pcol),a
        ld a,(prow)
        inc a
        ld hl,rows
        cp (hl)
        jr c,.n
        xor a
.n:     ld (prow),a
        ret

; INPUT #4: J Invalid I/O device
chin:   rst 8
        db 18

; The cell of row B, column C of the screen in HL
cellpos:
        ld a,b
        and 0x18
        ld h,a
        ld a,b
        and 7
        rrca
        rrca
        rrca
        or c
        ld l,a
        ret

; The 8 lines of the glyph into the screen from HL on
gcopy:  ld de,glyph
        call invmask
        ld c,a
        ld b,8
.l:     ld a,(de)
        xor c
        ld (hl),a
        inc de
        inc h
        djnz .l
        ret

; 0xFF with INVERSE 1, else 0
invmask:
        ld a,(inverse)
        and 1
        neg
        ret

; Characters of the ULA modes: B = row, C = column
g_ula:  call cellpos
        push hl
        call gcopy
        pop hl
        call attrof
        call curattr
        ld (hl),a
        ret
g_hic:  call cellpos
        push hl
        call gcopy
        pop hl
        set 5,h
        call curattr
        ld b,8
.l:     ld (hl),a
        inc h
        djnz .l
        ret
g_hir:  srl c                   ; carry: an odd column, in the second screen
        push af
        call cellpos
        pop af
        jr nc,.e
        set 5,h
.e:     jr gcopy

; Characters of the other modes, pixel by pixel in ink and paper: B = row, C = column
g_pix:  ld a,c
        add a,a
        add a,a
        add a,a
        ld (gx),a
        ld a,b
        add a,a
        add a,a
        add a,a
        ld (gy),a
        ld hl,glyph
        ld b,8
.row:   push bc
        push hl
        call invmask
        xor (hl)
        ld (gbits),a
        ld b,8
.col:   push bc
        ld a,(gbits)
        rlca
        ld (gbits),a
        ld a,(paper)
        jr nc,.p
        ld a,(ink)
.p:     ld c,a
        ld a,(gx)
        ld l,a
        ld h,0
        ld a,(gy)
        ld e,a
        ld d,0
        call plot
        ld hl,gx
        inc (hl)
        pop bc
        djnz .col
        ld a,(gx)
        sub 8
        ld (gx),a
        ld hl,gy
        inc (hl)
        pop hl
        inc hl
        pop bc
        djnz .row
        ret

; The channel: output, input, letter
channel:
        dw chout, chin
        db 'N'

nl_code_end:

; ---- Variables
mode:   db 0
hiink:  db 0
cols:   db 32
rows:   db 24
plotv:  dw p_ula
glyphv: dw g_ula
clearv: dw c_ula
ink:    db 0
paper:  db 7
flash:  db 0
bright: db 0
inverse: db 0
over:   db 0
prow:   db 0
pcol:   db 0
ctl:    db 0
ctln:   db 0
ctlp:   db 0
l2map:  db 0xFF
gx:     db 0
gy:     db 0
gbits:  db 0
glyph:  ds 8
args:   ds 10
ldx:    dw 0
ldy:    dw 0
lsx:    dw 0
lsy:    dw 0
lerr:   dw 0
le2:    dw 0
rx:     dw 0
rn:     dw 0
savesp: dw 0
; The registers that the set-up changes and the finish puts back (the memory map apart), with
; their values from before the set-up
saved:  db 0x12,0, 0x14,0, 0x42,0, 0x43,0, 0x40,0, 0x4A,0, 0xFF
        ds 32
stack:
nl_end:
        assert nl_end <= 65368, "the library goes into the UDGs"
