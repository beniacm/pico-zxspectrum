// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// Loading a .nex file of the ZX Spectrum Next (Jam tier only), versions V1.0 to V1.2, and
// starting it as the .nexload of NextZXOS does.
//
// The file:
//   512 bytes header:
//     0 "Next", 4 "V1.x", 8 RAM needed (0 768K, 1 1792K), 9 number of banks,
//     10 screens (bit 0 Layer 2, 1 ULA, 2 LoRes, 3 Timex hi-res, 4 Timex hi-colour, 6 the
//        screens of byte 152, 7 no palette), 11 border colour, 12 SP, 14 PC (0: no start),
//     16 number of extra files, 18-129 one byte for each of the banks 0-111 (1: in the file),
//     130-133 loading bar and delays, 134 keep the Next registers, 135-137 core version,
//     138 Timex hi-res colour (port 0xFF bits 3-5), 139 the bank at 0xC000,
//     140 file handle (0: close it, 1: in BC, otherwise the address it is written to),
//     V1.2: 142 expansion bus, 143 checksum, 144 the offset of the first bank in the file,
//           148 CLI buffer, 152 more screens (1 Layer 2 320x256, 2 640x256, 3 tilemap),
//           153 copper code, 154-157 tilemap registers 0x6B, 0x6C, 0x6E, 0x6F, 158 bar y
//   then the palette (512 bytes, with Layer 2 or LoRes unless bit 7), the screens in the order
//   of the bits (Layer 2 49152, ULA 6912, LoRes 12288, hi-res 12288, hi-colour 12288), with
//   V1.2 the screens of byte 152 and 2048 bytes of copper code, and then the banks in the order
//   5, 2, 0, 1, 3, 4, 6, 7, 8, 9, ... 111, 16K each.
//
// What the program gets, as .nexload of NextZXOS leaves the machine (its source is on the Next's
// SD card, src/asm/nexload; read as a description, this is not a copy of it):
//   - a reset machine (the 128K type, all registers at their reset values, port 0x1FFD on)
//   - always: register 0x42 = 15, ULA palette entry 0x18 = 0xE3, Layer 2 off, register
//     0x15 = 1 (sprites on), the attributes cleared, border 0
//   - unless byte 134 says keep the registers: the copper stopped, register 0x06 bit 4 off and
//     bit 3 on, register 0x08 bits 7, 6, 3, 2, 1 on and 5, 0 off, 28 MHz, Layer 2 banks 9 and
//     12, transparent colour 0xE3, scrolls 0, all clip windows reset, the ULA palette the 16
//     standard colours, the Layer 2 and sprite palettes 0 to 255, fallback colour 0 (black),
//     sprite transparent index 0xE3, register 0x43 = 0x20. When the registers are kept the
//     speed is 14 MHz, as .nexload sets that while it loads.
//   - the screens loaded (Layer 2 in banks 9-11 and shown, the ULA screen in bank 5), each with
//     register 0x15, port 0x123B and port 0xFF as .nexload sets them; the border of the
//     header only with a screen
//   - the banks loaded; the RAM from page 16 on that is not loaded is cleared
//   - MMU 0xFF, 0xFF, 10, 11, 4, 5 and the entry bank in slots 6 and 7 (by the MMU only: port
//     0x7FFD is 0x10, bank 0 with the 48K ROM, and port 0xDFFD is 0, so a later write to port
//     0x7FFD pages in the bank it names, as Dizzy 1 needs)
//   - the border colour, SP and PC of the header, interrupts off, IM 1
//   - the file handle (header byte 140) when there are files for esxDOS (nextFiles): the .nex
//     stays open after its last bank, its handle in BC (140 is 1) or at the address of 140-141;
//     without files BC is 0xFFFF ("no file") and nothing is written
// Not done: the loading bar and delays, extra files, the CLI buffer, the checksum, the copper code
// and the tilemap screen (skipped).
//
// esxDOS calls (esxCall): RST 8 followed by the code of the call, when the divMMC automap
// (register 0x0A bit 4) is on and there are files. Done: F_OPEN 0x9A, F_CLOSE 0x9B, F_READ 0x9D,
// F_WRITE 0x9E, F_SEEK 0x9F, F_FGETPOS 0xA0. Any other code is logged (ZX_NEXT_LOG_ESX) and goes
// to the ROM at 0x0008 as before. The registers are those of the NextZXOS API (NextZXOS and esxDOS
// APIs, "Calling esxDOS-compatible API hooks"): a program gives the name or the address in IX and
// the seek mode in IXL; a dot command gives them in HL and L. The Jam runs no dot commands (it
// starts a .nex, a snapshot or a tape), so a call is in the program form unless the platform says
// that a dot command runs (nextEsxDot). On return: F_READ BC and DE the bytes read and HL the
// address after them; F_SEEK and F_FGETPOS BCDE the position; an error sets the carry and A.
// BraveStarr asks for its .nex's handle and reads with F_SEEK, F_READ and F_CLOSE, IX and HL the
// same (README-speed.txt). The .nxb picture packs of the nxc patches are read the same way: the
// patch's reader opens the path the loader wrote into the game (IX the name), seeks and reads.
#include "ZxSpectrum.h"
#if ZX_SPECTRUM_NEXT
#include <string.h>
#ifdef ZX_ESX_DEBUG
#include <stdio.h>
#endif
#include "hardware/watchdog.h"

static const uint8_t zx_nex_order_first[8] = { 5, 2, 0, 1, 3, 4, 6, 7 };

// Reads n bytes to p (or skips them when p is 0); gives false at the end of the file
// (Not inline and with a small buffer: a .nex is loaded from the menu, deep in the stack of the
// board, which is small)
static bool __attribute__((noinline)) zxNexRead(InputStream* is, uint8_t* p, uint32_t n) {
  uint8_t skip[64];
  while (n) {
    const uint32_t k = p ? n : (n < sizeof(skip) ? n : sizeof(skip));
    const int32_t r = is->read(p ? p : skip, k);
    if (r <= 0) return false;
    // The main loop waits while a .nex loads (1.8 MB: about 0.9 s from the card of the board):
    // the watchdog (8 s) is fed for each piece read, so a slower card does not restart the
    // board; a read that never ends still does
    watchdog_update();
    n -= r;
    if (p) p += r;
  }
  return true;
}

// The registers that .nexload sets before it loads the screens
void ZxSpectrum::nexRegisters(bool keep) {
  nextWrite(0x07, 2, 0);
  nextWrite(0x42, 15, 0);
  nextWrite(0x43, 0x00, 0);
  nextWrite(0x40, 0x18, 0);
  nextWrite(0x41, 0xE3, 0);
  writeIO(0x123B, 0);
  nextWrite(0x15, 0x01, 0);
  static const uint8_t slots[6] = { 10, 11, 4, 5, 0, 1 };
  for (uint32_t s = 0; s < 6; ++s) _mmu.writeReg(s + 2, slots[s]);
  memset(_mmu.page(10) + 0x1800, 0, 0x300);
  _borderColour = 0;
  _port254 &= ~7;
  if (keep) return;
  nextWrite(0x62, 0, 0);
  nextWrite(0x61, 0, 0);
  nextWrite(0x06, (readNextData(0x06) & ~0x10) | 0x08, 0);
  nextWrite(0x08, (readNextData(0x08) | 0xCE) & ~0x21, 0);
  nextWrite(0x07, 3, 0);
  static const uint8_t regs[][2] = {
    { 0x12, 9 }, { 0x13, 12 }, { 0x14, 0xE3 }, { 0x15, 1 }, { 0x16, 0 }, { 0x17, 0 }, { 0x1C, 0x0F },
    { 0x18, 0 }, { 0x18, 255 }, { 0x18, 0 }, { 0x18, 191 }, { 0x19, 0 }, { 0x19, 255 }, { 0x19, 0 }, { 0x19, 191 },
    { 0x1A, 0 }, { 0x1A, 255 }, { 0x1A, 0 }, { 0x1A, 191 }, { 0x1B, 0 }, { 0x1B, 159 }, { 0x1B, 0 }, { 0x1B, 255 },
    { 0x2D, 0 }, { 0x32, 0 }, { 0x33, 0 }, { 0x43, 0 }, { 0x42, 15 }
  };
  for (const auto& r : regs) nextWrite(r[0], r[1], 0);
  // The ULA palette: the 16 standard colours over and over
  static const uint8_t ula[16] = { 0x00, 0x02, 0xA0, 0xA2, 0x14, 0x16, 0xB4, 0xB6, 0x00, 0x03, 0xE0, 0xE7, 0x1C, 0x1F, 0xFC, 0xFF };
  nextWrite(0x40, 0, 0);
  for (uint32_t i = 0; i < 256; ++i) nextWrite(0x41, ula[i & 15], 0);
  // Layer 2 and the sprites: colour i is i
  for (uint8_t sel : { 0x10, 0x20 }) {
    nextWrite(0x43, sel, 0);
    nextWrite(0x40, 0, 0);
    for (uint32_t i = 0; i < 256; ++i) nextWrite(0x41, i, 0);
  }
  nextWrite(0x4A, 0, 0);
  nextWrite(0x4B, 0xE3, 0);
  _mmu.writeReg(0, 0xFF);
  _mmu.writeReg(1, 0xFF);
}

// After a screen is loaded: Layer 2 on or off (port 0x123B), register 0x15 and port 0xFF
void ZxSpectrum::nexScreen(bool layer2, uint8_t nr15, uint8_t timex) {
  writeIO(0x123B, layer2 ? 0x02 : 0x00);
  nextWrite(0x15, nr15, 0);
  writeIO(0x00FF, timex);
}

bool ZxSpectrum::loadNex(InputStream* is) {
  // The header is 512 bytes; the loader reads the first 160 (up to byte 157) and skips the rest
  uint8_t h[160];
  if (!zxNexRead(is, h, sizeof(h)) || !zxNexRead(is, 0, 512 - sizeof(h))) return false;
  if (memcmp(h, "Next", 4) != 0) return false;
  // The banks must have RAM
  for (uint32_t b = 0; b < 112; ++b) {
    if (h[18 + b] && (!_mmu.page(b << 1) || !_mmu.page((b << 1) + 1))) return false;
  }
  const bool v12 = h[4] == 'V' && h[5] == '1' && h[6] == '.' && h[7] >= '2';

  reset(ZxSpectrum128k);
  _portEnable = 0xFF;
  for (uint32_t p = 16; p < ZX_SPECTRUM_MMU_PAGES; ++p) {
    uint8_t* m = _mmu.page(p);
    if (m) memset(m, 0, 0x2000);
  }
  nexRegisters(h[134] != 0);
  uint32_t pos = 512;
  const uint32_t screens = h[10];
  // The palette
  if ((screens & 0x05) && !(screens & 0x80)) {
    pos += 512;
    // Layer 2 or (LoRes) the ULA palette with ULANext on, as .nexload does; 9 bits as with
    // register 0x44 (read in parts of 64 bytes, for the stack)
    nextWrite(0x43, (screens & 4) ? 0x01 : 0x10, 0);
    nextWrite(0x40, 0, 0);
    for (uint32_t k = 0; k < 512; k += 64) {
      uint8_t pal[64];
      if (!zxNexRead(is, pal, 64)) return false;
      for (uint32_t i = 0; i < 64; ++i) nextWrite(0x44, pal[i], 0);
    }
  }
  if (screens & 0x01) {
    // Layer 2 in banks 9 to 11
    for (uint32_t i = 0; i < 6; ++i) {
      uint8_t* m = _mmu.page(18 + i);
      if (!m || !zxNexRead(is, m, 0x2000)) return false;
    }
    pos += 49152;
    nexScreen(true, 0x01, 0x00);
  }
  if (screens & 0x02) {
    if (!zxNexRead(is, _mmu.page(10), 6912)) return false;
    pos += 6912;
    nexScreen(false, 0x01, 0x00);
  }
  if (screens & 0x04) {
    if (!zxNexRead(is, _mmu.page(10), 6144)) return false;
    if (!zxNexRead(is, _mmu.page(11), 6144)) return false;
    pos += 12288;
    nexScreen(false, 0x81, 0x03);
  }
  if (screens & 0x08) {
    if (!zxNexRead(is, _mmu.page(10), 6144)) return false;
    if (!zxNexRead(is, _mmu.page(11), 6144)) return false;
    pos += 12288;
    nexScreen(false, 0x01, 0x06 | (h[138] & 0x38));
  }
  if (screens & 0x10) {
    if (!zxNexRead(is, _mmu.page(10), 6144)) return false;
    if (!zxNexRead(is, _mmu.page(11), 6144)) return false;
    pos += 12288;
    nexScreen(false, 0x01, 0x02);
  }
  // The rest before the banks: with V1.2 the offset is in the header
  uint32_t first = v12 ? (uint32_t)h[144] | (h[145] << 8) | (h[146] << 16) | ((uint32_t)h[147] << 24) : 0;
  if (v12 && !first) {
    first = pos;
    if ((screens & 0x40) && (h[152] == 1 || h[152] == 2)) first += 81920 + 512;
    if (h[153]) first += 2048;
  }
  if (first > pos) {
    if (!zxNexRead(is, 0, first - pos)) return false;
    pos = first;
  }
  // The banks
  for (uint32_t k = 0; k < 112; ++k) {
    const uint32_t b = k < 8 ? zx_nex_order_first[k] : k;
    if (!h[18 + b]) continue;
    pos += 0x4000;
    if (!zxNexRead(is, _mmu.page(b << 1), 0x2000)) return false;
    if (!zxNexRead(is, _mmu.page((b << 1) + 1), 0x2000)) return false;
  }
  if (v12 && h[154]) {
    // The tilemap registers of the header
    nextWrite(0x6B, h[154], 0);
    nextWrite(0x6C, h[155], 0);
    nextWrite(0x6E, h[156], 0);
    nextWrite(0x6F, h[157], 0);
  }

  // The memory map
  const uint32_t entry = h[139];
  _portMem = 0x10;
  _mmu.write7ffd(_portMem, rom(_portMem));
  _mmu.writeDffd(0, _portMem);
  nextPaged();
  const uint8_t mmu[8] = { 0xFF, 0xFF, 10, 11, 4, 5, (uint8_t)(entry << 1), (uint8_t)((entry << 1) + 1) };
  for (uint32_t s = 0; s < 8; ++s) _mmu.writeReg(s, mmu[s]);
  _nexRun = true;
  tapeTrapUpdate();

  _borderColour = (screens & 0x1F) ? h[11] & 7 : 0;
  _port254 = (_port254 & ~7) | _borderColour;
  Z80_SP(_Z80) = h[12] | (h[13] << 8);
  Z80_PC(_Z80) = h[14] | (h[15] << 8);
  Z80_BC(_Z80) = 0xFFFF;
  const uint32_t handleAt = h[140] | (h[141] << 8);
  if (handleAt && _files) {
    const int32_t fh = _files->nexHandle(pos);
    if (fh >= 0) {
      if (handleAt == 1) Z80_BC(_Z80) = (uint16_t)fh;
      else writeByte(handleAt, (uint8_t)fh);
    }
  }
  _Z80.iff1 = _Z80.iff2 = 0;
  _Z80.im = 1;
  return true;
}

// ---- esxDOS calls, see the top of this file

bool ZxSpectrum::esxCall() {
  if (!_files || !(_nr[0x0A] & 0x10)) return false;
  const uint16_t sp = Z80_SP(_Z80);
  const uint16_t ret = readWord(sp);
  const uint8_t code = readByte(ret);
  const uint8_t a = Z80_A(_Z80);
  // The name or the address, and the seek mode: IX from a program, HL from a dot command
  const uint16_t addr = _esxDot ? Z80_HL(_Z80) : Z80_IX(_Z80);
  int32_t r = 0;
  uint32_t moved = 0;
  uint8_t buf[256];
  _files->callBegin();
#ifdef ZX_ESX_DEBUG
  printf("esxcall %02X from %04X A %02X BC %04X DE %04X HL %04X IX %04X\n", code, ret - 1, a, Z80_BC(_Z80), Z80_DE(_Z80), Z80_HL(_Z80), Z80_IX(_Z80));
#endif
  switch (code) {
    case 0x9A: { // F_OPEN: A the drive, the name (ends with a zero), B the mode; A the handle
      char name[256];
      uint32_t n = 0;
      for (; n < sizeof(name) - 1; ++n) {
        const uint8_t c = readByte((uint16_t)(addr + n));
        if (!c || c == 0xFF) break;
        name[n] = c;
      }
      name[n] = 0;
      // Longer than a path can be (NextZXOS: 255 at most)
      const uint8_t end = readByte((uint16_t)(addr + n));
      if (n == sizeof(name) - 1 && end && end != 0xFF) r = -ZX_NEXT_FILE_ENAMETOOLONG;
      // (bit 6, the +3DOS header in DE: not kept)
      else r = _files->open(name, Z80_B(_Z80) & 0x0F);
      if (r >= 0) Z80_A(_Z80) = (uint8_t)r;
      break;
    }
    case 0x9B: // F_CLOSE: A the handle
      r = _files->close(a);
      if (r >= 0) Z80_A(_Z80) = 0;
      break;
    case 0x9D:   // F_READ: A the handle, the address, BC the bytes; BC (and DE) the bytes read, HL after them
    case 0x9E: { // F_WRITE: the same, BC the bytes written
      const uint32_t want = Z80_BC(_Z80);
      uint32_t done = 0;
      while (done < want) {
        const uint32_t n = want - done < sizeof(buf) ? want - done : sizeof(buf);
        int32_t k;
        if (code == 0x9D) {
          k = _files->read(a, buf, n);
          for (int32_t i = 0; i < k; ++i) writeByte((uint16_t)(addr + done + i), buf[i]);
        }
        else {
          for (uint32_t i = 0; i < n; ++i) buf[i] = readByte((uint16_t)(addr + done + i));
          k = _files->write(a, buf, n);
        }
        if (k < 0) { r = k; break; }
        done += k;
        if ((uint32_t)k < n) break;
      }
      Z80_BC(_Z80) = (uint16_t)done;
      moved = done;
      if (code == 0x9D && r >= 0) {
        Z80_DE(_Z80) = (uint16_t)done;
        Z80_HL(_Z80) = (uint16_t)(addr + done);
      }
      break;
    }
    case 0x9F:   // F_SEEK: A the handle, BCDE the offset, the mode in IXL (L); BCDE the new position
    case 0xA0: { // F_FGETPOS: A the handle; BCDE the position
      r = code == 0x9F ? _files->seek(a, ((uint32_t)Z80_BC(_Z80) << 16) | Z80_DE(_Z80), addr & 0xFF) : _files->position(a);
      if (r >= 0) {
        Z80_BC(_Z80) = (uint16_t)(r >> 16);
        Z80_DE(_Z80) = (uint16_t)r;
      }
      break;
    }
    default:
      nextLog(ZX_NEXT_LOG_ESX, code, a);
      return false;
  }
  // The carry and A for an error; on after the code byte
  if (r < 0) {
    Z80_A(_Z80) = (uint8_t)-r;
    Z80_F(_Z80) |= 0x01;
  }
  else Z80_F(_Z80) &= ~0x01;
  Z80_SP(_Z80) = sp + 2;
  Z80_PC(_Z80) = ret + 1;
  _files->callEnd(code, moved, r, frames());
  return true;
}

#endif
