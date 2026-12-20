// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors

/* ZxNextLineAsm.S: the busiest loops of the line function (ZxNextLine.cpp, ZxNextSprites.cpp) in
   Thumb-2 assembly for the Cortex-M33 of the board, with its DSP instructions (ZX_NEXT_LINE_ASM,
   see ZxNextConfig.h). Each function does what the C beside it does (named at each), so the
   pictures are the same; the C stays for the other builds. */
#if ZX_NEXT_LINE_ASM
	.syntax unified
	.cpu cortex-m33
	.thumb

#if PICO_ON_DEVICE || defined(NEXHOST_RAM_SECTIONS)
#define ZXN_SECTION(name) .section .time_critical.name, "ax", %progbits
#else
#define ZXN_SECTION(name) .section .text.name, "ax", %progbits
#endif

/* A colour of the sprite palette as the line has it (ZX_NEXT_SPR_MASK): RGB565 as it is, RGB333
   only bits 0-8. MASK_C is the same in an IT block (one more instruction in it). */
#if ZX_NEXT_OUT_RGB565
	.macro MASK r
	.endm
	.macro MASK_C cond, r
	.endm
#else
	.macro MASK r
	ubfx \r, \r, #0, #9
	.endm
	.macro MASK_C cond, r
	ubfx\cond \r, \r, #0, #9
	.endm
#endif

/* struct ZxNextSprRowCtx (ZxNextSprites.cpp) */
	.equ K_PAL, 0
	.equ K_MK, 4
	.equ K_OUT, 8
	.equ K_TR, 12

/* uint32_t zxn_spr_row8(const uint8_t* row, uint32_t px0, uint32_t pm, const ZxNextSprRowCtx* k)
   As zxNextSpritePaintRow<false, false> (ZxNextSprites.cpp): the 16 pixels of a
   row of an 8-bit pattern at pixel px0 of the line, pm bits 0-7 the palette offset (a multiple
   of 16), bit 8 the X mirror and bit 9 zot (register 0x15 bit 6: the sprite drawn first
   stays). Gives 1 when a pixel went on a sprite pixel (a collision).
   A word of 4 pixels at a time. Each byte is made the palette index at once ((b + offset) & 255,
   UADD8); the transparent index is then (tr + offset) & 255 (the same bytes are transparent).
   A word all transparent is passed over; a word without marks and with no transparent pixel
   goes straight in (the common case); the others pixel by pixel.
   Registers: r0 the row, r1 the marks at the first pixel of the word, r2 the line there, r3 the
   palette, r4 the offset in each byte, r5 the transparent index in each byte, r6 the indexes,
   r7, r8, lr scratch, r9 the OR of the marks met, r10 0x01000100 (the marks of two pixels),
   r11 the end of the row, r12 the transparent index. */

/* One pixel k (0-3) of the word in r6, when there are no marks: a mark and the colour where it
   is not transparent */
	.macro PIX_NOMARK k
	.if \k == 0
	uxtb r7, r6
	.elseif \k == 3
	lsrs r7, r6, #24
	.else
	ubfx r7, r6, #(8 * \k), #8
	.endif
	cmp r7, r12
#if ZX_NEXT_OUT_RGB565
	ittt ne
#else
	itttt ne
#endif
	ldrhne r7, [r3, r7, lsl #1]
	MASK_C ne, r7
	strhne r7, [r2, #(2 * \k)]
	strhne r10, [r1, #(2 * \k)]
	.endm

/* One pixel k with the marks (as zxNextSpritePaintRow): the mark gets 0x100, the colour goes in
   where the mark is not 0x200, and the marks met are kept for the collision; zot: not over a
   sprite pixel (mark 0x100) */
	.macro PIX_MARK k, zot
	.if \k == 0
	uxtb r7, r6
	.elseif \k == 3
	lsrs r7, r6, #24
	.else
	ubfx r7, r6, #(8 * \k), #8
	.endif
	cmp r7, r12
	beq 9f
	ldrh r8, [r1, #(2 * \k)]
	orr r9, r9, r8
	.if \zot
	tst r8, #0x100
	bne 9f
	.endif
	orr lr, r8, #0x100
	strh lr, [r1, #(2 * \k)]
	tst r8, #0x200
#if ZX_NEXT_OUT_RGB565
	itt eq
#else
	ittt eq
#endif
	ldrheq r7, [r3, r7, lsl #1]
	MASK_C eq, r7
	strheq r7, [r2, #(2 * \k)]
9:
	.endm

/* The loop over the 4 words: STEP +8 (the next word to the right) or -8 with the bytes of each
   word turned round (REV, the X mirror: the first pixel of the row is the last of the line). The
   rare cases (3: and 4: below) are shared by both: the step is at [sp]. */
	.macro ROW8 step, rev
1:
	ldr r6, [r0], #4
	.if \rev
	rev r6, r6
	.endif
	uadd8 r6, r6, r4
	cmp r6, r5
	beq 2f
	ldr r7, [r1]
	ldr r8, [r1, #4]
	orrs r7, r8
	bne 4f
	/* A transparent byte: a zero byte of the indexes xor the transparent ones */
	eor r7, r6, r5
	sub r8, r7, #0x01010101
	bic r8, r8, r7
	tst r8, #0x80808080
	bne 3f
	ubfx r7, r6, #8, #8
	ldrh r7, [r3, r7, lsl #1]
	MASK r7
	strh r7, [r2, #2]
	ubfx r7, r6, #16, #8
	ldrh r7, [r3, r7, lsl #1]
	MASK r7
	strh r7, [r2, #4]
	lsrs r7, r6, #24
	ldrh r7, [r3, r7, lsl #1]
	MASK r7
	strh r7, [r2, #6]
	uxtb r7, r6
	ldrh r7, [r3, r7, lsl #1]
	MASK r7
	strh r7, [r2], #\step
	str r10, [r1, #4]
	str r10, [r1], #\step
	cmp r0, r11
	bne 1b
	b zxn_spr_row8_done
2:	/* all transparent */
	add r1, r1, #\step
	add r2, r2, #\step
	cmp r0, r11
	bne 1b
	b zxn_spr_row8_done
	.endm

	ZXN_SECTION(zxn_spr_row8)
	.global zxn_spr_row8
	.type zxn_spr_row8, %function
	.thumb_func
	.align 2
zxn_spr_row8:
	push {r4-r11, lr}
	sub sp, #8
	mov r6, r2
	ubfx r7, r2, #9, #1
	str r7, [sp, #4]
	ldrd r4, r5, [r3, #K_MK]
	ldr r7, [r3, #K_TR]
	ldr r3, [r3, #K_PAL]
	lsls r1, r1, #1
	add r2, r5, r1
	add r1, r4, r1
	uxtb r4, r6
	add r12, r7, r4
	uxtb r12, r12
	mov r8, #0x01010101
	mul r5, r12, r8
	mul r4, r4, r8
	movs r9, #0
	mov r10, #0x01000100
	add r11, r0, #16
	tst r6, #0x100
	bne 5f
	movs r7, #8
	str r7, [sp]
zxn_spr_row8_n:
	ROW8 8, 0
5:	/* the X mirror: the first word is at pixel 12 */
	adds r1, #24
	adds r2, #24
	mvn r7, #7
	str r7, [sp]
zxn_spr_row8_m:
	ROW8 -8, 1
3:	/* some transparent, no marks */
	PIX_NOMARK 0
	PIX_NOMARK 1
	PIX_NOMARK 2
	PIX_NOMARK 3
	b 7f
4:	/* marks */
	ldr r7, [sp, #4]
	cmp r7, #0
	bne 8f
	PIX_MARK 0, 0
	PIX_MARK 1, 0
	PIX_MARK 2, 0
	PIX_MARK 3, 0
	b 7f
8:	/* marks, the sprite drawn first stays (zot) */
	PIX_MARK 0, 1
	PIX_MARK 1, 1
	PIX_MARK 2, 1
	PIX_MARK 3, 1
7:	ldr r7, [sp]
	add r1, r1, r7
	add r2, r2, r7
	cmp r0, r11
	beq zxn_spr_row8_done
	cmp r7, #0
	blt zxn_spr_row8_m
	b zxn_spr_row8_n
zxn_spr_row8_done:
	ubfx r0, r9, #8, #1
	add sp, #8
	pop {r4-r11, pc}
	.size zxn_spr_row8, . - zxn_spr_row8

/* void zxn_l2_pairs(const uint8_t* p, uint32_t n, uint16_t* o, const uint32_t* pairs)
   As the loop of layer2Paint640 (ZxNextLine.cpp) for Layer 2 640x256 without priority: n bytes,
   256 apart from p (a column each), each two pixels of o from its entry of pairs (the left one in
   the low half; ZX_NEXT_OUT_NONE, or TRANSPARENT for RGB333, where one is transparent): both, the
   one with a colour, or none. 4 bytes to a round of the loop. Registers: r0 p, r1 the bytes left,
   r2 o, r3 pairs, r4 an entry of two transparent pixels, r5 the entry, r6 and r7 scratch. */
#if ZX_NEXT_OUT_RGB565
	.equ L2_NONE2, 0x00010001
#else
	.equ L2_NONE2, 0x02000200
#endif
/* The two pixels of entry r5 (not both transparent) at o + 4 * k, then on to label next */
	.macro L2_PUT k, next
#if ZX_NEXT_OUT_RGB565
	uxth r6, r5
	cmp r6, #1
	beq 1f
	lsrs r7, r5, #16
	cmp r7, #1
	ite eq
	strheq r5, [r2, #(4 * \k)]
	strne r5, [r2, #(4 * \k)]
	b \next
1:	lsrs r7, r5, #16
	strh r7, [r2, #(4 * \k + 2)]
	b \next
#else
	tst r5, #L2_NONE2
	bne 1f
	str r5, [r2, #(4 * \k)]
	b \next
1:	tst r5, #0x200
	itee eq
	strheq r5, [r2, #(4 * \k)]
	lsrne r7, r5, #16
	strhne r7, [r2, #(4 * \k + 2)]
	b \next
#endif
	.endm

	ZXN_SECTION(zxn_l2_pairs)
	.global zxn_l2_pairs
	.type zxn_l2_pairs, %function
	.thumb_func
	.align 2
zxn_l2_pairs:
	push {r4-r7, lr}
	mov r4, #L2_NONE2
	subs r1, #4
	blo 20f
10:	ldrb r5, [r0]
	ldr r5, [r3, r5, lsl #2]
	cmp r5, r4
	bne 30f
11:	ldrb r5, [r0, #256]
	ldr r5, [r3, r5, lsl #2]
	cmp r5, r4
	bne 31f
12:	ldrb r5, [r0, #512]
	ldr r5, [r3, r5, lsl #2]
	cmp r5, r4
	bne 32f
13:	ldrb r5, [r0, #768]
	ldr r5, [r3, r5, lsl #2]
	cmp r5, r4
	bne 33f
14:	add r0, r0, #1024
	adds r2, #16
	subs r1, #4
	bhs 10b
20:	adds r1, #4
	beq 22f
21:	ldrb r5, [r0]
	add r0, r0, #256
	ldr r5, [r3, r5, lsl #2]
	cmp r5, r4
	bne 34f
23:	adds r2, #4
	subs r1, #1
	bne 21b
22:	pop {r4-r7, pc}
30:	L2_PUT 0, 11b
31:	L2_PUT 1, 12b
32:	L2_PUT 2, 13b
33:	L2_PUT 3, 14b
34:	L2_PUT 0, 23b
	.size zxn_l2_pairs, . - zxn_l2_pairs

/* uint32_t zxn_spr_row4w(const uint8_t* row, uint32_t px0, uint32_t pm, const ZxNextSprRowCtx* k)
   As zxNextSpritePaintRow<true, true> (ZxNextSprites.cpp): the 16 pixels of a row
   of a 4-bit pattern at pixel px0 of a line of 640 (each sprite pixel is two pixels of the line,
   one word), pm as for zxn_spr_row8. Gives 1 for a collision. A word of 8 pixels at a time.
   Registers as zxn_spr_row8, but: r2 the line at the first pixel of the group (4 bytes a pixel),
   r5 the transparent nibble in each nibble (a word all transparent, and the test for one
   transparent nibble), r6 and r7 the palette indexes (offset | nibble) of the pixels 0, 2, 4, 6
   and 1, 3, 5, 7 of the group (from the left), one in each byte, r12 the transparent index. */

/* Pixel k (0-7) of the group: its index, from r6 (even k) or r7 (odd k), into r8 */
	.macro PIX4_INDEX k
	.if (\k & 1) == 0
	.if \k == 0
	uxtb r8, r6
	.elseif \k == 6
	lsrs r8, r6, #24
	.else
	ubfx r8, r6, #(4 * \k), #8
	.endif
	.else
	.if \k == 1
	uxtb r8, r7
	.elseif \k == 7
	lsrs r8, r7, #24
	.else
	ubfx r8, r7, #(4 * (\k - 1)), #8
	.endif
	.endif
	.endm

/* Pixel k, no transparent pixel and no marks in the group */
	.macro PIX4_FAST k
	PIX4_INDEX \k
	ldrh lr, [r3, r8, lsl #1]
	MASK lr
	pkhbt r8, lr, lr, lsl #16
	str r8, [r2, #(4 * \k)]
	.endm

/* Pixel k without marks: the mark and the two pixels of the line where it is not transparent */
	.macro PIX4_NOMARK k
	PIX4_INDEX \k
	cmp r8, r12
	beq 9f
	ldrh lr, [r3, r8, lsl #1]
	MASK lr
	pkhbt r8, lr, lr, lsl #16
	str r8, [r2, #(4 * \k)]
	strh r10, [r1, #(2 * \k)]
9:
	.endm

/* Pixel k with the marks (the general loop of zxNextSpritePaintRow, WIDE); zot: not over a
   sprite pixel */
	.macro PIX4_MARK k, zot
	PIX4_INDEX \k
	cmp r8, r12
	beq 9f
	ldrh lr, [r3, r8, lsl #1]
	MASK lr
	ldrh r8, [r1, #(2 * \k)]
	orr r9, r9, r8
	.if \zot
	tst r8, #0x100
	bne 9f
	.endif
	tst r8, #0x200
	it eq
	strheq lr, [r2, #(4 * \k)]
	tst r8, #0x400
	it eq
	strheq lr, [r2, #(4 * \k + 2)]
	orr r8, r8, #0x100
	strh r8, [r1, #(2 * \k)]
9:
	.endm

/* The nibbles of the word in r6 into r6 (the left pixel of each pair) and r7, with the offset */
	.macro SPLIT4 rev
	.if \rev
	lsr r7, r6, #4
	and r6, r6, #0x0F0F0F0F
	and r7, r7, #0x0F0F0F0F
	.else
	and r7, r6, #0x0F0F0F0F
	lsr r6, r6, #4
	and r6, r6, #0x0F0F0F0F
	.endif
	orr r6, r6, r4
	orr r7, r7, r4
	.endm

/* The loop over the 2 words: MSTEP and OSTEP the steps of the marks and of the line (+16 and
   +32 to the right; with the X mirror -16 and -32 with the bytes of the word turned round). The
   rare cases (3: and 4: below) are shared by both: MSTEP is at [sp]. */
	.macro ROW4W mstep, ostep, rev
1:
	ldr r6, [r0], #4
	cmp r6, r5
	beq 2f
	ldr r8, [r1]
	ldr lr, [r1, #4]
	orr r8, r8, lr
	ldr lr, [r1, #8]
	orr r8, r8, lr
	ldr lr, [r1, #12]
	orrs r8, r8, lr
	/* (no flags are set from here to bne) */
	.if \rev
	rev r6, r6
	.endif
	/* A transparent pixel: a zero nibble of the word xor the transparent ones */
	eor r7, r6, r5
	sub lr, r7, #0x11111111
	bic lr, lr, r7
	SPLIT4 \rev
	bne 4f
	tst lr, #0x88888888
	bne 3f
	PIX4_FAST 0
	PIX4_FAST 1
	PIX4_FAST 2
	PIX4_FAST 3
	PIX4_FAST 4
	PIX4_FAST 5
	PIX4_FAST 6
	PIX4_FAST 7
	str r10, [r1, #4]
	str r10, [r1, #8]
	str r10, [r1, #12]
	str r10, [r1], #\mstep
	add r2, r2, #\ostep
	cmp r0, r11
	bne 1b
	b zxn_spr_row4w_done
2:	/* all transparent */
	add r1, r1, #\mstep
	add r2, r2, #\ostep
	cmp r0, r11
	bne 1b
	b zxn_spr_row4w_done
	.endm

	ZXN_SECTION(zxn_spr_row4w)
	.global zxn_spr_row4w
	.type zxn_spr_row4w, %function
	.thumb_func
	.align 2
zxn_spr_row4w:
	push {r4-r11, lr}
	sub sp, #8
	mov r6, r2
	ubfx r7, r2, #9, #1
	str r7, [sp, #4]
	ldrd r4, r5, [r3, #K_MK]
	ldr r7, [r3, #K_TR]
	ldr r3, [r3, #K_PAL]
	add r2, r5, r1, lsl #2
	add r1, r4, r1, lsl #1
	uxtb r4, r6
	and r7, r7, #15
	orr r12, r4, r7
	mov r8, #0x01010101
	mul r4, r4, r8
	mov r8, #0x11111111
	mul r5, r7, r8
	movs r9, #0
	mov r10, #0x01000100
	add r11, r0, #8
	tst r6, #0x100
	bne 5f
	movs r7, #16
	str r7, [sp]
zxn_spr_row4w_n:
	ROW4W 16, 32, 0
5:	/* the X mirror: the first word is at pixel 8 */
	adds r1, #16
	adds r2, #32
	mvn r7, #15
	str r7, [sp]
zxn_spr_row4w_m:
	ROW4W -16, -32, 1
3:	/* some transparent, no marks */
	PIX4_NOMARK 0
	PIX4_NOMARK 1
	PIX4_NOMARK 2
	PIX4_NOMARK 3
	PIX4_NOMARK 4
	PIX4_NOMARK 5
	PIX4_NOMARK 6
	PIX4_NOMARK 7
	b 7f
4:	/* marks (r7 holds pixels: lr for the flag) */
	ldr lr, [sp, #4]
	cmp lr, #0
	bne 8f
	PIX4_MARK 0, 0
	PIX4_MARK 1, 0
	PIX4_MARK 2, 0
	PIX4_MARK 3, 0
	PIX4_MARK 4, 0
	PIX4_MARK 5, 0
	PIX4_MARK 6, 0
	PIX4_MARK 7, 0
	b 7f
8:	/* marks, the sprite drawn first stays (zot) */
	PIX4_MARK 0, 1
	PIX4_MARK 1, 1
	PIX4_MARK 2, 1
	PIX4_MARK 3, 1
	PIX4_MARK 4, 1
	PIX4_MARK 5, 1
	PIX4_MARK 6, 1
	PIX4_MARK 7, 1
7:	ldr r7, [sp]
	add r1, r1, r7
	add r2, r2, r7, lsl #1
	cmp r0, r11
	beq zxn_spr_row4w_done
	cmp r7, #0
	blt zxn_spr_row4w_m
	b zxn_spr_row4w_n
zxn_spr_row4w_done:
	ubfx r0, r9, #8, #1
	add sp, #8
	pop {r4-r11, pc}
	.size zxn_spr_row4w, . - zxn_spr_row4w

/* uint32_t zxn_spr_fast(ZxNextSprLine* st, uint32_t bits)
   The loop of zxNextSpritesLine (ZxNextSprites.cpp) over the sprites of a word of the band, for
   the common sprites only: a sprite not on the line is passed over; one on the line that is
   D_FAST, of the kind of the line (4 bits a pixel when st->four) and in the time of the line is
   drawn by zxn_spr_row8 or zxn_spr_row4w as the C does; at any other the bits left are given
   back (that sprite first), for the C. 0: all done.
   Registers: r4 st, r5 the bits, r6 st->drawn, r7 st->y, r8 st->pattern, r9 st->lineClocks,
   r10 st->four, r11 st->pmZot; r0 to r3 and r12, lr scratch. */
	.equ S_DRAWN, 16
	.equ S_PATTERN, 20
	.equ S_Y, 24
	.equ S_USED, 28
	.equ S_CLOCKS, 32
	.equ S_QUAL, 36
	.equ S_LO, 40
	.equ S_HI, 44
	.equ S_COL, 48
	.equ S_ANY, 52
	.equ S_ZOT, 56
	.equ S_FOUR, 60
	.equ D_X, 0
	.equ D_Y, 2
	.equ D_PAT, 4
	.equ D_INDEX, 6
	.equ D_YS, 8
	.equ D_FLAGS, 9
	.equ D_PALOFF, 10

	ZXN_SECTION(zxn_spr_fast)
	.global zxn_spr_fast
	.type zxn_spr_fast, %function
	.thumb_func
	.align 2
zxn_spr_fast:
	push {r4-r11, lr}
	mov r4, r0
	mov r5, r1
	ldr r6, [r4, #S_DRAWN]
	ldrd r8, r7, [r4, #S_PATTERN]
	ldr r9, [r4, #S_CLOCKS]
	ldrd r11, r10, [r4, #S_ZOT]
1:	cmp r5, #0
	beq 9f
	rbit r0, r5
	clz r0, r0
	add r0, r0, r0, lsl #1
	add r12, r6, r0, lsl #2          /* the Drawn */
	ldrh r1, [r12, #D_Y]
	ldrb r2, [r12, #D_YS]
	sub r1, r7, r1
	ubfx r1, r1, #0, #9              /* raw: the line in the sprite */
	movs r3, #16
	lsls r3, r3, r2
	cmp r1, r3
	bhs 2f                           /* not on the line */
	ldrb r3, [r12, #D_FLAGS]
	tst r3, #16
	beq 8f                           /* not D_FAST: the C */
	and r0, r3, #1
	cmp r0, r10
	bne 8f                           /* not the kind of the line: the C */
	ldrb r0, [r12, #D_INDEX]
	adds r0, #1                      /* qualified */
	ldr lr, [r4, #S_USED]
	add lr, lr, #16
	add r0, r0, lr
	cmp r0, r9
	bhi 8f                           /* the time of the line: the C */
	str lr, [r4, #S_USED]
	sub r0, r0, lr
	str r0, [r4, #S_QUAL]
	sub r0, r5, #1
	and r5, r5, r0
	/* the row: (raw >> ys), 15 less it with the Y mirror */
	lsrs r1, r1, r2
	tst r3, #4
	it ne
	rsbne r1, r1, #15
	ldrh r0, [r12, #D_PAT]
	add r0, r8, r0
	cmp r10, #0
	ite ne
	addne r0, r0, r1, lsl #3
	addeq r0, r0, r1, lsl #4
	/* lo and hi */
	ldrh r1, [r12, #D_X]
	ldrd r2, lr, [r4, #S_LO]
	cmp r1, r2
	it lo
	movlo r2, r1
	add r1, r1, #15
	cmp r1, lr
	it hi
	movhi lr, r1
	strd r2, lr, [r4, #S_LO]
	sub r1, r1, #15
	/* pm: the offset, the X mirror in bit 8, zot */
	ldrb r2, [r12, #D_PALOFF]
	and r3, r3, #2
	orr r2, r2, r3, lsl #7
	orr r2, r2, r11
	mov r3, r4
	cmp r10, #0
	bne 3f
	bl zxn_spr_row8
	b 4f
3:	bl zxn_spr_row4w
4:	ldr r1, [r4, #S_COL]
	orr r1, r1, r0
	movs r0, #1
	strd r1, r0, [r4, #S_COL]       /* col and any */
	b 1b
2:	sub r0, r5, #1
	and r5, r5, r0
	b 1b
8:	mov r0, r5
	pop {r4-r11, pc}
9:	movs r0, #0
	pop {r4-r11, pc}
	.size zxn_spr_fast, . - zxn_spr_fast

#endif
