# The ZX Spectrum Next subset ("Next light")

This fork adds a part of what a ZX Spectrum Next has to the emulator, with
one rule: what is there behaves as on a real Next, so a program written for
it runs unchanged on a Next. It is made for the Raspberry Pi Pico (RP2040)
on the Pimoroni VGA Demo Base; the graphics are in the scanline VGA builds.

## What is there

| Feature | How a program uses it |
|---|---|
| ULAplus, 64 colours | ports 0xBF3B / 0xFF3B |
| Timex screens: second screen, hi-colour (8x1 attributes), hi-res 512x192 | port 0xFF |
| Next registers | ports 0x243B / 0x253B |
| Next palettes for the ULA, 8 and 9 bit colour, ULANext | registers 0x40 to 0x44 |
| LoRes 128x96 in 256 colours, Radastan 128x96 in 16 colours | registers 0x15, 0x6A |
| Memory: the eight 8K slots, pages 0 to 15 (the 128K of RAM), RAM in place of the ROM | registers 0x50 to 0x57 |
| +3 style paging | port 0x1FFD, after bit 3 of register 0x82 is set |
| CPU speed 3.5, 7, 14, 28 MHz (as fast as the Pico manages) | register 0x07 |
| ULA scroll and clip window | registers 0x26, 0x27, 0x1A, 0x1C |
| Layer 2, 256x192 in 256 colours, with palettes, scroll, clip, layer order | registers 0x12, 0x15 to 0x18, 0x43, 0x69, 0x70, port 0x123B |
| SAVE and LOAD of the ROM straight to `.tap` files on the SD card | a switch in the tape menu |
| Two tapes in the flash: `LOAD "nextlib"`, `LOAD "nextdemo"` | no SD card needed |
| More ROMs in the reset menu, from your own files | [extra-roms.md](extra-roms.md) |

`nextlib` is a small machine code library that gives Spectrum BASIC (48 and
128) calls for all of the graphics: choose a mode, clear, plot, line,
rectangle, `PRINT #4` in every mode, palettes, scroll, clip, layer order.
`nextdemo` is a BASIC program that shows every mode with it. The manual is
[nextlib.txt](nextlib.txt); the sources are in `nextlib/`.

## What is not there

Sprites, the tilemap, copper, DMA, Layer 2 at 320x256 and 640x256, more than
128K of RAM, NextZXOS and `.nex` programs. A Pico has not the memory for
them. On the Adafruit Fruit Jam (RP2350B with 8 MB of PSRAM) the Next image
has them, except NextZXOS, and runs `.nex` games: see
[fruitjam.md](fruitjam.md).

## Limits on the Pico

- Layer 2 with the standard screen in front of it, and the blend modes, need
  more time for a scanline than the Pico has: blue lines flicker in the
  picture. Layer 2 in front fits. `nextlib` uses that.
- Pages 16 and up have no RAM: they read 255 and writes are lost.
- A change of palette or mode takes effect from the next scanline.
- Snapshots do not keep the Next state.

## How far it is tested

- On a Pico with the Pimoroni VGA Demo Base, by eye: ULAplus, the second
  screen, hi-colour, and the menu with extra ROMs.
- Everything else only on a PC: unit tests from the Next's register
  documentation (`test/host`), and the emulator's own code run on the PC
  with BASIC programs typed in and the pictures compared.
- The two tapes were run in ZEsarUX's Next machine in six set-ups (the 48K
  and 128K machines of the boot menu, NextZXOS 2.06 in 48K, 128K and USR 0
  mode, the fast 48K start): the demo runs to its end, the standard screen,
  hi-colour, hi-res, LoRes and Layer 2 are the same pictures as here, and the
  registers are as before the load afterwards. ZEsarUX does not draw Radastan
  or this ULAplus palette on its Next machine; for those two the registers
  and the screen memory were compared instead.
- On a Spectrum without the Next registers the library stops with
  "J Invalid I/O device" (seen in ZEsarUX's 48K and 128K machines).
- Not tested on a real Next.

## Step by step texts, to type in BASIC

They were written while testing and name test images by stage; a build of
this branch has all of it.

- [ulaplus-timex-test.txt](../ulaplus-timex-test.txt): ULAplus and the Timex modes
- [graphics-and-memory-test.txt](graphics-and-memory-test.txt): Next palettes, LoRes, Radastan, the memory registers
- [tape-speed-layer2-test.txt](tape-speed-layer2-test.txt): SAVE and LOAD on the SD card, speed, scroll and clip, Layer 2
- [nextlib-test.txt](nextlib-test.txt): the built-in tapes
- [nextlib.txt](nextlib.txt): the manual of the library

## Building

As upstream describes, with two additions: CMake needs Python 3 to make the
built-in tapes (`-DZX_BUILTIN_TAPES=OFF` leaves them out), and the SD card
fix for the Pimoroni library is in
[patches/pimoroni-pico-sdcard.patch](../../patches/pimoroni-pico-sdcard.patch).
Ready-made images for the Pimoroni VGA Demo Base are on the fork's
[releases page](https://github.com/beniacm/pico-zxspectrum/releases). The
images in the `uf2-*` folders are upstream's and do not have these features.
