# Building Simon

## The game's files

Simon plays two versions of Simon the Sorcerer, in English: the DOS
CD, and the Amiga's for the OCS on nine floppy disks. It plays the CD's
demo too, which ScummVM offers to download. It checks that the files
are one of these before using them, and any will do; with more than
one, `SIMON.CFG` chooses.

### The DOS CD

Copy these files from the CD, or from the folder it installed to, into
`tmp/Simon1` (any case will do):

| File | What it holds |
| --- | --- |
| `SIMON.GME` | the pictures, animations, music, text and tables |
| `GAMEPC` | the game's items, text and scripts |
| `ICON.DAT` | the inventory's icons |
| `TBLLIST` | which TABLES file each script is in |
| `STRIPPED.TXT` | which TEXT file each string is in |
| `EFFECTS.VOC` | the sound effects |
| `SIMON.VOC` | the speech |
| `MT_FM.IBK` | the instruments for an OPL, MD/SideBlaster's (optional) |

The CD's other files (the installer, the setup program, the drivers) are
not needed. `tmp/` is ignored by Git: nothing of the game is committed.

`tools/convert.py tmp/Simon1 dist/DATA` (or `make data`) compares the
files with the version Simon plays, as ScummVM identifies it (the MD5
of each file's first 5000 bytes), then by size and SHA-256, and copies the
ones the engine reads as they are into `dist/DATA/DOSCD`. It needs only
Python 3. It then converts the sound effects and the speech to signed
samples for the DMA sound of an STE, a TT or a Falcon: `EFFECTS.DAT`
(2MB), and `SPEECH.IDX` with `SPEECH0.DAT` and on (98MB). With
`--no-speech` it writes `SPEECH.IDX` alone, the lines' lengths, which
time the speech where it is not heard: for a plain ST, or a small disk.
Last it converts the music for the YM2149, `MUS00.STM` to `MUS34.STM`,
with STDL's converter from the submodule. A second run converts again
only what changed. [Data format](data-format.md) has the files.

### The Amiga's floppy disks

Put the images of the nine disks (ADF files, 880K each, any names) into
`tmp/amiga`, or the files copied off them. `tools/convert.py tmp/amiga
dist/DATA` (or `make data`) reads the images itself, checking each
block, compares the files as for the CD, and writes them into
`dist/DATA/OCS`: the game file as `GAMEPC`, `ICON.PKD` as `ICON.DAT`,
`TBLLIST`, `STRIPPED.TXT` and the `TABLESnn` and `TEXTnn` files as they
are, and the pictures and their scripts, packed on the disks, unpacked,
`NNNT.PKD` to `NNNT.VGA` (9MB in all). Last it converts the music, the
Amiga's modules, for the YM2149, `MUS00.STM` to `MUS33.STM` (434K), and
writes the modules themselves, unpacked, as `MUS00.MOD` to `MUS33.MOD`
(833K), which an STE, a TT or a Falcon plays on its DMA sound.
This version has no speech, its text shown instead, and no sound
effects of its own, as ScummVM plays it: its two, a dragon's breath and
a door's creak, are in its tunes, and heard where the modules play.

A set of disks may carry a file twice. Where the two copies differ, the
converter keeps the original: some sets have a `TABLES05` patched past
the game's copy protection on one disk, and the original on another.
Simon passes the protection as ScummVM does, with either.

### The CD demo

The CD's demo is free to download from
[ScummVM's demos page](https://www.scummvm.org/demos/), as
`simon1-dos-cd-demo-en.zip` (19MB). The Acorn's CD demo there is the
same data under RISC OS names, and either will do. Put the zip as it is
into `tmp/demo`, or the files unpacked from it. `tools/convert.py
tmp/demo dist/DATA` (or `make data`) unpacks the zip, compares the
files as for the CD, and converts them as it does the CD's into
`dist/DATA/DEMO` (22MB, 20MB of it speech). Two editions of the demo's
`SIMON.GME` are known, ScummVM's and one from a Zork anthology, which
differ in one script; either will do.

The demo opens in the Goblins' dungeon, with its music, its speech and
its effects. ScummVM plays it as the CD, but names its saves apart, and
so does Simon: `SIMONDEM.001` and on.

### Or in a browser

The [data converter](https://labs.neilrackett.com/atarist-simon/) does
`build.sh`'s first step in a web page: drop the CD's files, the Amiga's
disk images or the demo's zip on it and it gives back the `DATA` folder,
the same files byte for byte, with the latest `SIMON.TOS` beside them.
It runs the same `tools/*.py`, and STDL's `stdlconv.py`, in
[Pyodide](https://pyodide.org), Python built for the browser: the demo
in about 20 seconds, the CD with its speech in about a minute. Nothing
is uploaded. The page links to the demo on ScummVM's server, and does
not fetch, host or keep it.

It lives in `web/` (Vite and TypeScript, with pnpm). `pnpm install` then
`pnpm run dev` serves it locally, without `SIMON.TOS` in its zip, which
only the published page may fetch. `pnpm test` converts the demo's zip
in `tmp/demo` through Pyodide in Node, and the CD's files in
`tmp/Simon1` and the Amiga's disks in `tmp/amiga` where they are, and
checks each against `dist/DATA`, skipping any that is missing. Each
push to `main` that changes `web/` or the converter publishes it to
the `gh-pages` branch (`.github/workflows/pages.yml`), which GitHub
Pages serves.

The release's `tools.zip` is the same converter, `convert.py` and its
modules with STDL's `stdlconv.py` beside them, for a player who has not
cloned the repository: `python3 convert.py CD DATA` makes the `DATA`
folder from the game's files in `CD`, the CD's, the Amiga's or the
demo's.

## Building

[atarist-toolkit-docker](https://github.com/neilrackett/atarist-toolkit-docker)
carries the `m68k-atari-mint` cross compiler and libcmini; its `stcmd`
runs `make` in the container, which sees only the folder it starts in.

```
git clone --recurse-submodules https://github.com/neilrackett/atarist-simon.git
cd atarist-simon
./build.sh
```

`build.sh` fetches STDL (`extern/stdl`, a submodule) if the clone lacks
it, checks and copies the game's files from `tmp/Simon1`, `tmp/amiga`
and `tmp/demo`, where they are, and compiles `dist/SIMON.TOS`; without
any it compiles the program alone.

| Command | What it does |
| --- | --- |
| `STCMD_NO_TTY=1 stcmd make` | compiles `dist/SIMON.TOS`, and STDL's libcmini archive into `build/stdl`, then checks for libgcc's arithmetic |
| `make data` | checks and copies the game's files into `dist/DATA/DOSCD`, `dist/DATA/OCS` and `dist/DATA/DEMO` |
| `make play` | `build.sh`, then the program in a Hatari window |
| `make test` | `build.sh`, then the intro test in Hatari ([Testing](testing.md)) |
| `make clean` | removes `build` and the program |

`dist` holds only what the Atari needs: copy `SIMON.TOS` and its
`DATA` folder to a folder on the Atari's hard disk. `DATA` needs only
the version that is to be played. With the CD's and the Amiga's,
`amiga` in `SIMON.CFG` chooses (`SIMON.CFG.template`); the demo is
played where it is the only one there, or where `demo` asks. A `DATA` folder made by an earlier
converter, with the CD's files in it directly, still works.

## Releases

Two workflows build the program on GitHub, in the same toolkit's
container. `pr.yml` checks that a pull request builds and that the
converter starts. `release.yml` runs on every push to `main` that
changes more than the docs: it builds `SIMON.TOS`, packs `tools.zip`,
and replaces both, with `SIMON.CFG.template`, on the rolling
`latest` release, whose tag it then moves to the commit. Neither has the
game's files, so neither runs the tests: those run in Hatari, on a
computer with the game's files ([Testing](testing.md)).

`demo.yml` fetches the demo from ScummVM's server (kept in GitHub's
cache between runs), converts it, plays it on the host (`make
hostdemo`) and converts it again in the web converter, whose files
must be the same. The demo goes no further: not into the repository,
a release or an artifact. `pages.yml` publishes the web converter.
