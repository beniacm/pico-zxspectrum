# ZX Spectrum Next games on the Adafruit Fruit Jam

The image `ZxSpectrumFruitJam_720x576x50Hz_next.uf2` is this emulator for the Adafruit Fruit
Jam. The board has an RP2350B, 8 MB of
PSRAM, HDMI out and an SD card slot. The image has the "Jam tier" of the core:

- **Enhanced ZX Spectrum games made by [nxc](https://github.com/jattree/nxc)** run on it.
  These are `.nex` files of Spectrum games with the colour clash fixed, and often Enhanced
  colour sets.
- It has the parts of the ZX Spectrum Next that such `.nex` games use: the Z80N, 2 MB of
  memory, Layer 2, sprites, the tilemap, the copper, the DMA, the alternate ROM and esxDOS file
  calls.
- It is also a **plain 48K and 128K Spectrum**, with the ULAplus and Timex screen modes of this
  fork (see [README.md](README.md) for the Pico 1 version of those).

It starts as a plain 128K Spectrum. HDMI out is 720x576 at 50 Hz; it is a DVI signal with no
sound in it, and the sound goes to the board's headphone socket and speaker. A second target,
`ZxSpectrumFruitJam_720x576x50Hz`, is the plain Spectrum for the Fruit Jam without the Next
parts.

No games, no nxc patches, no Next ROMs and no NextZXOS come with this project. You make the
`.nex` files yourself from your own games ([nxc-build.md](nxc-build.md)).

**One clock: 336 MHz with the core at 1.30 V.** There is no other clock, no setting and no
fallback; a restart after a hang or a fault starts at 336 MHz again. This was proven on one
board only. A chip that does not run at 336 MHz and 1.30 V would need another build.

## Flashing

1. Start the Fruit Jam in the USB boot loader of its RP2350, as Adafruit's guide for the board
   describes. It then shows up on the PC as a USB drive.
2. Copy `ZxSpectrumFruitJam_720x576x50Hz_next.uf2` onto it. The board restarts into the
   emulator.

## The SD card

The image reads and writes only inside the folder `/zxspectrum`:

| Path | What |
|---|---|
| `/zxspectrum/nex/` | `.nex` files (any name ending in `.nex`, subfolders allowed). Files that a game reads at run time go next to its `.nex`. |
| `/zxspectrum/snapshots/` | `.z80` snapshots |
| `/zxspectrum/tapes/` | `.tap` and `.tzx` tapes |
| `/zxspectrum/fruitjam.cfg` | settings that the board writes (sound out, video) |
| `.dcache` in each folder | the file list cache. The board makes it again at start when the number of files changed. |

**The card guard.** The card can hold other files. The Next image writes, creates, renames and
deletes only inside `/zxspectrum`, and never with `..` in a path. The FatFs calls that write are
wrapped (`src/fruitjam/FruitJamFsGuard.c`), and anything outside is refused, whether it comes
from the menu, a game's esxDOS calls or the control port. A game that reads files at run time
reads them next to its `.nex`; a name that starts with `/` is under `/zxspectrum`.

## Making the games

See [nxc-build.md](nxc-build.md): `tools/nxc_build.py` runs nxc's converter over your own game
files and writes the `.nex` files. Copy them to `/zxspectrum/nex`. If the board is running,
press 5 in the file list to read the folder again.

## Using it

- **The menu**: F1 on a USB keyboard, button 1 of the board, or Start on a USB pad.
  - "N. Next program (.nex)" starts a `.nex`.
  - "1. Snapshot" loads a `.z80`. "2. Tape player" plays a `.tap` or `.tzx`; then type
    `LOAD ""` in 48 BASIC or choose "Tape Loader" in the 128 menu.
  - "6. Reset" gives "Reset 48K ZX Spectrum" or "Reset 128K ZX Spectrum". A reset after a
    `.nex` gives back the plain Spectrum.
- **Keys in a file list**: 1 delete, 2 rename, 3 copy, 4 paste, 5 refresh, 6 save.
  - Delete asks first and needs "2" (Yes), or Down and Enter. 1 or Enter alone answer No.
  - A list cannot go above its own folder.
- **Input**: a USB keyboard is the Spectrum keyboard. A USB pad is a Kempston joystick.
- **Sound out**: Settings, Audio, "Sound out" cycles Headphones, Both, Speaker, Off. It starts
  with the speaker off and the headphones on. The choice is kept in `/zxspectrum/fruitjam.cfg`.
- **The control port**: the USB-C port is a serial port with text commands (status, load,
  reset, key presses, picture dumps and more). The commands are in
  `src/fruitjam/FruitJamControl.cpp`.

## What was tested, and how

All of this was on one Fruit Jam, at 336 MHz, against a PC harness that runs the same core.
Pictures were compared pixel by pixel: exact dumps of the board against the harness at the same
frame.

- **The nxc games.** All 255 `.nex` files made with nxc from the games of the test set were
  run in a batch (20 December, on the image before the final one).
  - Each file went onto the card, and the board and the PC harness ran the same key script frame
    by frame.
  - All 255 started, and the board's pictures at two fixed frames were the same as the
    harness's.
  - In the 12 s measured after the start keys, 238 ran clean and 17 had late lines or were slow.
  - "Clean" means clean in that window after the start keys, not clean in all of play. Most
    games were in their title or first screen when they were measured.
- **The rerun on the final image.** The 17 late or slow games and the 20 with the most MHz in
  their heaviest frames (29 games) were run again.
  - 27 ran clean.
  - Trantor had 850 to 1,260 lines drawn early in its 12 s window, over three runs.
  - Cisco Heat had a wrong picture (see the open points below).
- **Games played with a script.** R-Type in play, Chase H.Q. on the road (three variants), New
  Zealand Story, Pentagram, Pentagram Enhanced, Martianoids Enhanced, Alien 8 and Dizzy 1
  Enhanced had 0 early lines.
  - All of them ran at 49.96 to 50.07 frames a second with no sound underrun.
  - Chase H.Q. runs at the Next's pace: its TIME figure went from 46 to 34 in 15 s, the same as
    in the PC harness.
- **Dizzy.** All 14 Dizzy files (Dizzy 1 to 7, plain and Enhanced) reach the first room and
  Dizzy walks.
  - Every picture of each step was the same to the pixel as the harness.
  - While walking: 50 frames a second, no line missed or late.
- **Plain programs**: 12 runs of 11 `.z80`, `.tap` and `.tzx` titles on the 48K and 128K
  machines. They
  include Dizzy 1, Fantasy World Dizzy, Manic Miner, Chuckie Egg, IK+ (turbo `.tzx`) and Head
  over Heels.
  - Each loaded, reached its title or menu and took input, with the same picture as the harness.
  - Machine changes both ways (`.nex`, 48K tape, 128K snapshot, ...) gave the same pictures.
- **ULAplus**: Monty on the Run, Jet Set Willy, testrgb and a ULAplus palette tape gave the same
  pictures as the harness.
- **The library tapes**: `LOAD "nextdemo"` runs on the 48K machine of the Next image.
- **Sound**: a beeper test tone measured on the samples sent to the codec matched the harness
  to 0.003 % and 0.015 %.
- **Clock and memory**:
  - All the PSRAM the emulator does not use was written and read 10 times with 0 errors; the
    CRC of the flash was the same 10 times.
  - Soaks: 30 minutes each of R-Type and Dizzy 1 on earlier images, and 20 minutes of Chase
    H.Q. on the road on the final image with a card read each minute. There was no restart and
    no fault, the display never ran dry, and the chip stayed at 39 to 42.7 degrees C.
  - The Chase H.Q. soak had 24 sound underruns and 831 early lines in the 20 minutes, at stage
    starts and crashes.

## Not tested

- A real USB keyboard and a real USB pad with the games. The input for the tests came through
  the control port. The pad code maps a DragonRise pad (0079:0006) to Kempston and has host
  tests, but no pad was plugged in.
- Plugging USB devices in and out while it runs.
- Listening to the sound on headphones (only the samples were measured).
- Any board other than the one Fruit Jam.

## Known issues and open points

- **Cisco Heat**: the board and the PC harness part somewhere between frames 40 and 790. The
  point where they part depends on the host, so it was not found. In the rerun its second
  picture differed by 281 pixels.
- **Trantor**: 850 to 1,260 lines drawn early in its 12 s window. The game asks for more than
  the board gives in its heaviest frames.
- **Alien 8 Enhanced**: 242 early lines in 13 s of walking in play. Its batch window is clean.
- **Lines drawn early.** When the Z80 falls behind in a heavy frame, a line is drawn from the
  registers of the line before it. A sprite that moved can then show where it was, and a split
  or copper effect can come a few lines late.
- **White** is about 3 % darker than 255 (RGB565 out).
- **One unexplained restart** was seen once, on an earlier test build, and not since.

## Building

The folder layout is the one in the top [README.md](../../README.md): clone the projects it
lists side by side with pico-zxspectrum, and edit pimoroni-pico as it says. The Fruit Jam also
needs these:

- [Pico-PIO-USB](https://github.com/sekigon-gonnoc/Pico-PIO-USB) 0.7.2 with
  `patches/Pico-PIO-USB-fruitjam.patch` applied.
- pico-hid-host with `patches/pico-hid-host-fruitjam.patch` applied. Each patch says how to
  apply it.

Then:

    export PICO_SDK_PATH=... PICO_EXTRAS_PATH=.../pico-extras
    export SOURCE_DATE_EPOCH=1797768000
    cmake -DPICO_PLATFORM=rp2350-arm-s -DPICO_BOARD=adafruit_fruit_jam -DPICO_COPY_TO_RAM=0 \
          -DPICO_PIO_USB_PATH=$PWD/../Pico-PIO-USB -S . -B build-jam
    make -C build-jam ZxSpectrumFruitJam_720x576x50Hz_next ZxSpectrumFruitJam_720x576x50Hz

The images are in `build-jam/bin/fruitjam/`.

The menu shows the build date (`__DATE__`). `SOURCE_DATE_EPOCH=1797768000` is 20 December 2026,
the date in the released image. Without it, an image built on another day differs in those
bytes.

The released image `ZxSpectrumFruitJam_720x576x50Hz_next.uf2` (md5
`edbbc5cefe29db09f7e74a9cc574337d`) was built this way with these versions:

- Arm GNU Toolchain 14.2.Rel1 and pico-sdk 2.2.0 (with its submodules);
- picotool 2.2.0 (an installed one, or the SDK fetches it) and cmake 3.31;
- PicoDVI 70ab634, pico-dvi-menu 66ca27c, pico-emu-utils f989ab8, pico-extras bd1c6dd,
  pico-hid-host 35662a0, pico-nespad c62f62f, pimoroni-pico 536ba40, Z80 efaa9e0,
  Zeta 58ed382.

## Licences

The files of this fork are MIT, as pico-zxspectrum is, with these exceptions:

| File | Licence | Origin |
|---|---|---|
| `src/ZxNextZ80.c` | LGPL-3.0-or-later | `sources/Z80.c` of the Z80 library by Manuel Sainz de Baranda y Goñi, changed for the Next image (the changes are marked) |
| `src/ZxNextZ80Asm.S` | LGPL-3.0-or-later | the run loop of the same Z80 in Thumb-2 assembly, made by `tools/z80asm_gen.py` from the instructions of `sources/Z80.c` |
| `tools/z80asm_gen.py` | LGPL-3.0-or-later | the generator of the file above |
| `patches/pico-hid-host-fruitjam.patch`, `patches/Pico-PIO-USB-fruitjam.patch` | MIT, as the projects they change | changes to those projects |

Each of these files carries its SPDX line and says where it comes from. The LGPL files are
built into the Next image only, in place of the library's own `Z80.c`. The plain Fruit Jam image
and the Pico 1 images use the Z80 library as it is.

**What this means for the Jam image.** The image is one program linked from several parts:

- this fork (MIT);
- the Z80 library and Zeta, and the two LGPL files above (LGPL-3.0-or-later);
- the Pico SDK and pico-extras, including the `audio_i2s` PIO program (BSD-3-Clause);
- TinyUSB, Pico-PIO-USB, pico-hid-host, pico-nespad and pimoroni-pico's SD card driver (MIT);
- FatFs (its own BSD-style licence);
- pico-emu-utils and pico-dvi-menu (fruit-bat; the copies used have no licence file), as in
  upstream's images.

Each part keeps its licence. For the LGPL parts, anyone must be able to rebuild the image with a
changed version of them. All of the source and the build steps above are public, so that holds.
nxc and NexClash (GPL) are not part of the image or of this tree: `tools/nxc_build.py` only
runs nxc's own converter as a separate program.
