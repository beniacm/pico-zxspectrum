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

It starts as a plain 128K Spectrum. HDMI out is 720x576 at 50 Hz. The sound goes to the board's
headphone socket and speaker, and it can also go in the HDMI signal (off by default, see
[Sound in the HDMI signal](#sound-in-the-hdmi-signal)). A second target,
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
| `/zxspectrum/fruitjam.cfg` | settings that the board writes: `sound=` (sound out), `video=`, `hdmi=on` or `hdmi=off` (HDMI sound) |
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
- **The control port**: the USB-C port is a serial port with text commands; see
  [The control port and tools/jamctl.py](#the-control-port-and-toolsjamctlpy).

## Sound in the HDMI signal

The Next image can send its sound in the HDMI signal as well as to the headphones and speaker.
**It is off by default**: the HDMI output is then the plain DVI signal of next-jam-1.

- **To turn it on**: open the menu, then Audio, "HDMI sound". It shows "On - press a key to
  keep". Press a key within 10 s to keep it; it is then saved on the card. With no key it goes
  back to Off: a monitor that takes DVI only loses the picture when it is on, and this brings the
  picture back by itself.
- **Other ways**:
  - the line `hdmi=on` or `hdmi=off` in `/zxspectrum/fruitjam.cfg`;
  - the control port: `hdmiaudio on`, `hdmiaudio off`, add `save` to keep the setting.
    `hdmiaudio` alone shows the state.
- **DVI-only monitors** (a DVI monitor on an adapter, some old panels) need it off.
- **Only at 720x576 50 Hz.** The 720x480 mode of the control port stays plain DVI.
- **After a start** the sound stays silent for 1.5 s while the sink locks on, then fades in.
  A change of the setting is taken at the end of a frame, with a 10 ms fade.
- **The sound**: 48,000 samples a second, 16-bit stereo L-PCM. The sink is told 720x576 50 Hz,
  4:3, RGB full range (AVI InfoFrame, VIC 17).
- **The I2S now runs at exactly 48,000 Hz**, so the headphones and the HDMI signal play the same
  samples.
  - The emulator makes its own number of samples per frame, which at 50 frames a second is
    47,483 Hz on the 128K and 46,800 Hz on the 48K.
  - To reach 48,000, the board sends about one sample in 92 twice (one in 39 on the 48K).
  - This costs a little treble: about 0.4 dB at 8 kHz and 1.7 dB at 16 kHz.
- **Cost**: about 3.6 KB of RAM. About 9.1 KB is free at the start (9,152 bytes, against 12,744
  in next-jam-1).

## The control port and tools/jamctl.py

The USB-C port of the Fruit Jam is a serial port (USB id 2e8a:0009) with text commands.
`tools/jamctl.py` is the PC side. It needs Python 3 and pyserial, and it finds the board's
port under `/sys/class/tty` (Linux). The commands most people need:

| Command | What it does |
|---|---|
| `jamctl.py upload game.nex /zxspectrum/nex/game.nex` | copies a file onto the card (about 60 KB a second, checked by CRC) |
| `jamctl.py download /zxspectrum/fruitjam.cfg out.cfg` | copies a file from the card |
| `jamctl.py load /zxspectrum/nex/game.nex` | starts a `.nex`, snapshot or tape |
| `jamctl.py dump screen.png` | the picture as it is now, as a PNG |
| `jamctl.py hdmiaudio on save` | HDMI sound on, and kept (`off` turns it off; alone it shows the state) |
| `jamctl.py sound phones` | sound out: `off`, `speaker`, `phones` or `both` |
| `jamctl.py status` | the board's state: clock, temperature, counters |
| `jamctl.py reset 48` | a plain 48K (or `reset 128`) |
| `jamctl.py help` | the list of all the board's commands |

A file sent with `upload` while the board runs shows up in the menu after 5 (refresh) in its
list. Several commands can go in one call, split by `--`, for example
`jamctl.py reset 48 -- wait 3 -- type "PRINT 1\n" -- dump a.png`. `jamctl.py --help` lists the
rest: typing, keys, the pad.

## What was tested, and how

All of this was on one Fruit Jam, at 336 MHz, against a PC harness that runs the same core.
Pictures were compared pixel by pixel: exact dumps of the board against the harness at the same
frame.

- **The nxc games.** All 255 `.nex` files made with nxc from the games of the test set were
  run in a batch (20 December, on the image before next-jam-1).
  - Each file went onto the card, and the board and the PC harness ran the same key script frame
    by frame.
  - All 255 started, and the board's pictures at two fixed frames were the same as the
    harness's.
  - In the 12 s measured after the start keys, 238 ran clean and 17 had late lines or were slow.
  - "Clean" means clean in that window after the start keys, not clean in all of play. Most
    games were in their title or first screen when they were measured.
- **The rerun on the next-jam-1 image.** The 17 late or slow games and the 20 with the most MHz in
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
    H.Q. on the road on the next-jam-1 image with a card read each minute. There was no restart and
    no fault, the display never ran dry, and the chip stayed at 39 to 42.7 degrees C.
  - The Chase H.Q. soak had 24 sound underruns and 831 early lines in the 20 minutes, at stage
    starts and crashes.

### HDMI sound (next-jam-2)

The sink for all of these was a USB HDMI capture card: its frames and its USB audio.

- **The bring-up steps**: AVI InfoFrame only, null packets, silence. In each one the picture was
  the same to the byte as without HDMI sound.
- **A 1 kHz test tone** arrived as 999.990 Hz (10 ppm against the PC's sound clock), at the same
  level on both channels, with the phase within 0.3 samples over 60 s.
- **Against the PC harness**, four programs: Fantasy World Dizzy (AY), Deathchase, and New
  Zealand Story and R-Type (nxc). Each had the same start on both, then 25 s with no input.
  - The pitch ratio of board to PC was 1.0000 (0.99999 to 1.00004).
  - The RMS levels were the same within 0.4 dB, and the spectrum from 63 Hz to 4 kHz within
    0.5 dB.
  - Left and right, DC and clipping were the same as the harness, and there were no gaps.
  - The highs were lower: 1.1 to 1.3 dB at 8 kHz and 3.6 to 6.7 dB at 16 kHz. Part of this is
    the sample repeat above and part is the capture card's own filter.
- **The test set with HDMI sound on**: all 10 games had 0 early lines at 49.96 to 50.07 frames a
  second. Dizzy 1 gave 7 of 7 pictures. The plain programs gave the same pictures as before.
- **A 20-minute soak** of Chase H.Q. on the road, with HDMI sound on and a card read each minute.
  - No restart, no fault, no packet late and no reset of the sample reader, at 40.1 to 42.0
    degrees C.
  - The sound of the HDMI signal was present at every 2-minute check.
  - It had 31 sound underruns and 1,678 early lines, against 24 and 831 in the soak of
    next-jam-1 (see the open points).
- **The menu item**, by USB keyboard keys:
  - On to Off saves off.
  - Off to On with no key for 10 s goes back to Off; a key keeps it and saves it.
  - A restart comes up as last chosen.

## Not tested

- A real USB keyboard and a real USB pad with the games. The input for the tests came through
  the control port. The pad code maps a DragonRise pad (0079:0006) to Kempston and has host
  tests, but no pad was plugged in.
- Plugging USB devices in and out while it runs.
- Listening to the sound on headphones (only the samples were measured).
- HDMI sound on a monitor's or a TV's own speakers. The only sink was one USB capture card.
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
- **A burst of early lines at a start.** In the first half second after the Z80 is set running
  from a pause, there were 27 to 127 early lines and a few sound underruns. In the first 4 s
  after a `.nex` load there were 0 to 129 early lines and about 90 underruns, because the sound
  ring runs empty while the file loads. These vary from run to run, and are the same with HDMI
  sound on or off.
- **The HDMI sound soak** had 31 sound underruns and 1,678 early lines in 20 minutes, against
  24 and 831 in the soak of next-jam-1 without it. This was not explained. The test set showed
  no such difference.
- **Treble**: the sample repeat that brings the sound to 48,000 Hz loses a little of the highs
  (see above). Linear interpolation was tried and kept off.
- **The tape after a trap load**: after a tape loads with the traps, it stays in the player and
  runs on while the game runs, and a game can read it. Deathchase then took another course of
  the game than in the PC harness. Which of the two behaviours is right was not looked into.
  Ejecting the tape after the load avoids it.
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

A host test of the HDMI sound blocks (gcc and Python 3) builds `FruitJamHdmiAudio.c` for the PC,
decodes whole frames of its output as a sink would, and checks that single flipped bits are
found: `sh test/hdmiaudio/run.sh`.

The menu shows the build date (`__DATE__`). The compiler takes `SOURCE_DATE_EPOCH` as UTC.
`SOURCE_DATE_EPOCH=1797768000` (20 December 2026, 12:00 UTC) gives "Dec 20 2026", the date in
both released images. Without it, `build.sh` takes the time of the last commit, and an image
built by hand takes the day it is built; such images differ in those bytes only.

Built this way with the versions listed below, each release's tag gives its image byte for byte:

| Image | Release | md5 |
|---|---|---|
| `ZxSpectrumFruitJam_720x576x50Hz_next.uf2` | next-jam-2 (tag `next-jam-2`), HDMI sound | `1bb62726f5d70a058da8f8bd95162e96` |
| `ZxSpectrumFruitJam_720x576x50Hz_next.uf2` | next-jam-1 (tag `next-jam-1`) | `edbbc5cefe29db09f7e74a9cc574337d` |
| `ZxSpectrumFruitJam_720x576x50Hz.uf2` (plain) | both | `5cc30c31f9f3f88bd4dec341b74ccd38` |

The versions:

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
| `src/fruitjam/audio_i2s128.pio` | BSD-3-Clause | `audio_i2s.pio` of pico-extras (Raspberry Pi (Trading) Ltd., its notice kept), changed to 4 PIO cycles a bit for exactly 48,000 Hz |
| `patches/pico-hid-host-fruitjam.patch`, `patches/Pico-PIO-USB-fruitjam.patch` | MIT, as the projects they change | changes to those projects |

Each of these files carries its SPDX line and says where it comes from.
`src/fruitjam/FruitJamHdmiAudio.c` (MIT) follows the packet coding of the HDMI audio in the
author's own Neo6502 firmware, written again for the HSTX. The LGPL files are
built into the Next image only, in place of the library's own `Z80.c`. The plain Fruit Jam image
and the Pico 1 images use the Z80 library as it is.

**What this means for the Jam image.** The image is one program linked from several parts:

- this fork (MIT);
- the Z80 library and Zeta, and the two LGPL files above (LGPL-3.0-or-later);
- the Pico SDK and pico-extras, and `audio_i2s128.pio` from pico-extras' `audio_i2s.pio`
  (BSD-3-Clause);
- TinyUSB, Pico-PIO-USB, pico-hid-host, pico-nespad and pimoroni-pico's SD card driver (MIT);
- FatFs (its own BSD-style licence);
- pico-emu-utils and pico-dvi-menu (fruit-bat; the copies used have no licence file), as in
  upstream's images.

Each part keeps its licence. For the LGPL parts, anyone must be able to rebuild the image with a
changed version of them. All of the source and the build steps above are public, so that holds.
nxc and NexClash (GPL) are not part of the image or of this tree: `tools/nxc_build.py` only
runs nxc's own converter as a separate program.
