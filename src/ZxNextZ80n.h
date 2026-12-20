// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
#pragma once

#include "Z80.h"

// The instructions that the Z80N of the ZX Spectrum Next has more than a Z80 (Jam tier only).
//
// They all start with 0xED, at codes that are two NOPs on a Z80. The Z80 core calls its "illegal"
// callback for those codes with PC still at the 0xED: zxNextZ80n runs the instruction there and
// gives its T-states. This needs no change to the Z80 core. A code that is not an instruction of
// the Z80N is two NOPs, as before (8 T-states).
//
// All of them, as the core 3.02 of the Next has them (T-states in brackets):
//   ED 23     SWAPNIB         A = its two nibbles swapped (8)
//   ED 24     MIRROR A        A = its bits in the other order (8)
//   ED 27 n   TEST n          the flags of AND n, A is not changed (11)
//   ED 28     BSLA DE,B       DE = DE << (B & 31) (8)
//   ED 29     BSRA DE,B       DE = DE >> (B & 31), the sign comes in (8)
//   ED 2A     BSRL DE,B       DE = DE >> (B & 31), 0 comes in (8)
//   ED 2B     BSRF DE,B       DE = DE >> (B & 31), 1 comes in (8)
//   ED 2C     BRLC DE,B       DE rotated left by B & 15 (8)
//   ED 30     MUL D,E         DE = D * E (8)
//   ED 31     ADD HL,A        HL = HL + A, carry 0, other flags kept (8)
//   ED 32     ADD DE,A        (8)
//   ED 33     ADD BC,A        (8)
//   ED 34 nn  ADD HL,nn       no flags (16)
//   ED 35 nn  ADD DE,nn       (16)
//   ED 36 nn  ADD BC,nn       (16)
//   ED 8A h l PUSH nn         the word is big-endian in the code (23)
//   ED 90     OUTINB          OUT (C),(HL), HL + 1, B and the flags not changed (16)
//   ED 91 r n NEXTREG r,n     write register r (20)
//   ED 92 r   NEXTREG r,A     (17)
//   ED 93     PIXELDN         HL = the screen address of the pixel line below (8)
//   ED 94     PIXELAD         HL = the screen address of pixel X = E, Y = D (8)
//   ED 95     SETAE           A = 0x80 >> (E & 7) (8)
//   ED 98     JP (C)          PC = (PC & 0xC000) + (IN (C) << 6), PC after the instruction (13)
//   ED A4     LDIX            as LDI, but (DE) is not written when the byte is A (16)
//   ED A5     LDWS            (DE) = (HL), L + 1, D + 1, the flags of INC D (14)
//   ED AC     LDDX            as LDIX with HL - 1, DE still + 1 (16)
//   ED B4     LDIRX           LDIX until BC is 0 (21 for each byte, 16 for the last)
//   ED B7     LDPIRX          as LDIRX, the byte from (HL & 0xFFF8) + (E & 7), HL not changed (21/16)
//   ED BC     LDDRX           LDDX until BC is 0 (21/16)
// The block instructions have the flags of LDI and are repeated by running the instruction again,
// as the Z80 core does it with LDIR: an interrupt can come between two bytes.
//
// writeReg(reg, value, tstates) is called for NEXTREG, with the T-states of the instruction.

#define ZX_NEXT_Z80N_SF 0x80
#define ZX_NEXT_Z80N_ZF 0x40
#define ZX_NEXT_Z80N_YF 0x20
#define ZX_NEXT_Z80N_HF 0x10
#define ZX_NEXT_Z80N_XF 0x08
#define ZX_NEXT_Z80N_PF 0x04
#define ZX_NEXT_Z80N_NF 0x02
#define ZX_NEXT_Z80N_CF 0x01

static inline uint8_t zxNextZ80nParity(uint32_t v) {
  v ^= v >> 4;
  v ^= v >> 2;
  v ^= v >> 1;
  return (v & 1) ? 0 : ZX_NEXT_Z80N_PF;
}

template <typename WriteReg>
static inline zuint8 zxNextZ80n(Z80* cpu, zuint8 opcode, WriteReg writeReg) {
  void* const ctx = cpu->context;
  const uint16_t pc = Z80_PC(*cpu);
  uint8_t& a = Z80_A(*cpu);
  uint8_t& f = Z80_F(*cpu);
  cpu->q = 0;
  switch (opcode) {
    case 0x23: // SWAPNIB
      a = (uint8_t)((a << 4) | (a >> 4));
      Z80_PC(*cpu) = pc + 2;
      return 8;
    case 0x24: { // MIRROR A
      uint32_t v = a, r = 0;
      for (uint32_t i = 0; i < 8; ++i) { r = (r << 1) | (v & 1); v >>= 1; }
      a = (uint8_t)r;
      Z80_PC(*cpu) = pc + 2;
      return 8;
    }
    case 0x27: { // TEST n
      const uint8_t r = a & cpu->fetch(ctx, (uint16_t)(pc + 2));
      f = (r & (ZX_NEXT_Z80N_SF | ZX_NEXT_Z80N_YF | ZX_NEXT_Z80N_XF)) | (r ? 0 : ZX_NEXT_Z80N_ZF) | ZX_NEXT_Z80N_HF | zxNextZ80nParity(r);
      cpu->q = f;
      Z80_PC(*cpu) = pc + 3;
      return 11;
    }
    case 0x28: // BSLA DE,B
      Z80_DE(*cpu) = (uint16_t)((uint32_t)Z80_DE(*cpu) << (Z80_B(*cpu) & 31));
      Z80_PC(*cpu) = pc + 2;
      return 8;
    case 0x29: // BSRA DE,B
    case 0x2A: // BSRL DE,B
    case 0x2B: { // BSRF DE,B
      const uint32_t de = Z80_DE(*cpu);
      const uint32_t fill = opcode == 0x29 ? (de >> 15) & 1 : opcode & 1;
      // 17 bits with the bit that comes in on top, shifted as a signed number
      int32_t v = (int32_t)((de | (fill << 16)) << 15) >> 15;
      const uint32_t n = Z80_B(*cpu) & 31;
      v >>= n > 16 ? 16 : n;
      Z80_DE(*cpu) = (uint16_t)v;
      Z80_PC(*cpu) = pc + 2;
      return 8;
    }
    case 0x2C: { // BRLC DE,B
      const uint32_t de = Z80_DE(*cpu), n = Z80_B(*cpu) & 15;
      Z80_DE(*cpu) = (uint16_t)((de << n) | (de >> (16 - n)));
      Z80_PC(*cpu) = pc + 2;
      return 8;
    }
    case 0x30: // MUL D,E
      Z80_DE(*cpu) = (uint16_t)(Z80_D(*cpu) * Z80_E(*cpu));
      Z80_PC(*cpu) = pc + 2;
      return 8;
    case 0x31: // ADD HL,A
    case 0x32: // ADD DE,A
    case 0x33: { // ADD BC,A
      if (opcode == 0x31) Z80_HL(*cpu) = (uint16_t)(Z80_HL(*cpu) + a);
      else if (opcode == 0x32) Z80_DE(*cpu) = (uint16_t)(Z80_DE(*cpu) + a);
      else Z80_BC(*cpu) = (uint16_t)(Z80_BC(*cpu) + a);
      f &= ~ZX_NEXT_Z80N_CF;
      cpu->q = f;
      Z80_PC(*cpu) = pc + 2;
      return 8;
    }
    case 0x34: // ADD HL,nn
    case 0x35: // ADD DE,nn
    case 0x36: { // ADD BC,nn
      const uint16_t nn = cpu->fetch(ctx, (uint16_t)(pc + 2)) | (cpu->fetch(ctx, (uint16_t)(pc + 3)) << 8);
      if (opcode == 0x34) Z80_HL(*cpu) = (uint16_t)(Z80_HL(*cpu) + nn);
      else if (opcode == 0x35) Z80_DE(*cpu) = (uint16_t)(Z80_DE(*cpu) + nn);
      else Z80_BC(*cpu) = (uint16_t)(Z80_BC(*cpu) + nn);
      Z80_PC(*cpu) = pc + 4;
      return 16;
    }
    case 0x8A: { // PUSH nn, big-endian
      const uint8_t hi = cpu->fetch(ctx, (uint16_t)(pc + 2));
      const uint8_t lo = cpu->fetch(ctx, (uint16_t)(pc + 3));
      uint16_t sp = Z80_SP(*cpu);
      cpu->write(ctx, --sp, hi);
      cpu->write(ctx, --sp, lo);
      Z80_SP(*cpu) = sp;
      Z80_PC(*cpu) = pc + 4;
      return 23;
    }
    case 0x90: { // OUTINB
      const uint16_t hl = Z80_HL(*cpu);
      cpu->out(ctx, Z80_BC(*cpu), cpu->read(ctx, hl));
      Z80_HL(*cpu) = (uint16_t)(hl + 1);
      Z80_PC(*cpu) = pc + 2;
      return 16;
    }
    case 0x91: { // NEXTREG r,n
      const uint8_t r = cpu->fetch(ctx, (uint16_t)(pc + 2));
      const uint8_t n = cpu->fetch(ctx, (uint16_t)(pc + 3));
      Z80_PC(*cpu) = pc + 4;
      writeReg(r, n, 20);
      return 20;
    }
    case 0x92: { // NEXTREG r,A
      const uint8_t r = cpu->fetch(ctx, (uint16_t)(pc + 2));
      Z80_PC(*cpu) = pc + 3;
      writeReg(r, a, 17);
      return 17;
    }
    case 0x93: { // PIXELDN
      const uint32_t h = Z80_H(*cpu), l = Z80_L(*cpu);
      // The line in the screen as H4 H3 L7 L6 L5 H2 H1 H0, plus 1
      const uint32_t t = ((((h >> 3) & 3) << 6) | (((l >> 5) & 7) << 3) | (h & 7)) + 1;
      Z80_H(*cpu) = (uint8_t)((h & 0xE0) | (((t >> 6) & 3) << 3) | (t & 7));
      Z80_L(*cpu) = (uint8_t)((((t >> 3) & 7) << 5) | (l & 0x1F));
      Z80_PC(*cpu) = pc + 2;
      return 8;
    }
    case 0x94: { // PIXELAD
      const uint32_t d = Z80_D(*cpu), e = Z80_E(*cpu);
      Z80_H(*cpu) = (uint8_t)(0x40 | ((d >> 6) << 3) | (d & 7));
      Z80_L(*cpu) = (uint8_t)((((d >> 3) & 7) << 5) | (e >> 3));
      Z80_PC(*cpu) = pc + 2;
      return 8;
    }
    case 0x95: // SETAE
      a = (uint8_t)(0x80 >> (Z80_E(*cpu) & 7));
      Z80_PC(*cpu) = pc + 2;
      return 8;
    case 0x98: { // JP (C)
      const uint8_t v = cpu->in(ctx, Z80_BC(*cpu));
      Z80_PC(*cpu) = (uint16_t)(((pc + 2) & 0xC000) | (v << 6));
      return 13;
    }
    case 0xA4: // LDIX
    case 0xAC: // LDDX
    case 0xB4: // LDIRX
    case 0xBC: // LDDRX
    case 0xB7: { // LDPIRX
      uint16_t hl = Z80_HL(*cpu);
      uint16_t de = Z80_DE(*cpu);
      uint16_t bc = Z80_BC(*cpu);
      const uint16_t from = opcode == 0xB7 ? (uint16_t)((hl & 0xFFF8) | (de & 7)) : hl;
      const uint8_t t = cpu->read(ctx, from);
      if (t != a) cpu->write(ctx, de, t);
      if (opcode == 0xA4 || opcode == 0xB4) ++hl;
      else if (opcode == 0xAC || opcode == 0xBC) --hl;
      ++de;
      --bc;
      Z80_HL(*cpu) = hl;
      Z80_DE(*cpu) = de;
      Z80_BC(*cpu) = bc;
      const uint8_t n = (uint8_t)(a + t);
      f = (f & (ZX_NEXT_Z80N_SF | ZX_NEXT_Z80N_ZF | ZX_NEXT_Z80N_CF)) | (n & ZX_NEXT_Z80N_XF) | ((n << 4) & ZX_NEXT_Z80N_YF) | (bc ? ZX_NEXT_Z80N_PF : 0);
      cpu->q = f;
      if ((opcode & 0x10) && bc) return 21; // Again: PC stays at the 0xED
      Z80_PC(*cpu) = pc + 2;
      return 16;
    }
    case 0xA5: { // LDWS
      cpu->write(ctx, Z80_DE(*cpu), cpu->read(ctx, Z80_HL(*cpu)));
      Z80_L(*cpu) = (uint8_t)(Z80_L(*cpu) + 1);
      const uint8_t d = (uint8_t)(Z80_D(*cpu) + 1);
      Z80_D(*cpu) = d;
      f = (f & ZX_NEXT_Z80N_CF) | (d & (ZX_NEXT_Z80N_SF | ZX_NEXT_Z80N_YF | ZX_NEXT_Z80N_XF)) | (d ? 0 : ZX_NEXT_Z80N_ZF) |
        ((d & 0x0F) == 0 ? ZX_NEXT_Z80N_HF : 0) | (d == 0x80 ? ZX_NEXT_Z80N_PF : 0);
      cpu->q = f;
      Z80_PC(*cpu) = pc + 2;
      return 14;
    }
    default: // Two NOPs, as on a Z80
      Z80_PC(*cpu) = pc + 2;
      return 8;
  }
}
