/* SPDX-License-Identifier: LGPL-3.0-or-later
   ZxNextZ80Asm.S: the run loop of the Z80 of ZxNextZ80.c in Thumb-2 assembly, for the Cortex-M33
   of the board (ZX_NEXT_Z80_ASM). MADE BY tools/z80asm_gen.py: change that, not this file.
   Each instruction does what the Z80 library of Manuel Sainz de Baranda y Goñi (Z80 v0.2,
   sources/Z80.c, Copyright (C) 1999-2026 Manuel Sainz de Baranda y Goñi, LGPL-3.0-or-later;
   ZxNextZ80.c is its changed copy) does for it: the same registers, flags, R, MEMPTR, Q, DATA,
   cycles, memory and callbacks. The opcodes not here go to the library's functions.

   void zxn_asm_run(Z80 *self, Insn const *table)
   Runs while the cycles are under the limit, no request is there and the opcode at PC can be
   fetched as a plain read (the window after the page tables of the context, see ZxNextZ80.c).
   Returns with all of the state in self; z80_run goes on from there.

   Registers: r4 self, r5 the context (the page tables), r6 PC, r7 the cycles left (the limit
   less the cycles), r8 the PC whose fetch is not a plain read (0x10000: none), r9 R (only its
   low 8 bits are kept), r10 the table of the handlers (the flag tables after it), r11 Q, r12
   the opcode (DATA[0] at the end). The handlers use r0 to r3 (r2 is the page of PC at their
   start), and r12 when they set it again before the end; lr is &IX or &IY in the DD/FD ones. */

	.syntax unified
	.cpu cortex-m33
	.thumb

	.equ O_CYCLES, 0
	.equ O_LIMIT, 4
	.equ O_CONTEXT, 8
	.equ O_IN, 28
	.equ O_OUT, 32
	.equ O_DATA, 80
	.equ O_IX, 84
	.equ O_IY, 86
	.equ O_PC, 88
	.equ O_SP, 90
	.equ O_XY, 92
	.equ O_MEMPTR, 94
	.equ O_F, 96
	.equ O_A, 97
	.equ O_AF, 96
	.equ O_AF_, 98
	.equ O_C, 100
	.equ O_B, 101
	.equ O_BC, 100
	.equ O_BC_, 102
	.equ O_E, 104
	.equ O_D, 105
	.equ O_DE, 104
	.equ O_DE_, 106
	.equ O_L, 108
	.equ O_H, 109
	.equ O_HL, 108
	.equ O_HL_, 110
	.equ O_R, 112
	.equ O_I, 113
	.equ O_R7, 114
	.equ O_IM, 115
	.equ O_REQUEST, 116
	.equ O_RESUME, 117
	.equ O_IFF1, 118
	.equ O_IFF2, 119
	.equ O_Q, 120
	.equ O_OPTIONS, 121
	.equ O_INT_LINE, 122
	.equ O_HALT_LINE, 123
	.equ O_XYL, 92
	.equ O_XYH, 93
	.equ L_ON, 124
	.equ L_SPEEDMARK, 128
	.equ L_SPEEDTICKS, 132
	.equ L_BZRUN, 136
	.equ L_INTHOLD, 140
	.equ L_TICKS, 144
	.equ L_CYCLE16, 148
	.equ L_Q16, 152
	.equ L_BZPEND, 156
	.equ L_TOTAL, 160
	.equ L_BUSY, 164
	.equ L_CC, 168
	.equ L_SLCLIM, 172
	.equ L_LEFT, 176
	.equ L_STEPBYTES, 180
	.equ L_CLOCK16, 184
	.equ L_SLC, 188
	.equ L_AY, 192
	.equ L_INTON, 196
	.equ L_PACEON, 200
	.equ L_PACEARMED, 204
	.equ O_TA32, 212
	.equ O_PAS, 220
	.equ O_MODERATE, 228

/* The next instruction: its opcode to r12 and its handler (the PC whose fetch is not a plain
   read ends the loop); r2 is the page of PC for the handler */
	.macro DISPATCH
	cmp r6, r8
	beq done
	lsrs r2, r6, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r12, [r2, r6]
	adds r9, #1
	ldr pc, [r10, r12, lsl #2]
	.endm

/* n cycles for this instruction, then the next one if the budget is not used up */
	.macro NEXT n
	subs r7, #\n
	ble mark
	DISPATCH
	.endm

/* The same for the handlers in flash (those that run less often): RAM is too far for a
   branch, so done and mark by their addresses before the table (r10 - 4, r10 - 8) */
	.macro DISPATCH_C
	cmp r6, r8
	bne 2f
	ldr pc, [r10, #-4]
2:	lsrs r2, r6, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r12, [r2, r6]
	adds r9, #1
	ldr pc, [r10, r12, lsl #2]
	.endm

	.macro NEXT_C n
	subs r7, #\n
	bgt 1f
	ldr pc, [r10, #-8]
1:	DISPATCH_C
	.endm

/* After a callback: the budget from the limit and the cycles (a callback may end the run or add
   cycles), PC, the opcode (a call does not keep r12), the fetch window; r0 stays */
	.macro RELOAD
	ldrb r12, [r4, #O_DATA]
	ldr r1, [r4, #O_LIMIT]
	ldr r2, [r4, #O_CYCLES]
	subs r7, r1, r2
	ldrh r6, [r4, #O_PC]
	ldr r1, [r5, #68]
	mov r8, #0x10000
	cmp r1, r8
	it lo
	ldrlo r8, [r5, #64]
	.endm

#if PICO_ON_DEVICE || defined(NEXHOST_RAM_SECTIONS)
	.section .time_critical.zxn_asm_run, "ax", %progbits
#else
	.section .text.zxn_asm_run, "ax", %progbits
#endif
	.global zxn_asm_run
	.type zxn_asm_run, %function
	.thumb_func
zxn_asm_run:
	push {r4-r11, lr}
	sub sp, #12
	str r1, [sp]
	mov r4, r0
	ldr r5, [r4, #O_CONTEXT]
	/* The fetch window: always plain (mask 0x1FFFF): no PC is 0x10000; plain but at the head
	   (mask 0xFFFF): r8 the head; else nothing here */
	ldrd r0, r1, [r5, #64]
	mov r8, #0x10000
	cmp r1, r8
	bhs 1f
	mov r8, r0
	movw r0, #0xFFFF
	cmp r1, r0
	bne 2f
1:	ldrb r0, [r4, #O_REQUEST]
	cbnz r0, 2f
	ldrh r6, [r4, #O_PC]
	ldr r7, [r4, #O_LIMIT]
	ldr r0, [r4, #O_CYCLES]
	subs r7, r0
	ble 2f
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	ldrb r9, [r4, #O_R]
	ldrb r11, [r4, #O_Q]
	ldrb r12, [r4, #O_DATA]
	movw r10, #:lower16:handlers
	movt r10, #:upper16:handlers
	DISPATCH
2:	add sp, #12
	pop {r4-r11, pc}

/* The opcodes not here: the library's function (with the state in self), then the state back */
other:
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #O_DATA]
	strh r6, [r4, #O_PC]
	ldr r0, [r4, #O_LIMIT]
	subs r0, r7
	str r0, [r4, #O_CYCLES]
	strb r9, [r4, #O_R]
	strb r11, [r4, #O_Q]
	ldr r1, [sp]
	ldr r1, [r1, r12, lsl #2]
	mov r0, r4
	blx r1
	ldr r1, [r4, #O_CYCLES]
	add r1, r0
	str r1, [r4, #O_CYCLES]
	ldr r7, [r4, #O_LIMIT]
	subs r7, r1
	ldrh r6, [r4, #O_PC]
	ldrb r9, [r4, #O_R]
	ldrb r11, [r4, #O_Q]
	ldrb r12, [r4, #O_DATA]
	ldr r0, [r5, #68]
	mov r8, #0x10000
	cmp r0, r8
	it lo
	ldrlo r8, [r5, #64]
	movw r1, #0xFFFF
	cmp r0, r1
	blo 3f
	ldrb r0, [r4, #O_REQUEST]
	cbnz r0, 3f
	cmp r7, #0
	ble mark
	DISPATCH
3:	add sp, #12
	pop {r4-r11, pc}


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
	movw r3, #:lower16:xy_handlers
	movt r3, #:upper16:xy_handlers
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
	movw r3, #:lower16:xy_handlers
	movt r3, #:upper16:xy_handlers
	ldr r3, [r3, r0, lsl #2]
	b xy_go
9:	pop {r5, r8, r10, r12}

done:
	strb r12, [r4, #O_DATA]
	strh r6, [r4, #O_PC]
	ldr r0, [r4, #O_LIMIT]
	subs r0, r7
	str r0, [r4, #O_CYCLES]
	strb r9, [r4, #O_R]
	strb r11, [r4, #O_Q]
	add sp, #12
	pop {r4-r11, pc}

/* CB, ED: the opcode after the prefix (an M1 fetch: through the library when its address is
   the one of the callback); its handler, or the library for the whole instruction */
pre_cb:
	adds r1, r6, #1
	uxth r1, r1
	cmp r1, r8
	beq other
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	movw r3, #:lower16:cb_handlers
	movt r3, #:upper16:cb_handlers
	ldr pc, [r3, r0, lsl #2]

pre_ed:
	adds r1, r6, #1
	uxth r1, r1
	cmp r1, r8
	beq other
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	movw r3, #:lower16:ed_handlers
	movt r3, #:upper16:ed_handlers
	ldr pc, [r3, r0, lsl #2]

/* DD, FD: as XY_PREFIX: 4 cycles (the library does it all when they are the last of the
   budget, or the opcode after it is not here), R, XY = the register, DATA; then the handler
   with lr = the register */
pre_dd:
	add lr, r4, #O_IX
	b 1f
pre_fd:
	add lr, r4, #O_IY
1:	cmp r7, #4
	ble other
	adds r1, r6, #1
	uxth r1, r1
	cmp r1, r8
	beq other
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	movw r3, #:lower16:xy_handlers
	movt r3, #:upper16:xy_handlers
	ldr r3, [r3, r0, lsl #2]
	cmp r3, #0
	beq other
	subs r7, #4
xy_go:
	adds r9, #1
	strb r12, [r4, #O_DATA]
	strb r0, [r4, #O_DATA + 1]
	ldrh r1, [lr]
	strh r1, [r4, #O_XY]
	bx r3
/* DD or FD before an opcode without XY (xy_illegal): the opcode as if alone, DATA[0] = it */
xy_main:
	adds r6, #1
	uxth r6, r6
	mov r12, r0
	lsrs r2, r6, #13
	ldr r2, [r5, r2, lsl #2]
	ldr pc, [r10, r12, lsl #2]
/* DD CB d op: MEMPTR = XY + d, DATA[3] = op, PC += 4 (the offset and op are plain reads) */
xy_cb:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r2, [r4, #O_XY]
	add r2, r2, r0
	uxth r2, r2
	strh r2, [r4, #O_MEMPTR]
	adds r1, r6, #3
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #O_DATA + 3]
	adds r6, #4
	uxth r6, r6
	mov r1, r2
	movw r3, #:lower16:xycb_handlers
	movt r3, #:upper16:xycb_handlers
	ldr pc, [r3, r0, lsl #2]

#ifndef ZX_NEXT_Z80_ASM_RAM
#define ZX_NEXT_Z80_ASM_RAM 17
#endif
op_main_00:
	movs r11, #0
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_01:
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw1
	add r1, r2, r6
	ldrh r0, [r1, #1]
	b .Lfe2
.Lfw1:
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe2:
	strh r0, [r4, #100]
	movs r11, #0
	adds r6, #3
	uxth r6, r6
	NEXT 10

op_main_11:
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw3
	add r1, r2, r6
	ldrh r0, [r1, #1]
	b .Lfe4
.Lfw3:
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe4:
	strh r0, [r4, #104]
	movs r11, #0
	adds r6, #3
	uxth r6, r6
	NEXT 10

op_main_21:
	subw r1, r6, #0x04c2
	cbz r1, 8f
7:
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw5
	add r1, r2, r6
	ldrh r0, [r1, #1]
	b .Lfe6
.Lfw5:
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe6:
	strh r0, [r4, #108]
	movs r11, #0
	adds r6, #3
	uxth r6, r6
	NEXT 10
8:
	ldr r1, [r5, #64]
	lsls r1, r1, #14
	bpl 7b
	subs r9, #1
	b done

#if ZX_NEXT_Z80_ASM_RAM >= 17
op_main_31:
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw7
	add r1, r2, r6
	ldrh r0, [r1, #1]
	b .Lfe8
.Lfw7:
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe8:
	strh r0, [r4, #90]
	movs r11, #0
	adds r6, #3
	uxth r6, r6
	NEXT 10

#endif
op_main_02:
	movs r11, #0
	adds r6, #1
	uxth r6, r6
	ldrh r1, [r4, #100]
	ldrb r0, [r4, #97]
	adds r2, r1, #1
	strb r2, [r4, #94]
	strb r0, [r4, #95]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw9
	strb r0, [r3, r1]
.Lw9:
	NEXT 7

op_main_12:
	movs r11, #0
	adds r6, #1
	uxth r6, r6
	ldrh r1, [r4, #104]
	ldrb r0, [r4, #97]
	adds r2, r1, #1
	strb r2, [r4, #94]
	strb r0, [r4, #95]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw10
	strb r0, [r3, r1]
.Lw10:
	NEXT 7

op_main_0a:
	movs r11, #0
	ldrh r1, [r4, #100]
	adds r2, r1, #1
	strh r2, [r4, #94]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #97]
	adds r6, #1
	uxth r6, r6
	NEXT 7

op_main_1a:
	movs r11, #0
	ldrh r1, [r4, #104]
	adds r2, r1, #1
	strh r2, [r4, #94]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #97]
	adds r6, #1
	uxth r6, r6
	NEXT 7

op_main_03:
	movs r11, #0
	ldrh r0, [r4, #100]
	adds r0, #1
	strh r0, [r4, #100]
	adds r6, #1
	uxth r6, r6
	NEXT 6

op_main_0b:
	movs r11, #0
	ldrh r0, [r4, #100]
	subs r0, #1
	strh r0, [r4, #100]
	adds r6, #1
	uxth r6, r6
	NEXT 6

op_main_13:
	movs r11, #0
	ldrh r0, [r4, #104]
	adds r0, #1
	strh r0, [r4, #104]
	adds r6, #1
	uxth r6, r6
	NEXT 6

op_main_1b:
	movs r11, #0
	ldrh r0, [r4, #104]
	subs r0, #1
	strh r0, [r4, #104]
	adds r6, #1
	uxth r6, r6
	NEXT 6

op_main_23:
	movs r11, #0
	ldrh r0, [r4, #108]
	adds r0, #1
	strh r0, [r4, #108]
	adds r6, #1
	uxth r6, r6
	NEXT 6

op_main_2b:
	movs r11, #0
	ldrh r0, [r4, #108]
	subs r0, #1
	strh r0, [r4, #108]
	adds r6, #1
	uxth r6, r6
	NEXT 6

op_main_04:
	ldrb r0, [r4, #101]
	adds r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1280]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #101]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_05:
	ldrb r0, [r4, #101]
	subs r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1536]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #101]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_0c:
	ldrb r0, [r4, #100]
	adds r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1280]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #100]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_0d:
	ldrb r0, [r4, #100]
	subs r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1536]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #100]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_14:
	subw r1, r6, #0x0556
	cbz r1, 8f
7:
	ldrb r0, [r4, #105]
	adds r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1280]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #105]
	adds r6, #1
	uxth r6, r6
	NEXT 4
8:
	ldr r1, [r5, #64]
	lsls r1, r1, #14
	bpl 7b
	subs r9, #1
	b done

op_main_15:
	ldrb r0, [r4, #105]
	subs r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1536]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #105]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_1c:
	ldrb r0, [r4, #104]
	adds r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1280]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #104]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_1d:
	ldrb r0, [r4, #104]
	subs r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1536]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #104]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_24:
	ldrb r0, [r4, #109]
	adds r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1280]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #109]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_25:
	ldrb r0, [r4, #109]
	subs r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1536]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #109]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_2c:
	ldrb r0, [r4, #108]
	adds r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1280]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #108]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_2d:
	ldrb r0, [r4, #108]
	subs r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1536]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #108]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_3c:
	ldrb r0, [r4, #97]
	adds r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1280]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #97]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_3d:
	ldrb r0, [r4, #97]
	subs r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1536]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #97]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#if ZX_NEXT_Z80_ASM_RAM >= 15
op_main_34:
	adds r6, #1
	uxth r6, r6
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1280]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw11
	strb r0, [r3, r1]
.Lw11:
	NEXT 11

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 21
op_main_35:
	adds r6, #1
	uxth r6, r6
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	subs r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1536]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw12
	strb r0, [r3, r1]
.Lw12:
	NEXT 11

#endif
op_main_06:
	movs r11, #0
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #101]
	adds r6, #2
	uxth r6, r6
	NEXT 7

#if ZX_NEXT_Z80_ASM_RAM >= 15
op_main_0e:
	movs r11, #0
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #100]
	adds r6, #2
	uxth r6, r6
	NEXT 7

#endif
op_main_16:
	movs r11, #0
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #105]
	adds r6, #2
	uxth r6, r6
	NEXT 7

#if ZX_NEXT_Z80_ASM_RAM >= 17
op_main_1e:
	movs r11, #0
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #104]
	adds r6, #2
	uxth r6, r6
	NEXT 7

#endif
op_main_26:
	movs r11, #0
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #109]
	adds r6, #2
	uxth r6, r6
	NEXT 7

#if ZX_NEXT_Z80_ASM_RAM >= 19
op_main_2e:
	movs r11, #0
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #108]
	adds r6, #2
	uxth r6, r6
	NEXT 7

#endif
op_main_3e:
	movs r11, #0
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #97]
	adds r6, #2
	uxth r6, r6
	NEXT 7

op_main_36:
	movs r11, #0
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw13
	strb r0, [r3, r1]
.Lw13:
	adds r6, #2
	uxth r6, r6
	NEXT 10

op_main_07:
	ldrb r0, [r4, #97]
	ldrb r3, [r4, #96]
	lsls r1, r0, #1
	orr r1, r1, r0, lsr #7
	uxtb r1, r1
	and r2, r1, #41
	and r3, r3, #196
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #97]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_0f:
	ldrb r0, [r4, #97]
	ldrb r3, [r4, #96]
	lsrs r1, r0, #1
	orr r1, r1, r0, lsl #7
	uxtb r1, r1
	and r2, r1, #40
	orr r2, r2, r1, lsr #7
	and r3, r3, #196
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #97]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#if ZX_NEXT_Z80_ASM_RAM >= 15
op_main_17:
	ldrb r0, [r4, #97]
	ldrb r3, [r4, #96]
	and r2, r3, #1
	orr r1, r2, r0, lsl #1
	uxtb r1, r1
	and r2, r1, #40
	orr r2, r2, r0, lsr #7
	and r3, r3, #196
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #97]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
op_main_1f:
	ldrb r0, [r4, #97]
	ldrb r3, [r4, #96]
	lsrs r1, r0, #1
	orr r1, r1, r3, lsl #7
	uxtb r1, r1
	and r2, r1, #40
	and r0, r0, #1
	orr r2, r2, r0
	and r3, r3, #196
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #97]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_08:
	movs r11, #0
	ldr r0, [r4, #96]
	ror r0, r0, #16
	str r0, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_09:
	ldrh r1, [r4, #100]
	ldrh r0, [r4, #108]
	adds r2, r0, #1
	strh r2, [r4, #94]
	add r2, r0, r1
	eor r3, r0, r1
	eor r3, r3, r2
	lsrs r3, r3, #8
	and r3, r3, #16
	orr r3, r3, r2, lsr #16
	lsrs r0, r2, #8
	and r0, r0, #40
	orr r3, r3, r0
	strh r2, [r4, #108]
	ldrb r0, [r4, #96]
	and r0, r0, #196
	orr r11, r3, r0
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 11

op_main_19:
	ldrh r1, [r4, #104]
	ldrh r0, [r4, #108]
	adds r2, r0, #1
	strh r2, [r4, #94]
	add r2, r0, r1
	eor r3, r0, r1
	eor r3, r3, r2
	lsrs r3, r3, #8
	and r3, r3, #16
	orr r3, r3, r2, lsr #16
	lsrs r0, r2, #8
	and r0, r0, #40
	orr r3, r3, r0
	strh r2, [r4, #108]
	ldrb r0, [r4, #96]
	and r0, r0, #196
	orr r11, r3, r0
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 11

op_main_29:
	ldrh r1, [r4, #108]
	ldrh r0, [r4, #108]
	adds r2, r0, #1
	strh r2, [r4, #94]
	add r2, r0, r1
	eor r3, r0, r1
	eor r3, r3, r2
	lsrs r3, r3, #8
	and r3, r3, #16
	orr r3, r3, r2, lsr #16
	lsrs r0, r2, #8
	and r0, r0, #40
	orr r3, r3, r0
	strh r2, [r4, #108]
	ldrb r0, [r4, #96]
	and r0, r0, #196
	orr r11, r3, r0
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 11

op_main_10:
	movs r11, #0
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	ldrb r1, [r4, #101]
	subs r1, #1
	uxtb r1, r1
	strb r1, [r4, #101]
	cmp r1, #0
	beq .Ljr14
	sxtb r0, r0
	adds r6, #2
	add r6, r6, r0
	uxth r6, r6
	strh r6, [r4, #94]
	NEXT 13
.Ljr14:
	adds r6, #2
	uxth r6, r6
	NEXT 8

op_main_18:
	movs r11, #0
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	adds r6, #2
	add r6, r6, r0
	uxth r6, r6
	strh r6, [r4, #94]
	NEXT 12
.Ljr15:
	adds r6, #2
	uxth r6, r6
	NEXT 12

op_main_20:
	movs r11, #0
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	ldrb r1, [r4, #96]
	tst r1, #64
	bne .Ljr16
	sxtb r0, r0
	adds r6, #2
	add r6, r6, r0
	uxth r6, r6
	strh r6, [r4, #94]
	NEXT 12
.Ljr16:
	adds r6, #2
	uxth r6, r6
	NEXT 7

op_main_28:
	movs r11, #0
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	ldrb r1, [r4, #96]
	tst r1, #64
	beq .Ljr17
	sxtb r0, r0
	adds r6, #2
	add r6, r6, r0
	uxth r6, r6
	strh r6, [r4, #94]
	NEXT 12
.Ljr17:
	adds r6, #2
	uxth r6, r6
	NEXT 7

op_main_30:
	movs r11, #0
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	ldrb r1, [r4, #96]
	tst r1, #1
	bne .Ljr18
	sxtb r0, r0
	adds r6, #2
	add r6, r6, r0
	uxth r6, r6
	strh r6, [r4, #94]
	NEXT 12
.Ljr18:
	adds r6, #2
	uxth r6, r6
	NEXT 7

op_main_38:
	movs r11, #0
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	ldrb r1, [r4, #96]
	tst r1, #1
	beq .Ljr19
	sxtb r0, r0
	adds r6, #2
	add r6, r6, r0
	uxth r6, r6
	strh r6, [r4, #94]
	NEXT 12
.Ljr19:
	adds r6, #2
	uxth r6, r6
	NEXT 7

op_main_22:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw20
	add r1, r2, r6
	ldrh r0, [r1, #1]
	b .Lfe21
.Lfw20:
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe21:
	adds r1, r0, #1
	strh r1, [r4, #94]
	mov r12, r0
	ldrh r0, [r4, #108]
	mov r2, r12
	lsrs r3, r2, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw22
	strb r0, [r3, r2]
.Lw22:
	adds r1, r2, #1
	uxth r1, r1
	lsrs r0, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw23
	strb r0, [r3, r1]
.Lw23:
	movs r12, #0x22
	adds r6, #3
	uxth r6, r6
	NEXT 16

op_main_2a:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw24
	add r1, r2, r6
	ldrh r0, [r1, #1]
	b .Lfe25
.Lfw24:
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe25:
	adds r1, r0, #1
	strh r1, [r4, #94]
	mov r2, r0
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r2]
	adds r1, r2, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
	strh r0, [r4, #108]
	adds r6, #3
	uxth r6, r6
	NEXT 16

op_main_2f:
	ldrb r0, [r4, #97]
	mvns r0, r0
	uxtb r0, r0
	strb r0, [r4, #97]
	ldrb r1, [r4, #96]
	and r1, r1, #197
	and r2, r0, #40
	orr r1, r1, r2
	orr r11, r1, #18
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_32:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw26
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe27
.Lfw26:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe27:
	ldrb r0, [r4, #97]
	adds r2, r1, #1
	strb r2, [r4, #94]
	strb r0, [r4, #95]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw28
	strb r0, [r3, r1]
.Lw28:
	adds r6, #3
	uxth r6, r6
	NEXT 13

op_main_3a:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw29
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe30
.Lfw29:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe30:
	adds r2, r1, #1
	strh r2, [r4, #94]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #97]
	adds r6, #3
	uxth r6, r6
	NEXT 13

#if ZX_NEXT_Z80_ASM_RAM >= 21
op_main_37:
	ldrb r0, [r4, #96]
	ldrb r1, [r4, #121]
	eor r2, r0, r11
	and r2, r2, r1
	ldrb r1, [r4, #97]
	orr r2, r2, r1
	and r2, r2, #40
	and r1, r0, #196
	orr r2, r2, r1
	orr r2, r2, #1
	mov r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 21
op_main_41:
	movs r11, #0
	ldrb r0, [r4, #100]
	strb r0, [r4, #101]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 15
op_main_42:
	movs r11, #0
	ldrb r0, [r4, #105]
	strb r0, [r4, #101]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 21
op_main_43:
	movs r11, #0
	ldrb r0, [r4, #104]
	strb r0, [r4, #101]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 17
op_main_44:
	movs r11, #0
	ldrb r0, [r4, #109]
	strb r0, [r4, #101]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 21
op_main_45:
	movs r11, #0
	ldrb r0, [r4, #108]
	strb r0, [r4, #101]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
op_main_47:
	movs r11, #0
	ldrb r0, [r4, #97]
	strb r0, [r4, #101]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#if ZX_NEXT_Z80_ASM_RAM >= 15
op_main_46:
	movs r11, #0
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #101]
	adds r6, #1
	uxth r6, r6
	NEXT 7

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 19
op_main_70:
	movs r11, #0
	adds r6, #1
	uxth r6, r6
	ldrh r1, [r4, #108]
	ldrb r0, [r4, #101]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw31
	strb r0, [r3, r1]
.Lw31:
	NEXT 7

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 19
op_main_4d:
	movs r11, #0
	ldrb r0, [r4, #108]
	strb r0, [r4, #100]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
op_main_4f:
	movs r11, #0
	ldrb r0, [r4, #97]
	strb r0, [r4, #100]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#if ZX_NEXT_Z80_ASM_RAM >= 17
op_main_4e:
	movs r11, #0
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #100]
	adds r6, #1
	uxth r6, r6
	NEXT 7

#endif
op_main_71:
	movs r11, #0
	adds r6, #1
	uxth r6, r6
	ldrh r1, [r4, #108]
	ldrb r0, [r4, #100]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw32
	strb r0, [r3, r1]
.Lw32:
	NEXT 7

#if ZX_NEXT_Z80_ASM_RAM >= 15
op_main_50:
	movs r11, #0
	ldrb r0, [r4, #101]
	strb r0, [r4, #105]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 19
op_main_51:
	movs r11, #0
	ldrb r0, [r4, #100]
	strb r0, [r4, #105]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
op_main_57:
	movs r11, #0
	ldrb r0, [r4, #97]
	strb r0, [r4, #105]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_56:
	movs r11, #0
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #105]
	adds r6, #1
	uxth r6, r6
	NEXT 7

#if ZX_NEXT_Z80_ASM_RAM >= 15
op_main_72:
	movs r11, #0
	adds r6, #1
	uxth r6, r6
	ldrh r1, [r4, #108]
	ldrb r0, [r4, #105]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw33
	strb r0, [r3, r1]
.Lw33:
	NEXT 7

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 17
op_main_5d:
	movs r11, #0
	ldrb r0, [r4, #108]
	strb r0, [r4, #104]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
op_main_5f:
	movs r11, #0
	ldrb r0, [r4, #97]
	strb r0, [r4, #104]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_5e:
	movs r11, #0
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #104]
	adds r6, #1
	uxth r6, r6
	NEXT 7

op_main_73:
	movs r11, #0
	adds r6, #1
	uxth r6, r6
	ldrh r1, [r4, #108]
	ldrb r0, [r4, #104]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw34
	strb r0, [r3, r1]
.Lw34:
	NEXT 7

op_main_67:
	movs r11, #0
	ldrb r0, [r4, #97]
	strb r0, [r4, #109]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#if ZX_NEXT_Z80_ASM_RAM >= 19
op_main_66:
	movs r11, #0
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #109]
	adds r6, #1
	uxth r6, r6
	NEXT 7

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 15
op_main_69:
	movs r11, #0
	ldrb r0, [r4, #100]
	strb r0, [r4, #108]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
op_main_6a:
	movs r11, #0
	ldrb r0, [r4, #105]
	strb r0, [r4, #108]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_6b:
	movs r11, #0
	ldrb r0, [r4, #104]
	strb r0, [r4, #108]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_6f:
	movs r11, #0
	ldrb r0, [r4, #97]
	strb r0, [r4, #108]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_78:
	movs r11, #0
	ldrb r0, [r4, #101]
	strb r0, [r4, #97]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_79:
	movs r11, #0
	ldrb r0, [r4, #100]
	strb r0, [r4, #97]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_7a:
	movs r11, #0
	ldrb r0, [r4, #105]
	strb r0, [r4, #97]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_7b:
	movs r11, #0
	ldrb r0, [r4, #104]
	strb r0, [r4, #97]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_7c:
	movs r11, #0
	ldrb r0, [r4, #109]
	strb r0, [r4, #97]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_7d:
	movs r11, #0
	ldrb r0, [r4, #108]
	strb r0, [r4, #97]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_7e:
	movs r11, #0
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #97]
	adds r6, #1
	uxth r6, r6
	NEXT 7

op_main_77:
	movs r11, #0
	adds r6, #1
	uxth r6, r6
	ldrh r1, [r4, #108]
	ldrb r0, [r4, #97]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw37
	strb r0, [r3, r1]
.Lw37:
	NEXT 7

#if ZX_NEXT_Z80_ASM_RAM >= 19
op_main_80:
	ldrb r3, [r4, #101]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 19
op_main_81:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 21
op_main_82:
	ldrb r3, [r4, #105]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 17
op_main_83:
	ldrb r3, [r4, #104]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 19
op_main_85:
	ldrb r3, [r4, #108]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
op_main_87:
	ldrb r3, [r4, #97]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_c6:
	adds r1, r6, #1
	uxth r1, r1
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT 7

#if ZX_NEXT_Z80_ASM_RAM >= 17
op_main_91:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 19
op_main_95:
	ldrb r3, [r4, #108]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 21
op_main_96:
	ldrh r1, [r4, #108]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 7

#endif
op_main_d6:
	adds r1, r6, #1
	uxth r1, r1
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT 7

#if ZX_NEXT_Z80_ASM_RAM >= 15
op_main_a1:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 15
op_main_a2:
	ldrb r3, [r4, #105]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 15
op_main_a3:
	ldrb r3, [r4, #104]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
op_main_a7:
	ldrb r3, [r4, #97]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#if ZX_NEXT_Z80_ASM_RAM >= 15
op_main_a6:
	ldrh r1, [r4, #108]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 7

#endif
op_main_e6:
	adds r1, r6, #1
	uxth r1, r1
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT 7

op_main_a8:
	ldrb r3, [r4, #101]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#if ZX_NEXT_Z80_ASM_RAM >= 17
op_main_a9:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 19
op_main_aa:
	ldrb r3, [r4, #105]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#endif
op_main_ac:
	ldrb r3, [r4, #109]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_af:
	ldrb r3, [r4, #97]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_ae:
	ldrh r1, [r4, #108]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 7

#if ZX_NEXT_Z80_ASM_RAM >= 19
op_main_ee:
	adds r1, r6, #1
	uxth r1, r1
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT 7

#endif
op_main_b0:
	ldrb r3, [r4, #101]
	ldrb r0, [r4, #97]
	orrs r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_b1:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	orrs r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_b2:
	ldrb r3, [r4, #105]
	ldrb r0, [r4, #97]
	orrs r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_b3:
	ldrb r3, [r4, #104]
	ldrb r0, [r4, #97]
	orrs r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_b4:
	ldrb r3, [r4, #109]
	ldrb r0, [r4, #97]
	orrs r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_b5:
	ldrb r3, [r4, #108]
	ldrb r0, [r4, #97]
	orrs r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_b7:
	ldrb r3, [r4, #97]
	ldrb r0, [r4, #97]
	orrs r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_b6:
	ldrh r1, [r4, #108]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	orrs r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 7

op_main_f6:
	adds r1, r6, #1
	uxth r1, r1
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	orrs r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT 7

op_main_b9:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	and r2, r1, #128
	orr r11, r11, r2
	cmp r1, #0
	it eq
	orreq r11, r11, #64
	and r2, r3, #40
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_be:
	ldrh r1, [r4, #108]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	and r2, r1, #128
	orr r11, r11, r2
	cmp r1, #0
	it eq
	orreq r11, r11, #64
	and r2, r3, #40
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT 7

op_main_fe:
	adds r1, r6, #1
	uxth r1, r1
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	and r2, r1, #128
	orr r11, r11, r2
	cmp r1, #0
	it eq
	orreq r11, r11, #64
	and r2, r3, #40
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT 7

op_main_c9:
	movs r11, #0
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	adds r1, #2
	strh r1, [r4, #90]
	mov r6, r0
	strh r0, [r4, #94]
	NEXT 10

#if ZX_NEXT_Z80_ASM_RAM >= 15
op_main_c0:
	movs r11, #0
	ldrb r0, [r4, #96]
	tst r0, #64
	bne .Lrc38
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	adds r1, #2
	strh r1, [r4, #90]
	mov r6, r0
	strh r0, [r4, #94]
	NEXT 11
.Lrc38:
	adds r6, #1
	uxth r6, r6
	NEXT 5

#endif
op_main_c8:
	movs r11, #0
	ldrb r0, [r4, #96]
	tst r0, #64
	beq .Lrc39
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	adds r1, #2
	strh r1, [r4, #90]
	mov r6, r0
	strh r0, [r4, #94]
	NEXT 11
.Lrc39:
	adds r6, #1
	uxth r6, r6
	NEXT 5

#if ZX_NEXT_Z80_ASM_RAM >= 19
op_main_d0:
	movs r11, #0
	ldrb r0, [r4, #96]
	tst r0, #1
	bne .Lrc40
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	adds r1, #2
	strh r1, [r4, #90]
	mov r6, r0
	strh r0, [r4, #94]
	NEXT 11
.Lrc40:
	adds r6, #1
	uxth r6, r6
	NEXT 5

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 19
op_main_d8:
	movs r11, #0
	ldrb r0, [r4, #96]
	tst r0, #1
	beq .Lrc41
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	adds r1, #2
	strh r1, [r4, #90]
	mov r6, r0
	strh r0, [r4, #94]
	NEXT 11
.Lrc41:
	adds r6, #1
	uxth r6, r6
	NEXT 5

#endif
op_main_c1:
	movs r11, #0
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	strh r0, [r4, #100]
	adds r1, #2
	strh r1, [r4, #90]
	adds r6, #1
	uxth r6, r6
	NEXT 10

op_main_c5:
	movs r11, #0
	adds r6, #1
	uxth r6, r6
	ldrh r0, [r4, #100]
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw46
	strb r2, [r3, r1]
.Lw46:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw47
	strb r0, [r3, r1]
.Lw47:
	NEXT 11

op_main_d1:
	movs r11, #0
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	strh r0, [r4, #104]
	adds r1, #2
	strh r1, [r4, #90]
	adds r6, #1
	uxth r6, r6
	NEXT 10

op_main_d5:
	movs r11, #0
	adds r6, #1
	uxth r6, r6
	ldrh r0, [r4, #104]
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw48
	strb r2, [r3, r1]
.Lw48:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw49
	strb r0, [r3, r1]
.Lw49:
	NEXT 11

op_main_e1:
	movs r11, #0
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	strh r0, [r4, #108]
	adds r1, #2
	strh r1, [r4, #90]
	adds r6, #1
	uxth r6, r6
	NEXT 10

op_main_e5:
	movs r11, #0
	adds r6, #1
	uxth r6, r6
	ldrh r0, [r4, #108]
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw50
	strb r2, [r3, r1]
.Lw50:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw51
	strb r0, [r3, r1]
.Lw51:
	NEXT 11

op_main_f1:
	movs r11, #0
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	strh r0, [r4, #96]
	adds r1, #2
	strh r1, [r4, #90]
	adds r6, #1
	uxth r6, r6
	NEXT 10

op_main_f5:
	movs r11, #0
	adds r6, #1
	uxth r6, r6
	ldrh r0, [r4, #96]
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw52
	strb r2, [r3, r1]
.Lw52:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw53
	strb r0, [r3, r1]
.Lw53:
	NEXT 11

op_main_c3:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw54
	add r1, r2, r6
	ldrh r0, [r1, #1]
	b .Lfe55
.Lfw54:
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe55:
	strh r0, [r4, #94]
	mov r6, r0
	NEXT 10

op_main_c2:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw57
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe58
.Lfw57:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe58:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #64
	bne .Ljc56
	mov r6, r1
	NEXT 10
.Ljc56:
	adds r6, #3
	uxth r6, r6
	NEXT 10

op_main_ca:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw60
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe61
.Lfw60:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe61:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #64
	beq .Ljc59
	mov r6, r1
	NEXT 10
.Ljc59:
	adds r6, #3
	uxth r6, r6
	NEXT 10

#if ZX_NEXT_Z80_ASM_RAM >= 17
op_main_d2:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw63
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe64
.Lfw63:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe64:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #1
	bne .Ljc62
	mov r6, r1
	NEXT 10
.Ljc62:
	adds r6, #3
	uxth r6, r6
	NEXT 10

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 15
op_main_da:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw66
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe67
.Lfw66:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe67:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #1
	beq .Ljc65
	mov r6, r1
	NEXT 10
.Ljc65:
	adds r6, #3
	uxth r6, r6
	NEXT 10

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 21
op_main_f2:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw75
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe76
.Lfw75:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe76:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #128
	bne .Ljc74
	mov r6, r1
	NEXT 10
.Ljc74:
	adds r6, #3
	uxth r6, r6
	NEXT 10

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 21
op_main_fa:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw78
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe79
.Lfw78:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe79:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #128
	beq .Ljc77
	mov r6, r1
	NEXT 10
.Ljc77:
	adds r6, #3
	uxth r6, r6
	NEXT 10

#endif
op_main_cd:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw80
	add r1, r2, r6
	ldrh r0, [r1, #1]
	b .Lfe81
.Lfw80:
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe81:
	strh r0, [r4, #94]
	mov r12, r0
	adds r0, r6, #3
	uxth r0, r0
	mov r6, r12
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw82
	strb r2, [r3, r1]
.Lw82:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw83
	strb r0, [r3, r1]
.Lw83:
	movs r12, #0xCD
	NEXT 17

op_main_d9:
	movs r11, #0
	ldr r0, [r4, #100]
	ror r0, r0, #16
	str r0, [r4, #100]
	ldr r0, [r4, #104]
	ror r0, r0, #16
	str r0, [r4, #104]
	ldr r0, [r4, #108]
	ror r0, r0, #16
	str r0, [r4, #108]
	adds r6, #1
	uxth r6, r6
	NEXT 4

op_main_eb:
	movs r11, #0
	ldrh r0, [r4, #104]
	ldrh r1, [r4, #108]
	strh r1, [r4, #104]
	strh r0, [r4, #108]
	adds r6, #1
	uxth r6, r6
	NEXT 4

#if ZX_NEXT_Z80_ASM_RAM >= 17
op_main_e9:
	movs r11, #0
	ldrh r6, [r4, #108]
	NEXT 4

#endif
op_main_f9:
	movs r11, #0
	ldrh r0, [r4, #108]
	strh r0, [r4, #90]
	adds r6, #1
	uxth r6, r6
	NEXT 6

op_main_d3:
	movs r11, #0
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r6, #2
	uxth r6, r6
	adds r1, r0, #1
	strb r1, [r4, #94]
	ldrb r2, [r4, #97]
	strb r2, [r4, #95]
	orr r1, r0, r2, lsl #8
	push {r1, r2}
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #80]
	strh r6, [r4, #88]
	ldr r0, [r4, #4]
	subs r0, r0, r7
	str r0, [r4, #0]
	strb r9, [r4, #112]
	strb r11, [r4, #120]
	pop {r1, r2}
	mov r0, r5
	ldr r3, [r4, #32]
	blx r3
	RELOAD
	ldrb r1, [r4, #116]
	cbnz r1, .Lie143
	ldr r1, [r5, #68]
	cbnz r1, .Lio142
.Lie143:
	subs r7, #11
	b done
.Lio142:
	NEXT 11

op_main_db:
	tst.w r6, #0xfa00
	beq 8f
7:
	movs r11, #0
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r6, #2
	uxth r6, r6
	ldrb r2, [r4, #97]
	orr r1, r0, r2, lsl #8
	adds r0, r1, #1
	strh r0, [r4, #94]
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #80]
	strh r6, [r4, #88]
	ldr r0, [r4, #4]
	subs r0, r0, r7
	str r0, [r4, #0]
	strb r9, [r4, #112]
	strb r11, [r4, #120]
	mov r0, r5
	ldr r3, [r4, #28]
	blx r3
	RELOAD
	strb r0, [r4, #97]
	ldrb r1, [r4, #116]
	cbnz r1, .Lie145
	ldr r1, [r5, #68]
	cbnz r1, .Lio144
.Lie145:
	subs r7, #11
	b done
.Lio144:
	NEXT 11
8:
	subw r1, r6, #0x0562
	cmp r1, #0
	bne 7b
	ldr r1, [r5, #64]
	lsls r1, r1, #14
	bpl 7b
	subs r9, #1
	b done

op_cb_00:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	lsls r0, r1, #1
	orr r0, r0, r1, lsr #7
	uxtb r0, r0
	and r3, r0, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #101]
	NEXT 8

#if ZX_NEXT_Z80_ASM_RAM >= 19
op_cb_06:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	lsls r0, r1, #1
	orr r0, r0, r1, lsr #7
	uxtb r0, r0
	and r3, r0, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw146
	strb r0, [r3, r12]
.Lw146:
	movs r12, #0xCB
	NEXT 15

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 15
op_cb_08:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	and r3, r1, #1
	lsrs r0, r1, #1
	orr r0, r0, r1, lsl #7
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #101]
	NEXT 8

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 21
op_cb_10:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #101]
	NEXT 8

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 19
op_cb_11:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #100]
	NEXT 8

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 19
op_cb_12:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #105]
	NEXT 8

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 21
op_cb_13:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #104]
	NEXT 8

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 15
op_cb_16:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw148
	strb r0, [r3, r12]
.Lw148:
	movs r12, #0xCB
	NEXT 15

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 21
op_cb_1d:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	and r3, r1, #1
	ldrb r2, [r4, #96]
	lsls r2, r2, #7
	orr r0, r2, r1, lsr #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #108]
	NEXT 8

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 19
op_cb_21:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #100]
	NEXT 8

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 19
op_cb_23:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #104]
	NEXT 8

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 21
op_cb_27:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #97]
	NEXT 8

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 17
op_cb_39:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	and r3, r1, #1
	lsrs r0, r1, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #100]
	NEXT 8

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 21
op_cb_3a:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	and r3, r1, #1
	lsrs r0, r1, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #105]
	NEXT 8

#endif
op_cb_3f:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	and r3, r1, #1
	lsrs r0, r1, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #97]
	NEXT 8

#if ZX_NEXT_Z80_ASM_RAM >= 21
op_cb_40:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	ands r2, r1, #1
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT 8

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 15
op_cb_47:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	ands r2, r1, #1
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT 8

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 21
op_cb_5f:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	ands r2, r1, #8
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT 8

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 19
op_cb_78:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	ands r2, r1, #128
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT 8

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 17
op_cb_7e:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	ldrb r0, [r4, #95]
	ands r2, r1, #128
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	movs r12, #0xCB
	NEXT 12

#endif
op_cb_7f:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	ands r2, r1, #128
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT 8

#if ZX_NEXT_Z80_ASM_RAM >= 21
op_cb_a7:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	bic r1, r1, #16
	strb r1, [r4, #97]
	movs r11, #0
	NEXT 8

#endif
op_ed_a0:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	strh r1, [r4, #108]
	ldrh r1, [r4, #104]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw235
	strb r0, [r3, r1]
.Lw235:
	adds r1, #1
	strh r1, [r4, #104]
	ldrb r1, [r4, #97]
	add r0, r0, r1
	ldrh r1, [r4, #100]
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #100]
	ldrb r2, [r4, #96]
	and r2, r2, #193
	cmp r1, #0
	it ne
	orrne r2, r2, #4
	and r3, r0, #2
	orr r2, r2, r3, lsl #4
	and r3, r0, #8
	orr r11, r2, r3
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT 16

op_ed_b0:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	strh r1, [r4, #108]
	ldrh r1, [r4, #104]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw239
	strb r0, [r3, r1]
.Lw239:
	adds r1, #1
	strh r1, [r4, #104]
	ldrb r1, [r4, #97]
	add r0, r0, r1
	ldrh r1, [r4, #100]
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #100]
	ldrb r2, [r4, #96]
	and r2, r2, #193
	cbz r1, .Lld238
	lsrs r3, r6, #8
	and r3, r3, #40
	orr r2, r2, r3
	orr r11, r2, #4
	strb r11, [r4, #96]
	adds r3, r6, #1
	strh r3, [r4, #94]
	movs r12, #0xED
	NEXT 21
.Lld238:
	and r3, r0, #2
	orr r2, r2, r3, lsl #4
	and r3, r0, #8
	orr r11, r2, r3
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT 16

#if ZX_NEXT_Z80_ASM_RAM >= 21
op_ed_b8:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	subs r1, #1
	strh r1, [r4, #108]
	ldrh r1, [r4, #104]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw241
	strb r0, [r3, r1]
.Lw241:
	subs r1, #1
	strh r1, [r4, #104]
	ldrb r1, [r4, #97]
	add r0, r0, r1
	ldrh r1, [r4, #100]
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #100]
	ldrb r2, [r4, #96]
	and r2, r2, #193
	cbz r1, .Lld240
	lsrs r3, r6, #8
	and r3, r3, #40
	orr r2, r2, r3
	orr r11, r2, #4
	strb r11, [r4, #96]
	adds r3, r6, #1
	strh r3, [r4, #94]
	movs r12, #0xED
	NEXT 21
.Lld240:
	and r3, r0, #2
	orr r2, r2, r3, lsl #4
	and r3, r0, #8
	orr r11, r2, r3
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT 16

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 15
op_ed_42:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #100]
	ldrh r0, [r4, #108]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r3, r0, r1
	sub r3, r3, r2
	lsrs r2, r3, #8
	and r11, r2, #168
	uxth r2, r3
	cmp r2, #0
	it eq
	orreq r11, r11, #64
	eor r2, r0, r1
	eor r2, r2, r3
	lsrs r2, r2, #8
	and r2, r2, #16
	orr r11, r11, r2
	ubfx r2, r3, #16, #1
	orr r11, r11, r2
	eor r2, r0, r1
	eor r1, r0, r3
	and r2, r2, r1
	lsrs r2, r2, #13
	and r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r0, #1
	strh r0, [r4, #94]
	strh r3, [r4, #108]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT 15

#endif
op_ed_52:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #104]
	ldrh r0, [r4, #108]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r3, r0, r1
	sub r3, r3, r2
	lsrs r2, r3, #8
	and r11, r2, #168
	uxth r2, r3
	cmp r2, #0
	it eq
	orreq r11, r11, #64
	eor r2, r0, r1
	eor r2, r2, r3
	lsrs r2, r2, #8
	and r2, r2, #16
	orr r11, r11, r2
	ubfx r2, r3, #16, #1
	orr r11, r11, r2
	eor r2, r0, r1
	eor r1, r0, r3
	and r2, r2, r1
	lsrs r2, r2, #13
	and r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r0, #1
	strh r0, [r4, #94]
	strh r3, [r4, #108]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT 15

#if ZX_NEXT_Z80_ASM_RAM >= 17
op_ed_43:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1572864
	bcs .Lfw246
	add r1, r2, r6
	ldrh r0, [r1, #2]
	b .Lfe247
.Lfw246:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe247:
	adds r1, r0, #1
	strh r1, [r4, #94]
	mov r12, r0
	ldrh r0, [r4, #100]
	mov r2, r12
	lsrs r3, r2, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw248
	strb r0, [r3, r2]
.Lw248:
	adds r1, r2, #1
	uxth r1, r1
	lsrs r0, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw249
	strb r0, [r3, r1]
.Lw249:
	adds r6, #4
	uxth r6, r6
	movs r12, #0xED
	NEXT 20

#endif
op_ed_4b:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1572864
	bcs .Lfw250
	add r1, r2, r6
	ldrh r0, [r1, #2]
	b .Lfe251
.Lfw250:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe251:
	adds r1, r0, #1
	strh r1, [r4, #94]
	mov r2, r0
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r2]
	adds r1, r2, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
	strh r0, [r4, #100]
	adds r6, #4
	uxth r6, r6
	movs r12, #0xED
	NEXT 20

#if ZX_NEXT_Z80_ASM_RAM >= 17
op_ed_53:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1572864
	bcs .Lfw252
	add r1, r2, r6
	ldrh r0, [r1, #2]
	b .Lfe253
.Lfw252:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe253:
	adds r1, r0, #1
	strh r1, [r4, #94]
	mov r12, r0
	ldrh r0, [r4, #104]
	mov r2, r12
	lsrs r3, r2, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw254
	strb r0, [r3, r2]
.Lw254:
	adds r1, r2, #1
	uxth r1, r1
	lsrs r0, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw255
	strb r0, [r3, r1]
.Lw255:
	adds r6, #4
	uxth r6, r6
	movs r12, #0xED
	NEXT 20

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 15
op_ed_5b:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1572864
	bcs .Lfw256
	add r1, r2, r6
	ldrh r0, [r1, #2]
	b .Lfe257
.Lfw256:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe257:
	adds r1, r0, #1
	strh r1, [r4, #94]
	mov r2, r0
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r2]
	adds r1, r2, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
	strh r0, [r4, #104]
	adds r6, #4
	uxth r6, r6
	movs r12, #0xED
	NEXT 20

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 19
op_ed_73:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1572864
	bcs .Lfw264
	add r1, r2, r6
	ldrh r0, [r1, #2]
	b .Lfe265
.Lfw264:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe265:
	adds r1, r0, #1
	strh r1, [r4, #94]
	mov r12, r0
	ldrh r0, [r4, #90]
	mov r2, r12
	lsrs r3, r2, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw266
	strb r0, [r3, r2]
.Lw266:
	adds r1, r2, #1
	uxth r1, r1
	lsrs r0, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw267
	strb r0, [r3, r1]
.Lw267:
	adds r6, #4
	uxth r6, r6
	movs r12, #0xED
	NEXT 20

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 19
op_ed_7b:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1572864
	bcs .Lfw268
	add r1, r2, r6
	ldrh r0, [r1, #2]
	b .Lfe269
.Lfw268:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe269:
	adds r1, r0, #1
	strh r1, [r4, #94]
	mov r2, r0
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r2]
	adds r1, r2, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
	strh r0, [r4, #90]
	adds r6, #4
	uxth r6, r6
	movs r12, #0xED
	NEXT 20

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 17
op_ed_5f:
	adds r9, #1
	strb r0, [r4, #81]
	and r0, r9, #127
	ldrb r1, [r4, #114]
	and r1, r1, #128
	orr r0, r0, r1
	strb r0, [r4, #97]
	add r1, r10, r0
	ldrb r1, [r1, #1024]
	bic r11, r1, #4
	ldrb r1, [r4, #119]
	orr r11, r11, r1, lsl #2
	ldrb r1, [r4, #96]
	and r1, r1, #1
	orr r11, r11, r1
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT 9

#endif
op_ed_79:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	adds r6, #2
	uxth r6, r6
	ldrh r1, [r4, #100]
	adds r0, r1, #1
	strh r0, [r4, #94]
	ldrb r2, [r4, #97]
	push {r1, r2}
	movs r12, #0xED
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #80]
	strh r6, [r4, #88]
	ldr r0, [r4, #4]
	subs r0, r0, r7
	str r0, [r4, #0]
	strb r9, [r4, #112]
	strb r11, [r4, #120]
	pop {r1, r2}
	mov r0, r5
	ldr r3, [r4, #32]
	blx r3
	RELOAD
	movs r12, #0xED
	ldrb r1, [r4, #116]
	cbnz r1, .Lie283
	ldr r1, [r5, #68]
	cbnz r1, .Lio282
.Lie283:
	subs r7, #12
	b done
.Lio282:
	NEXT 12

op_ed_50:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #100]
	adds r0, r1, #1
	strh r0, [r4, #94]
	push {r1, r2}
	movs r12, #0xED
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #80]
	strh r6, [r4, #88]
	ldr r0, [r4, #4]
	subs r0, r0, r7
	str r0, [r4, #0]
	strb r9, [r4, #112]
	strb r11, [r4, #120]
	pop {r1, r2}
	mov r0, r5
	ldr r3, [r4, #28]
	blx r3
	RELOAD
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	ldrb r1, [r4, #96]
	and r1, r1, #1
	orr r11, r2, r1
	strb r11, [r4, #96]
	strb r0, [r4, #105]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	ldrb r1, [r4, #116]
	cbnz r1, .Lie289
	ldr r1, [r5, #68]
	cbnz r1, .Lio288
.Lie289:
	subs r7, #12
	b done
.Lio288:
	NEXT 12

#if ZX_NEXT_Z80_ASM_RAM >= 17
op_ed_60:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #100]
	adds r0, r1, #1
	strh r0, [r4, #94]
	push {r1, r2}
	movs r12, #0xED
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #80]
	strh r6, [r4, #88]
	ldr r0, [r4, #4]
	subs r0, r0, r7
	str r0, [r4, #0]
	strb r9, [r4, #112]
	strb r11, [r4, #120]
	pop {r1, r2}
	mov r0, r5
	ldr r3, [r4, #28]
	blx r3
	RELOAD
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	ldrb r1, [r4, #96]
	and r1, r1, #1
	orr r11, r2, r1
	strb r11, [r4, #96]
	strb r0, [r4, #109]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	ldrb r1, [r4, #116]
	cbnz r1, .Lie293
	ldr r1, [r5, #68]
	cbnz r1, .Lio292
.Lie293:
	subs r7, #12
	b done
.Lio292:
	NEXT 12

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 17
op_ed_68:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #100]
	adds r0, r1, #1
	strh r0, [r4, #94]
	push {r1, r2}
	movs r12, #0xED
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #80]
	strh r6, [r4, #88]
	ldr r0, [r4, #4]
	subs r0, r0, r7
	str r0, [r4, #0]
	strb r9, [r4, #112]
	strb r11, [r4, #120]
	pop {r1, r2}
	mov r0, r5
	ldr r3, [r4, #28]
	blx r3
	RELOAD
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	ldrb r1, [r4, #96]
	and r1, r1, #1
	orr r11, r2, r1
	strb r11, [r4, #96]
	strb r0, [r4, #108]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	ldrb r1, [r4, #116]
	cbnz r1, .Lie295
	ldr r1, [r5, #68]
	cbnz r1, .Lio294
.Lie295:
	subs r7, #12
	b done
.Lio294:
	NEXT 12

#endif
op_ed_78:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #100]
	adds r0, r1, #1
	strh r0, [r4, #94]
	push {r1, r2}
	movs r12, #0xED
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #80]
	strh r6, [r4, #88]
	ldr r0, [r4, #4]
	subs r0, r0, r7
	str r0, [r4, #0]
	strb r9, [r4, #112]
	strb r11, [r4, #120]
	pop {r1, r2}
	mov r0, r5
	ldr r3, [r4, #28]
	blx r3
	RELOAD
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	ldrb r1, [r4, #96]
	and r1, r1, #1
	orr r11, r2, r1
	strb r11, [r4, #96]
	strb r0, [r4, #97]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	ldrb r1, [r4, #116]
	cbnz r1, .Lie297
	ldr r1, [r5, #68]
	cbnz r1, .Lio296
.Lie297:
	subs r7, #12
	b done
.Lio296:
	NEXT 12

#if ZX_NEXT_Z80_ASM_RAM >= 21
op_xy_5c:
	movs r11, #0
	ldrb r0, [r4, #93]
	strb r0, [r4, #104]
	adds r6, #2
	uxth r6, r6
	NEXT 4

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 15
op_xy_25:
	ldrb r0, [r4, #93]
	subs r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1536]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #93]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT 4

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 21
op_xy_4e:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #100]
	adds r6, #3
	uxth r6, r6
	NEXT 15

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 17
op_xy_66:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #109]
	adds r6, #3
	uxth r6, r6
	NEXT 15

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 17
op_xy_6e:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #108]
	adds r6, #3
	uxth r6, r6
	NEXT 15

#endif
op_xy_7e:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #97]
	adds r6, #3
	uxth r6, r6
	NEXT 15

#if ZX_NEXT_Z80_ASM_RAM >= 15
op_xy_77:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	ldrb r0, [r4, #97]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw306
	strb r0, [r3, r1]
.Lw306:
	adds r6, #3
	uxth r6, r6
	NEXT 15

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 21
op_xy_a6:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #3
	uxth r6, r6
	NEXT 15

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 17
op_xy_be:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	and r2, r1, #128
	orr r11, r11, r2
	cmp r1, #0
	it eq
	orreq r11, r11, #64
	and r2, r3, #40
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #3
	uxth r6, r6
	NEXT 15

#endif
op_xy_19:
	ldrh r1, [r4, #104]
	ldrh r0, [r4, #92]
	adds r2, r0, #1
	strh r2, [r4, #94]
	add r2, r0, r1
	eor r3, r0, r1
	eor r3, r3, r2
	lsrs r3, r3, #8
	and r3, r3, #16
	orr r3, r3, r2, lsr #16
	lsrs r0, r2, #8
	and r0, r0, #40
	orr r3, r3, r0
	strh r2, [r4, #92]
	ldrb r0, [r4, #96]
	and r0, r0, #196
	orr r11, r3, r0
	strb r11, [r4, #96]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT 11

#if ZX_NEXT_Z80_ASM_RAM >= 19
op_xy_21:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1572864
	bcs .Lfw310
	add r1, r2, r6
	ldrh r0, [r1, #2]
	b .Lfe311
.Lfw310:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe311:
	strh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #4
	uxth r6, r6
	NEXT 10

#endif
op_xy_23:
	movs r11, #0
	ldrh r0, [r4, #92]
	adds r0, #1
	uxth r0, r0
	strh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT 6

#if ZX_NEXT_Z80_ASM_RAM >= 21
op_xy_2b:
	movs r11, #0
	ldrh r0, [r4, #92]
	subs r0, #1
	uxth r0, r0
	strh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT 6

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 15
op_xy_e1:
	movs r11, #0
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	strh r0, [r4, #92]
	strh r0, [lr]
	adds r1, #2
	strh r1, [r4, #90]
	adds r6, #2
	uxth r6, r6
	NEXT 10

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 15
op_xy_e5:
	movs r11, #0
	adds r6, #2
	uxth r6, r6
	ldrh r0, [r4, #92]
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw318
	strb r2, [r3, r1]
.Lw318:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw319
	strb r0, [r3, r1]
.Lw319:
	NEXT 11

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 21
op_xy_e9:
	movs r11, #0
	ldrh r6, [r4, #92]
	NEXT 4

#endif
#if ZX_NEXT_Z80_ASM_RAM >= 15
op_xycb_46:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #1
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT 16

#endif
	.section .text.zxn_asm_cold, "ax", %progbits
#if ZX_NEXT_Z80_ASM_RAM < 17
op_main_31:
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw7
	add r1, r2, r6
	ldrh r0, [r1, #1]
	b .Lfe8
.Lfw7:
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe8:
	strh r0, [r4, #90]
	movs r11, #0
	adds r6, #3
	uxth r6, r6
	NEXT_C 10

#endif
op_main_33:
	movs r11, #0
	ldrh r0, [r4, #90]
	adds r0, #1
	strh r0, [r4, #90]
	adds r6, #1
	uxth r6, r6
	NEXT_C 6

op_main_3b:
	movs r11, #0
	ldrh r0, [r4, #90]
	subs r0, #1
	strh r0, [r4, #90]
	adds r6, #1
	uxth r6, r6
	NEXT_C 6

#if ZX_NEXT_Z80_ASM_RAM < 15
op_main_34:
	adds r6, #1
	uxth r6, r6
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1280]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw11
	strb r0, [r3, r1]
.Lw11:
	NEXT_C 11

#endif
#if ZX_NEXT_Z80_ASM_RAM < 21
op_main_35:
	adds r6, #1
	uxth r6, r6
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	subs r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1536]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw12
	strb r0, [r3, r1]
.Lw12:
	NEXT_C 11

#endif
#if ZX_NEXT_Z80_ASM_RAM < 15
op_main_0e:
	movs r11, #0
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #100]
	adds r6, #2
	uxth r6, r6
	NEXT_C 7

#endif
#if ZX_NEXT_Z80_ASM_RAM < 17
op_main_1e:
	movs r11, #0
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #104]
	adds r6, #2
	uxth r6, r6
	NEXT_C 7

#endif
#if ZX_NEXT_Z80_ASM_RAM < 19
op_main_2e:
	movs r11, #0
	adds r1, r6, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #108]
	adds r6, #2
	uxth r6, r6
	NEXT_C 7

#endif
#if ZX_NEXT_Z80_ASM_RAM < 15
op_main_17:
	ldrb r0, [r4, #97]
	ldrb r3, [r4, #96]
	and r2, r3, #1
	orr r1, r2, r0, lsl #1
	uxtb r1, r1
	and r2, r1, #40
	orr r2, r2, r0, lsr #7
	and r3, r3, #196
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #97]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
op_main_39:
	ldrh r1, [r4, #90]
	ldrh r0, [r4, #108]
	adds r2, r0, #1
	strh r2, [r4, #94]
	add r2, r0, r1
	eor r3, r0, r1
	eor r3, r3, r2
	lsrs r3, r3, #8
	and r3, r3, #16
	orr r3, r3, r2, lsr #16
	lsrs r0, r2, #8
	and r0, r0, #40
	orr r3, r3, r0
	strh r2, [r4, #108]
	ldrb r0, [r4, #96]
	and r0, r0, #196
	orr r11, r3, r0
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 11

#if ZX_NEXT_Z80_ASM_RAM < 21
op_main_37:
	ldrb r0, [r4, #96]
	ldrb r1, [r4, #121]
	eor r2, r0, r11
	and r2, r2, r1
	ldrb r1, [r4, #97]
	orr r2, r2, r1
	and r2, r2, #40
	and r1, r0, #196
	orr r2, r2, r1
	orr r2, r2, #1
	mov r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
op_main_3f:
	ldrb r0, [r4, #96]
	ldrb r1, [r4, #121]
	eor r2, r0, r11
	and r2, r2, r1
	ldrb r1, [r4, #97]
	orr r2, r2, r1
	and r2, r2, #40
	and r1, r0, #197
	eor r1, r1, #1
	orr r2, r2, r1
	and r1, r0, #1
	orr r2, r2, r1, lsl #4
	mov r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_40:
	movs r11, #0
	ldrb r0, [r4, #101]
	strb r0, [r4, #101]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#if ZX_NEXT_Z80_ASM_RAM < 21
op_main_41:
	movs r11, #0
	ldrb r0, [r4, #100]
	strb r0, [r4, #101]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
#if ZX_NEXT_Z80_ASM_RAM < 15
op_main_42:
	movs r11, #0
	ldrb r0, [r4, #105]
	strb r0, [r4, #101]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
#if ZX_NEXT_Z80_ASM_RAM < 21
op_main_43:
	movs r11, #0
	ldrb r0, [r4, #104]
	strb r0, [r4, #101]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
#if ZX_NEXT_Z80_ASM_RAM < 17
op_main_44:
	movs r11, #0
	ldrb r0, [r4, #109]
	strb r0, [r4, #101]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
#if ZX_NEXT_Z80_ASM_RAM < 21
op_main_45:
	movs r11, #0
	ldrb r0, [r4, #108]
	strb r0, [r4, #101]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
#if ZX_NEXT_Z80_ASM_RAM < 15
op_main_46:
	movs r11, #0
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #101]
	adds r6, #1
	uxth r6, r6
	NEXT_C 7

#endif
#if ZX_NEXT_Z80_ASM_RAM < 19
op_main_70:
	movs r11, #0
	adds r6, #1
	uxth r6, r6
	ldrh r1, [r4, #108]
	ldrb r0, [r4, #101]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw31
	strb r0, [r3, r1]
.Lw31:
	NEXT_C 7

#endif
op_main_48:
	movs r11, #0
	ldrb r0, [r4, #101]
	strb r0, [r4, #100]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_49:
	movs r11, #0
	ldrb r0, [r4, #100]
	strb r0, [r4, #100]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_4a:
	movs r11, #0
	ldrb r0, [r4, #105]
	strb r0, [r4, #100]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_4b:
	movs r11, #0
	ldrb r0, [r4, #104]
	strb r0, [r4, #100]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_4c:
	movs r11, #0
	ldrb r0, [r4, #109]
	strb r0, [r4, #100]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#if ZX_NEXT_Z80_ASM_RAM < 19
op_main_4d:
	movs r11, #0
	ldrb r0, [r4, #108]
	strb r0, [r4, #100]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
#if ZX_NEXT_Z80_ASM_RAM < 17
op_main_4e:
	movs r11, #0
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #100]
	adds r6, #1
	uxth r6, r6
	NEXT_C 7

#endif
#if ZX_NEXT_Z80_ASM_RAM < 15
op_main_50:
	movs r11, #0
	ldrb r0, [r4, #101]
	strb r0, [r4, #105]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
#if ZX_NEXT_Z80_ASM_RAM < 19
op_main_51:
	movs r11, #0
	ldrb r0, [r4, #100]
	strb r0, [r4, #105]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
op_main_52:
	movs r11, #0
	ldrb r0, [r4, #105]
	strb r0, [r4, #105]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_53:
	movs r11, #0
	ldrb r0, [r4, #104]
	strb r0, [r4, #105]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_54:
	movs r11, #0
	ldrb r0, [r4, #109]
	strb r0, [r4, #105]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_55:
	movs r11, #0
	ldrb r0, [r4, #108]
	strb r0, [r4, #105]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#if ZX_NEXT_Z80_ASM_RAM < 15
op_main_72:
	movs r11, #0
	adds r6, #1
	uxth r6, r6
	ldrh r1, [r4, #108]
	ldrb r0, [r4, #105]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw33
	strb r0, [r3, r1]
.Lw33:
	NEXT_C 7

#endif
op_main_58:
	movs r11, #0
	ldrb r0, [r4, #101]
	strb r0, [r4, #104]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_59:
	movs r11, #0
	ldrb r0, [r4, #100]
	strb r0, [r4, #104]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_5a:
	movs r11, #0
	ldrb r0, [r4, #105]
	strb r0, [r4, #104]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_5b:
	movs r11, #0
	ldrb r0, [r4, #104]
	strb r0, [r4, #104]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_5c:
	movs r11, #0
	ldrb r0, [r4, #109]
	strb r0, [r4, #104]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#if ZX_NEXT_Z80_ASM_RAM < 17
op_main_5d:
	movs r11, #0
	ldrb r0, [r4, #108]
	strb r0, [r4, #104]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
op_main_60:
	movs r11, #0
	ldrb r0, [r4, #101]
	strb r0, [r4, #109]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_61:
	movs r11, #0
	ldrb r0, [r4, #100]
	strb r0, [r4, #109]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_62:
	movs r11, #0
	ldrb r0, [r4, #105]
	strb r0, [r4, #109]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_63:
	movs r11, #0
	ldrb r0, [r4, #104]
	strb r0, [r4, #109]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_64:
	movs r11, #0
	ldrb r0, [r4, #109]
	strb r0, [r4, #109]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_65:
	movs r11, #0
	ldrb r0, [r4, #108]
	strb r0, [r4, #109]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#if ZX_NEXT_Z80_ASM_RAM < 19
op_main_66:
	movs r11, #0
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #109]
	adds r6, #1
	uxth r6, r6
	NEXT_C 7

#endif
op_main_74:
	movs r11, #0
	adds r6, #1
	uxth r6, r6
	ldrh r1, [r4, #108]
	ldrb r0, [r4, #109]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw35
	strb r0, [r3, r1]
.Lw35:
	NEXT_C 7

op_main_68:
	movs r11, #0
	ldrb r0, [r4, #101]
	strb r0, [r4, #108]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#if ZX_NEXT_Z80_ASM_RAM < 15
op_main_69:
	movs r11, #0
	ldrb r0, [r4, #100]
	strb r0, [r4, #108]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
op_main_6c:
	movs r11, #0
	ldrb r0, [r4, #109]
	strb r0, [r4, #108]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_6d:
	movs r11, #0
	ldrb r0, [r4, #108]
	strb r0, [r4, #108]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_6e:
	movs r11, #0
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #108]
	adds r6, #1
	uxth r6, r6
	NEXT_C 7

op_main_75:
	movs r11, #0
	adds r6, #1
	uxth r6, r6
	ldrh r1, [r4, #108]
	ldrb r0, [r4, #108]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw36
	strb r0, [r3, r1]
.Lw36:
	NEXT_C 7

op_main_7f:
	movs r11, #0
	ldrb r0, [r4, #97]
	strb r0, [r4, #97]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#if ZX_NEXT_Z80_ASM_RAM < 19
op_main_80:
	ldrb r3, [r4, #101]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
#if ZX_NEXT_Z80_ASM_RAM < 19
op_main_81:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
#if ZX_NEXT_Z80_ASM_RAM < 21
op_main_82:
	ldrb r3, [r4, #105]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
#if ZX_NEXT_Z80_ASM_RAM < 17
op_main_83:
	ldrb r3, [r4, #104]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
op_main_84:
	ldrb r3, [r4, #109]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#if ZX_NEXT_Z80_ASM_RAM < 19
op_main_85:
	ldrb r3, [r4, #108]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
op_main_86:
	ldrh r1, [r4, #108]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 7

op_main_88:
	ldrb r3, [r4, #101]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r1, r0, r3
	add r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_89:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r1, r0, r3
	add r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_8a:
	ldrb r3, [r4, #105]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r1, r0, r3
	add r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_8b:
	ldrb r3, [r4, #104]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r1, r0, r3
	add r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_8c:
	ldrb r3, [r4, #109]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r1, r0, r3
	add r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_8d:
	ldrb r3, [r4, #108]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r1, r0, r3
	add r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_8f:
	ldrb r3, [r4, #97]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r1, r0, r3
	add r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_8e:
	ldrh r1, [r4, #108]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r1, r0, r3
	add r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 7

op_main_ce:
	adds r1, r6, #1
	uxth r1, r1
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r1, r0, r3
	add r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 7

op_main_90:
	ldrb r3, [r4, #101]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#if ZX_NEXT_Z80_ASM_RAM < 17
op_main_91:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
op_main_92:
	ldrb r3, [r4, #105]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_93:
	ldrb r3, [r4, #104]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_94:
	ldrb r3, [r4, #109]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#if ZX_NEXT_Z80_ASM_RAM < 19
op_main_95:
	ldrb r3, [r4, #108]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
op_main_97:
	ldrb r3, [r4, #97]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#if ZX_NEXT_Z80_ASM_RAM < 21
op_main_96:
	ldrh r1, [r4, #108]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 7

#endif
op_main_98:
	ldrb r3, [r4, #101]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r1, r0, r3
	sub r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_99:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r1, r0, r3
	sub r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_9a:
	ldrb r3, [r4, #105]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r1, r0, r3
	sub r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_9b:
	ldrb r3, [r4, #104]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r1, r0, r3
	sub r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_9c:
	ldrb r3, [r4, #109]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r1, r0, r3
	sub r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_9d:
	ldrb r3, [r4, #108]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r1, r0, r3
	sub r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_9f:
	ldrb r3, [r4, #97]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r1, r0, r3
	sub r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_9e:
	ldrh r1, [r4, #108]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r1, r0, r3
	sub r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 7

op_main_de:
	adds r1, r6, #1
	uxth r1, r1
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r1, r0, r3
	sub r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 7

op_main_a0:
	ldrb r3, [r4, #101]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#if ZX_NEXT_Z80_ASM_RAM < 15
op_main_a1:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
#if ZX_NEXT_Z80_ASM_RAM < 15
op_main_a2:
	ldrb r3, [r4, #105]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
#if ZX_NEXT_Z80_ASM_RAM < 15
op_main_a3:
	ldrb r3, [r4, #104]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
op_main_a4:
	ldrb r3, [r4, #109]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_a5:
	ldrb r3, [r4, #108]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#if ZX_NEXT_Z80_ASM_RAM < 15
op_main_a6:
	ldrh r1, [r4, #108]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 7

#endif
#if ZX_NEXT_Z80_ASM_RAM < 17
op_main_a9:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
#if ZX_NEXT_Z80_ASM_RAM < 19
op_main_aa:
	ldrb r3, [r4, #105]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#endif
op_main_ab:
	ldrb r3, [r4, #104]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_ad:
	ldrb r3, [r4, #108]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#if ZX_NEXT_Z80_ASM_RAM < 19
op_main_ee:
	adds r1, r6, #1
	uxth r1, r1
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 7

#endif
op_main_b8:
	ldrb r3, [r4, #101]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	and r2, r1, #128
	orr r11, r11, r2
	cmp r1, #0
	it eq
	orreq r11, r11, #64
	and r2, r3, #40
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_ba:
	ldrb r3, [r4, #105]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	and r2, r1, #128
	orr r11, r11, r2
	cmp r1, #0
	it eq
	orreq r11, r11, #64
	and r2, r3, #40
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_bb:
	ldrb r3, [r4, #104]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	and r2, r1, #128
	orr r11, r11, r2
	cmp r1, #0
	it eq
	orreq r11, r11, #64
	and r2, r3, #40
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_bc:
	ldrb r3, [r4, #109]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	and r2, r1, #128
	orr r11, r11, r2
	cmp r1, #0
	it eq
	orreq r11, r11, #64
	and r2, r3, #40
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_bd:
	ldrb r3, [r4, #108]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	and r2, r1, #128
	orr r11, r11, r2
	cmp r1, #0
	it eq
	orreq r11, r11, #64
	and r2, r3, #40
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

op_main_bf:
	ldrb r3, [r4, #97]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	and r2, r1, #128
	orr r11, r11, r2
	cmp r1, #0
	it eq
	orreq r11, r11, #64
	and r2, r3, #40
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #1
	uxth r6, r6
	NEXT_C 4

#if ZX_NEXT_Z80_ASM_RAM < 15
op_main_c0:
	movs r11, #0
	ldrb r0, [r4, #96]
	tst r0, #64
	bne .Lrc38
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	adds r1, #2
	strh r1, [r4, #90]
	mov r6, r0
	strh r0, [r4, #94]
	NEXT_C 11
.Lrc38:
	adds r6, #1
	uxth r6, r6
	NEXT_C 5

#endif
#if ZX_NEXT_Z80_ASM_RAM < 19
op_main_d0:
	movs r11, #0
	ldrb r0, [r4, #96]
	tst r0, #1
	bne .Lrc40
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	adds r1, #2
	strh r1, [r4, #90]
	mov r6, r0
	strh r0, [r4, #94]
	NEXT_C 11
.Lrc40:
	adds r6, #1
	uxth r6, r6
	NEXT_C 5

#endif
#if ZX_NEXT_Z80_ASM_RAM < 19
op_main_d8:
	movs r11, #0
	ldrb r0, [r4, #96]
	tst r0, #1
	beq .Lrc41
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	adds r1, #2
	strh r1, [r4, #90]
	mov r6, r0
	strh r0, [r4, #94]
	NEXT_C 11
.Lrc41:
	adds r6, #1
	uxth r6, r6
	NEXT_C 5

#endif
op_main_e0:
	movs r11, #0
	ldrb r0, [r4, #96]
	tst r0, #4
	bne .Lrc42
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	adds r1, #2
	strh r1, [r4, #90]
	mov r6, r0
	strh r0, [r4, #94]
	NEXT_C 11
.Lrc42:
	adds r6, #1
	uxth r6, r6
	NEXT_C 5

op_main_e8:
	movs r11, #0
	ldrb r0, [r4, #96]
	tst r0, #4
	beq .Lrc43
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	adds r1, #2
	strh r1, [r4, #90]
	mov r6, r0
	strh r0, [r4, #94]
	NEXT_C 11
.Lrc43:
	adds r6, #1
	uxth r6, r6
	NEXT_C 5

op_main_f0:
	movs r11, #0
	ldrb r0, [r4, #96]
	tst r0, #128
	bne .Lrc44
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	adds r1, #2
	strh r1, [r4, #90]
	mov r6, r0
	strh r0, [r4, #94]
	NEXT_C 11
.Lrc44:
	adds r6, #1
	uxth r6, r6
	NEXT_C 5

op_main_f8:
	movs r11, #0
	ldrb r0, [r4, #96]
	tst r0, #128
	beq .Lrc45
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	adds r1, #2
	strh r1, [r4, #90]
	mov r6, r0
	strh r0, [r4, #94]
	NEXT_C 11
.Lrc45:
	adds r6, #1
	uxth r6, r6
	NEXT_C 5

#if ZX_NEXT_Z80_ASM_RAM < 17
op_main_d2:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw63
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe64
.Lfw63:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe64:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #1
	bne .Ljc62
	mov r6, r1
	NEXT_C 10
.Ljc62:
	adds r6, #3
	uxth r6, r6
	NEXT_C 10

#endif
#if ZX_NEXT_Z80_ASM_RAM < 15
op_main_da:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw66
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe67
.Lfw66:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe67:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #1
	beq .Ljc65
	mov r6, r1
	NEXT_C 10
.Ljc65:
	adds r6, #3
	uxth r6, r6
	NEXT_C 10

#endif
op_main_e2:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw69
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe70
.Lfw69:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe70:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #4
	bne .Ljc68
	mov r6, r1
	NEXT_C 10
.Ljc68:
	adds r6, #3
	uxth r6, r6
	NEXT_C 10

op_main_ea:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw72
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe73
.Lfw72:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe73:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #4
	beq .Ljc71
	mov r6, r1
	NEXT_C 10
.Ljc71:
	adds r6, #3
	uxth r6, r6
	NEXT_C 10

#if ZX_NEXT_Z80_ASM_RAM < 21
op_main_f2:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw75
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe76
.Lfw75:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe76:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #128
	bne .Ljc74
	mov r6, r1
	NEXT_C 10
.Ljc74:
	adds r6, #3
	uxth r6, r6
	NEXT_C 10

#endif
#if ZX_NEXT_Z80_ASM_RAM < 21
op_main_fa:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw78
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe79
.Lfw78:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe79:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #128
	beq .Ljc77
	mov r6, r1
	NEXT_C 10
.Ljc77:
	adds r6, #3
	uxth r6, r6
	NEXT_C 10

#endif
op_main_c4:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw85
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe86
.Lfw85:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe86:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #64
	bne .Lcc84
	mov r12, r1
	adds r0, r6, #3
	uxth r0, r0
	mov r6, r12
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw87
	strb r2, [r3, r1]
.Lw87:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw88
	strb r0, [r3, r1]
.Lw88:
	movs r12, #0xC4
	NEXT_C 17
.Lcc84:
	adds r6, #3
	uxth r6, r6
	NEXT_C 10

op_main_cc:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw90
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe91
.Lfw90:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe91:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #64
	beq .Lcc89
	mov r12, r1
	adds r0, r6, #3
	uxth r0, r0
	mov r6, r12
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw92
	strb r2, [r3, r1]
.Lw92:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw93
	strb r0, [r3, r1]
.Lw93:
	movs r12, #0xCC
	NEXT_C 17
.Lcc89:
	adds r6, #3
	uxth r6, r6
	NEXT_C 10

op_main_d4:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw95
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe96
.Lfw95:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe96:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #1
	bne .Lcc94
	mov r12, r1
	adds r0, r6, #3
	uxth r0, r0
	mov r6, r12
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw97
	strb r2, [r3, r1]
.Lw97:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw98
	strb r0, [r3, r1]
.Lw98:
	movs r12, #0xD4
	NEXT_C 17
.Lcc94:
	adds r6, #3
	uxth r6, r6
	NEXT_C 10

op_main_dc:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw100
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe101
.Lfw100:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe101:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #1
	beq .Lcc99
	mov r12, r1
	adds r0, r6, #3
	uxth r0, r0
	mov r6, r12
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw102
	strb r2, [r3, r1]
.Lw102:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw103
	strb r0, [r3, r1]
.Lw103:
	movs r12, #0xDC
	NEXT_C 17
.Lcc99:
	adds r6, #3
	uxth r6, r6
	NEXT_C 10

op_main_e4:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw105
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe106
.Lfw105:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe106:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #4
	bne .Lcc104
	mov r12, r1
	adds r0, r6, #3
	uxth r0, r0
	mov r6, r12
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw107
	strb r2, [r3, r1]
.Lw107:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw108
	strb r0, [r3, r1]
.Lw108:
	movs r12, #0xE4
	NEXT_C 17
.Lcc104:
	adds r6, #3
	uxth r6, r6
	NEXT_C 10

op_main_ec:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw110
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe111
.Lfw110:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe111:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #4
	beq .Lcc109
	mov r12, r1
	adds r0, r6, #3
	uxth r0, r0
	mov r6, r12
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw112
	strb r2, [r3, r1]
.Lw112:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw113
	strb r0, [r3, r1]
.Lw113:
	movs r12, #0xEC
	NEXT_C 17
.Lcc109:
	adds r6, #3
	uxth r6, r6
	NEXT_C 10

op_main_f4:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw115
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe116
.Lfw115:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe116:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #128
	bne .Lcc114
	mov r12, r1
	adds r0, r6, #3
	uxth r0, r0
	mov r6, r12
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw117
	strb r2, [r3, r1]
.Lw117:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw118
	strb r0, [r3, r1]
.Lw118:
	movs r12, #0xF4
	NEXT_C 17
.Lcc114:
	adds r6, #3
	uxth r6, r6
	NEXT_C 10

op_main_fc:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1048576
	bcs .Lfw120
	add r1, r2, r6
	ldrh r1, [r1, #1]
	b .Lfe121
.Lfw120:
	push {r0}
	adds r0, r6, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r0]
	adds r0, #1
	uxth r0, r0
	lsrs r3, r0, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r0]
	orr r1, r1, r3, lsl #8
	pop {r0}
.Lfe121:
	strh r1, [r4, #94]
	ldrb r0, [r4, #96]
	tst r0, #128
	beq .Lcc119
	mov r12, r1
	adds r0, r6, #3
	uxth r0, r0
	mov r6, r12
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw122
	strb r2, [r3, r1]
.Lw122:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw123
	strb r0, [r3, r1]
.Lw123:
	movs r12, #0xFC
	NEXT_C 17
.Lcc119:
	adds r6, #3
	uxth r6, r6
	NEXT_C 10

op_main_c7:
	movs r11, #0
	adds r0, r6, #1
	uxth r0, r0
	movs r6, #0x00
	strh r6, [r4, #94]
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw124
	strb r2, [r3, r1]
.Lw124:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw125
	strb r0, [r3, r1]
.Lw125:
	NEXT_C 11

op_main_cf:
	movs r11, #0
	adds r0, r6, #1
	uxth r0, r0
	movs r6, #0x08
	strh r6, [r4, #94]
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw126
	strb r2, [r3, r1]
.Lw126:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw127
	strb r0, [r3, r1]
.Lw127:
	NEXT_C 11

op_main_d7:
	movs r11, #0
	adds r0, r6, #1
	uxth r0, r0
	movs r6, #0x10
	strh r6, [r4, #94]
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw128
	strb r2, [r3, r1]
.Lw128:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw129
	strb r0, [r3, r1]
.Lw129:
	NEXT_C 11

op_main_df:
	movs r11, #0
	adds r0, r6, #1
	uxth r0, r0
	movs r6, #0x18
	strh r6, [r4, #94]
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw130
	strb r2, [r3, r1]
.Lw130:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw131
	strb r0, [r3, r1]
.Lw131:
	NEXT_C 11

op_main_e7:
	movs r11, #0
	adds r0, r6, #1
	uxth r0, r0
	movs r6, #0x20
	strh r6, [r4, #94]
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw132
	strb r2, [r3, r1]
.Lw132:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw133
	strb r0, [r3, r1]
.Lw133:
	NEXT_C 11

op_main_ef:
	movs r11, #0
	adds r0, r6, #1
	uxth r0, r0
	movs r6, #0x28
	strh r6, [r4, #94]
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw134
	strb r2, [r3, r1]
.Lw134:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw135
	strb r0, [r3, r1]
.Lw135:
	NEXT_C 11

op_main_f7:
	movs r11, #0
	adds r0, r6, #1
	uxth r0, r0
	movs r6, #0x30
	strh r6, [r4, #94]
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw136
	strb r2, [r3, r1]
.Lw136:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw137
	strb r0, [r3, r1]
.Lw137:
	NEXT_C 11

op_main_ff:
	movs r11, #0
	adds r0, r6, #1
	uxth r0, r0
	movs r6, #0x38
	strh r6, [r4, #94]
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw138
	strb r2, [r3, r1]
.Lw138:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw139
	strb r0, [r3, r1]
.Lw139:
	NEXT_C 11

#if ZX_NEXT_Z80_ASM_RAM < 17
op_main_e9:
	movs r11, #0
	ldrh r6, [r4, #108]
	NEXT_C 4

#endif
op_main_e3:
	movs r11, #0
	adds r6, #1
	uxth r6, r6
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	strh r0, [r4, #94]
	ldrh r2, [r4, #108]
	strh r0, [r4, #108]
	adds r0, r1, #1
	uxth r0, r0
	lsrs r12, r2, #8
	lsrs r3, r0, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw140
	strb r12, [r3, r0]
.Lw140:
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw141
	strb r2, [r3, r1]
.Lw141:
	movs r12, #0xE3
	NEXT_C 19

op_cb_01:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	lsls r0, r1, #1
	orr r0, r0, r1, lsr #7
	uxtb r0, r0
	and r3, r0, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #100]
	NEXT_C 8

op_cb_02:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	lsls r0, r1, #1
	orr r0, r0, r1, lsr #7
	uxtb r0, r0
	and r3, r0, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #105]
	NEXT_C 8

op_cb_03:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	lsls r0, r1, #1
	orr r0, r0, r1, lsr #7
	uxtb r0, r0
	and r3, r0, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #104]
	NEXT_C 8

op_cb_04:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	lsls r0, r1, #1
	orr r0, r0, r1, lsr #7
	uxtb r0, r0
	and r3, r0, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #109]
	NEXT_C 8

op_cb_05:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	lsls r0, r1, #1
	orr r0, r0, r1, lsr #7
	uxtb r0, r0
	and r3, r0, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #108]
	NEXT_C 8

#if ZX_NEXT_Z80_ASM_RAM < 19
op_cb_06:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	lsls r0, r1, #1
	orr r0, r0, r1, lsr #7
	uxtb r0, r0
	and r3, r0, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw146
	strb r0, [r3, r12]
.Lw146:
	movs r12, #0xCB
	NEXT_C 15

#endif
op_cb_07:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	lsls r0, r1, #1
	orr r0, r0, r1, lsr #7
	uxtb r0, r0
	and r3, r0, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #97]
	NEXT_C 8

#if ZX_NEXT_Z80_ASM_RAM < 15
op_cb_08:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	and r3, r1, #1
	lsrs r0, r1, #1
	orr r0, r0, r1, lsl #7
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #101]
	NEXT_C 8

#endif
op_cb_09:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	and r3, r1, #1
	lsrs r0, r1, #1
	orr r0, r0, r1, lsl #7
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #100]
	NEXT_C 8

op_cb_0a:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	and r3, r1, #1
	lsrs r0, r1, #1
	orr r0, r0, r1, lsl #7
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #105]
	NEXT_C 8

op_cb_0b:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	and r3, r1, #1
	lsrs r0, r1, #1
	orr r0, r0, r1, lsl #7
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #104]
	NEXT_C 8

op_cb_0c:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	and r3, r1, #1
	lsrs r0, r1, #1
	orr r0, r0, r1, lsl #7
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #109]
	NEXT_C 8

op_cb_0d:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	and r3, r1, #1
	lsrs r0, r1, #1
	orr r0, r0, r1, lsl #7
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #108]
	NEXT_C 8

op_cb_0e:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	and r3, r1, #1
	lsrs r0, r1, #1
	orr r0, r0, r1, lsl #7
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw147
	strb r0, [r3, r12]
.Lw147:
	movs r12, #0xCB
	NEXT_C 15

op_cb_0f:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	and r3, r1, #1
	lsrs r0, r1, #1
	orr r0, r0, r1, lsl #7
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #97]
	NEXT_C 8

#if ZX_NEXT_Z80_ASM_RAM < 21
op_cb_10:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #101]
	NEXT_C 8

#endif
#if ZX_NEXT_Z80_ASM_RAM < 19
op_cb_11:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #100]
	NEXT_C 8

#endif
#if ZX_NEXT_Z80_ASM_RAM < 19
op_cb_12:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #105]
	NEXT_C 8

#endif
#if ZX_NEXT_Z80_ASM_RAM < 21
op_cb_13:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #104]
	NEXT_C 8

#endif
op_cb_14:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #109]
	NEXT_C 8

op_cb_15:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #108]
	NEXT_C 8

#if ZX_NEXT_Z80_ASM_RAM < 15
op_cb_16:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw148
	strb r0, [r3, r12]
.Lw148:
	movs r12, #0xCB
	NEXT_C 15

#endif
op_cb_17:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #97]
	NEXT_C 8

op_cb_18:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	and r3, r1, #1
	ldrb r2, [r4, #96]
	lsls r2, r2, #7
	orr r0, r2, r1, lsr #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #101]
	NEXT_C 8

op_cb_19:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	and r3, r1, #1
	ldrb r2, [r4, #96]
	lsls r2, r2, #7
	orr r0, r2, r1, lsr #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #100]
	NEXT_C 8

op_cb_1a:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	and r3, r1, #1
	ldrb r2, [r4, #96]
	lsls r2, r2, #7
	orr r0, r2, r1, lsr #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #105]
	NEXT_C 8

op_cb_1b:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	and r3, r1, #1
	ldrb r2, [r4, #96]
	lsls r2, r2, #7
	orr r0, r2, r1, lsr #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #104]
	NEXT_C 8

op_cb_1c:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	and r3, r1, #1
	ldrb r2, [r4, #96]
	lsls r2, r2, #7
	orr r0, r2, r1, lsr #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #109]
	NEXT_C 8

#if ZX_NEXT_Z80_ASM_RAM < 21
op_cb_1d:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	and r3, r1, #1
	ldrb r2, [r4, #96]
	lsls r2, r2, #7
	orr r0, r2, r1, lsr #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #108]
	NEXT_C 8

#endif
op_cb_1e:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	and r3, r1, #1
	ldrb r2, [r4, #96]
	lsls r2, r2, #7
	orr r0, r2, r1, lsr #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw149
	strb r0, [r3, r12]
.Lw149:
	movs r12, #0xCB
	NEXT_C 15

op_cb_1f:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	and r3, r1, #1
	ldrb r2, [r4, #96]
	lsls r2, r2, #7
	orr r0, r2, r1, lsr #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #97]
	NEXT_C 8

op_cb_20:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #101]
	NEXT_C 8

#if ZX_NEXT_Z80_ASM_RAM < 19
op_cb_21:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #100]
	NEXT_C 8

#endif
op_cb_22:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #105]
	NEXT_C 8

#if ZX_NEXT_Z80_ASM_RAM < 19
op_cb_23:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #104]
	NEXT_C 8

#endif
op_cb_24:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #109]
	NEXT_C 8

op_cb_25:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #108]
	NEXT_C 8

op_cb_26:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw150
	strb r0, [r3, r12]
.Lw150:
	movs r12, #0xCB
	NEXT_C 15

#if ZX_NEXT_Z80_ASM_RAM < 21
op_cb_27:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #97]
	NEXT_C 8

#endif
op_cb_28:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	and r3, r1, #1
	and r0, r1, #0x80
	orr r0, r0, r1, lsr #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #101]
	NEXT_C 8

op_cb_29:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	and r3, r1, #1
	and r0, r1, #0x80
	orr r0, r0, r1, lsr #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #100]
	NEXT_C 8

op_cb_2a:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	and r3, r1, #1
	and r0, r1, #0x80
	orr r0, r0, r1, lsr #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #105]
	NEXT_C 8

op_cb_2b:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	and r3, r1, #1
	and r0, r1, #0x80
	orr r0, r0, r1, lsr #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #104]
	NEXT_C 8

op_cb_2c:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	and r3, r1, #1
	and r0, r1, #0x80
	orr r0, r0, r1, lsr #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #109]
	NEXT_C 8

op_cb_2d:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	and r3, r1, #1
	and r0, r1, #0x80
	orr r0, r0, r1, lsr #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #108]
	NEXT_C 8

op_cb_2e:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	and r3, r1, #1
	and r0, r1, #0x80
	orr r0, r0, r1, lsr #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw151
	strb r0, [r3, r12]
.Lw151:
	movs r12, #0xCB
	NEXT_C 15

op_cb_2f:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	and r3, r1, #1
	and r0, r1, #0x80
	orr r0, r0, r1, lsr #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #97]
	NEXT_C 8

op_cb_30:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	orr r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #101]
	NEXT_C 8

op_cb_31:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	orr r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #100]
	NEXT_C 8

op_cb_32:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	orr r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #105]
	NEXT_C 8

op_cb_33:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	orr r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #104]
	NEXT_C 8

op_cb_34:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	orr r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #109]
	NEXT_C 8

op_cb_35:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	orr r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #108]
	NEXT_C 8

op_cb_36:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	orr r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw152
	strb r0, [r3, r12]
.Lw152:
	movs r12, #0xCB
	NEXT_C 15

op_cb_37:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	orr r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #97]
	NEXT_C 8

op_cb_38:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	and r3, r1, #1
	lsrs r0, r1, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #101]
	NEXT_C 8

#if ZX_NEXT_Z80_ASM_RAM < 17
op_cb_39:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	and r3, r1, #1
	lsrs r0, r1, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #100]
	NEXT_C 8

#endif
#if ZX_NEXT_Z80_ASM_RAM < 21
op_cb_3a:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	and r3, r1, #1
	lsrs r0, r1, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #105]
	NEXT_C 8

#endif
op_cb_3b:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	and r3, r1, #1
	lsrs r0, r1, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #104]
	NEXT_C 8

op_cb_3c:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	and r3, r1, #1
	lsrs r0, r1, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #109]
	NEXT_C 8

op_cb_3d:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	and r3, r1, #1
	lsrs r0, r1, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r0, [r4, #108]
	NEXT_C 8

op_cb_3e:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	and r3, r1, #1
	lsrs r0, r1, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw153
	strb r0, [r3, r12]
.Lw153:
	movs r12, #0xCB
	NEXT_C 15

#if ZX_NEXT_Z80_ASM_RAM < 21
op_cb_40:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	ands r2, r1, #1
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

#endif
op_cb_41:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	ands r2, r1, #1
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_42:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	ands r2, r1, #1
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_43:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	ands r2, r1, #1
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_44:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	ands r2, r1, #1
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_45:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	ands r2, r1, #1
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_46:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	ldrb r0, [r4, #95]
	ands r2, r1, #1
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	movs r12, #0xCB
	NEXT_C 12

#if ZX_NEXT_Z80_ASM_RAM < 15
op_cb_47:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	ands r2, r1, #1
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

#endif
op_cb_48:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	ands r2, r1, #2
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_49:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	ands r2, r1, #2
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_4a:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	ands r2, r1, #2
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_4b:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	ands r2, r1, #2
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_4c:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	ands r2, r1, #2
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_4d:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	ands r2, r1, #2
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_4e:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	ldrb r0, [r4, #95]
	ands r2, r1, #2
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	movs r12, #0xCB
	NEXT_C 12

op_cb_4f:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	ands r2, r1, #2
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_50:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	ands r2, r1, #4
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_51:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	ands r2, r1, #4
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_52:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	ands r2, r1, #4
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_53:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	ands r2, r1, #4
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_54:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	ands r2, r1, #4
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_55:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	ands r2, r1, #4
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_56:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	ldrb r0, [r4, #95]
	ands r2, r1, #4
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	movs r12, #0xCB
	NEXT_C 12

op_cb_57:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	ands r2, r1, #4
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_58:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	ands r2, r1, #8
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_59:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	ands r2, r1, #8
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_5a:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	ands r2, r1, #8
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_5b:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	ands r2, r1, #8
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_5c:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	ands r2, r1, #8
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_5d:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	ands r2, r1, #8
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_5e:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	ldrb r0, [r4, #95]
	ands r2, r1, #8
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	movs r12, #0xCB
	NEXT_C 12

#if ZX_NEXT_Z80_ASM_RAM < 21
op_cb_5f:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	ands r2, r1, #8
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

#endif
op_cb_60:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	ands r2, r1, #16
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_61:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	ands r2, r1, #16
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_62:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	ands r2, r1, #16
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_63:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	ands r2, r1, #16
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_64:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	ands r2, r1, #16
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_65:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	ands r2, r1, #16
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_66:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	ldrb r0, [r4, #95]
	ands r2, r1, #16
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	movs r12, #0xCB
	NEXT_C 12

op_cb_67:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	ands r2, r1, #16
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_68:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	ands r2, r1, #32
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_69:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	ands r2, r1, #32
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_6a:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	ands r2, r1, #32
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_6b:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	ands r2, r1, #32
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_6c:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	ands r2, r1, #32
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_6d:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	ands r2, r1, #32
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_6e:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	ldrb r0, [r4, #95]
	ands r2, r1, #32
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	movs r12, #0xCB
	NEXT_C 12

op_cb_6f:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	ands r2, r1, #32
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_70:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	ands r2, r1, #64
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_71:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	ands r2, r1, #64
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_72:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	ands r2, r1, #64
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_73:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	ands r2, r1, #64
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_74:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	ands r2, r1, #64
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_75:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	ands r2, r1, #64
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_76:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	ldrb r0, [r4, #95]
	ands r2, r1, #64
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	movs r12, #0xCB
	NEXT_C 12

op_cb_77:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	ands r2, r1, #64
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

#if ZX_NEXT_Z80_ASM_RAM < 19
op_cb_78:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	ands r2, r1, #128
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

#endif
op_cb_79:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	ands r2, r1, #128
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_7a:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	ands r2, r1, #128
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_7b:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	ands r2, r1, #128
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_7c:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	ands r2, r1, #128
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

op_cb_7d:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	ands r2, r1, #128
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r1, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 8

#if ZX_NEXT_Z80_ASM_RAM < 17
op_cb_7e:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	ldrb r0, [r4, #95]
	ands r2, r1, #128
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	movs r12, #0xCB
	NEXT_C 12

#endif
op_cb_80:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	bic r1, r1, #1
	strb r1, [r4, #101]
	movs r11, #0
	NEXT_C 8

op_cb_81:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	bic r1, r1, #1
	strb r1, [r4, #100]
	movs r11, #0
	NEXT_C 8

op_cb_82:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	bic r1, r1, #1
	strb r1, [r4, #105]
	movs r11, #0
	NEXT_C 8

op_cb_83:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	bic r1, r1, #1
	strb r1, [r4, #104]
	movs r11, #0
	NEXT_C 8

op_cb_84:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	bic r1, r1, #1
	strb r1, [r4, #109]
	movs r11, #0
	NEXT_C 8

op_cb_85:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	bic r1, r1, #1
	strb r1, [r4, #108]
	movs r11, #0
	NEXT_C 8

op_cb_86:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	movs r11, #0
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	bic r1, r1, #1
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw218
	strb r1, [r3, r12]
.Lw218:
	movs r12, #0xCB
	NEXT_C 15

op_cb_87:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	bic r1, r1, #1
	strb r1, [r4, #97]
	movs r11, #0
	NEXT_C 8

op_cb_88:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	bic r1, r1, #2
	strb r1, [r4, #101]
	movs r11, #0
	NEXT_C 8

op_cb_89:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	bic r1, r1, #2
	strb r1, [r4, #100]
	movs r11, #0
	NEXT_C 8

op_cb_8a:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	bic r1, r1, #2
	strb r1, [r4, #105]
	movs r11, #0
	NEXT_C 8

op_cb_8b:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	bic r1, r1, #2
	strb r1, [r4, #104]
	movs r11, #0
	NEXT_C 8

op_cb_8c:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	bic r1, r1, #2
	strb r1, [r4, #109]
	movs r11, #0
	NEXT_C 8

op_cb_8d:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	bic r1, r1, #2
	strb r1, [r4, #108]
	movs r11, #0
	NEXT_C 8

op_cb_8e:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	movs r11, #0
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	bic r1, r1, #2
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw219
	strb r1, [r3, r12]
.Lw219:
	movs r12, #0xCB
	NEXT_C 15

op_cb_8f:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	bic r1, r1, #2
	strb r1, [r4, #97]
	movs r11, #0
	NEXT_C 8

op_cb_90:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	bic r1, r1, #4
	strb r1, [r4, #101]
	movs r11, #0
	NEXT_C 8

op_cb_91:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	bic r1, r1, #4
	strb r1, [r4, #100]
	movs r11, #0
	NEXT_C 8

op_cb_92:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	bic r1, r1, #4
	strb r1, [r4, #105]
	movs r11, #0
	NEXT_C 8

op_cb_93:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	bic r1, r1, #4
	strb r1, [r4, #104]
	movs r11, #0
	NEXT_C 8

op_cb_94:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	bic r1, r1, #4
	strb r1, [r4, #109]
	movs r11, #0
	NEXT_C 8

op_cb_95:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	bic r1, r1, #4
	strb r1, [r4, #108]
	movs r11, #0
	NEXT_C 8

op_cb_96:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	movs r11, #0
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	bic r1, r1, #4
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw220
	strb r1, [r3, r12]
.Lw220:
	movs r12, #0xCB
	NEXT_C 15

op_cb_97:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	bic r1, r1, #4
	strb r1, [r4, #97]
	movs r11, #0
	NEXT_C 8

op_cb_98:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	bic r1, r1, #8
	strb r1, [r4, #101]
	movs r11, #0
	NEXT_C 8

op_cb_99:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	bic r1, r1, #8
	strb r1, [r4, #100]
	movs r11, #0
	NEXT_C 8

op_cb_9a:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	bic r1, r1, #8
	strb r1, [r4, #105]
	movs r11, #0
	NEXT_C 8

op_cb_9b:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	bic r1, r1, #8
	strb r1, [r4, #104]
	movs r11, #0
	NEXT_C 8

op_cb_9c:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	bic r1, r1, #8
	strb r1, [r4, #109]
	movs r11, #0
	NEXT_C 8

op_cb_9d:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	bic r1, r1, #8
	strb r1, [r4, #108]
	movs r11, #0
	NEXT_C 8

op_cb_9e:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	movs r11, #0
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	bic r1, r1, #8
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw221
	strb r1, [r3, r12]
.Lw221:
	movs r12, #0xCB
	NEXT_C 15

op_cb_9f:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	bic r1, r1, #8
	strb r1, [r4, #97]
	movs r11, #0
	NEXT_C 8

op_cb_a0:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	bic r1, r1, #16
	strb r1, [r4, #101]
	movs r11, #0
	NEXT_C 8

op_cb_a1:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	bic r1, r1, #16
	strb r1, [r4, #100]
	movs r11, #0
	NEXT_C 8

op_cb_a2:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	bic r1, r1, #16
	strb r1, [r4, #105]
	movs r11, #0
	NEXT_C 8

op_cb_a3:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	bic r1, r1, #16
	strb r1, [r4, #104]
	movs r11, #0
	NEXT_C 8

op_cb_a4:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	bic r1, r1, #16
	strb r1, [r4, #109]
	movs r11, #0
	NEXT_C 8

op_cb_a5:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	bic r1, r1, #16
	strb r1, [r4, #108]
	movs r11, #0
	NEXT_C 8

op_cb_a6:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	movs r11, #0
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	bic r1, r1, #16
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw222
	strb r1, [r3, r12]
.Lw222:
	movs r12, #0xCB
	NEXT_C 15

#if ZX_NEXT_Z80_ASM_RAM < 21
op_cb_a7:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	bic r1, r1, #16
	strb r1, [r4, #97]
	movs r11, #0
	NEXT_C 8

#endif
op_cb_a8:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	bic r1, r1, #32
	strb r1, [r4, #101]
	movs r11, #0
	NEXT_C 8

op_cb_a9:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	bic r1, r1, #32
	strb r1, [r4, #100]
	movs r11, #0
	NEXT_C 8

op_cb_aa:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	bic r1, r1, #32
	strb r1, [r4, #105]
	movs r11, #0
	NEXT_C 8

op_cb_ab:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	bic r1, r1, #32
	strb r1, [r4, #104]
	movs r11, #0
	NEXT_C 8

op_cb_ac:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	bic r1, r1, #32
	strb r1, [r4, #109]
	movs r11, #0
	NEXT_C 8

op_cb_ad:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	bic r1, r1, #32
	strb r1, [r4, #108]
	movs r11, #0
	NEXT_C 8

op_cb_ae:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	movs r11, #0
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	bic r1, r1, #32
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw223
	strb r1, [r3, r12]
.Lw223:
	movs r12, #0xCB
	NEXT_C 15

op_cb_af:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	bic r1, r1, #32
	strb r1, [r4, #97]
	movs r11, #0
	NEXT_C 8

op_cb_b0:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	bic r1, r1, #64
	strb r1, [r4, #101]
	movs r11, #0
	NEXT_C 8

op_cb_b1:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	bic r1, r1, #64
	strb r1, [r4, #100]
	movs r11, #0
	NEXT_C 8

op_cb_b2:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	bic r1, r1, #64
	strb r1, [r4, #105]
	movs r11, #0
	NEXT_C 8

op_cb_b3:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	bic r1, r1, #64
	strb r1, [r4, #104]
	movs r11, #0
	NEXT_C 8

op_cb_b4:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	bic r1, r1, #64
	strb r1, [r4, #109]
	movs r11, #0
	NEXT_C 8

op_cb_b5:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	bic r1, r1, #64
	strb r1, [r4, #108]
	movs r11, #0
	NEXT_C 8

op_cb_b6:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	movs r11, #0
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	bic r1, r1, #64
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw224
	strb r1, [r3, r12]
.Lw224:
	movs r12, #0xCB
	NEXT_C 15

op_cb_b7:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	bic r1, r1, #64
	strb r1, [r4, #97]
	movs r11, #0
	NEXT_C 8

op_cb_b8:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	bic r1, r1, #128
	strb r1, [r4, #101]
	movs r11, #0
	NEXT_C 8

op_cb_b9:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	bic r1, r1, #128
	strb r1, [r4, #100]
	movs r11, #0
	NEXT_C 8

op_cb_ba:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	bic r1, r1, #128
	strb r1, [r4, #105]
	movs r11, #0
	NEXT_C 8

op_cb_bb:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	bic r1, r1, #128
	strb r1, [r4, #104]
	movs r11, #0
	NEXT_C 8

op_cb_bc:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	bic r1, r1, #128
	strb r1, [r4, #109]
	movs r11, #0
	NEXT_C 8

op_cb_bd:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	bic r1, r1, #128
	strb r1, [r4, #108]
	movs r11, #0
	NEXT_C 8

op_cb_be:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	movs r11, #0
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	bic r1, r1, #128
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw225
	strb r1, [r3, r12]
.Lw225:
	movs r12, #0xCB
	NEXT_C 15

op_cb_bf:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	bic r1, r1, #128
	strb r1, [r4, #97]
	movs r11, #0
	NEXT_C 8

op_cb_c0:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	orr r1, r1, #1
	strb r1, [r4, #101]
	movs r11, #0
	NEXT_C 8

op_cb_c1:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	orr r1, r1, #1
	strb r1, [r4, #100]
	movs r11, #0
	NEXT_C 8

op_cb_c2:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	orr r1, r1, #1
	strb r1, [r4, #105]
	movs r11, #0
	NEXT_C 8

op_cb_c3:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	orr r1, r1, #1
	strb r1, [r4, #104]
	movs r11, #0
	NEXT_C 8

op_cb_c4:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	orr r1, r1, #1
	strb r1, [r4, #109]
	movs r11, #0
	NEXT_C 8

op_cb_c5:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	orr r1, r1, #1
	strb r1, [r4, #108]
	movs r11, #0
	NEXT_C 8

op_cb_c6:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	movs r11, #0
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	orr r1, r1, #1
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw226
	strb r1, [r3, r12]
.Lw226:
	movs r12, #0xCB
	NEXT_C 15

op_cb_c7:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	orr r1, r1, #1
	strb r1, [r4, #97]
	movs r11, #0
	NEXT_C 8

op_cb_c8:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	orr r1, r1, #2
	strb r1, [r4, #101]
	movs r11, #0
	NEXT_C 8

op_cb_c9:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	orr r1, r1, #2
	strb r1, [r4, #100]
	movs r11, #0
	NEXT_C 8

op_cb_ca:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	orr r1, r1, #2
	strb r1, [r4, #105]
	movs r11, #0
	NEXT_C 8

op_cb_cb:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	orr r1, r1, #2
	strb r1, [r4, #104]
	movs r11, #0
	NEXT_C 8

op_cb_cc:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	orr r1, r1, #2
	strb r1, [r4, #109]
	movs r11, #0
	NEXT_C 8

op_cb_cd:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	orr r1, r1, #2
	strb r1, [r4, #108]
	movs r11, #0
	NEXT_C 8

op_cb_ce:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	movs r11, #0
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	orr r1, r1, #2
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw227
	strb r1, [r3, r12]
.Lw227:
	movs r12, #0xCB
	NEXT_C 15

op_cb_cf:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	orr r1, r1, #2
	strb r1, [r4, #97]
	movs r11, #0
	NEXT_C 8

op_cb_d0:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	orr r1, r1, #4
	strb r1, [r4, #101]
	movs r11, #0
	NEXT_C 8

op_cb_d1:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	orr r1, r1, #4
	strb r1, [r4, #100]
	movs r11, #0
	NEXT_C 8

op_cb_d2:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	orr r1, r1, #4
	strb r1, [r4, #105]
	movs r11, #0
	NEXT_C 8

op_cb_d3:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	orr r1, r1, #4
	strb r1, [r4, #104]
	movs r11, #0
	NEXT_C 8

op_cb_d4:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	orr r1, r1, #4
	strb r1, [r4, #109]
	movs r11, #0
	NEXT_C 8

op_cb_d5:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	orr r1, r1, #4
	strb r1, [r4, #108]
	movs r11, #0
	NEXT_C 8

op_cb_d6:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	movs r11, #0
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	orr r1, r1, #4
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw228
	strb r1, [r3, r12]
.Lw228:
	movs r12, #0xCB
	NEXT_C 15

op_cb_d7:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	orr r1, r1, #4
	strb r1, [r4, #97]
	movs r11, #0
	NEXT_C 8

op_cb_d8:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	orr r1, r1, #8
	strb r1, [r4, #101]
	movs r11, #0
	NEXT_C 8

op_cb_d9:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	orr r1, r1, #8
	strb r1, [r4, #100]
	movs r11, #0
	NEXT_C 8

op_cb_da:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	orr r1, r1, #8
	strb r1, [r4, #105]
	movs r11, #0
	NEXT_C 8

op_cb_db:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	orr r1, r1, #8
	strb r1, [r4, #104]
	movs r11, #0
	NEXT_C 8

op_cb_dc:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	orr r1, r1, #8
	strb r1, [r4, #109]
	movs r11, #0
	NEXT_C 8

op_cb_dd:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	orr r1, r1, #8
	strb r1, [r4, #108]
	movs r11, #0
	NEXT_C 8

op_cb_de:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	movs r11, #0
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	orr r1, r1, #8
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw229
	strb r1, [r3, r12]
.Lw229:
	movs r12, #0xCB
	NEXT_C 15

op_cb_df:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	orr r1, r1, #8
	strb r1, [r4, #97]
	movs r11, #0
	NEXT_C 8

op_cb_e0:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	orr r1, r1, #16
	strb r1, [r4, #101]
	movs r11, #0
	NEXT_C 8

op_cb_e1:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	orr r1, r1, #16
	strb r1, [r4, #100]
	movs r11, #0
	NEXT_C 8

op_cb_e2:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	orr r1, r1, #16
	strb r1, [r4, #105]
	movs r11, #0
	NEXT_C 8

op_cb_e3:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	orr r1, r1, #16
	strb r1, [r4, #104]
	movs r11, #0
	NEXT_C 8

op_cb_e4:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	orr r1, r1, #16
	strb r1, [r4, #109]
	movs r11, #0
	NEXT_C 8

op_cb_e5:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	orr r1, r1, #16
	strb r1, [r4, #108]
	movs r11, #0
	NEXT_C 8

op_cb_e6:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	movs r11, #0
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	orr r1, r1, #16
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw230
	strb r1, [r3, r12]
.Lw230:
	movs r12, #0xCB
	NEXT_C 15

op_cb_e7:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	orr r1, r1, #16
	strb r1, [r4, #97]
	movs r11, #0
	NEXT_C 8

op_cb_e8:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	orr r1, r1, #32
	strb r1, [r4, #101]
	movs r11, #0
	NEXT_C 8

op_cb_e9:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	orr r1, r1, #32
	strb r1, [r4, #100]
	movs r11, #0
	NEXT_C 8

op_cb_ea:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	orr r1, r1, #32
	strb r1, [r4, #105]
	movs r11, #0
	NEXT_C 8

op_cb_eb:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	orr r1, r1, #32
	strb r1, [r4, #104]
	movs r11, #0
	NEXT_C 8

op_cb_ec:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	orr r1, r1, #32
	strb r1, [r4, #109]
	movs r11, #0
	NEXT_C 8

op_cb_ed:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	orr r1, r1, #32
	strb r1, [r4, #108]
	movs r11, #0
	NEXT_C 8

op_cb_ee:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	movs r11, #0
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	orr r1, r1, #32
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw231
	strb r1, [r3, r12]
.Lw231:
	movs r12, #0xCB
	NEXT_C 15

op_cb_ef:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	orr r1, r1, #32
	strb r1, [r4, #97]
	movs r11, #0
	NEXT_C 8

op_cb_f0:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	orr r1, r1, #64
	strb r1, [r4, #101]
	movs r11, #0
	NEXT_C 8

op_cb_f1:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	orr r1, r1, #64
	strb r1, [r4, #100]
	movs r11, #0
	NEXT_C 8

op_cb_f2:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	orr r1, r1, #64
	strb r1, [r4, #105]
	movs r11, #0
	NEXT_C 8

op_cb_f3:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	orr r1, r1, #64
	strb r1, [r4, #104]
	movs r11, #0
	NEXT_C 8

op_cb_f4:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	orr r1, r1, #64
	strb r1, [r4, #109]
	movs r11, #0
	NEXT_C 8

op_cb_f5:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	orr r1, r1, #64
	strb r1, [r4, #108]
	movs r11, #0
	NEXT_C 8

op_cb_f6:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	movs r11, #0
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	orr r1, r1, #64
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw232
	strb r1, [r3, r12]
.Lw232:
	movs r12, #0xCB
	NEXT_C 15

op_cb_f7:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	orr r1, r1, #64
	strb r1, [r4, #97]
	movs r11, #0
	NEXT_C 8

op_cb_f8:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #101]
	orr r1, r1, #128
	strb r1, [r4, #101]
	movs r11, #0
	NEXT_C 8

op_cb_f9:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #100]
	orr r1, r1, #128
	strb r1, [r4, #100]
	movs r11, #0
	NEXT_C 8

op_cb_fa:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #105]
	orr r1, r1, #128
	strb r1, [r4, #105]
	movs r11, #0
	NEXT_C 8

op_cb_fb:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #104]
	orr r1, r1, #128
	strb r1, [r4, #104]
	movs r11, #0
	NEXT_C 8

op_cb_fc:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #109]
	orr r1, r1, #128
	strb r1, [r4, #109]
	movs r11, #0
	NEXT_C 8

op_cb_fd:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #108]
	orr r1, r1, #128
	strb r1, [r4, #108]
	movs r11, #0
	NEXT_C 8

op_cb_fe:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	movs r11, #0
	ldrh r12, [r4, #108]
	lsrs r3, r12, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, r12]
	orr r1, r1, #128
	lsrs r3, r12, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw233
	strb r1, [r3, r12]
.Lw233:
	movs r12, #0xCB
	NEXT_C 15

op_cb_ff:
	adds r9, #1
	strb r0, [r4, #81]
	adds r6, #2
	uxth r6, r6
	ldrb r1, [r4, #97]
	orr r1, r1, #128
	strb r1, [r4, #97]
	movs r11, #0
	NEXT_C 8

op_ed_a8:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	subs r1, #1
	strh r1, [r4, #108]
	ldrh r1, [r4, #104]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw237
	strb r0, [r3, r1]
.Lw237:
	subs r1, #1
	strh r1, [r4, #104]
	ldrb r1, [r4, #97]
	add r0, r0, r1
	ldrh r1, [r4, #100]
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #100]
	ldrb r2, [r4, #96]
	and r2, r2, #193
	cmp r1, #0
	it ne
	orrne r2, r2, #4
	and r3, r0, #2
	orr r2, r2, r3, lsl #4
	and r3, r0, #8
	orr r11, r2, r3
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 16

#if ZX_NEXT_Z80_ASM_RAM < 21
op_ed_b8:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	subs r1, #1
	strh r1, [r4, #108]
	ldrh r1, [r4, #104]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw241
	strb r0, [r3, r1]
.Lw241:
	subs r1, #1
	strh r1, [r4, #104]
	ldrb r1, [r4, #97]
	add r0, r0, r1
	ldrh r1, [r4, #100]
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #100]
	ldrb r2, [r4, #96]
	and r2, r2, #193
	cbz r1, .Lld240
	lsrs r3, r6, #8
	and r3, r3, #40
	orr r2, r2, r3
	orr r11, r2, #4
	strb r11, [r4, #96]
	adds r3, r6, #1
	strh r3, [r4, #94]
	movs r12, #0xED
	NEXT_C 21
.Lld240:
	and r3, r0, #2
	orr r2, r2, r3, lsl #4
	and r3, r0, #8
	orr r11, r2, r3
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 16

#endif
op_ed_a1:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	strh r1, [r4, #108]
	ldrb r1, [r4, #97]
	sub r2, r1, r0
	uxtb r2, r2
	eor r3, r1, r0
	eor r3, r3, r2
	and r3, r3, #16
	sub r0, r2, r3, lsr #4
	uxtb r0, r0
	and r11, r2, #128
	orr r11, r11, r3
	cmp r2, #0
	it eq
	orreq r11, r11, #64
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r11, r3
	orr r11, r11, #2
	ldrh r1, [r4, #100]
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #100]
	cmp r1, #0
	it ne
	orrne r11, r11, #4
	and r3, r0, #2
	orr r11, r11, r3, lsl #4
	and r3, r0, #8
	orr r11, r11, r3
	strb r11, [r4, #96]
	ldrh r3, [r4, #94]
	adds r3, #1
	strh r3, [r4, #94]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 16

op_ed_a9:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	subs r1, #1
	strh r1, [r4, #108]
	ldrb r1, [r4, #97]
	sub r2, r1, r0
	uxtb r2, r2
	eor r3, r1, r0
	eor r3, r3, r2
	and r3, r3, #16
	sub r0, r2, r3, lsr #4
	uxtb r0, r0
	and r11, r2, #128
	orr r11, r11, r3
	cmp r2, #0
	it eq
	orreq r11, r11, #64
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r11, r3
	orr r11, r11, #2
	ldrh r1, [r4, #100]
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #100]
	cmp r1, #0
	it ne
	orrne r11, r11, #4
	and r3, r0, #2
	orr r11, r11, r3, lsl #4
	and r3, r0, #8
	orr r11, r11, r3
	strb r11, [r4, #96]
	ldrh r3, [r4, #94]
	subs r3, #1
	strh r3, [r4, #94]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 16

op_ed_b1:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	strh r1, [r4, #108]
	ldrb r1, [r4, #97]
	sub r2, r1, r0
	uxtb r2, r2
	eor r3, r1, r0
	eor r3, r3, r2
	and r3, r3, #16
	sub r0, r2, r3, lsr #4
	uxtb r0, r0
	and r11, r2, #128
	orr r11, r11, r3
	cmp r2, #0
	it eq
	orreq r11, r11, #64
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r11, r3
	orr r11, r11, #2
	ldrh r1, [r4, #100]
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #100]
	cmp r1, #0
	it ne
	orrne r11, r11, #4
	cbz r2, .Lcp244
	cbz r1, .Lcp244
	lsrs r3, r6, #8
	and r3, r3, #40
	orr r11, r11, r3
	strb r11, [r4, #96]
	adds r3, r6, #1
	strh r3, [r4, #94]
	movs r12, #0xED
	NEXT_C 21
.Lcp244:
	and r3, r0, #2
	orr r11, r11, r3, lsl #4
	and r3, r0, #8
	orr r11, r11, r3
	strb r11, [r4, #96]
	ldrh r3, [r4, #94]
	adds r3, #1
	strh r3, [r4, #94]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 16

op_ed_b9:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #108]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	subs r1, #1
	strh r1, [r4, #108]
	ldrb r1, [r4, #97]
	sub r2, r1, r0
	uxtb r2, r2
	eor r3, r1, r0
	eor r3, r3, r2
	and r3, r3, #16
	sub r0, r2, r3, lsr #4
	uxtb r0, r0
	and r11, r2, #128
	orr r11, r11, r3
	cmp r2, #0
	it eq
	orreq r11, r11, #64
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r11, r3
	orr r11, r11, #2
	ldrh r1, [r4, #100]
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #100]
	cmp r1, #0
	it ne
	orrne r11, r11, #4
	cbz r2, .Lcp245
	cbz r1, .Lcp245
	lsrs r3, r6, #8
	and r3, r3, #40
	orr r11, r11, r3
	strb r11, [r4, #96]
	adds r3, r6, #1
	strh r3, [r4, #94]
	movs r12, #0xED
	NEXT_C 21
.Lcp245:
	and r3, r0, #2
	orr r11, r11, r3, lsl #4
	and r3, r0, #8
	orr r11, r11, r3
	strb r11, [r4, #96]
	ldrh r3, [r4, #94]
	subs r3, #1
	strh r3, [r4, #94]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 16

op_ed_44:
	adds r9, #1
	strb r0, [r4, #81]
	ldrb r0, [r4, #97]
	rsbs r1, r0, #0
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r11, r2, #4
	eor r2, r0, r1
	and r2, r2, #16
	orr r11, r11, r2
	cmp r1, #0x80
	it eq
	orreq r11, r11, #4
	cmp r0, #0
	it ne
	orrne r11, r11, #1
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 8

op_ed_46:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	movs r0, #0
	strb r0, [r4, #115]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 8

op_ed_56:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	movs r0, #1
	strb r0, [r4, #115]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 8

op_ed_5e:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	movs r0, #2
	strb r0, [r4, #115]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 8

op_ed_4a:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #100]
	ldrh r0, [r4, #108]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r3, r0, r1
	add r3, r3, r2
	lsrs r2, r3, #8
	and r11, r2, #168
	uxth r2, r3
	cmp r2, #0
	it eq
	orreq r11, r11, #64
	eor r2, r0, r1
	eor r2, r2, r3
	lsrs r2, r2, #8
	and r2, r2, #16
	orr r11, r11, r2
	ubfx r2, r3, #16, #1
	orr r11, r11, r2
	mvn r2, r1
	eor r2, r2, r0
	eor r1, r0, r3
	and r2, r2, r1
	lsrs r2, r2, #13
	and r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r0, #1
	strh r0, [r4, #94]
	strh r3, [r4, #108]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 15

#if ZX_NEXT_Z80_ASM_RAM < 15
op_ed_42:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #100]
	ldrh r0, [r4, #108]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r3, r0, r1
	sub r3, r3, r2
	lsrs r2, r3, #8
	and r11, r2, #168
	uxth r2, r3
	cmp r2, #0
	it eq
	orreq r11, r11, #64
	eor r2, r0, r1
	eor r2, r2, r3
	lsrs r2, r2, #8
	and r2, r2, #16
	orr r11, r11, r2
	ubfx r2, r3, #16, #1
	orr r11, r11, r2
	eor r2, r0, r1
	eor r1, r0, r3
	and r2, r2, r1
	lsrs r2, r2, #13
	and r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r0, #1
	strh r0, [r4, #94]
	strh r3, [r4, #108]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 15

#endif
op_ed_5a:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #104]
	ldrh r0, [r4, #108]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r3, r0, r1
	add r3, r3, r2
	lsrs r2, r3, #8
	and r11, r2, #168
	uxth r2, r3
	cmp r2, #0
	it eq
	orreq r11, r11, #64
	eor r2, r0, r1
	eor r2, r2, r3
	lsrs r2, r2, #8
	and r2, r2, #16
	orr r11, r11, r2
	ubfx r2, r3, #16, #1
	orr r11, r11, r2
	mvn r2, r1
	eor r2, r2, r0
	eor r1, r0, r3
	and r2, r2, r1
	lsrs r2, r2, #13
	and r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r0, #1
	strh r0, [r4, #94]
	strh r3, [r4, #108]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 15

op_ed_6a:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #108]
	ldrh r0, [r4, #108]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r3, r0, r1
	add r3, r3, r2
	lsrs r2, r3, #8
	and r11, r2, #168
	uxth r2, r3
	cmp r2, #0
	it eq
	orreq r11, r11, #64
	eor r2, r0, r1
	eor r2, r2, r3
	lsrs r2, r2, #8
	and r2, r2, #16
	orr r11, r11, r2
	ubfx r2, r3, #16, #1
	orr r11, r11, r2
	mvn r2, r1
	eor r2, r2, r0
	eor r1, r0, r3
	and r2, r2, r1
	lsrs r2, r2, #13
	and r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r0, #1
	strh r0, [r4, #94]
	strh r3, [r4, #108]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 15

op_ed_62:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #108]
	ldrh r0, [r4, #108]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r3, r0, r1
	sub r3, r3, r2
	lsrs r2, r3, #8
	and r11, r2, #168
	uxth r2, r3
	cmp r2, #0
	it eq
	orreq r11, r11, #64
	eor r2, r0, r1
	eor r2, r2, r3
	lsrs r2, r2, #8
	and r2, r2, #16
	orr r11, r11, r2
	ubfx r2, r3, #16, #1
	orr r11, r11, r2
	eor r2, r0, r1
	eor r1, r0, r3
	and r2, r2, r1
	lsrs r2, r2, #13
	and r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r0, #1
	strh r0, [r4, #94]
	strh r3, [r4, #108]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 15

op_ed_7a:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #90]
	ldrh r0, [r4, #108]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r3, r0, r1
	add r3, r3, r2
	lsrs r2, r3, #8
	and r11, r2, #168
	uxth r2, r3
	cmp r2, #0
	it eq
	orreq r11, r11, #64
	eor r2, r0, r1
	eor r2, r2, r3
	lsrs r2, r2, #8
	and r2, r2, #16
	orr r11, r11, r2
	ubfx r2, r3, #16, #1
	orr r11, r11, r2
	mvn r2, r1
	eor r2, r2, r0
	eor r1, r0, r3
	and r2, r2, r1
	lsrs r2, r2, #13
	and r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r0, #1
	strh r0, [r4, #94]
	strh r3, [r4, #108]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 15

op_ed_72:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #90]
	ldrh r0, [r4, #108]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r3, r0, r1
	sub r3, r3, r2
	lsrs r2, r3, #8
	and r11, r2, #168
	uxth r2, r3
	cmp r2, #0
	it eq
	orreq r11, r11, #64
	eor r2, r0, r1
	eor r2, r2, r3
	lsrs r2, r2, #8
	and r2, r2, #16
	orr r11, r11, r2
	ubfx r2, r3, #16, #1
	orr r11, r11, r2
	eor r2, r0, r1
	eor r1, r0, r3
	and r2, r2, r1
	lsrs r2, r2, #13
	and r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r0, #1
	strh r0, [r4, #94]
	strh r3, [r4, #108]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 15

#if ZX_NEXT_Z80_ASM_RAM < 17
op_ed_43:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1572864
	bcs .Lfw246
	add r1, r2, r6
	ldrh r0, [r1, #2]
	b .Lfe247
.Lfw246:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe247:
	adds r1, r0, #1
	strh r1, [r4, #94]
	mov r12, r0
	ldrh r0, [r4, #100]
	mov r2, r12
	lsrs r3, r2, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw248
	strb r0, [r3, r2]
.Lw248:
	adds r1, r2, #1
	uxth r1, r1
	lsrs r0, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw249
	strb r0, [r3, r1]
.Lw249:
	adds r6, #4
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 20

#endif
#if ZX_NEXT_Z80_ASM_RAM < 17
op_ed_53:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1572864
	bcs .Lfw252
	add r1, r2, r6
	ldrh r0, [r1, #2]
	b .Lfe253
.Lfw252:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe253:
	adds r1, r0, #1
	strh r1, [r4, #94]
	mov r12, r0
	ldrh r0, [r4, #104]
	mov r2, r12
	lsrs r3, r2, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw254
	strb r0, [r3, r2]
.Lw254:
	adds r1, r2, #1
	uxth r1, r1
	lsrs r0, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw255
	strb r0, [r3, r1]
.Lw255:
	adds r6, #4
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 20

#endif
#if ZX_NEXT_Z80_ASM_RAM < 15
op_ed_5b:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1572864
	bcs .Lfw256
	add r1, r2, r6
	ldrh r0, [r1, #2]
	b .Lfe257
.Lfw256:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe257:
	adds r1, r0, #1
	strh r1, [r4, #94]
	mov r2, r0
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r2]
	adds r1, r2, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
	strh r0, [r4, #104]
	adds r6, #4
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 20

#endif
op_ed_63:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1572864
	bcs .Lfw258
	add r1, r2, r6
	ldrh r0, [r1, #2]
	b .Lfe259
.Lfw258:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe259:
	adds r1, r0, #1
	strh r1, [r4, #94]
	mov r12, r0
	ldrh r0, [r4, #108]
	mov r2, r12
	lsrs r3, r2, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw260
	strb r0, [r3, r2]
.Lw260:
	adds r1, r2, #1
	uxth r1, r1
	lsrs r0, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw261
	strb r0, [r3, r1]
.Lw261:
	adds r6, #4
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 20

op_ed_6b:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1572864
	bcs .Lfw262
	add r1, r2, r6
	ldrh r0, [r1, #2]
	b .Lfe263
.Lfw262:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe263:
	adds r1, r0, #1
	strh r1, [r4, #94]
	mov r2, r0
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r2]
	adds r1, r2, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
	strh r0, [r4, #108]
	adds r6, #4
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 20

#if ZX_NEXT_Z80_ASM_RAM < 19
op_ed_73:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1572864
	bcs .Lfw264
	add r1, r2, r6
	ldrh r0, [r1, #2]
	b .Lfe265
.Lfw264:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe265:
	adds r1, r0, #1
	strh r1, [r4, #94]
	mov r12, r0
	ldrh r0, [r4, #90]
	mov r2, r12
	lsrs r3, r2, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw266
	strb r0, [r3, r2]
.Lw266:
	adds r1, r2, #1
	uxth r1, r1
	lsrs r0, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw267
	strb r0, [r3, r1]
.Lw267:
	adds r6, #4
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 20

#endif
#if ZX_NEXT_Z80_ASM_RAM < 19
op_ed_7b:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1572864
	bcs .Lfw268
	add r1, r2, r6
	ldrh r0, [r1, #2]
	b .Lfe269
.Lfw268:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe269:
	adds r1, r0, #1
	strh r1, [r4, #94]
	mov r2, r0
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r2]
	adds r1, r2, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
	strh r0, [r4, #90]
	adds r6, #4
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 20

#endif
op_ed_57:
	adds r9, #1
	strb r0, [r4, #81]
	ldrb r0, [r4, #113]
	strb r0, [r4, #97]
	add r1, r10, r0
	ldrb r1, [r1, #1024]
	bic r11, r1, #4
	ldrb r1, [r4, #119]
	orr r11, r11, r1, lsl #2
	ldrb r1, [r4, #96]
	and r1, r1, #1
	orr r11, r11, r1
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 9

#if ZX_NEXT_Z80_ASM_RAM < 17
op_ed_5f:
	adds r9, #1
	strb r0, [r4, #81]
	and r0, r9, #127
	ldrb r1, [r4, #114]
	and r1, r1, #128
	orr r0, r0, r1
	strb r0, [r4, #97]
	add r1, r10, r0
	ldrb r1, [r1, #1024]
	bic r11, r1, #4
	ldrb r1, [r4, #119]
	orr r11, r11, r1, lsl #2
	ldrb r1, [r4, #96]
	and r1, r1, #1
	orr r11, r11, r1
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	NEXT_C 9

#endif
op_ed_41:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	adds r6, #2
	uxth r6, r6
	ldrh r1, [r4, #100]
	adds r0, r1, #1
	strh r0, [r4, #94]
	ldrb r2, [r4, #101]
	push {r1, r2}
	movs r12, #0xED
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #80]
	strh r6, [r4, #88]
	ldr r0, [r4, #4]
	subs r0, r0, r7
	str r0, [r4, #0]
	strb r9, [r4, #112]
	strb r11, [r4, #120]
	pop {r1, r2}
	mov r0, r5
	ldr r3, [r4, #32]
	blx r3
	RELOAD
	movs r12, #0xED
	ldrb r1, [r4, #116]
	cbnz r1, .Lie271
	ldr r1, [r5, #68]
	cbnz r1, .Lio270
.Lie271:
	subs r7, #12
	ldr pc, [r10, #-4]
.Lio270:
	NEXT_C 12

op_ed_49:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	adds r6, #2
	uxth r6, r6
	ldrh r1, [r4, #100]
	adds r0, r1, #1
	strh r0, [r4, #94]
	ldrb r2, [r4, #100]
	push {r1, r2}
	movs r12, #0xED
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #80]
	strh r6, [r4, #88]
	ldr r0, [r4, #4]
	subs r0, r0, r7
	str r0, [r4, #0]
	strb r9, [r4, #112]
	strb r11, [r4, #120]
	pop {r1, r2}
	mov r0, r5
	ldr r3, [r4, #32]
	blx r3
	RELOAD
	movs r12, #0xED
	ldrb r1, [r4, #116]
	cbnz r1, .Lie273
	ldr r1, [r5, #68]
	cbnz r1, .Lio272
.Lie273:
	subs r7, #12
	ldr pc, [r10, #-4]
.Lio272:
	NEXT_C 12

op_ed_51:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	adds r6, #2
	uxth r6, r6
	ldrh r1, [r4, #100]
	adds r0, r1, #1
	strh r0, [r4, #94]
	ldrb r2, [r4, #105]
	push {r1, r2}
	movs r12, #0xED
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #80]
	strh r6, [r4, #88]
	ldr r0, [r4, #4]
	subs r0, r0, r7
	str r0, [r4, #0]
	strb r9, [r4, #112]
	strb r11, [r4, #120]
	pop {r1, r2}
	mov r0, r5
	ldr r3, [r4, #32]
	blx r3
	RELOAD
	movs r12, #0xED
	ldrb r1, [r4, #116]
	cbnz r1, .Lie275
	ldr r1, [r5, #68]
	cbnz r1, .Lio274
.Lie275:
	subs r7, #12
	ldr pc, [r10, #-4]
.Lio274:
	NEXT_C 12

op_ed_59:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	adds r6, #2
	uxth r6, r6
	ldrh r1, [r4, #100]
	adds r0, r1, #1
	strh r0, [r4, #94]
	ldrb r2, [r4, #104]
	push {r1, r2}
	movs r12, #0xED
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #80]
	strh r6, [r4, #88]
	ldr r0, [r4, #4]
	subs r0, r0, r7
	str r0, [r4, #0]
	strb r9, [r4, #112]
	strb r11, [r4, #120]
	pop {r1, r2}
	mov r0, r5
	ldr r3, [r4, #32]
	blx r3
	RELOAD
	movs r12, #0xED
	ldrb r1, [r4, #116]
	cbnz r1, .Lie277
	ldr r1, [r5, #68]
	cbnz r1, .Lio276
.Lie277:
	subs r7, #12
	ldr pc, [r10, #-4]
.Lio276:
	NEXT_C 12

op_ed_61:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	adds r6, #2
	uxth r6, r6
	ldrh r1, [r4, #100]
	adds r0, r1, #1
	strh r0, [r4, #94]
	ldrb r2, [r4, #109]
	push {r1, r2}
	movs r12, #0xED
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #80]
	strh r6, [r4, #88]
	ldr r0, [r4, #4]
	subs r0, r0, r7
	str r0, [r4, #0]
	strb r9, [r4, #112]
	strb r11, [r4, #120]
	pop {r1, r2}
	mov r0, r5
	ldr r3, [r4, #32]
	blx r3
	RELOAD
	movs r12, #0xED
	ldrb r1, [r4, #116]
	cbnz r1, .Lie279
	ldr r1, [r5, #68]
	cbnz r1, .Lio278
.Lie279:
	subs r7, #12
	ldr pc, [r10, #-4]
.Lio278:
	NEXT_C 12

op_ed_69:
	adds r9, #1
	strb r0, [r4, #81]
	movs r11, #0
	adds r6, #2
	uxth r6, r6
	ldrh r1, [r4, #100]
	adds r0, r1, #1
	strh r0, [r4, #94]
	ldrb r2, [r4, #108]
	push {r1, r2}
	movs r12, #0xED
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #80]
	strh r6, [r4, #88]
	ldr r0, [r4, #4]
	subs r0, r0, r7
	str r0, [r4, #0]
	strb r9, [r4, #112]
	strb r11, [r4, #120]
	pop {r1, r2}
	mov r0, r5
	ldr r3, [r4, #32]
	blx r3
	RELOAD
	movs r12, #0xED
	ldrb r1, [r4, #116]
	cbnz r1, .Lie281
	ldr r1, [r5, #68]
	cbnz r1, .Lio280
.Lie281:
	subs r7, #12
	ldr pc, [r10, #-4]
.Lio280:
	NEXT_C 12

op_ed_40:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #100]
	adds r0, r1, #1
	strh r0, [r4, #94]
	push {r1, r2}
	movs r12, #0xED
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #80]
	strh r6, [r4, #88]
	ldr r0, [r4, #4]
	subs r0, r0, r7
	str r0, [r4, #0]
	strb r9, [r4, #112]
	strb r11, [r4, #120]
	pop {r1, r2}
	mov r0, r5
	ldr r3, [r4, #28]
	blx r3
	RELOAD
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	ldrb r1, [r4, #96]
	and r1, r1, #1
	orr r11, r2, r1
	strb r11, [r4, #96]
	strb r0, [r4, #101]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	ldrb r1, [r4, #116]
	cbnz r1, .Lie285
	ldr r1, [r5, #68]
	cbnz r1, .Lio284
.Lie285:
	subs r7, #12
	ldr pc, [r10, #-4]
.Lio284:
	NEXT_C 12

op_ed_48:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #100]
	adds r0, r1, #1
	strh r0, [r4, #94]
	push {r1, r2}
	movs r12, #0xED
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #80]
	strh r6, [r4, #88]
	ldr r0, [r4, #4]
	subs r0, r0, r7
	str r0, [r4, #0]
	strb r9, [r4, #112]
	strb r11, [r4, #120]
	pop {r1, r2}
	mov r0, r5
	ldr r3, [r4, #28]
	blx r3
	RELOAD
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	ldrb r1, [r4, #96]
	and r1, r1, #1
	orr r11, r2, r1
	strb r11, [r4, #96]
	strb r0, [r4, #100]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	ldrb r1, [r4, #116]
	cbnz r1, .Lie287
	ldr r1, [r5, #68]
	cbnz r1, .Lio286
.Lie287:
	subs r7, #12
	ldr pc, [r10, #-4]
.Lio286:
	NEXT_C 12

op_ed_58:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #100]
	adds r0, r1, #1
	strh r0, [r4, #94]
	push {r1, r2}
	movs r12, #0xED
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #80]
	strh r6, [r4, #88]
	ldr r0, [r4, #4]
	subs r0, r0, r7
	str r0, [r4, #0]
	strb r9, [r4, #112]
	strb r11, [r4, #120]
	pop {r1, r2}
	mov r0, r5
	ldr r3, [r4, #28]
	blx r3
	RELOAD
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	ldrb r1, [r4, #96]
	and r1, r1, #1
	orr r11, r2, r1
	strb r11, [r4, #96]
	strb r0, [r4, #104]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	ldrb r1, [r4, #116]
	cbnz r1, .Lie291
	ldr r1, [r5, #68]
	cbnz r1, .Lio290
.Lie291:
	subs r7, #12
	ldr pc, [r10, #-4]
.Lio290:
	NEXT_C 12

#if ZX_NEXT_Z80_ASM_RAM < 17
op_ed_60:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #100]
	adds r0, r1, #1
	strh r0, [r4, #94]
	push {r1, r2}
	movs r12, #0xED
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #80]
	strh r6, [r4, #88]
	ldr r0, [r4, #4]
	subs r0, r0, r7
	str r0, [r4, #0]
	strb r9, [r4, #112]
	strb r11, [r4, #120]
	pop {r1, r2}
	mov r0, r5
	ldr r3, [r4, #28]
	blx r3
	RELOAD
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	ldrb r1, [r4, #96]
	and r1, r1, #1
	orr r11, r2, r1
	strb r11, [r4, #96]
	strb r0, [r4, #109]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	ldrb r1, [r4, #116]
	cbnz r1, .Lie293
	ldr r1, [r5, #68]
	cbnz r1, .Lio292
.Lie293:
	subs r7, #12
	ldr pc, [r10, #-4]
.Lio292:
	NEXT_C 12

#endif
#if ZX_NEXT_Z80_ASM_RAM < 17
op_ed_68:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #100]
	adds r0, r1, #1
	strh r0, [r4, #94]
	push {r1, r2}
	movs r12, #0xED
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #80]
	strh r6, [r4, #88]
	ldr r0, [r4, #4]
	subs r0, r0, r7
	str r0, [r4, #0]
	strb r9, [r4, #112]
	strb r11, [r4, #120]
	pop {r1, r2}
	mov r0, r5
	ldr r3, [r4, #28]
	blx r3
	RELOAD
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	ldrb r1, [r4, #96]
	and r1, r1, #1
	orr r11, r2, r1
	strb r11, [r4, #96]
	strb r0, [r4, #108]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	ldrb r1, [r4, #116]
	cbnz r1, .Lie295
	ldr r1, [r5, #68]
	cbnz r1, .Lio294
.Lie295:
	subs r7, #12
	ldr pc, [r10, #-4]
.Lio294:
	NEXT_C 12

#endif
op_ed_70:
	adds r9, #1
	strb r0, [r4, #81]
	ldrh r1, [r4, #100]
	adds r0, r1, #1
	strh r0, [r4, #94]
	push {r1, r2}
	movs r12, #0xED
	ldr r0, [r4, #L_ON]
	orr r0, r0, #2
	str r0, [r4, #L_ON]
	strb r12, [r4, #80]
	strh r6, [r4, #88]
	ldr r0, [r4, #4]
	subs r0, r0, r7
	str r0, [r4, #0]
	strb r9, [r4, #112]
	strb r11, [r4, #120]
	pop {r1, r2}
	mov r0, r5
	ldr r3, [r4, #28]
	blx r3
	RELOAD
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	ldrb r1, [r4, #96]
	and r1, r1, #1
	orr r11, r2, r1
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	movs r12, #0xED
	ldrb r1, [r4, #116]
	cbnz r1, .Lie299
	ldr r1, [r5, #68]
	cbnz r1, .Lio298
.Lie299:
	subs r7, #12
	ldr pc, [r10, #-4]
.Lio298:
	NEXT_C 12

op_xy_00:
	movs r11, #0
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_41:
	movs r11, #0
	ldrb r0, [r4, #100]
	strb r0, [r4, #101]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_42:
	movs r11, #0
	ldrb r0, [r4, #105]
	strb r0, [r4, #101]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_43:
	movs r11, #0
	ldrb r0, [r4, #104]
	strb r0, [r4, #101]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_44:
	movs r11, #0
	ldrb r0, [r4, #93]
	strb r0, [r4, #101]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_45:
	movs r11, #0
	ldrb r0, [r4, #92]
	strb r0, [r4, #101]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_47:
	movs r11, #0
	ldrb r0, [r4, #97]
	strb r0, [r4, #101]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_48:
	movs r11, #0
	ldrb r0, [r4, #101]
	strb r0, [r4, #100]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_4a:
	movs r11, #0
	ldrb r0, [r4, #105]
	strb r0, [r4, #100]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_4b:
	movs r11, #0
	ldrb r0, [r4, #104]
	strb r0, [r4, #100]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_4c:
	movs r11, #0
	ldrb r0, [r4, #93]
	strb r0, [r4, #100]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_4d:
	movs r11, #0
	ldrb r0, [r4, #92]
	strb r0, [r4, #100]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_4f:
	movs r11, #0
	ldrb r0, [r4, #97]
	strb r0, [r4, #100]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_50:
	movs r11, #0
	ldrb r0, [r4, #101]
	strb r0, [r4, #105]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_51:
	movs r11, #0
	ldrb r0, [r4, #100]
	strb r0, [r4, #105]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_53:
	movs r11, #0
	ldrb r0, [r4, #104]
	strb r0, [r4, #105]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_54:
	movs r11, #0
	ldrb r0, [r4, #93]
	strb r0, [r4, #105]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_55:
	movs r11, #0
	ldrb r0, [r4, #92]
	strb r0, [r4, #105]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_57:
	movs r11, #0
	ldrb r0, [r4, #97]
	strb r0, [r4, #105]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_58:
	movs r11, #0
	ldrb r0, [r4, #101]
	strb r0, [r4, #104]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_59:
	movs r11, #0
	ldrb r0, [r4, #100]
	strb r0, [r4, #104]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_5a:
	movs r11, #0
	ldrb r0, [r4, #105]
	strb r0, [r4, #104]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

#if ZX_NEXT_Z80_ASM_RAM < 21
op_xy_5c:
	movs r11, #0
	ldrb r0, [r4, #93]
	strb r0, [r4, #104]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

#endif
op_xy_5d:
	movs r11, #0
	ldrb r0, [r4, #92]
	strb r0, [r4, #104]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_5f:
	movs r11, #0
	ldrb r0, [r4, #97]
	strb r0, [r4, #104]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_60:
	movs r11, #0
	ldrb r0, [r4, #101]
	strb r0, [r4, #93]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_61:
	movs r11, #0
	ldrb r0, [r4, #100]
	strb r0, [r4, #93]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_62:
	movs r11, #0
	ldrb r0, [r4, #105]
	strb r0, [r4, #93]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_63:
	movs r11, #0
	ldrb r0, [r4, #104]
	strb r0, [r4, #93]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_65:
	movs r11, #0
	ldrb r0, [r4, #92]
	strb r0, [r4, #93]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_67:
	movs r11, #0
	ldrb r0, [r4, #97]
	strb r0, [r4, #93]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_68:
	movs r11, #0
	ldrb r0, [r4, #101]
	strb r0, [r4, #92]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_69:
	movs r11, #0
	ldrb r0, [r4, #100]
	strb r0, [r4, #92]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_6a:
	movs r11, #0
	ldrb r0, [r4, #105]
	strb r0, [r4, #92]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_6b:
	movs r11, #0
	ldrb r0, [r4, #104]
	strb r0, [r4, #92]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_6c:
	movs r11, #0
	ldrb r0, [r4, #93]
	strb r0, [r4, #92]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_6f:
	movs r11, #0
	ldrb r0, [r4, #97]
	strb r0, [r4, #92]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_78:
	movs r11, #0
	ldrb r0, [r4, #101]
	strb r0, [r4, #97]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_79:
	movs r11, #0
	ldrb r0, [r4, #100]
	strb r0, [r4, #97]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_7a:
	movs r11, #0
	ldrb r0, [r4, #105]
	strb r0, [r4, #97]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_7b:
	movs r11, #0
	ldrb r0, [r4, #104]
	strb r0, [r4, #97]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_7c:
	movs r11, #0
	ldrb r0, [r4, #93]
	strb r0, [r4, #97]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_7d:
	movs r11, #0
	ldrb r0, [r4, #92]
	strb r0, [r4, #97]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_06:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #101]
	adds r6, #3
	uxth r6, r6
	NEXT_C 7

op_xy_04:
	ldrb r0, [r4, #101]
	adds r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1280]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #101]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_05:
	ldrb r0, [r4, #101]
	subs r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1536]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #101]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_0e:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #100]
	adds r6, #3
	uxth r6, r6
	NEXT_C 7

op_xy_0c:
	ldrb r0, [r4, #100]
	adds r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1280]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #100]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_0d:
	ldrb r0, [r4, #100]
	subs r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1536]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #100]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_16:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #105]
	adds r6, #3
	uxth r6, r6
	NEXT_C 7

op_xy_14:
	ldrb r0, [r4, #105]
	adds r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1280]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #105]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_15:
	ldrb r0, [r4, #105]
	subs r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1536]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #105]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_1e:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #104]
	adds r6, #3
	uxth r6, r6
	NEXT_C 7

op_xy_1c:
	ldrb r0, [r4, #104]
	adds r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1280]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #104]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_1d:
	ldrb r0, [r4, #104]
	subs r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1536]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #104]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_26:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #93]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #3
	uxth r6, r6
	NEXT_C 7

op_xy_24:
	ldrb r0, [r4, #93]
	adds r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1280]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #93]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

#if ZX_NEXT_Z80_ASM_RAM < 15
op_xy_25:
	ldrb r0, [r4, #93]
	subs r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1536]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #93]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

#endif
op_xy_2e:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #92]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #3
	uxth r6, r6
	NEXT_C 7

op_xy_2c:
	ldrb r0, [r4, #92]
	adds r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1280]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #92]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_2d:
	ldrb r0, [r4, #92]
	subs r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1536]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #92]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_3e:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #97]
	adds r6, #3
	uxth r6, r6
	NEXT_C 7

op_xy_3c:
	ldrb r0, [r4, #97]
	adds r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1280]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #97]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_3d:
	ldrb r0, [r4, #97]
	subs r1, r0, #1
	uxtb r1, r1
	add r2, r10, r1
	ldrb r2, [r2, #1536]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	strb r1, [r4, #97]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_46:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #101]
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

op_xy_70:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	ldrb r0, [r4, #101]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw300
	strb r0, [r3, r1]
.Lw300:
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

#if ZX_NEXT_Z80_ASM_RAM < 21
op_xy_4e:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #100]
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

#endif
op_xy_71:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	ldrb r0, [r4, #100]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw301
	strb r0, [r3, r1]
.Lw301:
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

op_xy_56:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #105]
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

op_xy_72:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	ldrb r0, [r4, #105]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw302
	strb r0, [r3, r1]
.Lw302:
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

op_xy_5e:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #104]
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

op_xy_73:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	ldrb r0, [r4, #104]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw303
	strb r0, [r3, r1]
.Lw303:
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

#if ZX_NEXT_Z80_ASM_RAM < 17
op_xy_66:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #109]
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

#endif
op_xy_74:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	ldrb r0, [r4, #109]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw304
	strb r0, [r3, r1]
.Lw304:
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

#if ZX_NEXT_Z80_ASM_RAM < 17
op_xy_6e:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	strb r0, [r4, #108]
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

#endif
op_xy_75:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	ldrb r0, [r4, #108]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw305
	strb r0, [r3, r1]
.Lw305:
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

#if ZX_NEXT_Z80_ASM_RAM < 15
op_xy_77:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	ldrb r0, [r4, #97]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw306
	strb r0, [r3, r1]
.Lw306:
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

#endif
op_xy_36:
	movs r11, #0
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	adds r2, r6, #3
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r2]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw307
	strb r0, [r3, r1]
.Lw307:
	adds r6, #4
	uxth r6, r6
	NEXT_C 15

op_xy_34:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1280]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw308
	strb r0, [r3, r1]
.Lw308:
	adds r6, #3
	uxth r6, r6
	NEXT_C 19

op_xy_35:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	subs r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1536]
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw309
	strb r0, [r3, r1]
.Lw309:
	adds r6, #3
	uxth r6, r6
	NEXT_C 19

op_xy_80:
	ldrb r3, [r4, #101]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_81:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_82:
	ldrb r3, [r4, #105]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_83:
	ldrb r3, [r4, #104]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_84:
	ldrb r3, [r4, #93]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_85:
	ldrb r3, [r4, #92]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_87:
	ldrb r3, [r4, #97]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_86:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	add r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

op_xy_88:
	ldrb r3, [r4, #101]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r1, r0, r3
	add r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_89:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r1, r0, r3
	add r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_8a:
	ldrb r3, [r4, #105]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r1, r0, r3
	add r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_8b:
	ldrb r3, [r4, #104]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r1, r0, r3
	add r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_8c:
	ldrb r3, [r4, #93]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r1, r0, r3
	add r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_8d:
	ldrb r3, [r4, #92]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r1, r0, r3
	add r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_8f:
	ldrb r3, [r4, #97]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r1, r0, r3
	add r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_8e:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	add r1, r0, r3
	add r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	mvn r2, r3
	eor r2, r2, r0
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	strb r11, [r4, #96]
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

op_xy_90:
	ldrb r3, [r4, #101]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_91:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_92:
	ldrb r3, [r4, #105]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_93:
	ldrb r3, [r4, #104]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_94:
	ldrb r3, [r4, #93]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_95:
	ldrb r3, [r4, #92]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_97:
	ldrb r3, [r4, #97]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_96:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

op_xy_98:
	ldrb r3, [r4, #101]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r1, r0, r3
	sub r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_99:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r1, r0, r3
	sub r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_9a:
	ldrb r3, [r4, #105]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r1, r0, r3
	sub r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_9b:
	ldrb r3, [r4, #104]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r1, r0, r3
	sub r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_9c:
	ldrb r3, [r4, #93]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r1, r0, r3
	sub r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_9d:
	ldrb r3, [r4, #92]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r1, r0, r3
	sub r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_9f:
	ldrb r3, [r4, #97]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r1, r0, r3
	sub r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_9e:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	ldrb r2, [r4, #96]
	and r2, r2, #1
	sub r1, r0, r3
	sub r1, r1, r2
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	strb r1, [r4, #97]
	add r2, r10, r1
	ldrb r2, [r2, #1024]
	bic r2, r2, #4
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

op_xy_a0:
	ldrb r3, [r4, #101]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_a1:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_a2:
	ldrb r3, [r4, #105]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_a3:
	ldrb r3, [r4, #104]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_a4:
	ldrb r3, [r4, #93]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_a5:
	ldrb r3, [r4, #92]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_a7:
	ldrb r3, [r4, #97]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

#if ZX_NEXT_Z80_ASM_RAM < 21
op_xy_a6:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	ands r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	orr r11, r11, #16
	strb r11, [r4, #96]
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

#endif
op_xy_a8:
	ldrb r3, [r4, #101]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_a9:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_aa:
	ldrb r3, [r4, #105]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_ab:
	ldrb r3, [r4, #104]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_ac:
	ldrb r3, [r4, #93]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_ad:
	ldrb r3, [r4, #92]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_af:
	ldrb r3, [r4, #97]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_ae:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	eors r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

op_xy_b0:
	ldrb r3, [r4, #101]
	ldrb r0, [r4, #97]
	orrs r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_b1:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	orrs r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_b2:
	ldrb r3, [r4, #105]
	ldrb r0, [r4, #97]
	orrs r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_b3:
	ldrb r3, [r4, #104]
	ldrb r0, [r4, #97]
	orrs r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_b4:
	ldrb r3, [r4, #93]
	ldrb r0, [r4, #97]
	orrs r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_b5:
	ldrb r3, [r4, #92]
	ldrb r0, [r4, #97]
	orrs r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_b7:
	ldrb r3, [r4, #97]
	ldrb r0, [r4, #97]
	orrs r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_b6:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	orrs r0, r0, r3
	strb r0, [r4, #97]
	add r11, r10, r0
	ldrb r11, [r11, #1024]
	strb r11, [r4, #96]
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

op_xy_b8:
	ldrb r3, [r4, #101]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	and r2, r1, #128
	orr r11, r11, r2
	cmp r1, #0
	it eq
	orreq r11, r11, #64
	and r2, r3, #40
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_b9:
	ldrb r3, [r4, #100]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	and r2, r1, #128
	orr r11, r11, r2
	cmp r1, #0
	it eq
	orreq r11, r11, #64
	and r2, r3, #40
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_ba:
	ldrb r3, [r4, #105]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	and r2, r1, #128
	orr r11, r11, r2
	cmp r1, #0
	it eq
	orreq r11, r11, #64
	and r2, r3, #40
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_bb:
	ldrb r3, [r4, #104]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	and r2, r1, #128
	orr r11, r11, r2
	cmp r1, #0
	it eq
	orreq r11, r11, #64
	and r2, r3, #40
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_bc:
	ldrb r3, [r4, #93]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	and r2, r1, #128
	orr r11, r11, r2
	cmp r1, #0
	it eq
	orreq r11, r11, #64
	and r2, r3, #40
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_bd:
	ldrb r3, [r4, #92]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	and r2, r1, #128
	orr r11, r11, r2
	cmp r1, #0
	it eq
	orreq r11, r11, #64
	and r2, r3, #40
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

op_xy_bf:
	ldrb r3, [r4, #97]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	and r2, r1, #128
	orr r11, r11, r2
	cmp r1, #0
	it eq
	orreq r11, r11, #64
	and r2, r3, #40
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #2
	uxth r6, r6
	NEXT_C 4

#if ZX_NEXT_Z80_ASM_RAM < 17
op_xy_be:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	sxtb r0, r0
	ldrh r1, [r4, #92]
	add r1, r1, r0
	uxth r1, r1
	strh r1, [r4, #94]
	lsrs r2, r1, #13
	ldr r2, [r5, r2, lsl #2]
	ldrb r3, [r2, r1]
	ldrb r0, [r4, #97]
	sub r1, r0, r3
	eor r2, r0, r3
	eor r2, r2, r1
	and r11, r2, #16
	ubfx r2, r1, #8, #1
	orr r11, r11, r2
	eor r2, r0, r3
	eor r0, r0, r1
	and r2, r2, r0
	lsrs r2, r2, #5
	and r2, r2, #4
	orr r11, r11, r2
	uxtb r1, r1
	and r2, r1, #128
	orr r11, r11, r2
	cmp r1, #0
	it eq
	orreq r11, r11, #64
	and r2, r3, #40
	orr r11, r11, r2
	orr r11, r11, #2
	strb r11, [r4, #96]
	adds r6, #3
	uxth r6, r6
	NEXT_C 15

#endif
op_xy_09:
	ldrh r1, [r4, #100]
	ldrh r0, [r4, #92]
	adds r2, r0, #1
	strh r2, [r4, #94]
	add r2, r0, r1
	eor r3, r0, r1
	eor r3, r3, r2
	lsrs r3, r3, #8
	and r3, r3, #16
	orr r3, r3, r2, lsr #16
	lsrs r0, r2, #8
	and r0, r0, #40
	orr r3, r3, r0
	strh r2, [r4, #92]
	ldrb r0, [r4, #96]
	and r0, r0, #196
	orr r11, r3, r0
	strb r11, [r4, #96]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 11

op_xy_29:
	ldrh r1, [r4, #92]
	ldrh r0, [r4, #92]
	adds r2, r0, #1
	strh r2, [r4, #94]
	add r2, r0, r1
	eor r3, r0, r1
	eor r3, r3, r2
	lsrs r3, r3, #8
	and r3, r3, #16
	orr r3, r3, r2, lsr #16
	lsrs r0, r2, #8
	and r0, r0, #40
	orr r3, r3, r0
	strh r2, [r4, #92]
	ldrb r0, [r4, #96]
	and r0, r0, #196
	orr r11, r3, r0
	strb r11, [r4, #96]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 11

op_xy_39:
	ldrh r1, [r4, #90]
	ldrh r0, [r4, #92]
	adds r2, r0, #1
	strh r2, [r4, #94]
	add r2, r0, r1
	eor r3, r0, r1
	eor r3, r3, r2
	lsrs r3, r3, #8
	and r3, r3, #16
	orr r3, r3, r2, lsr #16
	lsrs r0, r2, #8
	and r0, r0, #40
	orr r3, r3, r0
	strh r2, [r4, #92]
	ldrb r0, [r4, #96]
	and r0, r0, #196
	orr r11, r3, r0
	strb r11, [r4, #96]
	ldrh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 11

#if ZX_NEXT_Z80_ASM_RAM < 19
op_xy_21:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1572864
	bcs .Lfw310
	add r1, r2, r6
	ldrh r0, [r1, #2]
	b .Lfe311
.Lfw310:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe311:
	strh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #4
	uxth r6, r6
	NEXT_C 10

#endif
op_xy_22:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1572864
	bcs .Lfw312
	add r1, r2, r6
	ldrh r0, [r1, #2]
	b .Lfe313
.Lfw312:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe313:
	adds r1, r0, #1
	strh r1, [r4, #94]
	mov r12, r0
	ldrh r0, [r4, #92]
	mov r2, r12
	lsrs r3, r2, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw314
	strb r0, [r3, r2]
.Lw314:
	adds r1, r2, #1
	uxth r1, r1
	lsrs r0, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw315
	strb r0, [r3, r1]
.Lw315:
	ldrb r12, [r4, #80]
	adds r6, #4
	uxth r6, r6
	NEXT_C 16

op_xy_2a:
	movs r11, #0
	lsls r1, r6, #19
	cmn r1, #1572864
	bcs .Lfw316
	add r1, r2, r6
	ldrh r0, [r1, #2]
	b .Lfe317
.Lfw316:
	adds r1, r6, #2
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r1, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
.Lfe317:
	adds r1, r0, #1
	strh r1, [r4, #94]
	mov r2, r0
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r2]
	adds r1, r2, #1
	uxth r1, r1
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r1]
	orr r0, r0, r3, lsl #8
	strh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #4
	uxth r6, r6
	NEXT_C 16

#if ZX_NEXT_Z80_ASM_RAM < 21
op_xy_2b:
	movs r11, #0
	ldrh r0, [r4, #92]
	subs r0, #1
	uxth r0, r0
	strh r0, [r4, #92]
	strh r0, [lr]
	adds r6, #2
	uxth r6, r6
	NEXT_C 6

#endif
#if ZX_NEXT_Z80_ASM_RAM < 15
op_xy_e1:
	movs r11, #0
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	strh r0, [r4, #92]
	strh r0, [lr]
	adds r1, #2
	strh r1, [r4, #90]
	adds r6, #2
	uxth r6, r6
	NEXT_C 10

#endif
#if ZX_NEXT_Z80_ASM_RAM < 15
op_xy_e5:
	movs r11, #0
	adds r6, #2
	uxth r6, r6
	ldrh r0, [r4, #92]
	ldrh r1, [r4, #90]
	subs r1, #1
	uxth r1, r1
	lsrs r2, r0, #8
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw318
	strb r2, [r3, r1]
.Lw318:
	subs r1, #1
	uxth r1, r1
	strh r1, [r4, #90]
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw319
	strb r0, [r3, r1]
.Lw319:
	NEXT_C 11

#endif
#if ZX_NEXT_Z80_ASM_RAM < 21
op_xy_e9:
	movs r11, #0
	ldrh r6, [r4, #92]
	NEXT_C 4

#endif
op_xy_f9:
	movs r11, #0
	ldrh r0, [r4, #92]
	strh r0, [r4, #90]
	adds r6, #2
	uxth r6, r6
	NEXT_C 6

op_xy_e3:
	movs r11, #0
	adds r6, #2
	uxth r6, r6
	ldrh r1, [r4, #90]
	lsrs r3, r1, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r0, [r3, r1]
	adds r2, r1, #1
	uxth r2, r2
	lsrs r3, r2, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r3, [r3, r2]
	orr r0, r0, r3, lsl #8
	strh r0, [r4, #94]
	ldrh r2, [r4, #92]
	strh r0, [r4, #92]
	strh r0, [lr]
	adds r0, r1, #1
	uxth r0, r0
	lsrs r12, r2, #8
	lsrs r3, r0, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw320
	strb r12, [r3, r0]
.Lw320:
	lsrs r3, r1, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw321
	strb r2, [r3, r1]
.Lw321:
	ldrb r12, [r4, #80]
	NEXT_C 19

op_xycb_00:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsls r0, r1, #1
	orr r0, r0, r1, lsr #7
	uxtb r0, r0
	and r3, r0, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw322
	strb r0, [r3, lr]
.Lw322:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_01:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsls r0, r1, #1
	orr r0, r0, r1, lsr #7
	uxtb r0, r0
	and r3, r0, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw323
	strb r0, [r3, lr]
.Lw323:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_02:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsls r0, r1, #1
	orr r0, r0, r1, lsr #7
	uxtb r0, r0
	and r3, r0, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw324
	strb r0, [r3, lr]
.Lw324:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_03:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsls r0, r1, #1
	orr r0, r0, r1, lsr #7
	uxtb r0, r0
	and r3, r0, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw325
	strb r0, [r3, lr]
.Lw325:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_04:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsls r0, r1, #1
	orr r0, r0, r1, lsr #7
	uxtb r0, r0
	and r3, r0, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw326
	strb r0, [r3, lr]
.Lw326:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_05:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsls r0, r1, #1
	orr r0, r0, r1, lsr #7
	uxtb r0, r0
	and r3, r0, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw327
	strb r0, [r3, lr]
.Lw327:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_06:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsls r0, r1, #1
	orr r0, r0, r1, lsr #7
	uxtb r0, r0
	and r3, r0, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw328
	strb r0, [r3, lr]
.Lw328:
	NEXT_C 19

op_xycb_07:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsls r0, r1, #1
	orr r0, r0, r1, lsr #7
	uxtb r0, r0
	and r3, r0, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw329
	strb r0, [r3, lr]
.Lw329:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_08:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	lsrs r0, r1, #1
	orr r0, r0, r1, lsl #7
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw330
	strb r0, [r3, lr]
.Lw330:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_09:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	lsrs r0, r1, #1
	orr r0, r0, r1, lsl #7
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw331
	strb r0, [r3, lr]
.Lw331:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_0a:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	lsrs r0, r1, #1
	orr r0, r0, r1, lsl #7
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw332
	strb r0, [r3, lr]
.Lw332:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_0b:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	lsrs r0, r1, #1
	orr r0, r0, r1, lsl #7
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw333
	strb r0, [r3, lr]
.Lw333:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_0c:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	lsrs r0, r1, #1
	orr r0, r0, r1, lsl #7
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw334
	strb r0, [r3, lr]
.Lw334:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_0d:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	lsrs r0, r1, #1
	orr r0, r0, r1, lsl #7
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw335
	strb r0, [r3, lr]
.Lw335:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_0e:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	lsrs r0, r1, #1
	orr r0, r0, r1, lsl #7
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw336
	strb r0, [r3, lr]
.Lw336:
	NEXT_C 19

op_xycb_0f:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	lsrs r0, r1, #1
	orr r0, r0, r1, lsl #7
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw337
	strb r0, [r3, lr]
.Lw337:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_10:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw338
	strb r0, [r3, lr]
.Lw338:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_11:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw339
	strb r0, [r3, lr]
.Lw339:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_12:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw340
	strb r0, [r3, lr]
.Lw340:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_13:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw341
	strb r0, [r3, lr]
.Lw341:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_14:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw342
	strb r0, [r3, lr]
.Lw342:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_15:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw343
	strb r0, [r3, lr]
.Lw343:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_16:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw344
	strb r0, [r3, lr]
.Lw344:
	NEXT_C 19

op_xycb_17:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	ldrb r2, [r4, #96]
	and r2, r2, #1
	orr r0, r2, r1, lsl #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw345
	strb r0, [r3, lr]
.Lw345:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_18:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	ldrb r2, [r4, #96]
	lsls r2, r2, #7
	orr r0, r2, r1, lsr #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw346
	strb r0, [r3, lr]
.Lw346:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_19:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	ldrb r2, [r4, #96]
	lsls r2, r2, #7
	orr r0, r2, r1, lsr #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw347
	strb r0, [r3, lr]
.Lw347:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_1a:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	ldrb r2, [r4, #96]
	lsls r2, r2, #7
	orr r0, r2, r1, lsr #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw348
	strb r0, [r3, lr]
.Lw348:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_1b:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	ldrb r2, [r4, #96]
	lsls r2, r2, #7
	orr r0, r2, r1, lsr #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw349
	strb r0, [r3, lr]
.Lw349:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_1c:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	ldrb r2, [r4, #96]
	lsls r2, r2, #7
	orr r0, r2, r1, lsr #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw350
	strb r0, [r3, lr]
.Lw350:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_1d:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	ldrb r2, [r4, #96]
	lsls r2, r2, #7
	orr r0, r2, r1, lsr #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw351
	strb r0, [r3, lr]
.Lw351:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_1e:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	ldrb r2, [r4, #96]
	lsls r2, r2, #7
	orr r0, r2, r1, lsr #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw352
	strb r0, [r3, lr]
.Lw352:
	NEXT_C 19

op_xycb_1f:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	ldrb r2, [r4, #96]
	lsls r2, r2, #7
	orr r0, r2, r1, lsr #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw353
	strb r0, [r3, lr]
.Lw353:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_20:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw354
	strb r0, [r3, lr]
.Lw354:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_21:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw355
	strb r0, [r3, lr]
.Lw355:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_22:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw356
	strb r0, [r3, lr]
.Lw356:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_23:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw357
	strb r0, [r3, lr]
.Lw357:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_24:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw358
	strb r0, [r3, lr]
.Lw358:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_25:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw359
	strb r0, [r3, lr]
.Lw359:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_26:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw360
	strb r0, [r3, lr]
.Lw360:
	NEXT_C 19

op_xycb_27:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw361
	strb r0, [r3, lr]
.Lw361:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_28:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	and r0, r1, #0x80
	orr r0, r0, r1, lsr #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw362
	strb r0, [r3, lr]
.Lw362:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_29:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	and r0, r1, #0x80
	orr r0, r0, r1, lsr #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw363
	strb r0, [r3, lr]
.Lw363:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_2a:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	and r0, r1, #0x80
	orr r0, r0, r1, lsr #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw364
	strb r0, [r3, lr]
.Lw364:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_2b:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	and r0, r1, #0x80
	orr r0, r0, r1, lsr #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw365
	strb r0, [r3, lr]
.Lw365:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_2c:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	and r0, r1, #0x80
	orr r0, r0, r1, lsr #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw366
	strb r0, [r3, lr]
.Lw366:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_2d:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	and r0, r1, #0x80
	orr r0, r0, r1, lsr #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw367
	strb r0, [r3, lr]
.Lw367:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_2e:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	and r0, r1, #0x80
	orr r0, r0, r1, lsr #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw368
	strb r0, [r3, lr]
.Lw368:
	NEXT_C 19

op_xycb_2f:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	and r0, r1, #0x80
	orr r0, r0, r1, lsr #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw369
	strb r0, [r3, lr]
.Lw369:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_30:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	orr r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw370
	strb r0, [r3, lr]
.Lw370:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_31:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	orr r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw371
	strb r0, [r3, lr]
.Lw371:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_32:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	orr r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw372
	strb r0, [r3, lr]
.Lw372:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_33:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	orr r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw373
	strb r0, [r3, lr]
.Lw373:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_34:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	orr r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw374
	strb r0, [r3, lr]
.Lw374:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_35:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	orr r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw375
	strb r0, [r3, lr]
.Lw375:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_36:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	orr r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw376
	strb r0, [r3, lr]
.Lw376:
	NEXT_C 19

op_xycb_37:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	lsrs r3, r1, #7
	lsls r0, r1, #1
	orr r0, r0, #1
	uxtb r0, r0
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw377
	strb r0, [r3, lr]
.Lw377:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_38:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	lsrs r0, r1, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw378
	strb r0, [r3, lr]
.Lw378:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_39:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	lsrs r0, r1, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw379
	strb r0, [r3, lr]
.Lw379:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_3a:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	lsrs r0, r1, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw380
	strb r0, [r3, lr]
.Lw380:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_3b:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	lsrs r0, r1, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw381
	strb r0, [r3, lr]
.Lw381:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_3c:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	lsrs r0, r1, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw382
	strb r0, [r3, lr]
.Lw382:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_3d:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	lsrs r0, r1, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw383
	strb r0, [r3, lr]
.Lw383:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_3e:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	lsrs r0, r1, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw384
	strb r0, [r3, lr]
.Lw384:
	NEXT_C 19

op_xycb_3f:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	and r3, r1, #1
	lsrs r0, r1, #1
	add r2, r10, r0
	ldrb r2, [r2, #1024]
	orr r11, r2, r3
	strb r11, [r4, #96]
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw385
	strb r0, [r3, lr]
.Lw385:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_40:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #1
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_41:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #1
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_42:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #1
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_43:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #1
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_44:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #1
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_45:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #1
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

#if ZX_NEXT_Z80_ASM_RAM < 15
op_xycb_46:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #1
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

#endif
op_xycb_47:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #1
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_48:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #2
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_49:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #2
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_4a:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #2
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_4b:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #2
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_4c:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #2
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_4d:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #2
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_4e:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #2
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_4f:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #2
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_50:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #4
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_51:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #4
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_52:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #4
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_53:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #4
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_54:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #4
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_55:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #4
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_56:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #4
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_57:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #4
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_58:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #8
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_59:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #8
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_5a:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #8
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_5b:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #8
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_5c:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #8
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_5d:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #8
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_5e:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #8
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_5f:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #8
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_60:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #16
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_61:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #16
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_62:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #16
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_63:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #16
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_64:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #16
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_65:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #16
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_66:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #16
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_67:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #16
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_68:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #32
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_69:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #32
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_6a:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #32
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_6b:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #32
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_6c:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #32
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_6d:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #32
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_6e:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #32
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_6f:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #32
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_70:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #64
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_71:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #64
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_72:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #64
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_73:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #64
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_74:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #64
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_75:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #64
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_76:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #64
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_77:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #64
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_78:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #128
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_79:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #128
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_7a:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #128
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_7b:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #128
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_7c:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #128
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_7d:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #128
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_7e:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #128
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_7f:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	ldrb r0, [r4, #95]
	ands r2, r1, #128
	and r2, r2, #128
	it eq
	moveq r2, #68
	and r3, r0, #40
	orr r2, r2, r3
	orr r2, r2, #16
	ldrb r3, [r4, #96]
	and r3, r3, #1
	orr r11, r2, r3
	strb r11, [r4, #96]
	NEXT_C 16

op_xycb_80:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #1
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw450
	strb r0, [r3, lr]
.Lw450:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_81:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #1
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw451
	strb r0, [r3, lr]
.Lw451:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_82:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #1
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw452
	strb r0, [r3, lr]
.Lw452:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_83:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #1
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw453
	strb r0, [r3, lr]
.Lw453:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_84:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #1
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw454
	strb r0, [r3, lr]
.Lw454:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_85:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #1
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw455
	strb r0, [r3, lr]
.Lw455:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_86:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #1
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw456
	strb r0, [r3, lr]
.Lw456:
	NEXT_C 19

op_xycb_87:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #1
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw457
	strb r0, [r3, lr]
.Lw457:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_88:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #2
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw458
	strb r0, [r3, lr]
.Lw458:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_89:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #2
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw459
	strb r0, [r3, lr]
.Lw459:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_8a:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #2
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw460
	strb r0, [r3, lr]
.Lw460:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_8b:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #2
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw461
	strb r0, [r3, lr]
.Lw461:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_8c:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #2
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw462
	strb r0, [r3, lr]
.Lw462:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_8d:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #2
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw463
	strb r0, [r3, lr]
.Lw463:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_8e:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #2
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw464
	strb r0, [r3, lr]
.Lw464:
	NEXT_C 19

op_xycb_8f:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #2
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw465
	strb r0, [r3, lr]
.Lw465:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_90:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #4
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw466
	strb r0, [r3, lr]
.Lw466:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_91:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #4
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw467
	strb r0, [r3, lr]
.Lw467:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_92:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #4
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw468
	strb r0, [r3, lr]
.Lw468:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_93:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #4
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw469
	strb r0, [r3, lr]
.Lw469:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_94:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #4
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw470
	strb r0, [r3, lr]
.Lw470:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_95:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #4
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw471
	strb r0, [r3, lr]
.Lw471:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_96:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #4
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw472
	strb r0, [r3, lr]
.Lw472:
	NEXT_C 19

op_xycb_97:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #4
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw473
	strb r0, [r3, lr]
.Lw473:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_98:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #8
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw474
	strb r0, [r3, lr]
.Lw474:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_99:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #8
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw475
	strb r0, [r3, lr]
.Lw475:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_9a:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #8
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw476
	strb r0, [r3, lr]
.Lw476:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_9b:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #8
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw477
	strb r0, [r3, lr]
.Lw477:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_9c:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #8
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw478
	strb r0, [r3, lr]
.Lw478:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_9d:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #8
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw479
	strb r0, [r3, lr]
.Lw479:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_9e:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #8
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw480
	strb r0, [r3, lr]
.Lw480:
	NEXT_C 19

op_xycb_9f:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #8
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw481
	strb r0, [r3, lr]
.Lw481:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_a0:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #16
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw482
	strb r0, [r3, lr]
.Lw482:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_a1:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #16
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw483
	strb r0, [r3, lr]
.Lw483:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_a2:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #16
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw484
	strb r0, [r3, lr]
.Lw484:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_a3:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #16
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw485
	strb r0, [r3, lr]
.Lw485:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_a4:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #16
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw486
	strb r0, [r3, lr]
.Lw486:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_a5:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #16
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw487
	strb r0, [r3, lr]
.Lw487:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_a6:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #16
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw488
	strb r0, [r3, lr]
.Lw488:
	NEXT_C 19

op_xycb_a7:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #16
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw489
	strb r0, [r3, lr]
.Lw489:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_a8:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #32
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw490
	strb r0, [r3, lr]
.Lw490:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_a9:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #32
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw491
	strb r0, [r3, lr]
.Lw491:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_aa:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #32
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw492
	strb r0, [r3, lr]
.Lw492:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_ab:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #32
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw493
	strb r0, [r3, lr]
.Lw493:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_ac:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #32
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw494
	strb r0, [r3, lr]
.Lw494:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_ad:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #32
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw495
	strb r0, [r3, lr]
.Lw495:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_ae:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #32
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw496
	strb r0, [r3, lr]
.Lw496:
	NEXT_C 19

op_xycb_af:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #32
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw497
	strb r0, [r3, lr]
.Lw497:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_b0:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #64
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw498
	strb r0, [r3, lr]
.Lw498:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_b1:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #64
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw499
	strb r0, [r3, lr]
.Lw499:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_b2:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #64
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw500
	strb r0, [r3, lr]
.Lw500:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_b3:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #64
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw501
	strb r0, [r3, lr]
.Lw501:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_b4:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #64
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw502
	strb r0, [r3, lr]
.Lw502:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_b5:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #64
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw503
	strb r0, [r3, lr]
.Lw503:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_b6:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #64
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw504
	strb r0, [r3, lr]
.Lw504:
	NEXT_C 19

op_xycb_b7:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #64
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw505
	strb r0, [r3, lr]
.Lw505:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_b8:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #128
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw506
	strb r0, [r3, lr]
.Lw506:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_b9:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #128
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw507
	strb r0, [r3, lr]
.Lw507:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_ba:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #128
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw508
	strb r0, [r3, lr]
.Lw508:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_bb:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #128
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw509
	strb r0, [r3, lr]
.Lw509:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_bc:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #128
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw510
	strb r0, [r3, lr]
.Lw510:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_bd:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #128
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw511
	strb r0, [r3, lr]
.Lw511:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_be:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #128
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw512
	strb r0, [r3, lr]
.Lw512:
	NEXT_C 19

op_xycb_bf:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	bic r0, r1, #128
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw513
	strb r0, [r3, lr]
.Lw513:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_c0:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #1
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw514
	strb r0, [r3, lr]
.Lw514:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_c1:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #1
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw515
	strb r0, [r3, lr]
.Lw515:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_c2:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #1
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw516
	strb r0, [r3, lr]
.Lw516:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_c3:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #1
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw517
	strb r0, [r3, lr]
.Lw517:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_c4:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #1
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw518
	strb r0, [r3, lr]
.Lw518:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_c5:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #1
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw519
	strb r0, [r3, lr]
.Lw519:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_c6:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #1
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw520
	strb r0, [r3, lr]
.Lw520:
	NEXT_C 19

op_xycb_c7:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #1
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw521
	strb r0, [r3, lr]
.Lw521:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_c8:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #2
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw522
	strb r0, [r3, lr]
.Lw522:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_c9:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #2
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw523
	strb r0, [r3, lr]
.Lw523:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_ca:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #2
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw524
	strb r0, [r3, lr]
.Lw524:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_cb:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #2
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw525
	strb r0, [r3, lr]
.Lw525:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_cc:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #2
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw526
	strb r0, [r3, lr]
.Lw526:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_cd:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #2
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw527
	strb r0, [r3, lr]
.Lw527:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_ce:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #2
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw528
	strb r0, [r3, lr]
.Lw528:
	NEXT_C 19

op_xycb_cf:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #2
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw529
	strb r0, [r3, lr]
.Lw529:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_d0:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #4
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw530
	strb r0, [r3, lr]
.Lw530:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_d1:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #4
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw531
	strb r0, [r3, lr]
.Lw531:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_d2:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #4
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw532
	strb r0, [r3, lr]
.Lw532:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_d3:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #4
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw533
	strb r0, [r3, lr]
.Lw533:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_d4:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #4
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw534
	strb r0, [r3, lr]
.Lw534:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_d5:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #4
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw535
	strb r0, [r3, lr]
.Lw535:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_d6:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #4
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw536
	strb r0, [r3, lr]
.Lw536:
	NEXT_C 19

op_xycb_d7:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #4
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw537
	strb r0, [r3, lr]
.Lw537:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_d8:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #8
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw538
	strb r0, [r3, lr]
.Lw538:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_d9:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #8
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw539
	strb r0, [r3, lr]
.Lw539:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_da:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #8
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw540
	strb r0, [r3, lr]
.Lw540:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_db:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #8
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw541
	strb r0, [r3, lr]
.Lw541:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_dc:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #8
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw542
	strb r0, [r3, lr]
.Lw542:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_dd:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #8
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw543
	strb r0, [r3, lr]
.Lw543:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_de:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #8
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw544
	strb r0, [r3, lr]
.Lw544:
	NEXT_C 19

op_xycb_df:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #8
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw545
	strb r0, [r3, lr]
.Lw545:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_e0:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #16
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw546
	strb r0, [r3, lr]
.Lw546:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_e1:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #16
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw547
	strb r0, [r3, lr]
.Lw547:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_e2:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #16
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw548
	strb r0, [r3, lr]
.Lw548:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_e3:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #16
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw549
	strb r0, [r3, lr]
.Lw549:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_e4:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #16
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw550
	strb r0, [r3, lr]
.Lw550:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_e5:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #16
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw551
	strb r0, [r3, lr]
.Lw551:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_e6:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #16
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw552
	strb r0, [r3, lr]
.Lw552:
	NEXT_C 19

op_xycb_e7:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #16
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw553
	strb r0, [r3, lr]
.Lw553:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_e8:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #32
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw554
	strb r0, [r3, lr]
.Lw554:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_e9:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #32
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw555
	strb r0, [r3, lr]
.Lw555:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_ea:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #32
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw556
	strb r0, [r3, lr]
.Lw556:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_eb:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #32
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw557
	strb r0, [r3, lr]
.Lw557:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_ec:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #32
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw558
	strb r0, [r3, lr]
.Lw558:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_ed:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #32
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw559
	strb r0, [r3, lr]
.Lw559:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_ee:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #32
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw560
	strb r0, [r3, lr]
.Lw560:
	NEXT_C 19

op_xycb_ef:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #32
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw561
	strb r0, [r3, lr]
.Lw561:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_f0:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #64
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw562
	strb r0, [r3, lr]
.Lw562:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_f1:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #64
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw563
	strb r0, [r3, lr]
.Lw563:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_f2:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #64
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw564
	strb r0, [r3, lr]
.Lw564:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_f3:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #64
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw565
	strb r0, [r3, lr]
.Lw565:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_f4:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #64
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw566
	strb r0, [r3, lr]
.Lw566:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_f5:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #64
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw567
	strb r0, [r3, lr]
.Lw567:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_f6:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #64
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw568
	strb r0, [r3, lr]
.Lw568:
	NEXT_C 19

op_xycb_f7:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #64
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw569
	strb r0, [r3, lr]
.Lw569:
	strb r0, [r4, #97]
	NEXT_C 19

op_xycb_f8:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #128
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw570
	strb r0, [r3, lr]
.Lw570:
	strb r0, [r4, #101]
	NEXT_C 19

op_xycb_f9:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #128
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw571
	strb r0, [r3, lr]
.Lw571:
	strb r0, [r4, #100]
	NEXT_C 19

op_xycb_fa:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #128
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw572
	strb r0, [r3, lr]
.Lw572:
	strb r0, [r4, #105]
	NEXT_C 19

op_xycb_fb:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #128
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw573
	strb r0, [r3, lr]
.Lw573:
	strb r0, [r4, #104]
	NEXT_C 19

op_xycb_fc:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #128
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw574
	strb r0, [r3, lr]
.Lw574:
	strb r0, [r4, #109]
	NEXT_C 19

op_xycb_fd:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #128
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw575
	strb r0, [r3, lr]
.Lw575:
	strb r0, [r4, #108]
	NEXT_C 19

op_xycb_fe:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #128
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw576
	strb r0, [r3, lr]
.Lw576:
	NEXT_C 19

op_xycb_ff:
	mov lr, r1
	lsrs r3, lr, #13
	ldr r3, [r5, r3, lsl #2]
	ldrb r1, [r3, lr]
	movs r11, #0
	orr r0, r1, #128
	lsrs r3, lr, #13
	adds r3, #8
	ldr r3, [r5, r3, lsl #2]
	cbz r3, .Lw577
	strb r0, [r3, lr]
.Lw577:
	strb r0, [r4, #97]
	NEXT_C 19

#if PICO_ON_DEVICE || defined(NEXHOST_RAM_SECTIONS)
	.section .time_critical.zxn_asm_tab, "a", %progbits
#else
	.section .text.zxn_asm_tab, "a", %progbits
#endif
	.align 2
	.word mark + 1
	.word done + 1
handlers:
	.word op_main_00 + 1
	.word op_main_01 + 1
	.word op_main_02 + 1
	.word op_main_03 + 1
	.word op_main_04 + 1
	.word op_main_05 + 1
	.word op_main_06 + 1
	.word op_main_07 + 1
	.word op_main_08 + 1
	.word op_main_09 + 1
	.word op_main_0a + 1
	.word op_main_0b + 1
	.word op_main_0c + 1
	.word op_main_0d + 1
	.word op_main_0e + 1
	.word op_main_0f + 1
	.word op_main_10 + 1
	.word op_main_11 + 1
	.word op_main_12 + 1
	.word op_main_13 + 1
	.word op_main_14 + 1
	.word op_main_15 + 1
	.word op_main_16 + 1
	.word op_main_17 + 1
	.word op_main_18 + 1
	.word op_main_19 + 1
	.word op_main_1a + 1
	.word op_main_1b + 1
	.word op_main_1c + 1
	.word op_main_1d + 1
	.word op_main_1e + 1
	.word op_main_1f + 1
	.word op_main_20 + 1
	.word op_main_21 + 1
	.word op_main_22 + 1
	.word op_main_23 + 1
	.word op_main_24 + 1
	.word op_main_25 + 1
	.word op_main_26 + 1
	.word other + 1
	.word op_main_28 + 1
	.word op_main_29 + 1
	.word op_main_2a + 1
	.word op_main_2b + 1
	.word op_main_2c + 1
	.word op_main_2d + 1
	.word op_main_2e + 1
	.word op_main_2f + 1
	.word op_main_30 + 1
	.word op_main_31 + 1
	.word op_main_32 + 1
	.word op_main_33 + 1
	.word op_main_34 + 1
	.word op_main_35 + 1
	.word op_main_36 + 1
	.word op_main_37 + 1
	.word op_main_38 + 1
	.word op_main_39 + 1
	.word op_main_3a + 1
	.word op_main_3b + 1
	.word op_main_3c + 1
	.word op_main_3d + 1
	.word op_main_3e + 1
	.word op_main_3f + 1
	.word op_main_40 + 1
	.word op_main_41 + 1
	.word op_main_42 + 1
	.word op_main_43 + 1
	.word op_main_44 + 1
	.word op_main_45 + 1
	.word op_main_46 + 1
	.word op_main_47 + 1
	.word op_main_48 + 1
	.word op_main_49 + 1
	.word op_main_4a + 1
	.word op_main_4b + 1
	.word op_main_4c + 1
	.word op_main_4d + 1
	.word op_main_4e + 1
	.word op_main_4f + 1
	.word op_main_50 + 1
	.word op_main_51 + 1
	.word op_main_52 + 1
	.word op_main_53 + 1
	.word op_main_54 + 1
	.word op_main_55 + 1
	.word op_main_56 + 1
	.word op_main_57 + 1
	.word op_main_58 + 1
	.word op_main_59 + 1
	.word op_main_5a + 1
	.word op_main_5b + 1
	.word op_main_5c + 1
	.word op_main_5d + 1
	.word op_main_5e + 1
	.word op_main_5f + 1
	.word op_main_60 + 1
	.word op_main_61 + 1
	.word op_main_62 + 1
	.word op_main_63 + 1
	.word op_main_64 + 1
	.word op_main_65 + 1
	.word op_main_66 + 1
	.word op_main_67 + 1
	.word op_main_68 + 1
	.word op_main_69 + 1
	.word op_main_6a + 1
	.word op_main_6b + 1
	.word op_main_6c + 1
	.word op_main_6d + 1
	.word op_main_6e + 1
	.word op_main_6f + 1
	.word op_main_70 + 1
	.word op_main_71 + 1
	.word op_main_72 + 1
	.word op_main_73 + 1
	.word op_main_74 + 1
	.word op_main_75 + 1
	.word other + 1
	.word op_main_77 + 1
	.word op_main_78 + 1
	.word op_main_79 + 1
	.word op_main_7a + 1
	.word op_main_7b + 1
	.word op_main_7c + 1
	.word op_main_7d + 1
	.word op_main_7e + 1
	.word op_main_7f + 1
	.word op_main_80 + 1
	.word op_main_81 + 1
	.word op_main_82 + 1
	.word op_main_83 + 1
	.word op_main_84 + 1
	.word op_main_85 + 1
	.word op_main_86 + 1
	.word op_main_87 + 1
	.word op_main_88 + 1
	.word op_main_89 + 1
	.word op_main_8a + 1
	.word op_main_8b + 1
	.word op_main_8c + 1
	.word op_main_8d + 1
	.word op_main_8e + 1
	.word op_main_8f + 1
	.word op_main_90 + 1
	.word op_main_91 + 1
	.word op_main_92 + 1
	.word op_main_93 + 1
	.word op_main_94 + 1
	.word op_main_95 + 1
	.word op_main_96 + 1
	.word op_main_97 + 1
	.word op_main_98 + 1
	.word op_main_99 + 1
	.word op_main_9a + 1
	.word op_main_9b + 1
	.word op_main_9c + 1
	.word op_main_9d + 1
	.word op_main_9e + 1
	.word op_main_9f + 1
	.word op_main_a0 + 1
	.word op_main_a1 + 1
	.word op_main_a2 + 1
	.word op_main_a3 + 1
	.word op_main_a4 + 1
	.word op_main_a5 + 1
	.word op_main_a6 + 1
	.word op_main_a7 + 1
	.word op_main_a8 + 1
	.word op_main_a9 + 1
	.word op_main_aa + 1
	.word op_main_ab + 1
	.word op_main_ac + 1
	.word op_main_ad + 1
	.word op_main_ae + 1
	.word op_main_af + 1
	.word op_main_b0 + 1
	.word op_main_b1 + 1
	.word op_main_b2 + 1
	.word op_main_b3 + 1
	.word op_main_b4 + 1
	.word op_main_b5 + 1
	.word op_main_b6 + 1
	.word op_main_b7 + 1
	.word op_main_b8 + 1
	.word op_main_b9 + 1
	.word op_main_ba + 1
	.word op_main_bb + 1
	.word op_main_bc + 1
	.word op_main_bd + 1
	.word op_main_be + 1
	.word op_main_bf + 1
	.word op_main_c0 + 1
	.word op_main_c1 + 1
	.word op_main_c2 + 1
	.word op_main_c3 + 1
	.word op_main_c4 + 1
	.word op_main_c5 + 1
	.word op_main_c6 + 1
	.word op_main_c7 + 1
	.word op_main_c8 + 1
	.word op_main_c9 + 1
	.word op_main_ca + 1
	.word pre_cb + 1
	.word op_main_cc + 1
	.word op_main_cd + 1
	.word op_main_ce + 1
	.word op_main_cf + 1
	.word op_main_d0 + 1
	.word op_main_d1 + 1
	.word op_main_d2 + 1
	.word op_main_d3 + 1
	.word op_main_d4 + 1
	.word op_main_d5 + 1
	.word op_main_d6 + 1
	.word op_main_d7 + 1
	.word op_main_d8 + 1
	.word op_main_d9 + 1
	.word op_main_da + 1
	.word op_main_db + 1
	.word op_main_dc + 1
	.word pre_dd + 1
	.word op_main_de + 1
	.word op_main_df + 1
	.word op_main_e0 + 1
	.word op_main_e1 + 1
	.word op_main_e2 + 1
	.word op_main_e3 + 1
	.word op_main_e4 + 1
	.word op_main_e5 + 1
	.word op_main_e6 + 1
	.word op_main_e7 + 1
	.word op_main_e8 + 1
	.word op_main_e9 + 1
	.word op_main_ea + 1
	.word op_main_eb + 1
	.word op_main_ec + 1
	.word pre_ed + 1
	.word op_main_ee + 1
	.word op_main_ef + 1
	.word op_main_f0 + 1
	.word op_main_f1 + 1
	.word op_main_f2 + 1
	.word other + 1
	.word op_main_f4 + 1
	.word op_main_f5 + 1
	.word op_main_f6 + 1
	.word op_main_f7 + 1
	.word op_main_f8 + 1
	.word op_main_f9 + 1
	.word op_main_fa + 1
	.word other + 1
	.word op_main_fc + 1
	.word pre_fd + 1
	.word op_main_fe + 1
	.word op_main_ff + 1
	.byte 0x44, 0x00, 0x00, 0x04, 0x00, 0x04, 0x04, 0x00, 0x08, 0x0c, 0x0c, 0x08, 0x0c, 0x08, 0x08, 0x0c
	.byte 0x00, 0x04, 0x04, 0x00, 0x04, 0x00, 0x00, 0x04, 0x0c, 0x08, 0x08, 0x0c, 0x08, 0x0c, 0x0c, 0x08
	.byte 0x20, 0x24, 0x24, 0x20, 0x24, 0x20, 0x20, 0x24, 0x2c, 0x28, 0x28, 0x2c, 0x28, 0x2c, 0x2c, 0x28
	.byte 0x24, 0x20, 0x20, 0x24, 0x20, 0x24, 0x24, 0x20, 0x28, 0x2c, 0x2c, 0x28, 0x2c, 0x28, 0x28, 0x2c
	.byte 0x00, 0x04, 0x04, 0x00, 0x04, 0x00, 0x00, 0x04, 0x0c, 0x08, 0x08, 0x0c, 0x08, 0x0c, 0x0c, 0x08
	.byte 0x04, 0x00, 0x00, 0x04, 0x00, 0x04, 0x04, 0x00, 0x08, 0x0c, 0x0c, 0x08, 0x0c, 0x08, 0x08, 0x0c
	.byte 0x24, 0x20, 0x20, 0x24, 0x20, 0x24, 0x24, 0x20, 0x28, 0x2c, 0x2c, 0x28, 0x2c, 0x28, 0x28, 0x2c
	.byte 0x20, 0x24, 0x24, 0x20, 0x24, 0x20, 0x20, 0x24, 0x2c, 0x28, 0x28, 0x2c, 0x28, 0x2c, 0x2c, 0x28
	.byte 0x80, 0x84, 0x84, 0x80, 0x84, 0x80, 0x80, 0x84, 0x8c, 0x88, 0x88, 0x8c, 0x88, 0x8c, 0x8c, 0x88
	.byte 0x84, 0x80, 0x80, 0x84, 0x80, 0x84, 0x84, 0x80, 0x88, 0x8c, 0x8c, 0x88, 0x8c, 0x88, 0x88, 0x8c
	.byte 0xa4, 0xa0, 0xa0, 0xa4, 0xa0, 0xa4, 0xa4, 0xa0, 0xa8, 0xac, 0xac, 0xa8, 0xac, 0xa8, 0xa8, 0xac
	.byte 0xa0, 0xa4, 0xa4, 0xa0, 0xa4, 0xa0, 0xa0, 0xa4, 0xac, 0xa8, 0xa8, 0xac, 0xa8, 0xac, 0xac, 0xa8
	.byte 0x84, 0x80, 0x80, 0x84, 0x80, 0x84, 0x84, 0x80, 0x88, 0x8c, 0x8c, 0x88, 0x8c, 0x88, 0x88, 0x8c
	.byte 0x80, 0x84, 0x84, 0x80, 0x84, 0x80, 0x80, 0x84, 0x8c, 0x88, 0x88, 0x8c, 0x88, 0x8c, 0x8c, 0x88
	.byte 0xa0, 0xa4, 0xa4, 0xa0, 0xa4, 0xa0, 0xa0, 0xa4, 0xac, 0xa8, 0xa8, 0xac, 0xa8, 0xac, 0xac, 0xa8
	.byte 0xa4, 0xa0, 0xa0, 0xa4, 0xa0, 0xa4, 0xa4, 0xa0, 0xa8, 0xac, 0xac, 0xa8, 0xac, 0xa8, 0xa8, 0xac
	.byte 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08
	.byte 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08
	.byte 0x30, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28
	.byte 0x30, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28
	.byte 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08
	.byte 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08
	.byte 0x30, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28
	.byte 0x30, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28
	.byte 0x94, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88
	.byte 0x90, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88
	.byte 0xb0, 0xa0, 0xa0, 0xa0, 0xa0, 0xa0, 0xa0, 0xa0, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8
	.byte 0xb0, 0xa0, 0xa0, 0xa0, 0xa0, 0xa0, 0xa0, 0xa0, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8
	.byte 0x90, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88
	.byte 0x90, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88
	.byte 0xb0, 0xa0, 0xa0, 0xa0, 0xa0, 0xa0, 0xa0, 0xa0, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8
	.byte 0xb0, 0xa0, 0xa0, 0xa0, 0xa0, 0xa0, 0xa0, 0xa0, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8
	.byte 0x42, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0a, 0x0a, 0x0a, 0x0a, 0x0a, 0x0a, 0x0a, 0x1a
	.byte 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0a, 0x0a, 0x0a, 0x0a, 0x0a, 0x0a, 0x0a, 0x1a
	.byte 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x2a, 0x2a, 0x2a, 0x2a, 0x2a, 0x2a, 0x2a, 0x3a
	.byte 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x2a, 0x2a, 0x2a, 0x2a, 0x2a, 0x2a, 0x2a, 0x3a
	.byte 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0a, 0x0a, 0x0a, 0x0a, 0x0a, 0x0a, 0x0a, 0x1a
	.byte 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0a, 0x0a, 0x0a, 0x0a, 0x0a, 0x0a, 0x0a, 0x1a
	.byte 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x2a, 0x2a, 0x2a, 0x2a, 0x2a, 0x2a, 0x2a, 0x3a
	.byte 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x2a, 0x2a, 0x2a, 0x2a, 0x2a, 0x2a, 0x2a, 0x3e
	.byte 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x8a, 0x8a, 0x8a, 0x8a, 0x8a, 0x8a, 0x8a, 0x9a
	.byte 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x8a, 0x8a, 0x8a, 0x8a, 0x8a, 0x8a, 0x8a, 0x9a
	.byte 0xa2, 0xa2, 0xa2, 0xa2, 0xa2, 0xa2, 0xa2, 0xa2, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xba
	.byte 0xa2, 0xa2, 0xa2, 0xa2, 0xa2, 0xa2, 0xa2, 0xa2, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xba
	.byte 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x8a, 0x8a, 0x8a, 0x8a, 0x8a, 0x8a, 0x8a, 0x9a
	.byte 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x8a, 0x8a, 0x8a, 0x8a, 0x8a, 0x8a, 0x8a, 0x9a
	.byte 0xa2, 0xa2, 0xa2, 0xa2, 0xa2, 0xa2, 0xa2, 0xa2, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xba
	.byte 0xa2, 0xa2, 0xa2, 0xa2, 0xa2, 0xa2, 0xa2, 0xa2, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xba
	.section .rodata.zxn_asm_pre, "a", %progbits
	.align 2
cb_handlers:
	.word op_cb_00 + 1
	.word op_cb_01 + 1
	.word op_cb_02 + 1
	.word op_cb_03 + 1
	.word op_cb_04 + 1
	.word op_cb_05 + 1
	.word op_cb_06 + 1
	.word op_cb_07 + 1
	.word op_cb_08 + 1
	.word op_cb_09 + 1
	.word op_cb_0a + 1
	.word op_cb_0b + 1
	.word op_cb_0c + 1
	.word op_cb_0d + 1
	.word op_cb_0e + 1
	.word op_cb_0f + 1
	.word op_cb_10 + 1
	.word op_cb_11 + 1
	.word op_cb_12 + 1
	.word op_cb_13 + 1
	.word op_cb_14 + 1
	.word op_cb_15 + 1
	.word op_cb_16 + 1
	.word op_cb_17 + 1
	.word op_cb_18 + 1
	.word op_cb_19 + 1
	.word op_cb_1a + 1
	.word op_cb_1b + 1
	.word op_cb_1c + 1
	.word op_cb_1d + 1
	.word op_cb_1e + 1
	.word op_cb_1f + 1
	.word op_cb_20 + 1
	.word op_cb_21 + 1
	.word op_cb_22 + 1
	.word op_cb_23 + 1
	.word op_cb_24 + 1
	.word op_cb_25 + 1
	.word op_cb_26 + 1
	.word op_cb_27 + 1
	.word op_cb_28 + 1
	.word op_cb_29 + 1
	.word op_cb_2a + 1
	.word op_cb_2b + 1
	.word op_cb_2c + 1
	.word op_cb_2d + 1
	.word op_cb_2e + 1
	.word op_cb_2f + 1
	.word op_cb_30 + 1
	.word op_cb_31 + 1
	.word op_cb_32 + 1
	.word op_cb_33 + 1
	.word op_cb_34 + 1
	.word op_cb_35 + 1
	.word op_cb_36 + 1
	.word op_cb_37 + 1
	.word op_cb_38 + 1
	.word op_cb_39 + 1
	.word op_cb_3a + 1
	.word op_cb_3b + 1
	.word op_cb_3c + 1
	.word op_cb_3d + 1
	.word op_cb_3e + 1
	.word op_cb_3f + 1
	.word op_cb_40 + 1
	.word op_cb_41 + 1
	.word op_cb_42 + 1
	.word op_cb_43 + 1
	.word op_cb_44 + 1
	.word op_cb_45 + 1
	.word op_cb_46 + 1
	.word op_cb_47 + 1
	.word op_cb_48 + 1
	.word op_cb_49 + 1
	.word op_cb_4a + 1
	.word op_cb_4b + 1
	.word op_cb_4c + 1
	.word op_cb_4d + 1
	.word op_cb_4e + 1
	.word op_cb_4f + 1
	.word op_cb_50 + 1
	.word op_cb_51 + 1
	.word op_cb_52 + 1
	.word op_cb_53 + 1
	.word op_cb_54 + 1
	.word op_cb_55 + 1
	.word op_cb_56 + 1
	.word op_cb_57 + 1
	.word op_cb_58 + 1
	.word op_cb_59 + 1
	.word op_cb_5a + 1
	.word op_cb_5b + 1
	.word op_cb_5c + 1
	.word op_cb_5d + 1
	.word op_cb_5e + 1
	.word op_cb_5f + 1
	.word op_cb_60 + 1
	.word op_cb_61 + 1
	.word op_cb_62 + 1
	.word op_cb_63 + 1
	.word op_cb_64 + 1
	.word op_cb_65 + 1
	.word op_cb_66 + 1
	.word op_cb_67 + 1
	.word op_cb_68 + 1
	.word op_cb_69 + 1
	.word op_cb_6a + 1
	.word op_cb_6b + 1
	.word op_cb_6c + 1
	.word op_cb_6d + 1
	.word op_cb_6e + 1
	.word op_cb_6f + 1
	.word op_cb_70 + 1
	.word op_cb_71 + 1
	.word op_cb_72 + 1
	.word op_cb_73 + 1
	.word op_cb_74 + 1
	.word op_cb_75 + 1
	.word op_cb_76 + 1
	.word op_cb_77 + 1
	.word op_cb_78 + 1
	.word op_cb_79 + 1
	.word op_cb_7a + 1
	.word op_cb_7b + 1
	.word op_cb_7c + 1
	.word op_cb_7d + 1
	.word op_cb_7e + 1
	.word op_cb_7f + 1
	.word op_cb_80 + 1
	.word op_cb_81 + 1
	.word op_cb_82 + 1
	.word op_cb_83 + 1
	.word op_cb_84 + 1
	.word op_cb_85 + 1
	.word op_cb_86 + 1
	.word op_cb_87 + 1
	.word op_cb_88 + 1
	.word op_cb_89 + 1
	.word op_cb_8a + 1
	.word op_cb_8b + 1
	.word op_cb_8c + 1
	.word op_cb_8d + 1
	.word op_cb_8e + 1
	.word op_cb_8f + 1
	.word op_cb_90 + 1
	.word op_cb_91 + 1
	.word op_cb_92 + 1
	.word op_cb_93 + 1
	.word op_cb_94 + 1
	.word op_cb_95 + 1
	.word op_cb_96 + 1
	.word op_cb_97 + 1
	.word op_cb_98 + 1
	.word op_cb_99 + 1
	.word op_cb_9a + 1
	.word op_cb_9b + 1
	.word op_cb_9c + 1
	.word op_cb_9d + 1
	.word op_cb_9e + 1
	.word op_cb_9f + 1
	.word op_cb_a0 + 1
	.word op_cb_a1 + 1
	.word op_cb_a2 + 1
	.word op_cb_a3 + 1
	.word op_cb_a4 + 1
	.word op_cb_a5 + 1
	.word op_cb_a6 + 1
	.word op_cb_a7 + 1
	.word op_cb_a8 + 1
	.word op_cb_a9 + 1
	.word op_cb_aa + 1
	.word op_cb_ab + 1
	.word op_cb_ac + 1
	.word op_cb_ad + 1
	.word op_cb_ae + 1
	.word op_cb_af + 1
	.word op_cb_b0 + 1
	.word op_cb_b1 + 1
	.word op_cb_b2 + 1
	.word op_cb_b3 + 1
	.word op_cb_b4 + 1
	.word op_cb_b5 + 1
	.word op_cb_b6 + 1
	.word op_cb_b7 + 1
	.word op_cb_b8 + 1
	.word op_cb_b9 + 1
	.word op_cb_ba + 1
	.word op_cb_bb + 1
	.word op_cb_bc + 1
	.word op_cb_bd + 1
	.word op_cb_be + 1
	.word op_cb_bf + 1
	.word op_cb_c0 + 1
	.word op_cb_c1 + 1
	.word op_cb_c2 + 1
	.word op_cb_c3 + 1
	.word op_cb_c4 + 1
	.word op_cb_c5 + 1
	.word op_cb_c6 + 1
	.word op_cb_c7 + 1
	.word op_cb_c8 + 1
	.word op_cb_c9 + 1
	.word op_cb_ca + 1
	.word op_cb_cb + 1
	.word op_cb_cc + 1
	.word op_cb_cd + 1
	.word op_cb_ce + 1
	.word op_cb_cf + 1
	.word op_cb_d0 + 1
	.word op_cb_d1 + 1
	.word op_cb_d2 + 1
	.word op_cb_d3 + 1
	.word op_cb_d4 + 1
	.word op_cb_d5 + 1
	.word op_cb_d6 + 1
	.word op_cb_d7 + 1
	.word op_cb_d8 + 1
	.word op_cb_d9 + 1
	.word op_cb_da + 1
	.word op_cb_db + 1
	.word op_cb_dc + 1
	.word op_cb_dd + 1
	.word op_cb_de + 1
	.word op_cb_df + 1
	.word op_cb_e0 + 1
	.word op_cb_e1 + 1
	.word op_cb_e2 + 1
	.word op_cb_e3 + 1
	.word op_cb_e4 + 1
	.word op_cb_e5 + 1
	.word op_cb_e6 + 1
	.word op_cb_e7 + 1
	.word op_cb_e8 + 1
	.word op_cb_e9 + 1
	.word op_cb_ea + 1
	.word op_cb_eb + 1
	.word op_cb_ec + 1
	.word op_cb_ed + 1
	.word op_cb_ee + 1
	.word op_cb_ef + 1
	.word op_cb_f0 + 1
	.word op_cb_f1 + 1
	.word op_cb_f2 + 1
	.word op_cb_f3 + 1
	.word op_cb_f4 + 1
	.word op_cb_f5 + 1
	.word op_cb_f6 + 1
	.word op_cb_f7 + 1
	.word op_cb_f8 + 1
	.word op_cb_f9 + 1
	.word op_cb_fa + 1
	.word op_cb_fb + 1
	.word op_cb_fc + 1
	.word op_cb_fd + 1
	.word op_cb_fe + 1
	.word op_cb_ff + 1
ed_handlers:
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word op_ed_40 + 1
	.word op_ed_41 + 1
	.word op_ed_42 + 1
	.word op_ed_43 + 1
	.word op_ed_44 + 1
	.word other + 1
	.word op_ed_46 + 1
	.word other + 1
	.word op_ed_48 + 1
	.word op_ed_49 + 1
	.word op_ed_4a + 1
	.word op_ed_4b + 1
	.word op_ed_44 + 1
	.word other + 1
	.word op_ed_46 + 1
	.word other + 1
	.word op_ed_50 + 1
	.word op_ed_51 + 1
	.word op_ed_52 + 1
	.word op_ed_53 + 1
	.word op_ed_44 + 1
	.word other + 1
	.word op_ed_56 + 1
	.word op_ed_57 + 1
	.word op_ed_58 + 1
	.word op_ed_59 + 1
	.word op_ed_5a + 1
	.word op_ed_5b + 1
	.word op_ed_44 + 1
	.word other + 1
	.word op_ed_5e + 1
	.word op_ed_5f + 1
	.word op_ed_60 + 1
	.word op_ed_61 + 1
	.word op_ed_62 + 1
	.word op_ed_63 + 1
	.word op_ed_44 + 1
	.word other + 1
	.word op_ed_46 + 1
	.word other + 1
	.word op_ed_68 + 1
	.word op_ed_69 + 1
	.word op_ed_6a + 1
	.word op_ed_6b + 1
	.word op_ed_44 + 1
	.word other + 1
	.word op_ed_46 + 1
	.word other + 1
	.word op_ed_70 + 1
	.word other + 1
	.word op_ed_72 + 1
	.word op_ed_73 + 1
	.word op_ed_44 + 1
	.word other + 1
	.word op_ed_56 + 1
	.word other + 1
	.word op_ed_78 + 1
	.word op_ed_79 + 1
	.word op_ed_7a + 1
	.word op_ed_7b + 1
	.word op_ed_44 + 1
	.word other + 1
	.word op_ed_5e + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word op_ed_a0 + 1
	.word op_ed_a1 + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word op_ed_a8 + 1
	.word op_ed_a9 + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word op_ed_b0 + 1
	.word op_ed_b1 + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word op_ed_b8 + 1
	.word op_ed_b9 + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
	.word other + 1
xy_handlers:
	.word op_xy_00 + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word op_xy_04 + 1
	.word op_xy_05 + 1
	.word op_xy_06 + 1
	.word xy_main + 1
	.word xy_main + 1
	.word op_xy_09 + 1
	.word xy_main + 1
	.word xy_main + 1
	.word op_xy_0c + 1
	.word op_xy_0d + 1
	.word op_xy_0e + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word op_xy_14 + 1
	.word op_xy_15 + 1
	.word op_xy_16 + 1
	.word xy_main + 1
	.word xy_main + 1
	.word op_xy_19 + 1
	.word xy_main + 1
	.word xy_main + 1
	.word op_xy_1c + 1
	.word op_xy_1d + 1
	.word op_xy_1e + 1
	.word xy_main + 1
	.word xy_main + 1
	.word op_xy_21 + 1
	.word op_xy_22 + 1
	.word op_xy_23 + 1
	.word op_xy_24 + 1
	.word op_xy_25 + 1
	.word op_xy_26 + 1
	.word xy_main + 1
	.word xy_main + 1
	.word op_xy_29 + 1
	.word op_xy_2a + 1
	.word op_xy_2b + 1
	.word op_xy_2c + 1
	.word op_xy_2d + 1
	.word op_xy_2e + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word op_xy_34 + 1
	.word op_xy_35 + 1
	.word op_xy_36 + 1
	.word 0
	.word xy_main + 1
	.word op_xy_39 + 1
	.word xy_main + 1
	.word xy_main + 1
	.word op_xy_3c + 1
	.word op_xy_3d + 1
	.word op_xy_3e + 1
	.word 0
	.word op_xy_00 + 1
	.word op_xy_41 + 1
	.word op_xy_42 + 1
	.word op_xy_43 + 1
	.word op_xy_44 + 1
	.word op_xy_45 + 1
	.word op_xy_46 + 1
	.word op_xy_47 + 1
	.word op_xy_48 + 1
	.word op_xy_00 + 1
	.word op_xy_4a + 1
	.word op_xy_4b + 1
	.word op_xy_4c + 1
	.word op_xy_4d + 1
	.word op_xy_4e + 1
	.word op_xy_4f + 1
	.word op_xy_50 + 1
	.word op_xy_51 + 1
	.word op_xy_00 + 1
	.word op_xy_53 + 1
	.word op_xy_54 + 1
	.word op_xy_55 + 1
	.word op_xy_56 + 1
	.word op_xy_57 + 1
	.word op_xy_58 + 1
	.word op_xy_59 + 1
	.word op_xy_5a + 1
	.word op_xy_00 + 1
	.word op_xy_5c + 1
	.word op_xy_5d + 1
	.word op_xy_5e + 1
	.word op_xy_5f + 1
	.word op_xy_60 + 1
	.word op_xy_61 + 1
	.word op_xy_62 + 1
	.word op_xy_63 + 1
	.word op_xy_00 + 1
	.word op_xy_65 + 1
	.word op_xy_66 + 1
	.word op_xy_67 + 1
	.word op_xy_68 + 1
	.word op_xy_69 + 1
	.word op_xy_6a + 1
	.word op_xy_6b + 1
	.word op_xy_6c + 1
	.word op_xy_00 + 1
	.word op_xy_6e + 1
	.word op_xy_6f + 1
	.word op_xy_70 + 1
	.word op_xy_71 + 1
	.word op_xy_72 + 1
	.word op_xy_73 + 1
	.word op_xy_74 + 1
	.word op_xy_75 + 1
	.word xy_main + 1
	.word op_xy_77 + 1
	.word op_xy_78 + 1
	.word op_xy_79 + 1
	.word op_xy_7a + 1
	.word op_xy_7b + 1
	.word op_xy_7c + 1
	.word op_xy_7d + 1
	.word op_xy_7e + 1
	.word op_xy_00 + 1
	.word op_xy_80 + 1
	.word op_xy_81 + 1
	.word op_xy_82 + 1
	.word op_xy_83 + 1
	.word op_xy_84 + 1
	.word op_xy_85 + 1
	.word op_xy_86 + 1
	.word op_xy_87 + 1
	.word op_xy_88 + 1
	.word op_xy_89 + 1
	.word op_xy_8a + 1
	.word op_xy_8b + 1
	.word op_xy_8c + 1
	.word op_xy_8d + 1
	.word op_xy_8e + 1
	.word op_xy_8f + 1
	.word op_xy_90 + 1
	.word op_xy_91 + 1
	.word op_xy_92 + 1
	.word op_xy_93 + 1
	.word op_xy_94 + 1
	.word op_xy_95 + 1
	.word op_xy_96 + 1
	.word op_xy_97 + 1
	.word op_xy_98 + 1
	.word op_xy_99 + 1
	.word op_xy_9a + 1
	.word op_xy_9b + 1
	.word op_xy_9c + 1
	.word op_xy_9d + 1
	.word op_xy_9e + 1
	.word op_xy_9f + 1
	.word op_xy_a0 + 1
	.word op_xy_a1 + 1
	.word op_xy_a2 + 1
	.word op_xy_a3 + 1
	.word op_xy_a4 + 1
	.word op_xy_a5 + 1
	.word op_xy_a6 + 1
	.word op_xy_a7 + 1
	.word op_xy_a8 + 1
	.word op_xy_a9 + 1
	.word op_xy_aa + 1
	.word op_xy_ab + 1
	.word op_xy_ac + 1
	.word op_xy_ad + 1
	.word op_xy_ae + 1
	.word op_xy_af + 1
	.word op_xy_b0 + 1
	.word op_xy_b1 + 1
	.word op_xy_b2 + 1
	.word op_xy_b3 + 1
	.word op_xy_b4 + 1
	.word op_xy_b5 + 1
	.word op_xy_b6 + 1
	.word op_xy_b7 + 1
	.word op_xy_b8 + 1
	.word op_xy_b9 + 1
	.word op_xy_ba + 1
	.word op_xy_bb + 1
	.word op_xy_bc + 1
	.word op_xy_bd + 1
	.word op_xy_be + 1
	.word op_xy_bf + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_cb + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word 0
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word op_xy_e1 + 1
	.word xy_main + 1
	.word op_xy_e3 + 1
	.word xy_main + 1
	.word op_xy_e5 + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word op_xy_e9 + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word op_xy_f9 + 1
	.word xy_main + 1
	.word xy_main + 1
	.word xy_main + 1
	.word 0
	.word xy_main + 1
	.word xy_main + 1
xycb_handlers:
	.word op_xycb_00 + 1
	.word op_xycb_01 + 1
	.word op_xycb_02 + 1
	.word op_xycb_03 + 1
	.word op_xycb_04 + 1
	.word op_xycb_05 + 1
	.word op_xycb_06 + 1
	.word op_xycb_07 + 1
	.word op_xycb_08 + 1
	.word op_xycb_09 + 1
	.word op_xycb_0a + 1
	.word op_xycb_0b + 1
	.word op_xycb_0c + 1
	.word op_xycb_0d + 1
	.word op_xycb_0e + 1
	.word op_xycb_0f + 1
	.word op_xycb_10 + 1
	.word op_xycb_11 + 1
	.word op_xycb_12 + 1
	.word op_xycb_13 + 1
	.word op_xycb_14 + 1
	.word op_xycb_15 + 1
	.word op_xycb_16 + 1
	.word op_xycb_17 + 1
	.word op_xycb_18 + 1
	.word op_xycb_19 + 1
	.word op_xycb_1a + 1
	.word op_xycb_1b + 1
	.word op_xycb_1c + 1
	.word op_xycb_1d + 1
	.word op_xycb_1e + 1
	.word op_xycb_1f + 1
	.word op_xycb_20 + 1
	.word op_xycb_21 + 1
	.word op_xycb_22 + 1
	.word op_xycb_23 + 1
	.word op_xycb_24 + 1
	.word op_xycb_25 + 1
	.word op_xycb_26 + 1
	.word op_xycb_27 + 1
	.word op_xycb_28 + 1
	.word op_xycb_29 + 1
	.word op_xycb_2a + 1
	.word op_xycb_2b + 1
	.word op_xycb_2c + 1
	.word op_xycb_2d + 1
	.word op_xycb_2e + 1
	.word op_xycb_2f + 1
	.word op_xycb_30 + 1
	.word op_xycb_31 + 1
	.word op_xycb_32 + 1
	.word op_xycb_33 + 1
	.word op_xycb_34 + 1
	.word op_xycb_35 + 1
	.word op_xycb_36 + 1
	.word op_xycb_37 + 1
	.word op_xycb_38 + 1
	.word op_xycb_39 + 1
	.word op_xycb_3a + 1
	.word op_xycb_3b + 1
	.word op_xycb_3c + 1
	.word op_xycb_3d + 1
	.word op_xycb_3e + 1
	.word op_xycb_3f + 1
	.word op_xycb_40 + 1
	.word op_xycb_41 + 1
	.word op_xycb_42 + 1
	.word op_xycb_43 + 1
	.word op_xycb_44 + 1
	.word op_xycb_45 + 1
	.word op_xycb_46 + 1
	.word op_xycb_47 + 1
	.word op_xycb_48 + 1
	.word op_xycb_49 + 1
	.word op_xycb_4a + 1
	.word op_xycb_4b + 1
	.word op_xycb_4c + 1
	.word op_xycb_4d + 1
	.word op_xycb_4e + 1
	.word op_xycb_4f + 1
	.word op_xycb_50 + 1
	.word op_xycb_51 + 1
	.word op_xycb_52 + 1
	.word op_xycb_53 + 1
	.word op_xycb_54 + 1
	.word op_xycb_55 + 1
	.word op_xycb_56 + 1
	.word op_xycb_57 + 1
	.word op_xycb_58 + 1
	.word op_xycb_59 + 1
	.word op_xycb_5a + 1
	.word op_xycb_5b + 1
	.word op_xycb_5c + 1
	.word op_xycb_5d + 1
	.word op_xycb_5e + 1
	.word op_xycb_5f + 1
	.word op_xycb_60 + 1
	.word op_xycb_61 + 1
	.word op_xycb_62 + 1
	.word op_xycb_63 + 1
	.word op_xycb_64 + 1
	.word op_xycb_65 + 1
	.word op_xycb_66 + 1
	.word op_xycb_67 + 1
	.word op_xycb_68 + 1
	.word op_xycb_69 + 1
	.word op_xycb_6a + 1
	.word op_xycb_6b + 1
	.word op_xycb_6c + 1
	.word op_xycb_6d + 1
	.word op_xycb_6e + 1
	.word op_xycb_6f + 1
	.word op_xycb_70 + 1
	.word op_xycb_71 + 1
	.word op_xycb_72 + 1
	.word op_xycb_73 + 1
	.word op_xycb_74 + 1
	.word op_xycb_75 + 1
	.word op_xycb_76 + 1
	.word op_xycb_77 + 1
	.word op_xycb_78 + 1
	.word op_xycb_79 + 1
	.word op_xycb_7a + 1
	.word op_xycb_7b + 1
	.word op_xycb_7c + 1
	.word op_xycb_7d + 1
	.word op_xycb_7e + 1
	.word op_xycb_7f + 1
	.word op_xycb_80 + 1
	.word op_xycb_81 + 1
	.word op_xycb_82 + 1
	.word op_xycb_83 + 1
	.word op_xycb_84 + 1
	.word op_xycb_85 + 1
	.word op_xycb_86 + 1
	.word op_xycb_87 + 1
	.word op_xycb_88 + 1
	.word op_xycb_89 + 1
	.word op_xycb_8a + 1
	.word op_xycb_8b + 1
	.word op_xycb_8c + 1
	.word op_xycb_8d + 1
	.word op_xycb_8e + 1
	.word op_xycb_8f + 1
	.word op_xycb_90 + 1
	.word op_xycb_91 + 1
	.word op_xycb_92 + 1
	.word op_xycb_93 + 1
	.word op_xycb_94 + 1
	.word op_xycb_95 + 1
	.word op_xycb_96 + 1
	.word op_xycb_97 + 1
	.word op_xycb_98 + 1
	.word op_xycb_99 + 1
	.word op_xycb_9a + 1
	.word op_xycb_9b + 1
	.word op_xycb_9c + 1
	.word op_xycb_9d + 1
	.word op_xycb_9e + 1
	.word op_xycb_9f + 1
	.word op_xycb_a0 + 1
	.word op_xycb_a1 + 1
	.word op_xycb_a2 + 1
	.word op_xycb_a3 + 1
	.word op_xycb_a4 + 1
	.word op_xycb_a5 + 1
	.word op_xycb_a6 + 1
	.word op_xycb_a7 + 1
	.word op_xycb_a8 + 1
	.word op_xycb_a9 + 1
	.word op_xycb_aa + 1
	.word op_xycb_ab + 1
	.word op_xycb_ac + 1
	.word op_xycb_ad + 1
	.word op_xycb_ae + 1
	.word op_xycb_af + 1
	.word op_xycb_b0 + 1
	.word op_xycb_b1 + 1
	.word op_xycb_b2 + 1
	.word op_xycb_b3 + 1
	.word op_xycb_b4 + 1
	.word op_xycb_b5 + 1
	.word op_xycb_b6 + 1
	.word op_xycb_b7 + 1
	.word op_xycb_b8 + 1
	.word op_xycb_b9 + 1
	.word op_xycb_ba + 1
	.word op_xycb_bb + 1
	.word op_xycb_bc + 1
	.word op_xycb_bd + 1
	.word op_xycb_be + 1
	.word op_xycb_bf + 1
	.word op_xycb_c0 + 1
	.word op_xycb_c1 + 1
	.word op_xycb_c2 + 1
	.word op_xycb_c3 + 1
	.word op_xycb_c4 + 1
	.word op_xycb_c5 + 1
	.word op_xycb_c6 + 1
	.word op_xycb_c7 + 1
	.word op_xycb_c8 + 1
	.word op_xycb_c9 + 1
	.word op_xycb_ca + 1
	.word op_xycb_cb + 1
	.word op_xycb_cc + 1
	.word op_xycb_cd + 1
	.word op_xycb_ce + 1
	.word op_xycb_cf + 1
	.word op_xycb_d0 + 1
	.word op_xycb_d1 + 1
	.word op_xycb_d2 + 1
	.word op_xycb_d3 + 1
	.word op_xycb_d4 + 1
	.word op_xycb_d5 + 1
	.word op_xycb_d6 + 1
	.word op_xycb_d7 + 1
	.word op_xycb_d8 + 1
	.word op_xycb_d9 + 1
	.word op_xycb_da + 1
	.word op_xycb_db + 1
	.word op_xycb_dc + 1
	.word op_xycb_dd + 1
	.word op_xycb_de + 1
	.word op_xycb_df + 1
	.word op_xycb_e0 + 1
	.word op_xycb_e1 + 1
	.word op_xycb_e2 + 1
	.word op_xycb_e3 + 1
	.word op_xycb_e4 + 1
	.word op_xycb_e5 + 1
	.word op_xycb_e6 + 1
	.word op_xycb_e7 + 1
	.word op_xycb_e8 + 1
	.word op_xycb_e9 + 1
	.word op_xycb_ea + 1
	.word op_xycb_eb + 1
	.word op_xycb_ec + 1
	.word op_xycb_ed + 1
	.word op_xycb_ee + 1
	.word op_xycb_ef + 1
	.word op_xycb_f0 + 1
	.word op_xycb_f1 + 1
	.word op_xycb_f2 + 1
	.word op_xycb_f3 + 1
	.word op_xycb_f4 + 1
	.word op_xycb_f5 + 1
	.word op_xycb_f6 + 1
	.word op_xycb_f7 + 1
	.word op_xycb_f8 + 1
	.word op_xycb_f9 + 1
	.word op_xycb_fa + 1
	.word op_xycb_fb + 1
	.word op_xycb_fc + 1
	.word op_xycb_fd + 1
	.word op_xycb_fe + 1
	.word op_xycb_ff + 1
#if PICO_ON_DEVICE || defined(NEXHOST_RAM_SECTIONS)
	.section .time_critical.zxn_asm_run, "ax", %progbits
#else
	.section .text.zxn_asm_run, "ax", %progbits
#endif

	.size zxn_asm_run, . - zxn_asm_run
