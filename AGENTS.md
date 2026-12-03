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
test` builds and runs `intro`; `make play` plays the build in a window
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
- Converted (`tools/voc.py`, [docs/data-format.md](docs/data-format.md)):
  `EFFECTS.VOC` (127 clips, 21,739Hz unsigned) to `EFFECTS.DAT`, signed
  at 12,517Hz; `SIMON.VOC` (3,596 clips, 170MB) to `SPEECH.IDX` and
  `SPEECH0.DAT`.. of at most 15MB each, signed at 12,517Hz, about 98MB
  in all. `--no-speech` writes the index alone, which still times the
  speech.
- To convert (still to come): music, GMF to STDL's STM YM streams through
  `extern/stdl/tools/stdlconv` with an MT-32 to General MIDI program map
  first (`MUS00.STM`-`MUS34.STM`).

### Drawing

Changed before the first picture was drawn: the planar design (sprites
blitted straight to planes, a planar shadow) would have rewritten
AGOS's drawing, its dirty logic and its read-backs (vc61's bank test,
the text and the icons' own) for planes. Translated as AGOS has them,
they are the reference's own behaviour, and the trace and pictures
compare with ScummVM's.

- **A chunky core**: AGOS's own screens, a byte a pixel (`_screenSurface`
  320x200, `_backGroundBuf`, `_window4BackScn`), drawn by AGOS's code as
  it is. Every write to the screen is marked (`updateBackendSurface`,
  `sys_mark`).
- **A presenter** (`sys_atari.c`): each 16-pixel group marked, if its
  pixels differ from what was converted last, is converted through a
  map (itself on 8 planes, the quantiser's slots on an ST) into a
  planar copy of the screen, then copied to each page the next time it
  is drawn. The pointer is blitted on the page with
  `STDL_BlitIndexed8` (the cursor is refused on 8 planes). On a TT the
  copies write both lines of a row. Three pages where STDL has the
  memory (32K more on an ST, 151K of a TT's ST-RAM), so a present does
  not wait for the blank; a present with nothing new is not made.
- **The cost is what changed**: a frame converts the groups AGOS
  redrew. On 4 planes in assembly, about 1,200 cycles a group by the
  instructions' count; in C it was some 3,000.
- **Window 4's copy, narrowed**: AGOS's `displayScreen` copies the box
  round everything drawn into window 4 since the last copy, which in
  Simon's room (a fire at one side, Simon at the other) is most of the
  room every frame. `draw.c` notes window 4's groups that may differ
  from the screen (drawn into, recoloured by vc45, or the screen written
  over them) and copies, of the box, only those that do. The pictures
  are ScummVM's as before: the host's frames are the same with it and
  without.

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
- **The game always speaks** (`_speech`): the English CD's scripts wait
  for each line's speech to end. Where it is not heard (a plain ST, or
  speech turned off) it is timed by its length in `SPEECH.IDX`, unheard.
  `_subtitles` stays off for English, as in AGOS; `_speechText` shows a
  line's text where its speech is not heard.
- **A plain ST** has no DMA sound: no effects, the speech timed and its
  text shown.

### Timing and memory

- AGOS's own loop (`delay`): `timerProc` every 50ms, its VGA events run
  2 or 3 times as AGOS alternates. A machine slower than the game does
  not sleep when a tick is due, wakes for the next tick rather than
  sleep a whole 20ms step past it (`sys_delay_tick`), and after falling
  two ticks behind keeps one more due at once, where AGOS puts the next
  a period on and a slow machine sleeps till it. The host keeps
  ScummVM's 20ms steps, and its trace is still ScummVM's.
- About 1.4MB once started, besides the program's own 171K: AGOS's
  1,000,000-byte zone pool (keep it until its high-water mark is
  measured: smaller, `allocBlock` can loop for ever), its tables, its
  screens a byte a pixel, the presenter's planar copy and three pages,
  and on a DMA machine 144K for sound, still to come. The largest free
  block once the engine has started, in Hatari under EmuTOS (December
  2026): ST 2300K of 3675K, Falcon 1732K of 3334K, with 4MB; a TT with
  2MB of ST-RAM and 4MB of TT-RAM 1303K of 1754K ST-RAM (the pages) and
  2413K of 3773K TT-RAM (everything else).

## Outstanding

In order; each step ends running.

1. **Resources and logic**: done. The GME index, GAMEPC, TBLLIST and
   TABLES, STRIPPED and TEXT, the items, and the 133 logic opcodes; the
   host run's trace (`make hosttest`) is ScummVM's, line for line, over
   the first 125 seconds.
2. **Pictures**: zones and their pool, the 56 VGA opcodes, the decoders,
   the drawing, the palettes and fades. Done as far as the first room,
   which Esc reaches on an ST, a TT and a Falcon (`tests/room.txt`); the
   VGA trace is ScummVM's until speech decides a wait. Still to do: the
   palette split in STDL, and an ST's speed. In Hatari (which compares
   builds, and does not budget a real ST's frame) a TT and a Falcon run
   the first room at the game's speed and an ST at 65-85% of it, and
   each new choice of an ST's colours stops it for about 1.3s; the
   sprites' column loop (`drawVertImageCompressed`) and the conversion
   take most of a frame (`tests/profile.txt`).
3. **The interface**: mouse, verbs, hit areas, inventory, speech text,
   pathfinding and walking; playable through the first rooms.
4. **Sound**: music, effects and speech.
5. **Saving and loading**, the keys, the rest of `STREGONE.CFG` (it has
   `profile`, `trace` and `seed`: `STREGONE.CFG.template`).
6. **A release**: the docs, a picture, workflows, a checklist played on
   real machines.
