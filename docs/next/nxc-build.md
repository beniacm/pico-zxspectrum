# Games from nxc patches (tools/nxc_build.py)

[nxc](https://github.com/jattree/nxc) (by Jon Attree and its contributors, GPL-3.0)
makes colour-clash-free versions of ZX Spectrum games for the ZX Spectrum Next.

- A `.nxc` patch holds no game. With your own copy of the game, nxc's converter
  (`tools/nxc.py`) writes a `.nex` file of the game with the clash fixed.
- Many patches also have Enhanced colour sets.
- nxc's patches are built with NexClash by Dean Woodyatt
  ([nexclash](https://github.com/bleughb/nexclash), GPL-3.0-or-later).

The Next image of the Fruit Jam ([fruitjam.md](fruitjam.md)) runs these `.nex` files.

`tools/nxc_build.py` (MIT) only finds the files and runs nxc's `nxc.py` for each patch, as a
separate program. **No games and no patches come with this project.**

## What you need

- Python 3 (its standard library only).
- A copy of nxc: `git clone https://github.com/jattree/nxc`
- Your own game files (`.tap`, `.tzx`, `.z80`, `.sna`) in any folders, or a Next SD card whose
  `nxc` folder holds each patch and its game side by side (as nxc's installer and Card Builder
  set it up).

## Running it

From the pico-zxspectrum folder:

    python3 tools/nxc_build.py --nxc PATH/TO/nxc --games PATH/TO/YOUR/GAMES --out nex

- `--games DIR`: any folder tree with your game files. You can give it more than once.
  - For each patch, the script looks for a file of a length that the patch lists, trying the
    listed name first.
  - nxc.py then checks the file: a patch only opens with the right game.
- `--card DIR`: a Next card's `nxc` folder. nxc.py finds the game beside each patch, as the
  Next's loader does. `--card` and `--games` can be given together.
- `--match PAT`: only the patches whose name matches, such as `--match "dizzy*"`.
- `--sets X`: the colour sets. `all` (the default), `none`, or one set by name, such as
  `--sets Enhanced`.

It writes these files:

- one `.nex` for each patch it has the game for (the bare `.nex`, without nxc's menu);
- one `.nex` for each colour set (`NAME__Enhanced.nex` and so on);
- `index.tsv`, one line per file. Each line has the patch, the game found, ok / no game / fail,
  the output file, its MD5, and nxc.py's message when it failed. The last line of `index.tsv`
  and of the output is a summary.

Copy the `.nex` files to the folder `/zxspectrum/nex` on the SD card of the Fruit Jam. If the
board is running, press 5 in the file list after copying to read the folder again.

The `.nex` files are made from your games: keep them for your own use and do not share them.
