# ULAplus and the Timex screen modes

The VGA builds that draw with `ZxScanlineVgaRenderLoop` (the Pimoroni Pico
VGA Demo Base among them) have the 64 colour palette of ULAplus and the
screen modes of the Timex SCLD. The DVI/HDMI, RGB332 and LCD builds do not:
there the ports do nothing and read 255, as on a Spectrum without them.

Everything is driven by ports, so it works from Sinclair BASIC with `OUT`
and `IN` (ports in decimal below) as well as from machine code.
[ulaplus-timex-test.txt](ulaplus-timex-test.txt) is a test to type in,
with what to expect at each step.

## ULAplus

| | |
|---|---|
| `OUT 48955,n` | n = 0..63: select palette entry n |
| `OUT 65339,c` | its colour, c = 32 * green + 4 * red + blue (green and red 0..7, blue 0..3) |
| `OUT 48955,64: OUT 65339,1` | palette on (`,0` off) |
| `IN 65339` | the selected entry, or with the mode group selected 1 = on, 0 = off |

Entry = 16 * (2 * FLASH + BRIGHT) + INK for an ink and the same + 8 + PAPER
for a paper, so FLASH and BRIGHT choose one of four tables and nothing
flashes. The border is entry 8 + border colour. After a reset the palette is
off and all entries are black.

## Timex screen modes

| | |
|---|---|
| `OUT 255,0` | the standard screen |
| `OUT 255,1` | the second screen: pixels at 24576, attributes at 30720 |
| `OUT 255,2` | hi-colour: pixels at 16384, an attribute for every 8x1 pixels at 24576 (laid out like the pixels) |
| `OUT 255,6+8*i` | hi-res, 512x192: of every 16 pixels the left 8 are the byte at 16384.. and the right 8 the byte at 24576..; ink i on paper 7-i, both bright, the border is the paper |

Bits 0-2 of port 255 are three switches (pixels from the second screen;
the second byte from the second screen's pixel area; hi-res), as in Fuse.
The port reads 255 until it has been written, then the last byte written.
While it has not been written since reset, the mode group of ULAplus
(`OUT 48955,64+mode`) selects the mode as well. In 128K mode the screens
are in the page that is displayed (5, or 7 with the shadow screen).

With the palette on, hi-colour uses it like the standard screen; hi-res
takes ink i from entry 24+i and paper and border from entry 31-i, as a
ZX Spectrum Next does.

## Limits

- A change of palette or mode takes effect from the next scanline, not in
  the middle of one.
- The grayscale bit of ULAplus is not there.
- Snapshots and quick saves do not keep the palette or the mode; a reset
  and loading a `.z80` go back to the standard screen.
- A program that writes port 255 for another reason changes the screen mode.
- ULAplus, the second screen and hi-colour have run on a Pico with the
  Pimoroni VGA Demo Base. Hi-res has been checked on the host only
  (`test/host/test_ulaplus.cpp`).

More that was added since (Next registers, LoRes, Radastan, memory paging,
Layer 2, a library for BASIC) is in [next/README.md](next/README.md). With
the shadow screen of the 128K selected the Timex modes are not shown, as on
a Next.
