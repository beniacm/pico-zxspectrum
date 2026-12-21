# Patches to other projects

| Patch | Project | Applies to | Licence of the project | Images |
|---|---|---|---|---|
| `pimoroni-pico-sdcard.patch` | [pimoroni-pico](https://github.com/pimoroni/pimoroni-pico) | 536ba40 | MIT | all (optional) |
| `Pico-PIO-USB-fruitjam.patch` | [Pico-PIO-USB](https://github.com/sekigon-gonnoc/Pico-PIO-USB) | 0.7.2 | MIT | Fruit Jam |
| `pico-hid-host-fruitjam.patch` | [pico-hid-host](https://github.com/fruit-bat/pico-hid-host) | 35662a0 | MIT | Fruit Jam |
| `pico-dvi-menu-fruitjam.patch` | [pico-dvi-menu](https://github.com/fruit-bat/pico-dvi-menu) | 66ca27c | none stated | Fruit Jam Next image |
| `pico-emu-utils-fruitjam.patch` | [pico-emu-utils](https://github.com/fruit-bat/pico-emu-utils) | f989ab8 | none stated | Fruit Jam Next image |

Each patch says at its top what it changes and how to apply it.

**pico-dvi-menu and pico-emu-utils** carry no licence statement in their repositories (no
licence file, none in the README, none in the files these patches touch). So their two patches
are kept as small as git allows: they are in the zero-context form (`git diff -U0`, applied
with `git apply --unidiff-zero` to the commits named above), and they hold only our added
lines and, to place them, the file names, the blob ids and the line numbers. No line of the
libraries' own text is in them, and nothing of the libraries is copied into this repository.
The added lines are ours and are offered under MIT, like the rest of the Fruit Jam changes.
The libraries themselves are not redistributed here and remain their author's.
