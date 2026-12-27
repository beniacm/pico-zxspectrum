# ZX Spectrum Next games on the Adafruit Fruit Jam

The image `ZxSpectrumFruitJam_720x576x50Hz_next.uf2` is this emulator for the Adafruit Fruit
Jam. The board has an RP2350B, 8 MB of
PSRAM, HDMI out and an SD card slot. The image has the "Jam tier" of the core:

- **Enhanced ZX Spectrum games made by [nxc](https://github.com/jattree/nxc)** run on it.
  These are `.nex` files of Spectrum games with the colour clash fixed, and often Enhanced
  colour sets. Since next-jam-6 the Painted scenery of the newer nxc patches works too: the
  game reads its pictures from a `.nxb` pack on the card (see
  [Painted scenery](#painted-scenery-the-nxb-picture-packs)).
- It has the parts of the ZX Spectrum Next that such `.nex` games use: the Z80N, 2 MB of
  memory, Layer 2, sprites, the tilemap, the copper, the DMA, the alternate ROM and esxDOS file
  calls.
- It is also a **plain 48K and 128K Spectrum**, with the ULAplus and Timex screen modes of this
  fork (see [README.md](README.md) for the Pico 1 version of those).

It starts as a plain 128K Spectrum. HDMI out is 720x576 at 50 Hz. The sound goes to the board's
headphone socket and speaker, and it can also go in the HDMI signal (off by default, see
[Sound in the HDMI signal](#sound-in-the-hdmi-signal)). It can join a WiFi network and fetch
Spectrum files from a zxdb-dl server ([The downloader](#the-downloader-wifi)). A second target,
`ZxSpectrumFruitJam_720x576x50Hz`, is the plain Spectrum for the Fruit Jam without the Next
parts.

No games, no nxc patches, no Next ROMs and no NextZXOS come with this project. You make the
`.nex` files yourself from your own games ([nxc-build.md](nxc-build.md)), or fetch files from a
service of your choice with the downloader.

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
| `/zxspectrum/nex/menu/` | a folder of your choice for the `.nex` files with nxc's own menu, apart from the bare files of the same games (see [Games with nxc's menu](#games-with-nxcs-menu)) |
| `/zxspectrum/nxc/<folder>/<name>.nxb` | the picture packs of nxc patches with Painted scenery, in folders named as on a Next's card (see [Painted scenery](#painted-scenery-the-nxb-picture-packs)) |
| `/zxspectrum/snapshots/` | `.z80` snapshots |
| `/zxspectrum/tapes/` | `.tap` and `.tzx` tapes |
| `/zxspectrum/.config` | the menu's settings (Settings, Save; "Button B" and the joystick type Keys are saved at once). 28 bytes in the Next image since next-jam-9 (16 in next-jam-7 and next-jam-8), 12 in the other images |
| `/zxspectrum/fruitjam.cfg` | settings that the board writes: `sound=` (sound out), `video=`, `hdmi=on` or `hdmi=off` (HDMI sound) |
| `/zxspectrum/wifi.cfg` | the WiFi network and its password, and the download service (see [The downloader](#the-downloader-wifi)). **The password is in clear text.** |
| `/zxspectrum/tapes/downloads/`, `snapshots/downloads/`, `nex/downloads/`, `downloads/` | files fetched by the downloader |
| `.dcache` in each folder | the file list cache. The board makes it again at start when the number of files changed. |

**The card guard.** The card can hold other files. The Next image writes, creates, renames and
deletes only inside `/zxspectrum`, and never with `..` in a path. The FatFs calls that write are
wrapped (`src/fruitjam/FruitJamFsGuard.c`), and anything outside is refused, whether it comes
from the menu, a game's esxDOS calls or the control port. A game that reads files at run time
reads them next to its `.nex`; a name that starts with `/` is under `/zxspectrum`, and a drive
such as `C:` is dropped. A name with `..` is refused, so a game's reads stay under
`/zxspectrum` too.

## Making the games

See [nxc-build.md](nxc-build.md): `tools/nxc_build.py` runs nxc's converter over your own game
files and writes the `.nex` files. Copy them to `/zxspectrum/nex`. If the board is running,
press 5 in the file list to read the folder again. A build with Painted scenery is made with
nxc's own converter and needs its `.nxb` pack on the card; nxc-build.md has the steps. With
`--menu` the script makes one `.nex` per game that carries nxc's own menu, with the cheats and
the options to choose at each start (see [Games with nxc's menu](#games-with-nxcs-menu)).

## Using it

- **The menu**: F1 on a USB keyboard, button 1 of the board, or Start on a USB pad.
  - "N. Next program (.nex)" starts a `.nex`.
  - "1. Snapshot" loads a `.z80`. "2. Tape player" plays a `.tap` or `.tzx`; then type
    `LOAD ""` in 48 BASIC or choose "Tape Loader" in the 128 menu.
  - "6. Reset" gives "Reset 48K ZX Spectrum" or "Reset 128K ZX Spectrum". A reset after a
    `.nex` gives back the plain Spectrum.
- **Moving in a file list**: Up and Down (they wrap round at the ends), PgUp and PgDn (a page;
  they stop at the first and the last entry), Home and End (the first and the last entry), a
  letter (the next entry that starts with it). Enter opens a folder or starts the file.
- **Keys in a file list**: 1 delete, 2 rename, 3 copy, 4 paste, 5 refresh, 6 save.
  - Delete asks first and needs "2" (Yes), or Down and Enter. 1 or Enter alone answer No.
  - A list cannot go above its own folder.
  - The first time a folder is listed, or after 5, the board reads it and sorts the names. A
    folder of 255 `.nex` files takes about 1.8 s; then it opens in about 0.1 s. A folder of
    more than 2,000 files, or too big to sort in the free memory, is listed in the order of the
    card, and the menu says "Too many files to sort: listed in card order (Esc)".
- **How fast a tape loads.**
  - At once: a `.tap` for the loader of the 48 BASIC ROM, also when the tape goes in while the
    ROM waits for it. Since next-jam-19 also the many games whose own loader uses the routine of
    the ROM from the address 0x0562 on; before, they loaded in the time of a real tape, which
    can be more than ten minutes for a 128K game.
  - In the time of a real tape: every `.tzx`; loaders with their own code for the pulses (turbo
    loaders, most loaders that draw or play while they load); a paused tape is not read.
  - The plain Fruit Jam image and the Pico images do the first at once, not the loaders that
    start at 0x0562.
- **Long tapes** (since next-jam-15): a `.tzx` whose tables do not fit in the free memory is
  taken out, and the menu opens with "Tape too long: not enough memory for it" and OK. Before, it
  stopped the firmware, and the watchdog restarted the board. With the memory that is usually
  free, about 1,900 blocks play; more than 4,096 are always refused.
- **Input**: a USB keyboard is the Spectrum keyboard. A USB pad is a Kempston joystick (or a
  Sinclair one, menu Joystick), or in the Next image since next-jam-9 it can press keys of your
  choice (the joystick type Keys); see [The pad](#the-pad-and-the-setting-button-b).
- **Sound out**: Settings, Audio, "Sound out" cycles Headphones, Both, Speaker, Off. It starts
  with the speaker off and the headphones on. The choice is kept in `/zxspectrum/fruitjam.cfg`.
- **Volume**: the Next image starts at 192 when no volume is saved (next-jam-4 and earlier, and
  the other images: 256). At 256 the loudest AY and beeper sounds went past full scale. A volume
  saved in the menu (Settings, Save) still wins, so a board that has 256 saved keeps it until
  another volume is saved. Samples at full scale in the HDMI sound, measured with a capture
  card:

  | | volume 256 | 192 | 128 |
  |---|---|---|---|
  | Lode Runner, title | 0.050 % | none (peak -0.9 dB) | |
  | Lode Runner, the game's menu | 0.075 % | none (peak -0.9 dB) | |
  | Lode Runner, a level (keys held) | 0.023 % | none (peak -0.9 dB) | |
  | Chase H.Q., title music | 0.912 % | 0.056 % | none (peak -1.5 dB) |

  The board's own output sample reaches full scale too, so it is the mix, not the capture. Only
  128 keeps Chase H.Q.'s title music clean.
- **Download (WiFi)**: the last item of the main menu; see
  [The downloader](#the-downloader-wifi).
- **The statistics line** (since next-jam-17): F7 (without Ctrl or Alt), or System, "Statistics
  line" in the menu, or `stats on` on the control port; see
  [The statistics line](#the-statistics-line).
- **The control port**: the USB-C port is a serial port with text commands; see
  [The control port and tools/jamctl.py](#the-control-port-and-toolsjamctlpy).

## The statistics line

Since next-jam-17, in the Next image. Two lines of small text in the border below the picture, made
new each second:

    50.0/50fps 19.9/20.0/21.3ms cpu 7.0/7.2/9.1 28MHz free 8.5K
    1s/10s/all miss 0/0/0 late 0/0/0 snd gap 0/0/0

| Figure | What it is |
|---|---|
| `50.0/50fps` | frames a second of the emulated machine (from the mean time of a frame), and of the display |
| `19.9/20.0/21.3ms` | the time of a frame of the machine: shortest, mean, longest. 20.0 is the nominal time at 50 Hz. One long frame (a slow read of the card, a picture taken by the control port) shows in the third figure when the mean still looks right |
| `cpu 7.0/7.2/9.1` | the part of that time the emulator worked, in ms: shortest, mean, longest. The rest is the headroom |
| `28MHz` | the CPU speed the program has set; `21/28MHz` when the board gives it less |
| `free 8.5K` | free RAM |

The second line counts events, each in the last second / the last ten seconds / since the display was
switched on (from 10,000 on as `12k`):

| Figure | What it counts |
|---|---|
| `miss 0/0/0` | lines the display showed twice because the next one was not ready |
| `late 0/0/0` | lines drawn before the emulated CPU had got to them |
| `snd gap 0/0/0` | skipped sound: blocks of 256 samples (5.3 ms) that were not ready in time, sent as silence |

The other kind of skipped sound, samples left out because there is no room for them, is not counted in
this image, so it is not shown.

- **Switching**: F7 alone, outside the menu (Ctrl or Alt with F7 stay quick save and load 7). No
  machine of the emulator used F7. The key is not taken from the program: F7 is no Spectrum key.
  F7 switches both lines together. They are off after each start: the setting is not saved.
- **Place**: at 720x576 the 16 lines below the area (the last ones of the picture) of 256 lines. 720x480 shows no line below that
  area, so there it covers 16 lines of the border below the paper; a program that draws in its
  border loses them. They are not shown in the menu. A display that cuts off its edge may hide them.
- **Pauses**: the time in the menu does not count as a long frame.
- **Cost**: when off, a few instructions for each line and a test for each frame and each second. When on, the text is made
  once a second and the renderer only turns its bits into pixels, for 16 lines a frame; the machine is
  not stopped. In the second in which the figures change, a frame may show parts of both texts.
  It takes 2,468 bytes of RAM, on or off: 1,924 for the bitmap, the text, the counters and the menu
  item, and 544 of code in the parts of the firmware that run from RAM.

## The pad, and the setting "Button B"

Two USB pads have their own decoder in the image: the DragonRise pad, described first, and since
next-jam-16 [the Retro Games joystick](#the-retro-games-joystick-and-other-usb-sticks). Every
other HID joystick or gamepad goes through generic code, described there too.

A DragonRise USB pad (USB id 0079:0006) works like this (the Next image; the plain image has
the same, without the "Button B" setting and without L and R in the menu):

| Pad control | In a game, Button B: Fire (the default) | In a game, Button B: Up | In a game, Button B: Up, stick up off | In the menu |
|---|---|---|---|---|
| Stick, D-pad or hat | the directions | the directions | down, left and right; up is left out | moves the cursor (up too) |
| A | fire | fire | fire | chooses |
| B | fire | up, and not fire | up, and not fire: the only up | chooses |
| B with left or right | fire and that direction | up and that direction: a jump to that side | the same as Up | |
| B with the stick down | fire and down | up only (B is the jump) | up only | |
| X | Kempston bit 5 (a second fire) | the same | the same | chooses |
| Y | Kempston bit 6 (a third fire) | the same | the same | |
| Select | ENTER | ENTER | ENTER | |
| L | SPACE | SPACE | SPACE | Page Up (next-jam-8) |
| R | not used | not used | not used | Page Down (next-jam-8) |
| Start | opens the menu | opens the menu | opens the menu | closes the menu |

**"Button B"** (next-jam-7, called "Pad B" up to next-jam-21; Next image only; the third value since next-jam-8) is for games that
jump with up on the joystick, such as Dizzy. It is in the menu under Joystick, item 4. Choosing
it goes Fire -> Up -> "Up, stick up off" -> Fire, and saves it at once in
`/zxspectrum/.config`. On the control port, `padb [fire|up|only]` shows it or sets it for this
run only (not saved; `only` is "Up, stick up off").

- With Up, the pad's B gives the up direction and is no longer fire; A stays fire. X, Y,
  Select, L and Start do what they did.
- **"Up, stick up off"** is Up, and in the game the up of the pad's stick, D-pad and hat is
  left out, so B is the only up. Down, left and right stay, and a diagonal of the D-pad is then
  just left or right. Why: a thumb on the D-pad often gives up-left or up-right instead of left
  or right, for up to a few seconds. With Up that is a jump as well, so a game such as Dizzy
  jumps again when it should not.
- The up is added (or left out) before the joystick type is applied, so all three values work
  for Kempston and both Sinclair modes.
- It is for the game only. In the menu the pad works as before (the stick's up still moves the
  cursor).
- **"Button for up"** (since next22, menu Joystick, item 7) says which button this is: A, B (the
  default), X, Y, L, R or Select; choosing it goes to the next one and saves it at once. Item 4 is then called
  "Button A", "Button X" and so on. The button chosen is up and nothing else: not fire, and L not
  SPACE, Select not ENTER. The other buttons do what they always do, B is fire again when another one is up.
  With item 4 on "Fire" (for L "Space", R "Not used", Select "Enter") nothing is changed. In the menu
  L and R stay the page keys. Start stays the menu.
- `padb [fire|up|only] [a|b|x|y|l|r|select]` on the control port sets either or both for this run, and
  answers `padb up button B`.
- Both settings are for the joysticks too since next22 (up to next-jam-21 only for the DragonRise
  pad). The Retro Games joystick's buttons 1 to 7 are A, B, X, Y, L, R, Select; 1 to 4 stay fire but for the
  one that is up. On any other HID stick the names go by the number in the same way. Xbox type pads are not
  changed. With "Up, stick up off" the up of a joystick is off in a game too: for these "Up" is mostly
  the better choice.
- Which letters are printed on the Retro Games joystick is not known here. The pad test shows the name of a
  button while it is pressed: choose that name.
- Which button of the DragonRise pad is B: bit 6 of byte 5 of the pad's report. That is the bottom one of the four
  face buttons, if they are read as X, A, B, Y from the top, clockwise. On the one pad tried by
  hand that button jumped as wanted. Pads of this kind differ in their printing: if the button
  marked B on your pad does not jump, the setting acts on another button than the one marked B.
- The settings file is 16 bytes since next-jam-7 (12 before). A file of 12 bytes, from an
  earlier image, reads as Fire. Up is stored as one byte (padB = 1). "Up, stick up off" is that
  byte and two marker bytes in what was padding in next-jam-7, so the file stays 16 bytes and
  next-jam-7 reads it as Up. next-jam-6 reads the file and leaves the new bytes alone. The plain
  Fruit Jam image saves 12 bytes, so the setting is lost when the plain image saves its
  settings.
- It takes 68 bytes of RAM (next-jam-7), and L and R in the menu 8 more (next-jam-8).
- In next-jam-9 the settings file is 28 bytes (see below); "Button B" stays where it was.

**"Fire button"** (next23, menu Joystick, item 8, Next image only) is Hold or Tap; choosing it goes to the
other one and saves it at once. `padfire [hold|tap]` on the control port shows it or sets it for this run.

- **Hold** (the default): fire as long as the button is held, as always.
- **Tap**: each press is fire for 3 frames, also when the button is held for longer or was
  pressed for less. The next one needs the button let go and pressed again. It is for games that take a held
  Kempston fire as many presses, for example a list of what you carry that opens and closes as long as fire is down.
- **Tap breaks everything that wants fire held**: automatic fire, charging a shot, holding on to something. Set it back to Hold
  after the game. There is one setting for all games.
- The 3 frames are those of the emulated machine: 60 ms at 50 Hz, 50 ms at 60 Hz, at any CPU speed. They
  begin with the frame after the press, so fire comes up to 20 ms later than with Hold.
- One press made while a tap is on is kept, and comes after 2 frames without fire. More are left out, so
  about ten presses a second get through.
- The button has to be up for a whole frame (20 to 40 ms) before it counts again, so a contact that bounces is one press.
- It acts on every button that is fire: 1 to 4 of the Retro Games joystick, A and B of the DragonRise pad, its X
  and Y (Kempston bits 5 and 6, each a tap of its own), other HID sticks and Xbox type pads, for Kempston and both
  Sinclair types. A second fire button pressed while the first is held is a press too.
- With the type Keys the fire is the key of A; other buttons with the same key are fire too (L with "QAOP + Space").
- Directions, the button that is up ("Button for up"), Select, the keyboard and the control port's keys
  and `joy` are not changed. The control port's `hid pad` is a pad, so it is.
- A button still held as the menu closes is no press. The pad test shows the buttons as held, and "fire: Tap".
- Saved as byte 29 of the settings file, 1 for Tap. Next22 and older images set it back to Hold when they save.

**L and R in the menu** (next-jam-8, Next image only): while the menu is shown, the pad's L is
the keyboard's Page Up and R its Page Down.

- In the file lists they turn a page and stop at the first and the last entry. Held down, they
  repeat as the keyboard's keys do.
- In the download window they turn the pages of the results.
- On the volume screen R raises and L lowers the volume, as Page Down and Page Up do there.
- The other screens do nothing with them. In a game nothing changed: L is SPACE, R is not used.

**The joystick type Keys** (next-jam-9, Next image only): menu Joystick, item 5. Each control of
the DragonRise pad presses one Spectrum key: up, down, left, right, A, B, X, Y, L, R and Select
(Start stays the menu). It is for games that read only keys.

- Choosing the item turns the type on (saved at once) and opens its screen:
  - the stick's up and down choose a line; left and right step its key through none, A to Z,
    0 to 9, Space, Enter, Caps Shift and Symbol Shift (held, it repeats);
  - the last line, "Set all", steps between the presets "QAOP + Space" and "Cursor (5 6 7 8, 0)"
    and sets the whole table at once;
  - on a keyboard: the arrows work as the stick, and a letter, digit, Space or Enter sets the
    key of the line at once;
  - A, Esc, or Start held for a second leave the screen. The table is saved as you leave.
- The defaults (the same as "QAOP + Space"): up Q, down A, left O, right P, A Space; B, X, Y and
  R none; L Space and Select Enter, as before. "Cursor" is 7, 6, 5, 8 for up, down, left, right,
  and 0 for A.
- The Retro Games joystick (next-jam-16) works with it too: its buttons 1 to 8 are A, B, X, Y, L,
  R, Select and Start here. With the default table only button 1 of the first four has a key
  (Space); give B, X and Y one if you want them.
- In this type the DragonRise pad (or that joystick) gives nothing to the Kempston and Sinclair ports, and "Button B"
  is not used (the menu says "not with Keys"). Another USB pad (generic HID) stays on the port
  of the joystick type chosen before.
- Choosing Kempston or Sinclair turns Keys off (saved at once).
- The pad's keys and the real keyboard act together: two controls on one key press it once, and
  a key held on the pad and on the keyboard is just down.
- In the menu the pad moves the menu as before.
- There is one table for all games; there are no tables per game. Those would need the name of
  the game that runs and a small file for each game, read when the game is loaded.

**The pad test** (next-jam-9, Next image only): menu Joystick, item 6, a live view of the pad of
the menu and of Kempston:

- its USB id (or "no pad"; another pad is shown by its id and its directions only);
- the last report of the pad in hex, and on its own line the last report sent by the control
  port (`hid pad`);
- the directions as decoded (stick and D-pad) and the hat, so a diagonal of the D-pad shows;
- the buttons A B X Y L R Select Start by name, inverted while pressed;
- the joystick type with "Button B", and what the game gets: the Kempston bits, the Sinclair keys,
  or with Keys the keys pressed.

While it is open the pad does not move the menu. Leave it with Esc, or Start held for a second.

Both screens are one window, `src/fruitjam/FruitJamPadWin.cpp`, in the Fruit Jam code; the menu
library is not changed. While a screen is open, the pad's controls go to it instead of to the
menu, and L and R are not page keys.

**The settings file in next-jam-9** is 28 bytes. Byte 15 stays unused (it was padding in
next-jam-7 and next-jam-8, and may hold anything in their files). Byte 16 is the type Keys (1 on),
bytes 17 to 27 are the table. next-jam-7 and next-jam-8 read their 16 bytes of the longer file;
when they save, they cut the file back to 16 bytes, and next-jam-9 then reads Keys as off with
the default table. A file of 12, 13 or 16 bytes gives the defaults too.

**The settings file since next22** is 32 bytes: byte 28 is "Button for up" (0 to 6, 1 is B; anything
else reads as B), byte 29 is "Fire button" since next23 (1 is Tap, anything else Hold), bytes 30 and 31 are 0. A file of next-jam-9 to next-jam-21 (28 bytes) or older gives B, so all is as it
was. Those images read their part of the longer file; when they save, "Button for up" is B again.

**The Sinclair types** (menu Joystick, "Sinclair L+R" and "Sinclair R+L") press the keys of the
Sinclair joysticks. The left one is 1 left, 2 right, 3 down, 4 up, 5 fire; the right one is 6 left, 7 right, 8 down,
9 up, 0 fire. With "L+R" the first pad is the left one, with "R+L" the right one.

- Since next23 a program sees them in every read of the keyboard that includes their row. Up to next22
  they were only in a read of that row alone (ports 0xF7FE and 0xEFFE), and a read of several rows at
  once, such as 0x00FE for "any key", missed them. On the real machine they are in the same matrix as
  the keys. A game that waits like that until all is let go did not wait for the joystick, and a "press any key"
  did not see it. The fault was upstream's and in all images.
- **If a held fire counts as many presses** with Kempston, for example a list of what you carry that opens and
  closes as long as fire is down: some games wait for the keys to be let go, but not for the Kempston port, and
  would do so on the real machine too. Choose the Sinclair joystick in the game and "Sinclair R+L" here (most games
  with one Sinclair joystick mean the keys 6 to 0; if nothing moves, take "Sinclair L+R"). If the game has only
  Kempston, set "Fire button" to Tap.

### The Retro Games joystick, and other USB sticks

Since next-jam-16, in both Fruit Jam images ("Keys", the pad test and `usb desc` are in the Next
image only).

**The Retro Games joystick** (USB id 1c59:0024) has its own decoder, made from the reports of one
stick. Up to next-jam-15 it went through the generic code, where only button 2 was Kempston fire. The stick
gives the directions. Its eight buttons are counted here in the order they were pressed for the
recording; which one is where on the stick was not noted, so look at the pad test:

| Button | In the report | In a game | In the menu |
|---|---|---|---|
| 1, 2, 3, 4 | byte 5, bits 4 to 7 | fire (Kempston, and both Sinclair types); the one of "Button for up" can be up | choose |
| 5 | byte 6, bit 0 | SPACE, as the DragonRise's L | Page Up (Next image) |
| 6 | byte 6, bit 1 | not used, as R | Page Down (Next image) |
| 7 | byte 6, bit 2 | ENTER, as Select | |
| 8 | byte 6, bit 3 | opens the menu, as Start | closes the menu |

- What each button does is this firmware's choice; the stick does not say it.
- The two axes are bytes 0 and 1 (00, 7f at rest, ff). That 00 is left and up was taken from
  the usual sense and the order of the movements in the recording.
- Its descriptor (90 bytes) names X once, Y four times and 8 buttons, and no hat. Bits 4 to 7 of
  byte 6 are not used. Two buttons at once, and a button together with a direction, are not in the
  recording.
- "Button B" (since next22): the button of "Button for up" (B is button 2) is up instead of fire.
- The pad test names it, and shows the buttons as A B X Y L R Select Start in the order of the
  table.

**Any other HID joystick or gamepad** goes through the generic code of pico-hid-host:

- The first stick or the D-pad gives the directions, else the second stick, else the hat.
- Since next-jam-16 **button 1 and button 2 are both Kempston fire**. Before, only button 2 was:
  button 1 is bit 7 of upstream's layout for four buttons, which most games do not look at (it
  still sets that bit as well). Buttons 3 and 4 are bits 5 and 6. With the Sinclair types all four
  were fire already.
- Button 4 together with button 2 opens the menu, as before; with button 1 it now does too.
- Some sticks name X or Y several times in one item of their descriptor. The last one counted
  before; now the first X and the first Y count. With X named several times the last one can be a
  copy of the other axis, and then left and right gave nothing.
- Xbox type pads (not HID) are unchanged: there button A is bit 7 and button B is fire.
- "Button B" and "Button for up" act on these since next22, by the number of the button (not on Xbox type pads). "Keys" does not act on them. The pad test shows their id and the directions.

If a stick does not work, send the output of `jamctl.py usb` (while something is held) and
`jamctl.py usb desc` with the report.

## Games with nxc's menu

A `.nex` from nxc is either *bare* or carries nxc's own menu. In a bare file the colour set and
the options are fixed when the file is made, and the cheats are off unless they were asked for
then. A file with the menu shows it when the game starts, so you choose each time:

- TRAINER: the patch's cheats, such as infinite lives or immunity;
- OPTIONS: what the patch has of the colour set, the colour clash fix, Enhanced colours, Painted
  scenery and so on.

`tools/nxc_build.py --menu` makes these files, one for each game
([nxc-build.md](nxc-build.md#games-with-nxcs-menu---menu)). Put them in a folder of their own,
such as `/zxspectrum/nex/menu`. A game with Painted scenery reads the same pack as its bare
build, `/zxspectrum/nxc/<folder>/<name>.nxb`. The menu needs the 2 MB of memory and the 28 MHz of
the Next image. On the PC harness such files also ran on the core before next-jam-10; only BREAK
did not work there.

**With a keyboard**: a digit key turns its line on or off, ENTER plays, BREAK leaves. BREAK is
Caps Shift and Space, or the Pause/Break key of a USB keyboard.

**BREAK goes back to the plain 128K Spectrum** (next-jam-10, Next image only), as "Reset 128K ZX
Spectrum" of the board's menu does. next-jam-9 and older stop on nxc's menu there: use Reset in
the board's menu. The menu asks for it through **Next register 0x02**:

- A write with bit 0 (soft reset) or bit 1 (hard reset) set asks for a reset. It is done between
  two steps of the emulator, not inside the write. Both give the plain 128K start; a Next would
  start NextZXOS again.
- Reading the register gives the last reset: 1 soft, 2 hard. It is 2 after the board's own start
  and after a reset from the menu.
- The NMI bits (2 and 3) and the bus reset (bit 7) are not there.

**With the pad alone**: nxc's menu reads only the keyboard, but Select is ENTER, so Select starts
the game with the choices as they are (no cheats). To choose from the pad, use
[the joystick type Keys](#the-pad-and-the-setting-button-b) and put the digits of the lines you want
on buttons, for example B = 1 and X = 6, with Select = Enter.

**Games without a menu build.** Of the patches tried (nxc's main branch at commit c89d925), 149
gave a menu build. nxc refuses it for four; use their bare files:

- BraveStarr: its `.nex` hands its open file on to the game;
- both versions of R-Type and one other game: with the menu they need more memory than a Next has.

**Known quirk**: if Caps Shift and Space go down in the same instant, nxc's menu can read Space
alone, and Space plays, as ENTER does. Press Caps Shift first and hold it. The Pause/Break key
sends both at once too; on the board it gave the reset.

## Painted scenery: the .nxb picture packs

The nxc patches of nxc's main branch (tested at commit c89d925) can keep a game's painted
scenery in a separate file next to the patch, a `.nxb` picture pack. A `.nex` built with the
patch's "Painted scenery" toggle on reads its pictures from the pack while it runs, through
esxDOS calls (F_OPEN, F_SEEK, F_READ of up to 8 KB a call, F_CLOSE). nxc's loader writes the
pack's path into the game, for example `C:/nxc/Game/Game.nxb` for a patch in `C:/nxc/Game` on a
Next. How to build such a `.nex` on a PC: [nxc-build.md](nxc-build.md).

**Where the pack goes.** The Jam drops the drive and takes `/` as `/zxspectrum`. So the pack of
the example goes to `/zxspectrum/nxc/Game/Game.nxb`, in a folder named as on the Next's card.
The `.nex` can go anywhere under `/zxspectrum/nex`, for example:

    /zxspectrum/nxc/Game/Game.nxb
    /zxspectrum/nex/painted/Game__Painted.nex

The same `.nex` then works on a Next (where the path is the one the loader wrote) and on the
Jam. A pack in another place is not found, and a missing pack is not an error for the game: it
shows its own scenery instead.

**The esxDOS calls** take their registers as the NextZXOS API describes them ("NextZXOS and
esxDOS APIs"):

- A program gives the name or the address in IX and the seek mode in IXL. (A dot command gives
  them in HL and L; the Jam runs no dot commands.) Up to next-jam-5 the Jam took HL from a
  program too, so a painted game got a wrong name and kept its own scenery. BraveStarr worked
  because it sets IX and HL to the same value.
- F_READ gives BC and DE the bytes read and HL the address after them. F_CLOSE gives A = 0.
- An error sets the carry flag and A to the number of the esxDOS list: 5 no such file, 6 I/O
  error, 7 invalid name, 12 too many files open, 13 bad file number, 21 path too long (a name
  longer than 255 bytes).
- A seek past the start or the end stops there, without an error. It no longer makes a file
  that is open for writing longer.
- Up to 4 files can be open at a time. The files a program left open are closed before the next
  `.nex` loads (next-jam-6). Before, a game that keeps its pack open (That Sinking Feeling) took
  one of the 4 handles at each start, and the fifth start had no painted scenery.

**What the reads cost.** Each read of a pack is a card read inside one emulated instruction. The
Z80 and the main loop wait for it; core 1 goes on drawing the picture. The games read at their
start or when play begins, in bursts of up to four 8 KB reads in one frame. An 8 KB read takes
6.5 to 7.5 ms (about 1.2 MB a second); an open takes 2 to 3 ms. Each game ran freely twice with
the same key script and the same build: once with its pack, and once with the pack's path
cleared in the game (`tools/packrun.py --nopack`). The figures are for the whole run (20 to 43
s):

| Game (build) | calls | bytes | longest call | largest burst in one frame | longest turn of the main loop | early lines, pack / none | missed lines, pack / none | sound underruns, pack / none |
|---|---|---|---|---|---|---|---|---|
| 3D Stock Car Championship (Enhanced Painted) | 14 | 71,463 | 7.1 ms | 31.5 ms | 29.5 ms | 1,148 / 104 | 189 / 0 | 12 / 3 |
| Army Moves (Enhanced Painted) | 13 | 66,080 | 7.2 ms | 32.6 ms | 30.5 ms | 1,239 / 10 | 0 / 0 | 13 / 2 |
| Cobra (Enhanced Painted) | 5 | 8,002 | 6.2 ms | 9.2 ms | 20.1 ms (1) | 951 / 0 | 0 / 0 | 5 / 1 |
| Game Over (Enhanced Painted) | 13 | 66,080 | 7.2 ms | 33.0 ms | 30.6 ms | 1,010 / 30 | 0 / 0 | 9 / 0 |
| Gauntlet (Painted) | 14 | 26,234 | 6.9 ms | 10.1 ms | 8.1 ms | 623 / 32 | 0 / 0 | 6 / 2 |
| Green Beret (Enhanced Painted) | 10 | 17,278 | 6.5 ms | 11.3 ms | 12.4 ms | 448 / 56 | 0 / 0 | 3 / 3 |
| Match Day (Enhanced Painted) | 7 | 24,445 | 7.1 ms | 23.3 ms | 15.8 ms | 1,204 / 11 | 0 / 0 | 11 / 1 |
| The New Zealand Story (Painted) | 13 | 9,360 | 2.8 ms | 4.9 ms | 16.0 ms (1) | 332 / 25 | 124 / 0 (1) | 2 / 1 |
| Nodes of Yesod (Enhanced Painted) | 7 | 3,446 | 2.8 ms | 5.0 ms | 5.9 ms | 112 / 27 | 0 / 0 | 2 / 1 |
| Super Tank Simulator (Enhanced Painted) | 7 | 17,142 | 7.2 ms | 18.3 ms | 15.0 ms | 343 / 24 | 0 / 0 | 5 / 0 |
| That Sinking Feeling (Enhanced Painted) | 30 | 141,363 | 7.5 ms | 20.0 ms | 19.7 ms | 1,987 / 40 | 0 / 0 | 15 / 1 |

(1) Not at a read: Cobra's longest turn and New Zealand Story's missed lines came in frames with
no esxDOS call.

Frames a second over a run: 49.50 to 49.94 with the pack, 49.86 to 49.96 without.

What this means:

- **A short hiccup at a burst.** The Z80 stops for up to 33 ms (two frames). Core 1 then draws
  the lines of those frames from the registers of the last line it had: these are the early
  lines above, all in the frames of the reads. The Z80 catches up within a few frames, so no
  frame of the game is lost over a run. What shows is the picture of that moment held for one
  or two frames, while the game sets up its screen. This is accepted for now
  ([issue 1](https://github.com/beniacm/pico-zxspectrum/issues/1)). Reading in slices over
  several frames would remove the bursts; that is not a small change, and on a real Next the
  read takes the Z80's time too.
- **Sound.** The codec (headphones and speaker) misses a few blocks of 5.3 ms at the bursts, 10
  to 75 ms in all, mostly while the game is still silent at its start. The HDMI sound was
  recorded in every run: no gap of 3 ms or more near a read that the run without the pack does
  not also have (`tools/wavgaps.py`).
- **Missed lines** (the display shows a line twice because core 1 was late): only in 3D Stock
  Car, at its first burst (four 8 KB reads right after the start). In two of three runs 189 and
  148 lines, in the third none: about one frame with half lines at the start.
- **The watchdog**: the longest call was 7.5 ms and the longest turn of the main loop 33 ms, far
  below the 3 s of the hang check and the 8 s of the watchdog. No hang record and no restart in
  any run.
- **Memory**: free RAM after every run, and after ten starts of That Sinking Feeling in a row,
  was 6,464 bytes, with one file open (the game's pack).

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
- **Cost**: about 3.6 KB of RAM. In next-jam-2 about 9.1 KB was free at the start (9,152
  bytes, against 12,744 in next-jam-1). The downloader of next-jam-3 takes about 2 KB more.

## The downloader (WiFi)

The Next image can join a WiFi network with the board's ESP32-C6 and fetch Spectrum files from
a server with the zxdb-dl API: search by words, see the titles, download one to the card and
load it. The plain Fruit Jam image and the Pico 1 images do not have it.

**The service.** By default the board asks `zxdb.remysharp.com`, port 80, a third-party service
with the zxdb-dl API. The files you search for and fetch come from that service, at your own
choice, and belong to their owners. Nothing is bundled with this project, and this project has
no part in the service. Any other server with the same API can be used instead: `host=` and
`port=` in `wifi.cfg`, or `dl host <host> [port] save` on the control port. It is plain HTTP
only: there is no HTTPS.

**Setting up the network.** Either put a file `/zxspectrum/wifi.cfg` on the card:

    ssid=MyNetwork
    pass=my-password

(two more lines may set the service: `host=zxdb.remysharp.com` and `port=80`), or in the menu:
Download (WiFi), Tab, the network name, Enter, the password (shown as `*`), Enter. The name and
the password are then written to `wifi.cfg` and the board joins. Type the name as the network
shows it: capitals count.

- **The password is stored in clear text** in `/zxspectrum/wifi.cfg` on the card. Anyone who
  has the card can read it. The image itself holds no network name and no password.
- With a `wifi.cfg` the board joins by itself, 1.5 s after the start. The start is not held up
  by it, with a good, a wrong or no `wifi.cfg` (measured on a first build of this release).
- The menu, the screen dumps and the control port never show the password. A `download` of
  `wifi.cfg` on the control port is refused.

**The window.** Download (WiFi) is the last item of the main menu.

- The first line shows the WiFi (connected, the signal and the board's address, or why not),
  the second the service.
- Type words, then Enter: up to 10 results a page (title, year, 48K/128K, size, type).
- PgDn and PgUp turn the pages; Down and Up choose; Enter downloads the chosen file.
- After the download, Enter loads it. A tape starts with `LOAD ""`, and the menu closes.
- **A tape starts to play when it goes in**, as from the file list. If `LOAD ""` (or the 128K
  Tape Loader) is started much later, the tape has run to its end and the loader waits. Then
  load it again from the window (Enter) while the loader waits, and it loads at once.
- Esc stops a search or a download that runs; otherwise Esc goes back. F1 during a job closes
  the menu; the job goes on, and its end shows when the menu is opened again.
- A download that comes short is fetched again, at most 3 tries in all: the progress line then
  shows "retry 2 of 3". With NINA firmware below 3.2 the third line of the window says
  "NINA 3.1.0: downloads may need retries; 3.2 or later is better" (with the version it read).
  What the image does for each NINA version is below.
- Tab joins a network from the keyboard (see above).
- While a search or a download runs, the emulator is paused, as in the menu. A join does not
  pause it.

**The files.**

| Type | Saved in | Loads from the window |
|---|---|---|
| `.tap`, `.tzx` | `/zxspectrum/tapes/downloads/` | yes, as a tape |
| `.z80` | `/zxspectrum/snapshots/downloads/` | yes, as a snapshot |
| `.nex` | `/zxspectrum/nex/downloads/` | yes, through the menu's `.nex` load |
| other types (`dsk`, `trd` and so on) | `/zxspectrum/downloads/` | no: shown in brackets, `[dsk]`, and "the emulator cannot load it" after the download |

- The name is the service's file name, made safe: letters, digits and `( ) ! _ . -` only.
- A file is never written over: the next one is `Name_2.tap` and so on.
- A download that fails leaves no file.
- The menu's file lists show a new file at once.
- The service unpacks zip files itself and serves the file inside. Of 120 results of 12 common
  searches, 67 were tzx, 41 tap and 12 z80, and none were zip or disk images.
- A download always starts again from the beginning: there is no resume, because the service
  does not answer `Range` requests.
- An empty body (a 200 reply with no data) is an error and leaves no file. One id of the
  service, 92277, answers like that (`curl` gets nothing too).
- A body with a length or in chunks is checked: a short one is fetched again. A body without a
  length, that ends when the server closes, cannot be proven complete: a lost piece there is
  not seen. The zxdb-dl service always sends a length or chunks.

**The hardware.** The board's ESP32-C6 runs Adafruit's NINA firmware: the first Fruit Jams come
with 3.1.0. The image talks to it over SPI1 at 8 MHz: SCK GPIO 30, MOSI 31, MISO 28, chip select
46, ready 3. The ESP's reset is GPIO 22, the same line as the reset of the audio codec. The chip
select must be high when it is pulsed, so the WiFi pins are set up at the start of the codec
set-up. The image works with NINA 3.1.0 as it comes, and better with 3.4.0 (below).

**The NINA 3.1.0 fault.** While the board reads fast, NINA 3.1.0 now and then loses a received
TCP segment (about 1.4 KB): the bytes go missing in the middle of the stream, in one read. This
matches nina-fw issue [#73](https://github.com/adafruit/nina-fw/issues/73), "FW 3.0.0 and 3.1.0"
(downloads that stall). Pull request [#74](https://github.com/adafruit/nina-fw/pull/74), "more
mutex fix", takes the socket's lock in the firmware's `getDataBufTcp`. Its text says "possibly
fix #73"; the issue was closed when it was merged, and it is in release 3.2.0.

Two more ways of 3.1.0:

- After a join that failed (a wrong password), it takes no other network until it is reset,
  not even after a disconnect. Release 3.4.0 has pull request
  [#85](https://github.com/adafruit/nina-fw/pull/85), "Stop a running connection attempt
  before a join and on DISCONNECT"; on 3.4.0 a join after a failed one worked without a reset
  (10 of 10).
- `START_SCAN_NETWORKS` does nothing; `wifi scan` uses `SCAN_NETWORKS`, which answers after 2
  to 3 s (3.3 to 3.5 s on 3.4.0).

**What the image does, by the NINA version.** It reads the version from the ESP at the start
(1.5 s after the start, before the join from `wifi.cfg`). A version it does not know counts as
old.

| NINA version | Reads | Before a second join |
|---|---|---|
| below 3.2.0, or not known | only when the count of waiting bytes has stayed the same for 8 ms (nothing coming in); the window's third line says "NINA x: downloads may need retries; 3.2 or later is better" | the ESP is reset: that resets the codec too, and the board sets it up again (about 150 ms; every codec register comes back as it was). The join is sent when the ESP answers again, about 1 s later. **The sound has a gap of that length** (1.05 s measured in the HDMI sound). |
| 3.2.0 and 3.3.0 | every count is read at once | the ESP is reset, as above |
| 3.4.0 and later | every count is read at once | no reset, no sound gap |

For all versions:

- A body with a length that still ends short, a bad chunk, or 15 s without data sends the GET
  again from the start, at most 3 tries in all.
- A late answer of the ESP, or an error byte for an answer, to the count or state question of a
  download is asked again in the next round, for up to 2 s; then the GET is sent again. NINA
  3.4.0 sends such an error byte now and then (about once in 100 downloads of 300 KB); the
  question reads nothing, so nothing is lost. `wifi stats` counts them as `asked_again`.

The reads on 3.1.0, measured with a build that checks every byte of the test data as it comes,
300 KB from the PC each time:

| How the board reads (NINA 3.1.0) | Replies that came short |
|---|---|
| every count at once | 22 of 30 (0.8 s each) |
| a gap of 2 ms after each read | 3 of 30 |
| when the count is steady for 1 ms | 9 of 30 |
| steady for 3 ms | 1 of 30 |
| steady for 5 ms | 1 of 60 |
| **steady for 8 ms (the image below 3.2.0)** | **0 of 90** (2.0 s for 300 KB) |

The same on 3.4.0, 90 downloads of 300 KB at each of four pacings (360 in all): no lost data
at all. Read at once 0.52 s each, steady 1 ms 0.69 s, 3 ms 0.99 s, 8 ms 1.73 s. To the card, a
download of 300 KB takes about 0.9 s on 3.4.0, against 2.4 s on 3.1.0.

The branches for versions below 3.2.0 and below 3.4.0 keep the logic of next-jam-3 (with the
fixes of next-jam-4). The board of this project now has 3.4.0, so in next-jam-4 they were
tried only on the PC, by `test/net/test_jobs.c` with a fake ESP that reports 3.1.0 or no
version. NINA 3.2.0 and 3.3.0 were never tried.

**A reply read is bounded.** A reply of the ESP is read until its lengths add up to more than
NINA can send (4096 bytes), or until 250 ms have passed since its start byte. The longest honest
reply measured took 2.5 ms (a 2 KB data read). A reply that breaks a bound is counted as
misframed, and the job sends its GET again; without the bounds such a reply would be skipped
byte by byte. `wifi stats` shows the counts: `misframed_replies` and `longest_reply_us`. The
count stayed 0 in all checks, on 3.1.0 and 3.4.0.

**How it works** (`src/fruitjam`):

- `FruitJamWifi.c`: the NINA SPI protocol of the ESP, with the bounds of a reply read.
- `FruitJamHttp.c`: a small HTTP/1.1 reader (status, `Content-Length`, chunked, or to the
  close) and the reader of the zxdb-dl list (fields split by `^`). Both read the bytes as they
  come; nothing is kept whole in RAM.
- `FruitJamNet.c`: the jobs (join, scan, resolve, a GET to a card file or to the list), a state
  machine called from the main loop. Commands the ESP answers at once wait at most 50 ms; slow
  ones (join, scan, DNS, connect) are sent and their reply is read in a later round. Each round
  reads at most about 10 ms of data. Time limits: DNS 12 s, connect 25 s, no data 15 s (then
  the GET is sent again). The paced reads and the retries are here.
- `FruitJamDownloadWin.cpp`: the menu window.
- The build option `FJ_WIFI` (on by default) builds it into the Next image only.

**Cost**: about 2 KB of RAM (the job state 0.5 KB, the result list 1 KB, the window) and 32 KB
of flash. About 7.0 KB of RAM is free at the start (7,072 bytes in next-jam-4, 7,040 in
next-jam-3, against 9,152 in next-jam-2).
In next-jam-3, after the first load from the window, 624 bytes more were taken once (6,400
bytes free) and stayed so: a second full round of the menu checks did not move it, so it is a
one-time allocation, not a leak. Where it comes from was not found. next-jam-4 adds 12 bytes of RAM and
1,184 bytes of flash.

## Updating the ESP's NINA firmware

This project does not give its own steps for this: follow Adafruit's guide, "Upgrading AirLift
Firmware" in the Fruit Jam guide
(<https://learn.adafruit.com/adafruit-fruit-jam/upgrading-airlift-firmware>), with the Fruit
Jam file of a [nina-fw release](https://github.com/adafruit/nina-fw/releases)
(`NINA_ADAFRUIT-fruitjam_c6-3.4.0.bin` for 3.4.0). The image needs no update: it works with
3.1.0, and does better on 3.4.0.

What was done on the one board of this project, on 21 December 2026, from 3.1.0 to 3.4.0:

- The guide's passthrough route was used: its passthrough UF2 on the RP2350, which passes
  the USB serial port through to the ESP32-C6, and `esptool` on the PC (version 5.7.0).
- First `chip_id` (an ESP32-C6 with 4 MB of flash) and `flash_id`, then a full backup of the
  4 MB flash with `read_flash`, read twice to the same hash. Its bootloader, partition table
  and app were byte for byte those of the 3.1.0 release file.
- Then `write_flash 0` with the 3.4.0 release file. `esptool` reported "Hash of data verified"
  at the first try.
- Back to the boot loader of the RP2350 with a 1200 baud touch on the passthrough's port, then
  the emulator image again.
- After it, the ESP's MAC address, the join from `wifi.cfg` and the codec registers were as
  before, and the image read the version as "3.4.0".

nina-fw 3.3.0 has pull request [#77](https://github.com/adafruit/nina-fw/pull/77), "no socket
available". 3.4.0 has [#84](https://github.com/adafruit/nina-fw/pull/84), "Don't restart a
running NTP client on a second join", and [#85](https://github.com/adafruit/nina-fw/pull/85),
"Stop a running connection attempt before a join and on DISCONNECT". 3.2.0 has #74 (above).

## The control port and tools/jamctl.py

The USB-C port of the Fruit Jam is a serial port (USB id 2e8a:0009) with text commands.
`tools/jamctl.py` is the PC side. It needs Python 3 and pyserial, and it finds the board's
port under `/sys/class/tty` (Linux). The commands most people need:

| Command | What it does |
|---|---|
| `jamctl.py upload game.nex /zxspectrum/nex/game.nex` | copies a file onto the card (about 60 KB a second, checked by CRC) |
| `jamctl.py download /zxspectrum/fruitjam.cfg out.cfg` | copies a file from the card |
| `jamctl.py load /zxspectrum/nex/game.nex` | starts a `.nex`, snapshot or tape |
| `jamctl.py dump screen.png` | the picture as it is now, as a PNG. A dump stops the Z80 for about 7 s, so the sound is silent while it runs: do not judge the sound during dumps |
| `jamctl.py hdmiaudio on save` | HDMI sound on, and kept (`off` turns it off; alone it shows the state) |
| `jamctl.py sound phones` | sound out: `off`, `speaker`, `phones` or `both` |
| `jamctl.py status` | the board's state: clock, temperature, counters (since next-jam-15 also `late_frames`, the frame interrupts that only came late) |
| `jamctl.py machine` | (only an image built with `FJ_BOOT_MENU`) see [Several images in the flash](#several-images-in-the-flash-the-boot-chooser) |
| `jamctl.py reset 48` | a plain 48K (or `reset 128`) |
| `jamctl.py help` | the list of all the board's commands |
| `jamctl.py dcache` | (Next image, next-jam-5) the last file list the menu made: entries, card reads, time, sorted or not. `dcache limit <n>` (for tests) leaves folders of more than n entries unsorted; `dcache limit 0` goes back to the heap's limit |
| `jamctl.py esx` | (Next image, next-jam-6) the esxDOS calls of the program: the calls of each kind, the bytes, the errors, the total time and the longest call (its code, bytes and frame), the files open now, the longest turn of the main loop and the free RAM. `esx log` adds the last 32 calls (frame, code, bytes, time, result); `esx reset` sets the figures to 0 |
| `jamctl.py usb` | the USB devices by id, with "DragonRise pad" or "Retro Games joystick"; the last report of any device in hex; what the pads with a decoder give |
| `jamctl.py usb desc` | (Next image, next-jam-16) the HID report descriptor of each interface in hex, as it was read when the device was plugged in (the first 400 bytes) |
| `jamctl.py stats on` | (Next image, next-jam-17) [the statistics line](#the-statistics-line) on or off; alone it shows the state and the text of the last second. Not saved |
| `jamctl.py padb up` | (Next image, next-jam-7) the setting "Button B" for this run: `fire`, `up` or (next-jam-8) `only` for "Up, stick up off"; alone it shows it. Not saved: the menu item saves it |
| `jamctl.py padfire tap` | (Next image, next23) the setting "Fire button" for this run: `hold` or `tap`; without a word it is shown |
| `jamctl.py padkeys` | (Next image, next-jam-9) the joystick type Keys: alone it shows the type, whether a screen has the pad, and the table. `padkeys on` or `off`, `padkeys preset 0` or `1` (QAOP + Space, Cursor), and `padkeys <control> <key>` (controls `up down left right a b x y l r select`; keys `a` to `z`, `0` to `9`, `enter`, `space`, `caps`, `sym`, or `none`) set them for this run. Not saved: the menu saves them |
| `jamctl.py hangclear` | (Next image) clears the record of a hang of the main loop. The record stays in the RAM over restarts (not over power-off), so clear it before a check. |
| `jamctl.py remote` | (Next image, next20) [the control port over WiFi](#the-control-port-over-wifi): its state; `remote on [port] [save]`, `remote off [save]` |
| `jamctl.py wifi join` | joins the network of `wifi.cfg` again |
| `jamctl.py wifi join <name> <password> save` | joins a network and writes it to `wifi.cfg`. Type it by hand: do not keep a password in a script or a shell history. |
| `jamnet.py wifi status` | the WiFi state (`ver`, `mac`, `scan`, `leave`, `abort` too) |
| `jamnet.py wifi stats` | the counters: jobs, SPI commands and errors, bytes, the longest step of the network code in the main loop (`poll_max_us`), free RAM, `misframed_replies`, `longest_reply_us`; `stats reset` sets them to 0. A line `wifi nina_num 304 paced_reads 0 reset_before_join 0 asked_again 0` gives the NINA version read at the start (major x 100 + minor; 0 = not known yet), what the image chose for it, and the questions that were asked again |
| `jamnet.py wifi resolve <host>` | a DNS lookup |
| `jamnet.py wifi get <host[:port]> <path> [file]` | any HTTP GET, to the count or to a card file; it prints `tries n`, the number of times the GET was sent. Since next-jam-15 it takes a file of up to 1,000,000,000 bytes (8 MB before: "too big"); about 360 KB a second to the card on NINA 3.4.0. The free space is not checked first: a full card ends with "cannot write" and the file is removed. For a big file give `-t <secs>` before the command, longer than the transfer. A download from the service (`dl get`, the menu) stays at 8 MB |
| `jamnet.py wifi pins`, `wifi raw`, `wifi ready` | checks of the SPI link to the ESP |
| `jamnet.py dl search <words> [page]` | a search on the service |
| `jamnet.py dl get <id> [name]` | downloads one result to the card |
| `jamnet.py dl list` | the results of the last search |
| `jamnet.py dl host [<host> [port] [save]]` | shows or sets the service |

A `download` or a `dump` can be stopped (since next-jam-18): Ctrl-C in `jamctl.py`, or a
timeout, sends the byte 0x18 (CAN); the board throws away what waits to be sent, answers
`ERR transfer stopped` after a line end and takes commands again. It also gives up when the
port is closed, and when the PC has the port open but takes nothing for 10 s (a dump: 2 s).
Before, the rest of the file stayed waiting for the next program that opened the port. The
transfers themselves are as before, so an older `jamctl.py` works with a newer image and the
other way round. An `upload` that stops ends after 5 s, as before. Since next20 a file that did not come whole
(the PC stopped, the CRC is wrong, the card is full) is left empty; before, the part that came
stayed, and a full card was not noticed.

A file sent with `upload` while the board runs shows up in the menu after 5 (refresh) in its
list. Several commands can go in one call, split by `--`, for example
`jamctl.py reset 48 -- wait 3 -- type "PRINT 1\n" -- dump a.png`. `jamctl.py --help` lists the
rest: typing, keys, the pad.

`tools/packrun.py` (Next image) starts a `.nex` on the board with a key script and takes the
figures of `status`, `nexstate` and `esx` once a second: the frames, the early and missed
lines, the sound underruns, and the esxDOS calls and their time. With `--nopack BANK:OFF` it
first clears the first byte of the pack's path in the game, so the same build runs without its
pack. With `--hdmi SECONDS` it records the HDMI sound with ffmpeg (from the PulseAudio source
in `PACKRUN_PULSE`), and `tools/wavgaps.py file.wav` lists the gaps in it. The figures of
[Painted scenery](#painted-scenery-the-nxb-picture-packs) were taken this way.

`tools/jamnet.py` sends one network command and waits for its end (60 s, or `-t <secs>`). It
hides the network names in its output (`-show` prints them), so its output can be kept in logs.
It does not send `wifi join`; use `jamctl.py` for that. While a network job of the control
port runs, the port takes only `wifi leave`, `wifi abort` and `wifi stats`. While a job of the
menu window runs, `upload`, `download` and `bench` are refused. `status` has a line
`dlwin mode .. job .. try .. msg ..` with the state of the window (never the network name or the
password).

### The control port over WiFi

Since next20 the same commands and file transfers also go over WiFi, so the board can be used
without the USB cable (flashing still needs it):

    jamctl.py --host 192.0.2.10 status
    jamctl.py --host 192.0.2.10 upload game.nex /zxspectrum/nex/game.nex -- load /zxspectrum/nex/game.nex
    jamnet.py --host 192.0.2.10:2350 dl search dizzy

(192.0.2.10 stands for the address of your board; the third line of the menu shows it, with the
port: `WiFi 192.0.2.10:2350`. When the control port is off the line says `WiFi 192.0.2.10, control
off`, without a network `WiFi: not joined`. It never shows the network's name.)

The same switch turns on [a page for files from a browser](#files-from-a-browser).

**It is off until you switch it on**, in one of these ways:

- in the menu: System, "Control over WiFi". The item shows on or off, and the address and port
  once the board is in the network. It counts until the board is switched off; Settings, Save
  keeps it;
- a file `/zxspectrum/remote.cfg` on the card with the line `remote=on`, and if you like a line
  `port=2350` (the port when there is none) and `http=80` (the port of the page for files; `http=0`:
  no page);
- by USB: `jamctl.py remote on` (for this run) or `jamctl.py remote on save`. `remote on 2351`
  takes another port, `remote off` switches it off, `remote` alone shows the state.

The board must be in a network first (`wifi.cfg`, see [The downloader](#the-downloader-wifi)).

**There is no password.** While it is on, everybody in the same network can do with the board
what you can: press keys, read and delete files in `/zxspectrum`, read the whole card, see the
picture, restart it, and send files to the card from a browser. Nothing is encrypted either: who can listen in the network can read what
goes over it. It is meant for a home network you trust. Switch it off in any other network, and
do not forward its port from the internet.

What the board does not do over WiFi, only over USB: `wifi join`, `wifi leave`, `wifi abort`,
`wifi scan`, `wifi raw`, `wifi pins`, `bootsel` (the boot loader has no WiFi), and writing or
deleting `wifi.cfg`. `wifi status` does not show the network's name there. `wifi.cfg` is not
given out on either way, and since next20 a program's esxDOS calls cannot open it either. This
keeps the WiFi password on the card; it does not keep out somebody who has the keys: the menu can
be used with them too, and it shows the network's name.

How it behaves:

- USB works at the same time. The commands of both are done one after the other: while a
  transfer of one runs, the other waits.
- While an `upload`, a `download` or a `dump` runs the emulated machine stands still, over WiFi as over USB,
  and goes on where it was afterwards. This is by design: the transfer has the time of the main loop, and
  the card, for itself.
- One connection at a time. A new one takes the place of an idle or dead one; while a transfer
  runs it is told `ERR busy`.
- When the connection ends in the middle of a transfer the board stops it: at once when
  the program on the PC ends; when the PC just goes silent, after 5 s in an upload and 10 to 15 s in a download (once more
  than 40 s, while the PC still took data into its buffer). A download or search that was started over WiFi
  ends with its connection, and with the stop byte 0x18.
- NINA 3.1.0 can lose a piece of what it receives (see [The downloader](#the-downloader-wifi)).
  The board reads with pauses there; if a piece is still lost, the upload ends with an error and
  an empty file, never with a wrong one. Send it again.
- When the board leaves the network (`wifi leave` over USB) while a session is open, the PC notices it only by its
  timeout.
- A command line has at most 639 characters (1023 over USB).
- A key that is pressed and let go of over WiFi is held longer than over USB: where 5 frames were
  asked for, the machine saw 8 to 12, now and then 21 (5 to 6 over USB). When the program on the PC
  dies while it holds a key down, the key stays down until something lets go of it.
- The first release with it is next-jam-21 (the text says next20 for what came first and next21
  for the image that was tested on the board).
- The ESP answers about one command in 100,000 with an error byte. It has not carried that command
  out, and the board sends it again.
- `jamctl.py remote` has a second line with figures since the start: `bytes_in` and `bytes_out` of the
  connections, `short_reads` (the ESP gave less than it had announced), `sent_again` (after an
  error byte) and `longest_gap_ms` (the longest time without data in an upload; at 5000 it ends).
- When it is switched off after it was on, the ESP still answers on the port until the next
  restart, but the board closes each connection at once.
- When the board joins another network with NINA below 3.4.0 the ESP is reset, and a connection ends.

For other programs: connect, send the line `JAM-REMOTE 1`, wait for `JAM-REMOTE 1 ready`; then
all is as on the USB port. The first line is not a login. It keeps out what was not made for this
port, such as a web page that makes your browser send a form there.

### Files from a browser

While the control port over WiFi is on, `http://192.0.2.10/` (the address of your board, as the menu
shows it) is a page that sends files to the card: choose a folder, then drop files on the page or
pick them. They go one by one, each with its progress. If a file of that name is there, the page
asks before it replaces it. The page comes from the board; the browser loads nothing from the internet.

- Files go into `/zxspectrum` and folders in it; a folder that is not there is made. `wifi.cfg`,
  `remote.cfg`, `fruitjam.cfg` and names that start with a dot are refused in every spelling. The
  page has no list of the card and gives no file out.
- There is no login: what is said about the control port above counts for the page too. The board
  answers only requests made to its own address, and refuses those that come from the page of
  another site.
- A file is written as `name.part` and gets its name when it is whole and its CRC-32 is right. Until
  then the old file of that name stays. A broken upload leaves nothing, and the page tries again up to
  three times. (If the power goes in the middle, the `.part` file stays; the next upload of that
  name writes over it. Names that end in `.part` are not taken.)
- The free room is not checked first, because on a large card that can take long. When the card is
  full the page says so and the part is deleted.
- Names keep only plain characters; the page puts `_` for others.
- Do not replace a file that is in use, such as a tape that plays.
- The emulated machine stands still while a file comes, and goes on where it was when the file is there. This is by
  design, as with `upload`: the transfer has the time of the main loop, and the card, for itself.
- One transfer at a time. While one runs, or a download or search, a browser is told `busy` and the
  page tries again every 2 s. While a file comes from a browser, a new connection of `jamctl.py`
  is told `ERR busy`; one that was open already stays open, and its next command is
  answered when the browser's request is done. With a large file that can be later than the
  time `jamctl.py` waits for an answer; it then ends with a timeout, and the command may still be
  carried out.

- The page does not wait for ever: when a question has no answer for 5 s, or a file does not go on for
  30 s, it tries again (four times in all).
- A file that is refused is answered at once; what the browser still sends of it is read for up to 3 s,
  else the browser would see a broken connection in place of the reason.

For scripts: `GET /ask?dir=/zxspectrum/tapes&name=game.tap&size=N&crc=XXXXXXXX` says if the file may come
(200, or 409 when it is there; then add `&replace=1`), and `PUT /up?` with the same values takes it as the
body, with a `Content-Length`. The CRC-32 is in hex. The answers are short texts.

### How it is made

The code is in `FruitJamRemote.c` (a step of the main loop sends one command to the ESP or reads
one reply, and does not wait for the ESP), `FruitJamWeb.c` (the page and the requests of a browser)
and `FruitJamControl.cpp`. They take about 1.5 KB
of RAM. `sh test/remote/hosttests.sh` tests it on the PC: the code of the image with a fake ESP, a USB
port and a card made of files, driven by `tools/jamctl.py`.

## Several images in the flash: the boot chooser

This is an option for people who build their own images (since next-jam-15). The release image is
one image for the whole flash and does not need any of it.

`cmake -DFJ_BOOT_MENU=ON` builds two things: `FruitJamChooser.uf2`, a small program for the start
of the flash with a partition table, and the Next image with the command `machine` on the control
port and the items "Change to machine: ..." in the menu (System). Without the option every image
is built as if the chooser did not exist, byte for byte.

| Partition | Place | Size | UF2 family |
|---|---|---|---|
| (the chooser) | 0x000000 | 64 KB | absolute |
| config: the saved choice | 0x010000 | 8 KB | none |
| 0 `next` | 0x020000 | 8192 KB | rp2350-arm-s, 0x4e584a31 |
| 1 `element` | 0x820000 | 4096 KB | 0x454c4d31 |
| 2 `classic` | 0xc20000 | 1952 KB | 0x434c5331 |
| 3 `sam` | 0xe08000 | 1952 KB | 0x53414d31 |

Only the Next image is published. The other three are places with a name, for images of your own;
`src/fruitjam/chooser/FruitJamBoot.h` says what such an image must do (in short: feed the
watchdog, never switch it off, and have a way into BOOTSEL). The boot ROM maps a partition to the
start of the flash, so an image is linked as always and has all the RAM.

- **Which one starts**: the one asked for by `machine <name>` (once) or by `machine <name> save`
  and the menu (kept over power-off), else the one of a button held at the start (button 2
  `element`, button 3 `classic`, button 3 until the LED blinks `sam`, both `next`), else the saved
  one, else `next`. An empty partition or a cut-off image is passed over.
- **Failed starts**: the watchdog runs from the chooser's first line. An image whose watchdog
  runs out within 30 s of its start three times in a row is given up and the next one is tried;
  with none left the board is in BOOTSEL.
- **Writing it**, in BOOTSEL: `picotool load --ignore-partitions -v FruitJamChooser.uf2`, then
  into BOOTSEL again so that the new table is read, then `picotool load -v -p 0 <image>.uf2`.
  `tools/mkcombined.py` makes one file of the chooser and the images.
- **Back to one image**: `picotool load --ignore-partitions -x <image>.uf2`.

**An image built with the option and no chooser in the flash** is linked to the same addresses
and has the same UF2 family as the release image. It finds no note of the chooser, has no
"Change to machine" item, and `machine` answers "started without the boot chooser". This is read
from the code and the file; that image was not run without the chooser.

Tested on one board (chip revision A4): images that hang, that crash, that restart for ever, half
an image and a damaged one, no image, a damaged and an erased chooser: each ends in another image
or in BOOTSEL, without a hand at the board. (These were made with an earlier chooser of three
partitions; the one here starts the images on the board and passes the test on the PC.) The
chooser takes 0.8 ms. Not tested: the buttons, a
start after power-off, and a `.uf2` dropped on the drive with the table in the flash.
`test/chooser/choosertest.sh` runs the chooser and its saved choice on the PC.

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

### The Retro Games joystick (next-jam-16)

- **The reports** came from one stick on a board running next-jam-15's image, through `usb`: rest,
  the four directions, the four diagonals and the eight buttons, one at a time.
- **On a board** (25 December 2026) ran the image built with `FJ_BOOT_MENU`, in its flash partition
  (md5 `9a491fca...`):
  - it starts by itself, at 50 frames a second, with 11,160 bytes of free RAM at the 128K start
    menu and no hang record;
  - `usb` names the stick "Retro Games joystick" and takes it as a pad;
  - `usb desc` read its descriptor: 90 bytes, X once, Y four times, 8 buttons, no hat;
  - the DragonRise pad's behaviour with the three settings of "Pad B", checked with 7 pad reports
    sent through the control port in a game, is unchanged.
- **By hand**: the real joystick was tried on that image and reported to work. Nothing more
  detailed was noted: not which buttons, which game, or whether the menu button was used.
- **PC**: `test/host/test_fruitjam_pad.cpp` has six more tests (19 in all). `test_retro_seen` feeds
  the 17 reports of the stick; `test_retro_pad_b` checked that no value of "Pad B" changes what it
  gives (since next22 `test_retro_button_b`, `test_jump_pad`, `test_jump_retro` and `test_generic_jump` check the
  settings: each button as up, with every place of the stick and every set of the other buttons); `test_generic_fire` and `test_generic_first_x_and_y` run pico-hid-host's descriptor parser
  and `ZxSpectrumHidJoystick` with made-up descriptors.
- **Before**, from the code: only button 2 was Kempston fire; button 1 set bit 7, and buttons 3 and
  4 bits 5 and 6. The directions should have worked: the last Y of its descriptor is a copy of the
  first.

### Timing, tapes, sound, memory and big files (next-jam-15)

next-jam-15 holds five steps after next-jam-10. **What ran on the board is the image built with
`FJ_BOOT_MENU`, in partition 0 behind the boot chooser** (md5
`4830594edb873360ae0f3e54d79876f4`). The release image without that option (`f41d8b58...`) is
built from the same source and was **not run on a board**. The steps before it were tested in the
same way, each as an image with the option. Keys and commands came through the control port.

- **The frame interrupt, tape traps, bit 6 of port 0xFE** (first step):
  - A tape made for the test (BASIC, then a screen) as `.tap` and `.tzx`, on the 48K and the
    128K, with the traps and as pulses: 8 of 8 loaded.
  - While the tape traps are on, three plain programs took 27.5 to 28.8 % of core 0 instead of
    32.5 to 34.4 %, a fourth 27 % instead of 28 %.
  - Test programs that depend on the exact machine still show faults (below).
- **The screen bytes kept with the line** (second step): in a program for the Pentagon that
  changes the screen in step with the raster, the HDMI pictures now differ from the PC harness in
  0 to 7 of 256 lines, against 33 to 64 before.
- **The check of the HDMI sync** (third step), provoked in measuring builds: a frame interrupt
  20 us late once does not start the output again; a frame time lost for good by 20 us or by 5 us
  starts it again once.
- **No stall after a reset** (fourth step): in 30 runs of the stall test 0 skips and 0
  sound underruns (next-jam-10: 2 skips, 83 underruns).
- **Late lines on the road in Chase H.Q. Speed**, three runs of 480 s each: 23, 75 and 20 early
  lines with the fourth step, 26, 0 and 0 with next-jam-10; no underrun in any of them.
- **The fifth step, the image named above**:
  - `wifi get` from a PC in the same network: 8,388,609, 35,651,584 and 67,108,864 bytes, each
    at the first try with the right CRC, at 360 to 376 KB a second. While they ran: 50 frames a
    second, no underrun, 19 to 92 early lines.
  - A `.tzx` of 5,000 blocks: refused with the message, OK goes back, and the next tape loads. The
    same file on the fourth step's image restarted the board. Tapes with 1,000 and 1,500 empty
    blocks before a good one load. A turbo `.tzx` loads.
  - A folder of 2,100 files: listed in card order with the message after 2.7 s, no restart.
  - `test/menu/menucheck.py`: no check failed (the folder of 255 files and the one of menu
    builds). The test set: 10 of 10 at 49.96 to 50.04 frames a second with 0 early lines. No
    hang record.
  - 990 characters typed through the control port: all right, one underrun.
  - Free RAM 11,304 bytes 19 s after the start (next-jam-10 measured the same way: 5,584).
- **PC**: `next_tests` 39 of 39, the pad tests 13 of 13, all 9 suites of `test/host`;
  `test/net/run.sh` with 58 job checks and 130 reader checks; `test/tape/run.sh`: 17 named cases
  and 1,287 over all sizes of the heap, never a stop; `test/chooser/choosertest.sh`: 184 checks.
- **Unchanged**: the four Pico 1 images are the same to the byte. The plain Fruit Jam image has
  changed for the first time (the check of the HDMI sync). It was run on the board once with that
  change (a snapshot and a tape, the picture steady, no restart of the output).

### nxc's menu and register 0x02 (next-jam-10)

With keys and pad reports sent through the control port. The menu builds are those of nxc's main
branch at commit c89d925.

- **All 149 menu builds on the PC harness**: 149 of 149 showed the menu, went back to the 128K
  start with BREAK (the same picture as after a reset to 128K), and started the game with ENTER.
- **The folder on the board**: 151 entries (149 `.nex` files and two text files), listed in
  sorted order.
- **The menu's screen** on the board is the same to the pixel as in the harness, in Dizzy 1,
  Exolon and Cobra.
- **The choices reach the game**, on the board:
  - Dizzy 1 with Infinite lives and Enhanced colours: the instruction that takes a life is gone
    from memory.
  - Exolon with Infinite lives and no input: the count of lives, read 16 times at every 250th
    frame, stays at 9 while the player is killed again and again. Without the cheat it counts
    down.
  - Cobra with Enhanced colours and Painted scenery: 5 of 5 pictures the same to the pixel as
    the bare Enhanced Painted build with the same key script.
  - Against the harness, the other game pictures are the same except where something moves
    (Dizzy's cloud, one picture of Cobra, Exolon's play area).
- **BREAK**: Caps Shift and then Space gives the plain 128K start (0 pixels differ from a reset
  to 128K), and register 0x02 reads 1. The Pause/Break key gives the same.
- **The pad**: Select alone started Dizzy 1 with no cheat. With the type Keys and B = 1, X = 6,
  Select = Enter, the two lines were turned on and the game started with them.
- **Speed**: six games run after ENTER and as bare files, at 50 frames a second with 0 early
  lines. The longest line took 12,710 of the 21,504 cycles a line has (Dizzy 1 from the menu;
  8,089 as a bare file).
- **The release image** (built twice from clean to the same bytes):
  - `test/menu/menucheck.py`: no check failed. The deepest point of the stack was 3,512 of 4,096
    bytes, at an entry loaded from the folder of menu builds, whose names are longer; 3,208
    without that folder.
  - The test set of 10 games: 10 of 10 at 50 frames a second. Chase H.Q. Orig pace had 80 early
    lines in that run, and 52, 0 and 0 in three more (this scene varies from run to run).
  - Dizzy 1, seven pictures: 7 of 7 the same as the PC harness.
  - No hang record. Free RAM about 5,840 bytes at the start (next-jam-9: 5,960).
- **PC**: in `test/host/test_next.cpp`, `test_nr02_soft_reset` (nothing happens inside the OUT,
  the next step is the 128K start, the register reads 1) and `test_nr02_hard_reset` (the same
  with NEXTREG and bit 1; a write without bits 0 and 1 does nothing).

### The joystick type Keys and the pad test (next-jam-9)

All with pad reports sent through the control port (`hid pad`, the same path as the pad's own
reports).

- **The pad test**: 9 of 9. A, B, X, Y, L, R and Select are each shown inverted. The stick
  up-right shows Up and Right, and the game gets Right with Kempston and "Up, stick up off", and
  Right and Up with Up. The hat down-left shows Down and Left. With Keys the game gets Q and P.
  The pad does not move the menu while the screen is open; Start tapped stays; Start held for
  1.6 s and Esc leave, and then the pad moves the menu again.
- **Keys in BASIC**: in 48K BASIC, after "10 REM", the stick's up, down, left, right, A, B, X and
  Select typed and entered "10 REM qaop ".
- **The definition screen from the pad alone**: 11 of 11. "Set all" to Cursor (up 7, A 0) and
  back; B stepped to M; A leaves, and the file is 28 bytes with the type on and B = M; X set to K
  from the keyboard; Esc leaves. After a restart the table was the same, and the pad typed
  "qaop mk".
- **Kempston afterwards**: choosing Kempston turns Keys off (saved). Then Dizzy 1, with a report
  held for 25 frames, gives the same pictures as next-jam-8: no input, the stick up, A, B with
  Up, right, and up-right with "Up, stick up off" (0 pixels differ in each).
- **Two faults found on the board and fixed before the release**:
  - the pad test mixed a report sent over the control port with the pad's own; it now shows it
    on its own line;
  - a button still held as a screen was left (A, which leaves the Keys screen) was taken as a
    new press by the menu, which chose the item again. The menu's own pad state now follows the
    pad while a screen has it.
- **The release image** (built twice from clean to the same bytes):
  - `test/menu/menucheck.py`: no check failed (the deepest point of the stack: 3,224 of 4,096
    bytes; next-jam-8: 3,144).
  - Dizzy 1, seven pictures: 7 of 7 the same as the PC harness.
  - No hang record. Free RAM 5,960 bytes at the start (next-jam-8: 6,416).
  - The test set of 10 games was not run again for this release: next-jam-9 changes only the
    pad and the menu.
- **PC**: in `test/host/test_fruitjam_pad.cpp`, `test_pad_controls` (the controls of a report:
  the stick, the hat, each button), `test_pad_keys_table` (both presets, a diagonal gives two
  keys, two controls on one key press it once, B X Y R none, Start never a key, a code that is
  not a key presses nothing) and `test_pad_keys_names_and_steps` (stepping goes through the 40
  keys once each and back, the names, the valid codes, the presets valid).

### "Up, stick up off" and L and R in the menu (next-jam-8)

- **The reason**, from the pad itself: a recording of the raw reports of one DragonRise pad in 4
  minutes of play showed B clean (45 presses of 0.09 to 0.36 s, each release seen at once). The
  D-pad's up, though, came 24 times, nearly always together with left or right, for up to 3.7 s.
  With Up such an up is a jump whenever the game looks at the joystick; which of the 24 were meant was not recorded. (This pad sends its D-pad as the stick axes; its hat stays
  at rest.)
- **The menu item**: 4 in the Joystick screen goes Up -> "Up, stick up off" -> Fire -> Up, and
  the settings file gets the two marker bytes, then loses them again. The label fits the column.
- **Dizzy 1 on the board**, with pad reports sent through the control port, a report held for
  25 frames, the pictures compared (20 comparisons). With "Up, stick up off":
  - the stick up gives the same picture as no input;
  - the stick up-right, and the hat up-right, give the picture of the stick right alone;
  - B gives the jump of Up's B; B with right, and B with the stick up-right, give the jump to
    the right of Up; B with down is the same as B; A is fire.
- **L and R** in the folder of 255 `.nex` files, by pad reports against the keyboard's page keys:
  13 of 13. R from the top is one Page Down, R again two; L twice goes back to the top; L at
  the top and R at the last entry stay; L from the end is one Page Up; R held for 4 s repeats
  to the last entry, loads nothing, does not make the list again, and stops when let go; in the
  main menu L and R change nothing.
- **The release image** (built twice from clean to the same bytes):
  - `test/menu/menucheck.py`: no check failed (the deepest point of the stack in that run:
    3,144 of 4,096 bytes).
  - The test set at 336 MHz: 10 of 10 games at 49.99 to 50.08 frames a second, no missed lines.
  - Dizzy 1, seven pictures: 7 of 7 the same as the PC harness.
  - No hang record after any part. Free RAM 6,416 bytes at the start (next-jam-7: 6,440).
- **PC**: `test_pad_b_only` in `test/host/test_fruitjam_pad.cpp`: the stick up alone is nothing
  for the game (and still up for the menu); up-right is right; the hat up and up-left; B is up;
  B with up-right is up and right; B with down is up; down, left and right alone stay; A with
  the stick up is fire only; the Sinclair ports.

### The setting "Pad B" (next-jam-7)

- **Dizzy 1 on the board**, with pad reports sent through the control port (`hid pad`, the same
  path as the pad's own reports): K at the title, then the first room, frame by frame from the
  same start, with a report held for 25 frames.
  - With Up: B gives the same picture as the stick up (Dizzy jumps) and differs from no input.
    B and right gives the same as the stick up and right. B and down gives the same as B alone.
  - A is fire with both settings. With Fire, B gives the same as A.
  - The setting chosen in the menu was in the settings file, and still Up after a restart.
- **The menu by pad**: Start opens it, the stick moves the cursor, B chooses the item under it.
  The same steps with Up and with Fire, from the same cursor place, gave the same screens.
- **The release image** (built twice from clean to the same bytes):
  - `test/menu/menucheck.py`: 17 of 17 (the deepest point of the stack in that run: 3,200 of
    4,096 bytes).
  - The test set at 336 MHz: 10 of 10 games at 49.99 to 50.05 frames a second, 0 early lines in
    all 10.
  - Dizzy 1, seven pictures: 7 of 7 the same as the PC harness.
  - No hang record after any part. Free RAM 6,440 bytes at the start (next-jam-6: 6,464).
- **PC**: `test_pad_b_up` in `test/host/test_fruitjam_pad.cpp`: B alone, A, A and B, B with
  right, left, down and down-right, X and Y, nothing pressed, and the Sinclair ports.
- **By hand**, after the tests above: one DragonRise pad, a game that jumps with up, the
  setting at Up: the button jumps. The single cases above (B with a direction, the Sinclair
  modes) were shown with sent reports only.

### Painted scenery and the esxDOS calls (next-jam-6)

- **The builds.** nxc at c89d925 has 12 patches with a pack. 11 were built (17 `.nex` files):
  3D Stock Car Championship (Painted, Enhanced Painted), Army Moves (Enhanced Painted), Cobra
  (both), Game Over (Enhanced Painted), Gauntlet (Painted), Green Beret (both), Match Day
  (both), The New Zealand Story (Painted), Nodes of Yesod (both), Super Tank Simulator (both)
  and That Sinking Feeling (Enhanced Painted). The patch refuses Painted scenery without
  Enhanced for Army Moves, Game Over and That Sinking Feeling. La Abadia del Crimen was not
  built: its original game was not at hand.
- **The card.** The packs went to `/zxspectrum/nxc/<folder>/`, the 17 builds to their own
  folder under `/zxspectrum/nex`. All files were read back over the control port with the same
  md5 as on the PC.
- **Pictures**, frame by frame against the PC harness: the 17 builds at two fixed frames, and 5
  games with play scripts into play (Army Moves, Cobra, Game Over, Green Beret, Match Day). The
  painted scenery shows in all of them, no picture is black, and there was no hang record. 48 of
  57 pictures are the same to the pixel. The other 9 differ only in moving figures (17 to 1,702
  pixels; the scenery is the same). For Nodes of Yesod that does not come from the pack reads:
  with the pack's path cleared (no esxDOS call at all) it differs from the harness in the same
  way. The other games were not tried that way. A second run on the board gives the same pixels
  as the first. The older builds of these games without packs match the harness to the pixel.
  This was not looked into further.
- **The cost of the reads**: the table in
  [Painted scenery](#painted-scenery-the-nxb-picture-packs).
- **A missing pack**: Cobra (Enhanced Painted) with its pack removed from the card. F_OPEN gets
  error 5 (1.9 ms), the game goes on with its own scenery, and there was no hang, no restart and
  no file left open. The pack was put back and checked by md5.
- **The open files**: ten starts of That Sinking Feeling in a row. After each, one file is open
  (its pack) and free RAM is the same, 6,464 bytes. On the image before the fix the fifth start
  got error 12 and showed no painted scenery.
- **BraveStarr**, which reads its own `.nex` the same way: both pictures the same as the harness
  to the pixel; it seeks, reads 256 bytes and closes its handle.
- **Seven games rebuilt from nxc c89d925** without packs (among them Atic Atac, Fantasy World
  Dizzy, Exolon and Seymour at the Movies) were checked on the board.
- **The release image** (built twice from clean to the same bytes):
  - `test/menu/menucheck.py`: 17 of 17. The deepest point of the stack in that run: 3,136 of
    4,096 bytes.
  - The test set at 336 MHz: 10 of 10 games at 49.97 to 50.06 frames a second, 0 early lines in
    9 of them and 2 in R-Type.
  - Dizzy 1, seven pictures: 7 of 7 the same as the PC harness.
  - 20 downloads of 300 KB to the card, all right at the first try; a short body refused and its
    file removed.
  - That Sinking Feeling with its pack: both pictures the same as the harness to the pixel, 22
    reads, 141,363 bytes, the longest call 7.1 ms.
  - Cobra with its pack missing: error 5 and its own scenery.
  - No hang record after any part. Free RAM 6,464 bytes at the start (next-jam-5: 7,040; the
    `esx` figures take 452 bytes), 6,368 after the downloads.
- **`test/menu/menucheck.py` against next-jam-4** fails as it should: 4 checks of the page keys
  fail, then the board restarts by the watchdog while the big folder is made again, and the
  script stops. (It goes to the big folder by its letter, as next-jam-4 has no Home key.)
- **The stack of core 0** while a list is made, the deepest point after each step, measured on
  the next-jam-5 image and on a build with the sort's two entries on the heap (the change that
  is in next-jam-6):

  | Step | next-jam-5 | entries on the heap |
  |---|---|---|
  | the start, the menu, the nex list | 1,880 | 1,936 |
  | PgDn, End, Home | 1,944 | 1,936 |
  | a letter jump | 2,696 | 2,696 |
  | refresh (5) of the nex list (21 entries) | 3,272 | 3,112 |
  | Enter on a big folder with no `.dcache` | 3,616 to 3,640 | 3,432 |

  The stack is 4,096 bytes, so about 660 are left on the deepest path. What is left on it is
  upstream's (an entry of 288 bytes in the file list's key handler, FatFs's folder objects).
- **PC**: host tests of the esxDOS calls in `test/host/test_next.cpp`: the program form (IX,
  IXL), the dot command form (HL, L), the returns of F_READ and F_SEEK, the error numbers, and
  RST 8 without the divMMC automap (no call).

### The menu's file lists and the volume (next-jam-5)

- **The faults, on next-jam-4**, with keys sent through the control port (the same path as a
  real keyboard): opening `/zxspectrum/nex/all` (255 `.nex` files) restarted the board by the
  watchdog; in the 21 entries of `/zxspectrum/nex`, PgDn went 0 -> 16 -> 11 and PgUp from 11
  went to 16. A run of `test/menu/menucheck.py` on next-jam-4 ended early; it showed the page
  key faults (4 checks failed) and that End did nothing.
- **Why the board restarted.** The sort of a list read each entry from the card, and its pivot
  was always the last entry. A folder copied nearly in order is the worst case for that: about
  31,500 card reads for 255 entries, far more than the 8 s of the watchdog, with the main loop
  stopped. The restart left the card without a `.dcache`, so the next open began again and
  restarted the board again. Card reads of the sort, counted by `test/menu/sortreads.py`
  (upstream -> next-jam-5): 255 entries in order 32,894 -> 2,174, reversed 32,894 -> 3,208, at
  random 2,333 -> 2,473; 1,000 in order 501,499 -> 10,474; 3,000 reversed 4,504,499 -> 62,850.
  The folder on the board's card: 31,762 -> 2,269.
- **next-jam-5 on the board**: `test/menu/menucheck.py` 17 of 17. It reboots the board, checks
  PgUp, PgDn, Home and End at both ends of the small and the big list, makes the list of `all`
  again (no restart, made once, sorted, under 5 s, no temporary files left, `.dcache`
  complete), opens it again (0.11 s; the first open 1.8 s), and loads a game by a letter and
  Enter. A test limit of 100 entries showed the "Too many files to sort" message and the list in
  card order. A test build that stopped feeding the watchdog after 0.5 s did not restart either:
  the sort is now shorter than the watchdog.
- **The rest of next-jam-5 on the board**: the test set at 336 MHz, 10 of 10 games at 49.97 to
  50.05 frames a second, 9 of them with 0 early lines; Chase H.Q. Orig pace on the road had 43
  early lines in that run. In five more runs each on the road: next-jam-5 0, 0, 0, 0 and 42
  early lines, next-jam-4 0, 42, 0, 0 and 58, so this varies from run to run and is not new.
  Dizzy 1, seven pictures, 7 of 7 the same as the PC harness. 20 downloads of 300 KB to the
  card, all right at the first try; a short body refused and its file removed. No hang record
  after any part. Free RAM at the start 7,040 bytes (next-jam-4 7,072).
- **Lode Runner** (128K and Enhanced; title, the game's menu and a level with keys held): 49.98
  to 50.01 frames a second, 0 early lines, 0 missed lines, 0 sound underruns. Its sound matches
  the PC harness: pitch 1.00000, level within 0.1 dB, no gaps.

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

### WiFi on NINA 3.4.0 (next-jam-4)

On one network with one access point, on 21 December, after the update of the board's ESP to
NINA 3.4.0:

- **The release image** (md5 `9d8e1fc6…`), with the hang record cleared after each part and
  checked after the next:
  - the three largest `.nex` loads (0.90 to 0.96 s from the card) left no hang record;
  - the test set: 10 of 10 games at 0 early lines, 49.97 to 50.05 frames a second; Dizzy 1 gave
    7 of 7 pictures. Early lines in the first 10 s after a start, and after them: New Zealand
    Story 95/0, R-Type 0/106, Alien 8 60/61, Chase H.Q. (the OP variant) 84/208 (next-jam-3:
    0/0, 54/101, 0/0, 0/221; the first 10 s vary from run to run);
  - 20 large downloads of 300 KB to the card: 20 of 20 at the first try, 0.93 s each; a short
    body ends as an error;
  - `test/net/step2.py`: 19 of 19;
  - a wrong, then the right password: 3 of 3 joined;
  - the start is not held up: the main loop started 0.44 s after power-up, and the board joined;
  - no hang record in any part.
- **A build with the network code of the release image** (before the hang-check fix):
  - large downloads: 300 KB with a length 60 of 60, in chunks 20 of 20, to the close 10 of 10,
    all at the first try, 0.90 to 0.99 s each (next-jam-3 on 3.1.0: 2.4 s); short and empty
    bodies as errors; the real service 9 of 10 (id 92277 is empty);
  - `test/net/step2.py` 19 of 19; the menu checks 0 fails (300 KB with HDMI sound on, off, on:
    0.51 s each, 0 underruns; the free RAM the same over 20 searches and 10 downloads);
  - a wrong, then the right password: 3 of 3 joined without the reset of the ESP, 0 sound
    underruns; the HDMI sound over a join had no gap (the longest quiet run 2.8 ms, against
    1.05 s in next-jam-3 with the reset);
  - SPI errors 0, misframed replies 0, questions asked again 0.
- **A measuring build** that checks every byte as it comes: 90 downloads of 300 KB at each of
  four pacings, 360 in all, all right at the first try (the figures are in the downloader
  section). Downloads to the card with every count read at once: 60 of 60, 20 of 20 and 10 of
  10, 0.9 to 1.05 s each, with one retry, caused by an error byte from the ESP to the count
  question. That error byte came about once in 1.3 million commands, 2 times in about 200
  downloads. A wrong, then the right password without the reset: 10 of 10 joined in 1.8 to
  2.1 s; the codec registers 32 of 32 as before.
- **The next-jam-3 image on 3.4.0**, before any code change: the same MAC address, the join
  from `wifi.cfg`, the codec registers 32 of 32 as before; large downloads 60 of 60 (59 at the
  first try), 20 of 20, 10 of 10; the real service 9 of 10; `step2.py` 19 of 19; the menu
  checks 0 fails. Its two retries came from the error byte to the count question, which
  next-jam-3 did not ask again.
- **`test/net/run.sh`** on the PC: `test_jobs.c` 44 of 44 (the fake ESP reports no version,
  3.1.0 or 3.4.0: the reads paced or at once, the reset before a second join or not, an error
  byte to the count or the state asked again, error bytes that go on end the try after 2 s, the
  retries in all of them), and the HTTP and list readers 130 passes.
- **The other images**: the four Pico 1 images and the plain Fruit Jam image are the same to
  the byte as before (the plain image built with the date of next-jam-2).

The paced reads and the reset before a join (below 3.2.0 and below 3.4.0) are the logic of
next-jam-3, tested on 3.1.0 below. In next-jam-4 they were tested only by `test_jobs.c`.

### WiFi and the downloader (next-jam-3, on NINA 3.1.0)

On one network with one access point, on 21 December, with the next-jam-3 release image (md5
`a0eef4d3…`) on NINA 3.1.0, unless it says otherwise:

- **Large downloads** from the PC's test server to the card, each file read back over the
  control port and compared byte for byte, then removed:
  - 300 KB with a length: 60 of 60 saved and right, 58 of them at the first try (2 retries),
    no failed job, 2.4 s each;
  - 300 KB in chunks: 20 of 20, all at the first try;
  - 300 KB to the close: 10 of 10;
  - so **90 of 90 large downloads saved and right, 87 of them at the first try**;
  - a short body ends as an error after 3 tries, and its file is removed; an empty body to a
    card file is an error and leaves no file.
- **The real service**: 10 larger files (42 to 120 KB, 10 different ids): 9 saved, the same
  bytes as `curl` gets, all at the first try. Id 92277 answers 200 with no data (`curl` gets
  nothing too), and the board reports it as an error.
- **Misframed NINA replies** in all of it: 0.
- **The first builds of this release, for comparison**: 4 to 6 of 20 GETs of 300 KB came short.
- **The 3.1.0 pacing table above** was measured with a measuring build (it checks every byte
  as it comes), not the release image.
- **`test/net/step2.py` against the PC test server** (the test paths of `test/net/server.py`):
  19 of 19. These are `Content-Length`, chunked, to the close, empty, a short body, a 404, a
  stall (45 s: three tries of 15 s), an unknown host, a closed port and no route. After each
  one the main loop ran on, with no hang record (cleared with `hangclear` first) and no partial
  file.
- **`test/net/run.sh`** on the PC (next-jam-3): `test_jobs.c` 16 of 16 (the GET job and the SPI steps with a
  fake ESP that loses a segment in some tries, holds the tail at the close, sends a short or
  empty body, or a reply with garbage lengths, fast or slow), and the HTTP and list readers 130
  passes.
- **The menu checks** (0 fails):
  - a download from the menu while a game is paused, then the game again: 0 early lines,
    0 sound underruns, 50 frames a second before and after;
  - 20 searches and 10 downloads of 48 KB: the free RAM the same before and after, and the
    first and the last file the same to the byte;
  - a wrong host, and `wifi leave` in the middle of a slow download, end with an error; the
    partial file is removed, and the board joins again;
  - downloads of 300 KB with HDMI sound on, off, on: right, and 0 underruns;
  - five rounds of search, download, "Enter: load it" and F1 back to the window; Esc and F1
    during a search and during a download, then a new search: the window never stayed on
    "Searching..." or "Stopping...". No hang record after it.
- **The test set with WiFi joined and idle**: 10 of 10 games at 0 early lines, 49.99 to 50.06
  frames a second; Dizzy 1 gave 7 of 7 pictures. Early lines in the first 10 s after a start,
  and after them: New Zealand Story 0/0, R-Type 54/101, Alien 8 0/0, Chase H.Q. (the OP variant)
  0/221. In next-jam-2 they were 0/0, 0/94, 104/70 and 0/194. The first 10 s vary from run to
  run.
- **The longest main-loop step** of the network code: up to 95 ms in a download to the card (a
  card write, or a late reply of the ESP waited for; the emulator is paused then).
- **The other images**: the four Pico 1 images and the plain Fruit Jam image are the same to
  the byte as before (the plain image built with the date of next-jam-2).
- **Measured on a first build of this release only**, not again on the release image:
  - downloads from the service the same bytes as `curl`: 4,311 bytes in 0.34 s, 48,016 bytes in
    0.64 s, 55,403 bytes in 0.65 s;
  - a wrong password: the board starts as usual and says "not connected"; the menu says "Not
    joined: check the name ..." after 20 s; a join with the right password (menu, Tab) then
    joins in about 2 s;
  - the main loop started 0.44 s after power-up with a good, a wrong or no `wifi.cfg`.

## Not tested

- **Of next-jam-17**: the statistics line on a board. On the PC its text, its pixels and its place in
  the renderer are tested (`test/host/test_stats.cpp`, `test_hstx_text.cpp`), against a display and a
  line source of the test, not with the times of the board.

- **Of next-jam-16** (see [its tests](#the-retro-games-joystick-next-jam-16)):
  - the release image without `FJ_BOOT_MENU`, and the plain Fruit Jam image, on a board: the same
    source built with `FJ_BOOT_MENU` is what ran;
  - any USB stick or pad other than the Retro Games joystick and the DragonRise pad: the generic
    code, with button 1 as fire, ran in tests on the PC only;
  - the DragonRise pad and the joystick plugged in together;
  - which button of the joystick is which, and each of its functions by itself.
- **The release image of next-jam-15 on a board** (see
  [its tests](#timing-tapes-sound-memory-and-big-files-next-jam-15)): the same source built with
  `FJ_BOOT_MENU` is what ran.
- **Anything of next-jam-8 to next-jam-15 by hand**: no pad in the hand, no real USB keyboard, no
  button of the board, no WiFi password typed in the menu, nobody listening, no start after a
  real power-off.
- **`wifi get` of more than 64 MB** on the board (the PC test has 70 MB).
- **"Button B" and "Button for up" by hand** (next22): tested on the PC with the reports of the pad and of the
  Retro Games joystick, and on the board with pad reports sent through the control port (B, X, L and A as up,
  read by a small Z80 program at the Kempston port). Not tried on the board: the Retro Games joystick itself,
  R, Y and Select, and the change of the value in the menu. Which letters are printed on the joystick is not known.
- **"Fire button: Tap"** (next23): tested on the PC (`test_tap_...` in `test/host/test_fruitjam_pad.cpp`, byte 29 in
  `test_settings.cpp`, and a game that opens and closes its list with a held fire: once for each press of 1 to 50 frames),
  and on the board with pad reports sent through the control port: a press of up to 2 seconds is 3 frames of fire, the menu
  shows the item, the pad test shows "fire: Tap". Not tried on the board with this image: a real button pressed by hand,
  the item chosen in the menu and saved, the type Keys, Xbox type pads. Whether a real stick's contact bounces was not measured.
- **The Sinclair joysticks in a read of several rows** (next23): tested on the PC only, with
  `test/host/test_keyboard.cpp` (every choice of rows, both Sinclair types) and with a game that waits for the keys;
  not on the board with this image.
- **If "Button B" was on "Up, stick up off" before next22** and you play with a joystick: its own up is
  off in a game now (before, the setting did not act on joysticks). Choose "Up" instead.
- **The setting "Button B" on other DragonRise pads.** It was tested with pad reports sent
  through the control port and by hand on one pad. Which letter is printed on the button that
  the image takes as B (bit 6 of byte 5 of the report) can differ from pad to pad.
- **La Abadia del Crimen** with Painted scenery: nxc has a pack for it, but its original game was
  not at hand, so there is no build.
- **The painted `.nex` files and their packs on a real Next.** The path they hold is the one
  nxc's loader writes there, but that was not seen on a Next. A loader that gave the path in 8.3
  short names would not match the folder names on the Jam's card.
- **"Up, stick up off" and L and R in the menu with a pad in the hand.** They were tested with
  pad reports sent through the control port.
- **nxc's menu with a real USB keyboard or a pad in the hand** (next-jam-10). It was tested with
  keys and pad reports sent through the control port.
- **All 149 menu builds on the board.** Six games were run there; all 149 ran on the PC harness.
- **The menu builds on a real Next.**
- **The Keys screen and the pad test with a pad in the hand** (next-jam-9). They were tested
  with pad reports sent through the control port.
- **The test set of 10 games on the next-jam-9 image.** It was not run again: next-jam-9 changes
  only the pad and the menu. It was run again on next-jam-10.
- **A real USB keyboard on the images since next-jam-5.** The file list
  fixes of next-jam-5 were tested with keys sent through the control port, which take the
  same path as a keyboard's (the HID usage goes into the keyboard report). The faults were found
  with a real keyboard on next-jam-4.
- The file list fixes in the plain Fruit Jam image and the Pico 1 images: they do not have them.
- A real USB keyboard and a real USB pad with the games. The input for the tests came through
  the control port. The pad code maps a DragonRise pad (0079:0006) to Kempston and has host
  tests, but no pad was plugged in (for next-jam-7 too).
- Plugging USB devices in and out while it runs.
- Listening to the sound on headphones (only the samples were measured).
- HDMI sound on a monitor's or a TV's own speakers. The only sink was one USB capture card.
- Any board other than the one Fruit Jam.
- The page for files from a browser in a real browser, by hand. On the board (next21) its requests
  were made by scripts and by curl, on the PC its own script was run by node with a fake ESP.
- Whether transfers over WiFi are as fast in other networks: on the one board they ran at 440 KB/s
  on one afternoon and at 150 to 250 KB/s some hours later, with the same image.
- HTTPS: the downloader has none, and the service is plain HTTP.
- `.nex` files and `.z80` snapshots downloaded through the window were not loaded on the board.
  Only tapes were. A `.nex` from the window goes through the menu's own `.nex` load, as from the
  file list.
- Only one WiFi network with one access point was tried. Other kinds of network security
  (open networks, enterprise logins) and other access points were not tried.
- Another server with the zxdb-dl API than the service and the PC test server.
- NINA firmware 3.2.0 and 3.3.0. (3.1.0 was tested with next-jam-3, 3.4.0 with next-jam-4.)
- The branches of next-jam-4 for NINA below 3.2.0 and below 3.4.0 on a board: the board of this
  project has 3.4.0 now, so they were tested only on the PC with a fake ESP. They are the logic
  of next-jam-3, which was tested on 3.1.0.
- `.nex` loads from a card much slower than the board's own: the watchdog is now fed during a
  load, but no slow card was tried.

The hardware and set-ups not tried yet are kept in
[issue 13](https://github.com/beniacm/pico-zxspectrum/issues/13).

## Known issues and open points

The open points are also issues of this fork, linked by number below.

- **A short hiccup at a pack read** ([issue 1](https://github.com/beniacm/pico-zxspectrum/issues/1)):
  a burst of pack reads stops the Z80 for up to 33 ms. The picture is held for one or two
  frames, with early lines in those frames, and the codec misses a few sound blocks. In 3D Stock
  Car the first burst also gave missed display lines in two of three runs. See
  [Painted scenery](#painted-scenery-the-nxb-picture-packs). It is accepted for now.
- **The plain Fruit Jam image and the Pico 1 images still have both file list faults**
  ([issue 2](https://github.com/beniacm/pico-zxspectrum/issues/2)). The plain image has the same
  8 s watchdog, so opening a big folder that is nearly in order restarts it in the same way, and
  its PgUp and PgDn still wrap. The fixes are in the Next image only, so that the plain image
  stays the same to the byte. The Pico 1 images have no watchdog: they wait instead, about 22 s
  for a folder of 255 entries nearly in order (estimated from the count of card reads).
- **The stack while a list is made**
  ([issue 3](https://github.com/beniacm/pico-zxspectrum/issues/3)): the deepest point of core 0
  is 3,512 of its 4,096 bytes in next-jam-10, in a folder with long names (3,432 in next-jam-6,
  3,616 to 3,640 in next-jam-5), so about 580 bytes are left. What is left on that path is
  upstream's (the key handler, FatFs, the card). A bigger stack would have to move to the main
  RAM: not done.
- **The tape** ([issue 4](https://github.com/beniacm/pico-zxspectrum/issues/4)):
  - **Long tapes** (since next-jam-15): about 1,900 blocks play with the memory that is usually
    free; more are refused, and more than 4,096 always.
  - A tape plays from when it goes in, so a loader started much later finds it at its end.
    Start the loader first, or load the tape again from the window while the loader waits.
    (Putting the tape in paused would need a change in the tape traps for all tapes; not done.)
  - After a tape loads with the traps, it stays in the player and runs on while the game runs,
    and a game can read it. Deathchase then took another course of the game than in the PC
    harness. Which of the two behaviours is right was not looked into. Ejecting the tape after
    the load avoids it.
- **The downloader: no HTTPS, and the password in clear text**
  ([issue 5](https://github.com/beniacm/pico-zxspectrum/issues/5)): requests and files go over
  the network as plain HTTP, and the WiFi password is stored in clear text in
  `/zxspectrum/wifi.cfg` on the card.
- **The downloader: other points** ([issue 6](https://github.com/beniacm/pico-zxspectrum/issues/6)):
  - **Retries.** NINA 3.1.0 loses a TCP segment now and then (see
    [the downloader](#the-downloader-wifi)); below 3.2.0 the paced reads and the retries handle
    it: in next-jam-3, 90 of 90 large downloads were right, 3 of them on a second try. On 3.4.0
    the ESP sends an error byte to the count question now and then, about once in 100
    downloads; next-jam-4 asks it again, so that costs no retry. No lost data was seen on 3.4.0
    in 360 downloads of 300 KB at four pacings. A retry fetches the whole file again (no
    resume).
  - **A body that ends at the close** (no length, no chunks) cannot be proven complete: a lost
    piece there is not seen. The zxdb-dl service always sends a length or chunks.
  - **A sound gap at a second join, below NINA 3.4.0**: a join after an earlier join resets the
    ESP and the audio codec (they share a reset line), and the sound stops for about 1 s. On
    3.4.0 there is no reset and no gap.
  - **An empty reply**: id 92277 of the service answers with no data; the board reports an
    error.
  - The paths that were not tested (see [Not tested](#not-tested)).
- **624 bytes taken once** after the first load from the window
  ([issue 7](https://github.com/beniacm/pico-zxspectrum/issues/7)). It is not a leak, but where
  it comes from was not found.
- **The sound mix clips on loud AY music** at the default volume
  ([issue 8](https://github.com/beniacm/pico-zxspectrum/issues/8)): at 192, Chase H.Q.'s title
  music still has 0.056 % of its samples at full scale; only 128 keeps it clean (see the volume
  table in [Using it](#using-it)).
- **HDMI sound** ([issue 9](https://github.com/beniacm/pico-zxspectrum/issues/9)):
  - The HDMI sound soak had 31 sound underruns and 1,678 early lines in 20 minutes, against 24
    and 831 in the soak of next-jam-1 without it. This was not explained. The test set showed
    no such difference.
  - **Treble**: the sample repeat that brings the sound to 48,000 Hz loses a little of the highs
    (see above). Linear interpolation was tried and kept off.
- **Cisco Heat** ([issue 10](https://github.com/beniacm/pico-zxspectrum/issues/10)): the board
  and the PC harness part somewhere between frames 40 and 790. The point where they part
  depends on the host, so it was not found. In the rerun its second picture differed by 281
  pixels.
- **Lines drawn early** ([issue 11](https://github.com/beniacm/pico-zxspectrum/issues/11)). When
  the Z80 falls behind in a heavy frame, a line is drawn from the registers of the line before
  it. A sprite that moved can then show where it was, and a split or copper effect can come a
  few lines late.
  - **Trantor**: 850 to 1,260 lines drawn early in its 12 s window. The game asks for more than
    the board gives in its heaviest frames.
  - **Alien 8 Enhanced**: 242 early lines in 13 s of walking in play. Its batch window is
    clean.
  - **Chase H.Q. Orig pace on the road** has 0 to 58 early lines in a run, varying from run to
    run (the same on next-jam-4).
  - **Chase H.Q. Speed on the road**: some early lines now and then, 20 to 75 in 8 minutes on
    next-jam-15's fourth step, 0 to 26 on next-jam-10. In one more run of 8 minutes it had 650,
    next-jam-10 had 40. Not explained.
  - **A burst of early lines at a start** (measured up to next-jam-10). In the first half second after the Z80 is set
    running from a pause, there were 27 to 127 early lines and a few sound underruns. In the
    first 4 s after a `.nex` load there were 0 to 129 early lines and about 90 underruns,
    because the sound ring runs empty while the file loads. These vary from run to run, and
    are the same with HDMI sound on or off. Since next-jam-15 the sound ring is filled with
    silence before a start: a start from a pause gave 35 to 222 early lines and no underrun.
- **Programs that need the exact machine.** There is no memory or I/O contention and no floating
  bus, and the border and the paper change per line only, so border pictures and effects within
  a line come out wrong. The Pentagon's frame length can be set with `nextreg 3 0xc0` on the 128K.
- **Sound breaks while many files are deleted**: 300 files made on the card gave 40 underruns,
  deleting them 188; one refused tape gave 6.
- **A restart of the HDMI output after a real loss of sync takes up to 1.3 s longer** than before
  next-jam-15, because the check now waits for 64 frames.
- **White** is about 3 % darker than 255 (RGB565 out)
  ([issue 12](https://github.com/beniacm/pico-zxspectrum/issues/12)).
- **Hardware and set-ups not tried yet**
  ([issue 13](https://github.com/beniacm/pico-zxspectrum/issues/13)): see
  [Not tested](#not-tested).
- **A screen dump stops the Z80 for about 7 s**
  ([issue 14](https://github.com/beniacm/pico-zxspectrum/issues/14)), so the sound is silent
  while it runs. Do not judge the sound during dumps.
- **The Pico 1 images** (round 4b): the hardware test and the Next demo on a real Next are still
  to be done ([issue 15](https://github.com/beniacm/pico-zxspectrum/issues/15)).
- **"Button B" and the plain image**: the plain Fruit Jam image saves the settings file in its
  old size (12 bytes), so a save there sets "Button B" back to Fire for the Next image, and the
  joystick type Keys back to off with the default table. A save in next-jam-7 or next-jam-8 does
  the same for Keys.
- **The joystick type Keys has one table for all games**; there are no tables per game.
- **BREAK in nxc's menu**: with Caps Shift and Space pressed in the same instant the menu can
  read Space alone and start the game (see [Games with nxc's menu](#games-with-nxcs-menu)).
- **One unexplained restart** was seen once, on an earlier test build, and not since.
- **Corrected (next-jam-4): there was no main-loop stall.** The next-jam-3 notes listed "one
  main-loop stall, not explained", in the read of an ESP reply. That record came from the hang
  check itself. At 336 MHz its 60 ms tick does not fit the 24-bit SysTick, so its "3 s" check
  fired after 0.5 s, and the card read of the three largest `.nex` files (0.9 to 1.0 s) was
  noted as a hang. This was in every 336 MHz image: it was seen in next-jam-2 and not tested on
  next-jam-1. It has nothing to do with the WiFi, and no restart followed. next-jam-4 checks
  for 3 s again. The bounds of a reply read stay.
- **A `.nex` load holds the main loop** for its card read (0.45 s for 0.65 MB, 0.9 to 1.0 s for
  1.7 to 1.8 MB). Up to next-jam-3, a card about 8 times slower than the board's own could have
  made the 8 s watchdog restart the board during a load. next-jam-4 feeds the watchdog for each
  piece it reads.
- **Free RAM** is about 11.3 KB at the start in next-jam-15 (11,160 bytes in next-jam-16; three colour tables that nothing
  reads are out, and the text typed by the control port is in the PSRAM). It was about 5.8 KB in
  next-jam-10 (about 5,840 bytes; 5,960 in
  next-jam-9, 6,416 in next-jam-8, 6,440 in next-jam-7, 6,464 in next-jam-6, 7,040 in
  next-jam-5, 9,152 in next-jam-2). The `esx` figures of the control port take 452 bytes, the
  setting "Pad B" 68, L and R in the menu 8, and the Keys and pad test screens 400 bytes of
  static RAM (296 of data, 104 of code that runs from RAM) and about 56 of heap. The reset of
  register 0x02 takes 80 bytes of static RAM (72 of them code that runs from RAM). In
  next-jam-6 it was 6,368 bytes after the downloads of the release check.

## Building

The folder layout is the one in the top [README.md](../../README.md): clone the projects it
lists side by side with pico-zxspectrum, and edit pimoroni-pico as it says. The Fruit Jam also
needs these:

- [Pico-PIO-USB](https://github.com/sekigon-gonnoc/Pico-PIO-USB) 0.7.2 with
  `patches/Pico-PIO-USB-fruitjam.patch` applied.
- pico-hid-host with `patches/pico-hid-host-fruitjam.patch` applied.
- pico-dvi-menu at commit 66ca27c and pico-emu-utils at commit f989ab8, each with its patch
  (the file list fixes of next-jam-5 and the sort's entries on the heap of next-jam-6; they
  change the Next image only). These two patches are
  in git's zero-context form and must be applied to exactly these commits:

      git -C pico-dvi-menu checkout 66ca27c
      git -C pico-dvi-menu apply --unidiff-zero ../pico-zxspectrum/patches/pico-dvi-menu-fruitjam.patch
      git -C pico-emu-utils checkout f989ab8
      git -C pico-emu-utils apply --unidiff-zero ../pico-zxspectrum/patches/pico-emu-utils-fruitjam.patch

Each patch says at its top what it changes and how to apply it; `patches/README.md` lists them.

Then:

    export PICO_SDK_PATH=... PICO_EXTRAS_PATH=.../pico-extras
    export SOURCE_DATE_EPOCH=1797854400
    cmake -DPICO_PLATFORM=rp2350-arm-s -DPICO_BOARD=adafruit_fruit_jam -DPICO_COPY_TO_RAM=0 \
          -DPICO_PIO_USB_PATH=$PWD/../Pico-PIO-USB -S . -B build-jam
    make -C build-jam ZxSpectrumFruitJam_720x576x50Hz_next ZxSpectrumFruitJam_720x576x50Hz

The images are in `build-jam/bin/fruitjam/`.

The host tests of the core (`test/host`; cmake and gcc, with Unity, Z80, Zeta,
pico-emu-utils and, since next-jam-16, pico-hid-host with its patch in the folder beside
pico-zxspectrum) include the esxDOS calls of the Next image:
the program form (IX, IXL), the dot command form (HL, L), the returns and the error numbers:

    cmake -S test/host -B build/host && make -C build/host && (cd build/host && ctest)

A host test of the HDMI sound blocks (gcc and Python 3) builds `FruitJamHdmiAudio.c` for the PC,
decodes whole frames of its output as a sink would, and checks that single flipped bits are
found: `sh test/hdmiaudio/run.sh`.

A host test of the control port over WiFi (gcc, Python 3 and pyserial): `sh test/remote/hosttests.sh`.

A host test of the downloader (gcc and Python 3, no board and no network): `sh test/net/run.sh`
(port 8791, or `PORT=...`). It builds `FruitJamNet.c`, `FruitJamWifi.c` and `FruitJamHttp.c`
for the PC and runs the GET job against a fake ESP at the SPI bytes (`test_jobs.c`, 58 checks,
with the NINA versions and files of up to 70 MB),
then feeds the HTTP and list readers canned replies in random pieces, and real replies of a
local test server through a socket (`test_net.c`, 130 checks). The test
server `test/net/server.py` serves small test files made by `test/net/maketaps.py`;
`test/net/step2.py` runs the HTTP checks on the board against it.

A test of long tapes and big folders with the malloc of the board: `sh test/tape/run.sh`. It
builds the tape classes and `FruitJamFsGuard.c` for the Cortex-M33 (`arm-none-eabi-g++`, and
`qemu-arm` to run them; pico-emu-utils and pimoroni-pico beside pico-zxspectrum).

The boot chooser on the PC: `sh test/chooser/choosertest.sh` (gcc).

The menu's file lists: `python3 test/menu/sortreads.py` counts the card reads of the folder
sort on the PC, for upstream's pivot and the one of the Next image, and stops with an error if
a result is not sorted. `test/menu/menucheck.py` checks the file lists on a board running the
Next image, by keys sent through the control port (it reboots the board first; it never sends 1,
which deletes in a list).

The menu shows the build date (`__DATE__`), and the SDK puts the same date in the image's
binary info. The compiler takes `SOURCE_DATE_EPOCH` as UTC. Without it, `build.sh` takes the
time of the last commit, and an image built by hand takes the day it is built. Build each
release from clean (a new build folder) with its date. Do not reuse a build folder for it:
`make` rebuilds only what changed, so the image can end up with objects of two dates.

| Release | `SOURCE_DATE_EPOCH` | Date in the menu |
|---|---|---|
| next-jam-16 | `1798200000` (25 December 2026, 12:00 UTC) | Dec 25 2026 |
| next-jam-15 | `1797940800` (22 December 2026, 12:00 UTC) | Dec 22 2026 |
| next-jam-10, next-jam-9, next-jam-8, next-jam-7, next-jam-6, next-jam-5, next-jam-4, next-jam-3 | `1797854400` (21 December 2026, 12:00 UTC) | Dec 21 2026 |
| next-jam-2, next-jam-1 | `1797768000` (20 December 2026, 12:00 UTC) | Dec 20 2026 |

Built this way with the versions listed below, each release's tag gives its image byte for byte:

| Image | Release | md5 |
|---|---|---|
| `ZxSpectrumFruitJam_720x576x50Hz_next.uf2` | next-jam-16 (tag `next-jam-16`), the Retro Games joystick, button 1 as fire | `7eb54b90c600b16f471d540193a18279` |
| the same target with `-DFJ_BOOT_MENU=ON` | next-jam-16, the image that ran on the board | `9a491fcadfd8702d07ef1020a33502d8` |
| `ZxSpectrumFruitJam_720x576x50Hz_next.uf2` | next-jam-15 (tag `next-jam-15`), timing, tapes, memory, big files | `f41d8b580ea47654827d9fcadc204d96` |
| the same target with `-DFJ_BOOT_MENU=ON` | next-jam-15, the image that ran on the board | `4830594edb873360ae0f3e54d79876f4` |
| `ZxSpectrumFruitJam_720x576x50Hz_next.uf2` | next-jam-10 (tag `next-jam-10`), Next register 0x02 (BREAK in nxc's menu) | `0654c4fc7e5314eb73b7daca9f3fcf98` |
| `ZxSpectrumFruitJam_720x576x50Hz_next.uf2` | next-jam-9 (tag `next-jam-9`), the joystick type Keys and the pad test | `2e7570ca9138a098772e7572cbf5a0ef` |
| `ZxSpectrumFruitJam_720x576x50Hz_next.uf2` | next-jam-8 (tag `next-jam-8`), "Pad B: Up, stick up off", L and R as page keys in the menu | `67f4e72cb45f9cac78ddfe7169fc3976` |
| `ZxSpectrumFruitJam_720x576x50Hz_next.uf2` | next-jam-7 (tag `next-jam-7`), the setting "Pad B" | `1abfb189ca3c276a65876a2b5c47a1d3` |
| `ZxSpectrumFruitJam_720x576x50Hz_next.uf2` | next-jam-6 (tag `next-jam-6`), Painted scenery (the esxDOS calls, the open files), `esx` | `a26e2dc59d678df34cc2fd908c111534` |
| `ZxSpectrumFruitJam_720x576x50Hz_next.uf2` | next-jam-5 (tag `next-jam-5`), the file lists of the menu, volume 192 | `f235892785dab1655e3684b1f3ce6f6d` |
| `ZxSpectrumFruitJam_720x576x50Hz_next.uf2` | next-jam-4 (tag `next-jam-4`), the NINA versions and two fixes | `9d8e1fc6048f63b73ffba9de123da3f4` |
| `ZxSpectrumFruitJam_720x576x50Hz_next.uf2` | next-jam-3 (tag `next-jam-3`), the downloader | `a0eef4d39bc61a25aedf52aabff43055` |
| `ZxSpectrumFruitJam_720x576x50Hz_next.uf2` | next-jam-2 (tag `next-jam-2`), HDMI sound | `1bb62726f5d70a058da8f8bd95162e96` |
| `ZxSpectrumFruitJam_720x576x50Hz_next.uf2` | next-jam-1 (tag `next-jam-1`) | `edbbc5cefe29db09f7e74a9cc574337d` |
| `ZxSpectrumFruitJam_720x576x50Hz.uf2` (plain) | next-jam-16 | `f0083f218900233b8ce4dcda620d53c0` |
| `ZxSpectrumFruitJam_720x576x50Hz.uf2` (plain) | next-jam-15 | `58e41f8c6cc7ae173bffe6a3ad291a8a` |
| `ZxSpectrumFruitJam_720x576x50Hz.uf2` (plain) | next-jam-1 to next-jam-10, built with `1797768000` | `5cc30c31f9f3f88bd4dec341b74ccd38` |

There are no releases next-jam-11 to next-jam-14: these were steps between next-jam-10 and
next-jam-15, one or more commits each.

The plain image did not change from next-jam-1 to next-jam-10, but its md5 depends on the date it
is built with: with the date of next-jam-3 to next-jam-10 (`1797854400`) it is
`874e06532a6e17b9e103b28fde74911e`.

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
| `src/fruitjam/FruitJamWifi.c` | MIT | the order of the SPI steps of the NINA protocol is adapted from `spi_drv.cpp` of the esp32spi driver of [pimoroni-pico](https://github.com/pimoroni/pimoroni-pico): Copyright (c) 2021 Pimoroni Ltd, MIT. Its notice is kept in the file. |
| `test/host/stub/tusb.h` and the three headers beside it that include it | MIT | new (next-jam-16): a stand-in for TinyUSB in the host tests |
| `patches/pico-hid-host-fruitjam.patch`, `patches/Pico-PIO-USB-fruitjam.patch` | MIT, as the projects they change | changes to those projects |
| `patches/pico-dvi-menu-fruitjam.patch` | MIT (our added lines) | a change to pico-dvi-menu, whose repository has no licence statement. Zero-context form for commit 66ca27c: our lines and, of the library, only file names, blob ids and line numbers; no line of its text. The library is not redistributed here and remains its author's. |
| `patches/pico-emu-utils-fruitjam.patch` | MIT (our added lines) | a change to pico-emu-utils, whose repository has no licence statement. Zero-context form for commit f989ab8, the same way as the row above. |
| `test/menu/menucheck.py`, `test/menu/sortreads.py` | MIT | new: the file list check on the board, and the count of the sort's card reads on the PC |
| `tools/packrun.py`, `tools/wavgaps.py` | MIT | new: the figures of a `.nex` run on the board, and the gaps in a recorded sound |
| `src/fruitjam/FruitJamPadWin.cpp`, `src/fruitjam/FruitJamPadWin.h` | MIT | new (next-jam-9): the menu's "Keys" and "Pad test" screens, one window in the Fruit Jam code; the menu library is not changed |
| `src/PulseProcRoom.h`, `src/fruitjam/chooser/`, `test/chooser/`, `test/tape/`, `tools/mkcombined.py` | MIT | new (next-jam-15): the check of the memory for a tape, the boot chooser, their tests, and the maker of the combined file |

Each of these files carries its SPDX line and says where it comes from.

The notice of pimoroni-pico, for `src/fruitjam/FruitJamWifi.c`:

> Copyright (c) 2021 Pimoroni Ltd
>
> Permission is hereby granted, free of charge, to any person obtaining a copy of this software
> and associated documentation files (the "Software"), to deal in the Software without
> restriction, including without limitation the rights to use, copy, modify, merge, publish,
> distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the
> Software is furnished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in all copies or
> substantial portions of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING
> BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
> NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
> DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
> OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
`src/fruitjam/FruitJamHdmiAudio.c` (MIT) follows the packet coding of the HDMI audio in the
author's own Neo6502 firmware, written again for the HSTX. The LGPL files are
built into the Next image only, in place of the library's own `Z80.c`. The plain Fruit Jam image
and the Pico 1 images use the Z80 library as it is.

**What this means for the Jam image.** The image is one program linked from several parts:

- this fork (MIT);
- the Z80 library and Zeta, and the two LGPL files above (LGPL-3.0-or-later);
- the Pico SDK and pico-extras, and `audio_i2s128.pio` from pico-extras' `audio_i2s.pio`
  (BSD-3-Clause);
- TinyUSB, Pico-PIO-USB, pico-hid-host, pico-nespad and pimoroni-pico's SD card driver (MIT),
  and `FruitJamWifi.c` with its pimoroni-pico notice (MIT);
- FatFs (its own BSD-style licence);
- pico-emu-utils and pico-dvi-menu (fruit-bat; the copies used have no licence file), as in
  upstream's images.

Each part keeps its licence. For the LGPL parts, anyone must be able to rebuild the image with a
changed version of them. All of the source and the build steps above are public, so that holds.
nxc and NexClash (GPL) are not part of the image or of this tree: `tools/nxc_build.py` only
runs nxc's own converter as a separate program.
