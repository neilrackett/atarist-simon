# Building STregone

## The game's files

STregone plays the DOS CD version of Simon the Sorcerer, and checks that
it is that version before using it. Copy these files from the CD, or from
the folder it installed to, into `tmp/Simon1` (any case will do):

| File | What it holds |
| --- | --- |
| `SIMON.GME` | the pictures, animations, music, text and tables |
| `GAMEPC` | the game's items, text and scripts |
| `ICON.DAT` | the inventory's icons |
| `TBLLIST` | which TABLES file each script is in |
| `STRIPPED.TXT` | which TEXT file each string is in |
| `EFFECTS.VOC` | the sound effects |
| `SIMON.VOC` | the speech |

The CD's other files (the installer, the setup program, the drivers) are
not needed. `tmp/` is ignored by Git: nothing of the game is committed.

`tools/convert.py tmp/Simon1 dist/DATA` (or `make data`) compares the
files with the version STregone plays, as ScummVM identifies it (the MD5
of each file's first 5000 bytes), then by size and SHA-256, and copies the
ones the engine reads as they are into `dist/DATA`. It needs only
Python 3. It then converts the sound effects and the speech to signed
samples for the DMA sound of an STE, a TT or a Falcon: `EFFECTS.DAT`
(2MB), and `SPEECH.IDX` with `SPEECH0.DAT` and on (98MB). With
`--no-speech` it writes `SPEECH.IDX` alone, the lines' lengths, which
time the speech where it is not heard: for a plain ST, or a small disk.
Last it converts the music for the YM2149, `MUS00.STM` to `MUS34.STM`,
with STDL's converter from the submodule. A second run converts again
only what changed. [Data format](data-format.md) has the files.

The release's `tools.zip` is the same converter, `convert.py` and its
modules with STDL's `stdlconv.py` beside them, for a player who has not
cloned the repository: `python3 convert.py CD DATA` makes the `DATA`
folder from the game's files in `CD`.

## Building

[atarist-toolkit-docker](https://github.com/neilrackett/atarist-toolkit-docker)
carries the `m68k-atari-mint` cross compiler and libcmini; its `stcmd`
runs `make` in the container, which sees only the folder it starts in.

```
git clone --recurse-submodules https://github.com/neilrackett/atarist-stregone.git
cd atarist-stregone
./build.sh
```

`build.sh` fetches STDL (`extern/stdl`, a submodule) if the clone lacks
it, checks and copies the game's files, and compiles
`dist/STREGONE.TOS`; without `tmp/Simon1` it compiles the program alone.

| Command | What it does |
| --- | --- |
| `STCMD_NO_TTY=1 stcmd make` | compiles `dist/STREGONE.TOS`, and STDL's libcmini archive into `build/stdl`, then checks for libgcc's arithmetic |
| `make data` | checks and copies the game's files into `dist/DATA` |
| `make play` | `build.sh`, then the program in a Hatari window |
| `make test` | `build.sh`, then the intro test in Hatari ([Testing](testing.md)) |
| `make clean` | removes `build` and the program |

`dist` holds only what the Atari needs: copy `STREGONE.TOS` and its
`DATA` folder to a folder on the Atari's hard disk.

## Releases

Two workflows build the program on GitHub, in the same toolkit's
container. `pr.yml` checks that a pull request builds and that the
converter starts. `release.yml` runs on every push to `main` that
changes more than the docs: it builds `STREGONE.TOS`, packs `tools.zip`,
and replaces both, with `STREGONE.CFG.template`, on the rolling
`latest` release, whose tag it then moves to the commit. Neither has the
game's files, so neither runs the tests: those run in Hatari, on a
computer with the CD's files ([Testing](testing.md)).
