# Working on STregone

STregone is a Simon the Sorcerer engine for the Atari ST, TT and Falcon:
a small engine of its own, written in C, that plays the DOS CD version's
own data on any ST with 4MB, in 16 colours on an ST and 256 on a TT or a
Falcon, with its music on the YM2149 and its speech and sound effects on
the DMA sound of an STE, a TT or a Falcon. ScummVM's AGOS engine is the
reference for how the game behaves; STDL runs the machine. This file holds
the rules, the design and what is still to do: read the docs for what
things are.

| For | Read |
| --- | --- |
| getting the game's files, building, `make` | [docs/building.md](docs/building.md) |
| test scripts, machines, screenshots | [docs/testing.md](docs/testing.md) |
| STDL, before writing anything that touches the machine | [.claude/skills/stdl/SKILL.md](.claude/skills/stdl/SKILL.md) |

## Rules

- **Commit or push only when Neil asks.** No `Co-Authored-By` trailer and
  no attribution lines, in commits or pull requests.
- **No game data in Git**: not the CD's files, not what they convert to,
  not a test fixture. `dist/`, `build/` and `tmp/` are ignored for this
  reason.
- **Folders**: build artifacts in `build/`; only what the Atari needs in
  `dist/` (`STREGONE.TOS`, and the game's files in `dist/DATA`); the CD's
  files in `tmp/Simon1`, TOS images in `tmp/tos`, test runs in
  `tmp/runs`. Nothing points at other checkouts on Neil's computer:
  ScummVM is cited by its repository,
  [scummvm/scummvm](https://github.com/scummvm/scummvm), `engines/agos`.
- **One binary for every machine**, built for the 68000 and linked with
  libcmini. Branch on the screen STDL gives (`format->BitsPerPixel`),
  never on the machine. 4MB is the least it needs, on every machine;
  a TT is tested with 2MB of ST-RAM and 4MB of TT-RAM, Neil's own. The
  program is flagged to load and allocate in alt-RAM (the toolchain's
  default, flags 7), so anything the Shifter or the DMA reads comes
  from `Mxalloc(n, 0)`, as STDL's own pages and rings do.
- **STDL runs the machine** (`extern/stdl`, a submodule on a release tag):
  the screen, the pages, the keyboard and mouse, music, samples. Read its
  skill before writing anything that touches the machine. Change STDL
  itself in the submodule, by its own `AGENTS.md`, released as a tag and
  moved to here in a commit of its own (`STDL v1.37.0: ...`).
- **Headers**: code, scripts, Makefiles and workflows start with
  `Copyright (C) 2026 Neil Rackett` and
  `SPDX-License-Identifier: GPL-3.0-or-later` (C and `.S` in `/* */`,
  `.s` with `|`, the rest with `#`). Markdown files have no header.
- **Code from ScummVM**: ScummVM is GPL-2.0-or-later, so what is
  translated from it can be released under GPL-3.0-or-later. A file with
  code or tables translated from it says so under its copyright line:
  `Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
  ScummVM Team, GPL-2.0-or-later`.
- **The game's data is read a byte at a time**: every word or long in
  it goes through `read_be16`, `read_be32` or `read_le32`, never a cast
  to a pointer or a struct. A 68000 takes an address error on a word at
  an odd address, and the game's scripts have them everywhere.
- **Code**: gnu99, 4-space indent, no warnings under `-Wall -Wextra`. No
  `int*int`, `/` or `%` in anything a frame does (`stdl_math.h`); `make
  libcallcheck`, part of the default build, lists libgcc's arithmetic,
  and a call has to be allowed in `libcalls.allow` with its reason.
- **Docs wording**: plain British English, short sentences, no
  marketing. Hatari's times compare builds; they do not budget a frame.
  Real machines' numbers go in only once measured on one.

## Build

```
./build.sh                       # check and copy tmp/Simon1, then compile
STCMD_NO_TTY=1 stcmd make        # compile dist/STREGONE.TOS only (agents, CI)
make data                        # the game's files into dist/DATA, on the host
```

gcc 4.6 `m68k-atari-mint` with libcmini, through `stcmd`
([atarist-toolkit-docker](https://github.com/neilrackett/atarist-toolkit-docker)),
and STDL's libcmini archive built by the same compiler into
`build/stdl`. The converter, `tools/convert.py`, needs only Python 3, and
runs on the host, not in the container.

## Test

`tools/test_hatari.sh NAME [MACHINE...]` runs `tests/NAME.txt` headless
on each machine (st, tt and falcon by default, with EmuTOS: 4MB on an
ST and a Falcon, 2MB of ST-RAM and 4MB of TT-RAM on a TT), and passes when the console printed every `expect` line;
`tmp/runs/NAME-MACHINE` has the console's log and the screenshots. `make
test` builds and runs `smoke`; `make play` plays the build in a window
(`MACHINE=st`, `ste`, `megaste`, `tt` or `falcon`). See
[docs/testing.md](docs/testing.md).

## The design

What the engine is to be, decided before it was written. Change it here
when the code teaches otherwise, and say why.

### The game and its data

The DOS CD talkie: ScummVM's "Infocom CD" entry (`GType_SIMON1`,
`GF_TALKIE`, nothing compressed). `tools/convert.py` checks it the way
ScummVM's detection does, then by size and SHA-256.

- Copied as they are: `SIMON.GME` (425 little-endian offsets, then the
  zones, the beard, music, text and tables), `GAMEPC`, `ICON.DAT`,
  `TBLLIST`, `STRIPPED.TXT`. The scripts and pictures are big-endian
  already; only the GME's index is swapped, at load.
- GME index: zones 0-327 (zone*2 + type-1; type 1 scripts, headers and
  palettes, type 2 pictures), 328 the beard, 329-363 the GMF music tracks
  0-34, 365-393 TEXT01-29, 394-423 TABLES01-30, 424 the end.
- To convert (still to come): music, GMF to STDL's STM YM streams through
  `extern/stdl/tools/stdlconv` with an MT-32 to General MIDI program map
  first (`MUS00.STM`-`MUS34.STM`); `EFFECTS.VOC` (127 clips, 21,739Hz
  unsigned) to `EFFECTS.DAT`, signed at 12,517Hz; `SIMON.VOC` (3,596
  clips, 170MB) to `SPEECH.IDX` and `SPEECH0.DAT`.. of at most 15MB each,
  signed at 12,517Hz, about 98MB in all.

### Drawing

- **Native planar, through STDL**: the responsive screen
  (`STDL_RESPONSIVE_COLOUR`, 320x200), 4 planes on an ST and 8 on a TT or
  a Falcon. No chunky screen and no c2p.
- **Sprites, icons and text pictures** are each drawn from one 16-colour
  bank (`palette*16 | nibble`), so each goes through
  `STDL_BlitIndexed8` (`COLMAJOR`, `XFLIP`) after being decoded into
  scratch, as AGOS decodes them on every draw, with a 16-entry map: on 8
  planes `bank*16 + i`, on an ST the quantiser's slot for it. Nothing is
  cached, so nothing goes stale when the colours change.
- **Room backgrounds** (5 bits a pixel, 32 colours, 320x134-136) are
  decoded once a room into a chunky copy and converted into a planar
  background through the map; the copy rebuilds it when an ST's map
  moves.
- **A persistent planar shadow screen** with a mask plane stands in for
  AGOS's `_window4BackScn` and the interface: AGOS's own dirty logic runs
  on it as it is, and a present copies the changed groups to the page,
  draws the pointer as a sprite (the cursor is refused on 8 planes) and
  flips. A present of the pointer alone each VBL keeps the mouse at 50Hz.
- **Masked pictures** (vc61) put background back over sprites. With bit
  flag 88 only over pixels drawn from bank 2: bank-2 sprites draw with
  `STDL_I8_MARK`, and a group-wise copy of the background goes through
  the mask picture's bits and the marks.

### Colour on an ST

- A sticky quantiser, after `extern/stdl/docs/porting.md`: 256 logical
  colours to 16 slots, weighted by what is drawn, new colours matched to
  the slot nearest the old, fades detected and done on the registers.
- **A palette split**: the room (window 4, with the sprites and the
  speech text) and the interface below it (bank 14's icons and arrows,
  the window text) get 16 colours each, all 16 registers set at the
  panel's first line by Timer B. It needs a new STDL call
  (`STDL_OpenSplit`, `STDL_SetSplitColours`, `STDL_CloseSplit`), made in
  STDL by its rules. It closes for full-screen scenes, and where Timer B
  is refused, and one shared quantisation stands in.

### Sound

- **Music** on the YM2149 everywhere: `STDL_LoadMusic` and
  `STDL_PlayMusic` of the track's STM, looped when the GMF says so.
- **Speech and effects** on a DMA machine: one 12,517Hz ring in ST-RAM
  under `STDL_PlaySampleLoop` (`extern/stdl/examples/mixahead.c`), two
  channels mixed into it as `(a+b)>>1`: speech streamed from disk, one
  effect at a time. Topped up in full before any load that blocks.
  `isVoiceActive` is the speech channel's.
- **A plain ST** has neither: subtitles on, speech off.

### Timing and memory

- A VGA tick each 50Hz step of the 200Hz clock (4 ticks), `timerProc`
  every 2 or 3 of them as AGOS alternates: 20 frames a second.
- About 2MB on a 4MB ST: AGOS's 1,000,000-byte zone pool (keep it until
  its high-water mark is measured: smaller, `allocBlock` can loop for
  ever), 50K of tables, the shadow screen, the background, two pages,
  64K of decode scratch, and on a DMA machine 144K for sound. Measured
  free once running in Hatari: ST 3806K, Falcon 3345K, with 4MB; a TT
  with 2MB and 4MB of TT-RAM 1454K of ST-RAM and 3943K of TT-RAM
  (EmuTOS, December 2026).

## Outstanding

In order; each step ends running.

1. **Resources and logic**: the GME index, GAMEPC, TBLLIST and TABLES,
   STRIPPED and TEXT, the items, and the 133 logic opcodes, with a
   headless host run in `tests/host` whose trace matches ScummVM's.
2. **Pictures**: zones and their pool, the 56 VGA opcodes, the decoders,
   the drawing, the palettes and fades; the intro and the first room on
   an ST and a TT or a Falcon. Then the palette split in STDL.
3. **The interface**: mouse, verbs, hit areas, inventory, speech text,
   pathfinding and walking; playable through the first rooms.
4. **Sound**: music, effects and speech.
5. **Saving and loading**, the keys, `STREGONE.CFG`.
6. **A release**: the docs, a picture, workflows, a checklist played on
   real machines.
