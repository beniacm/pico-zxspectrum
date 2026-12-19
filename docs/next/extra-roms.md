# More ROMs in the reset menu

The build can put further 16K ROMs into the firmware, from files that are
not part of this project. They appear in the reset menu beside the 48K and
the 128K. No ROM file is in this repository: you give your own.

    cmake -DZX_EXTRA_ROMS="/path/a.rom|Name A|48;/path/b.rom|Name B|128" ...

Each entry is `file|name|machine`:

- `file`: a ROM of exactly 16384 bytes that runs on a 48K Spectrum,
- `name`: the name in the menu, 1 to 18 characters,
- `machine`: `48` for the 48K, or `128` for the 128K hardware (all of its
  memory, port 0x7FFD and the sound chip) with this ROM in place of its two
  ROMs.

The same file can be in more than one entry; its bytes are in the flash only
once. Each ROM takes 16K of flash and no RAM. A file of the wrong length, a
name that is too long or an entry with a mistake stops the build with a
message. Without `ZX_EXTRA_ROMS` the menu has only the two machines.

A `.z80` snapshot saved from such a machine keeps the name of its ROM and
goes back to it when the same ROM is in the firmware; otherwise it loads on
the 48K or the 128K.

The code is in `zx_extra_roms.cmake`.
