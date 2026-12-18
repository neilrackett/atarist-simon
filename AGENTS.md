# Working on Simon

Simon is a Simon the Sorcerer engine for the Atari ST, TT and Falcon:
a small engine of its own, written in C, that plays the DOS CD version's
own data on any ST with 4MB, in 16 colours on an ST and 256 on a TT or a
Falcon, with its music on the YM2149, an OPL3 or a MIDI synth, and its
speech and sound effects on the DMA sound of an STE, a TT or a Falcon.
It plays the Amiga's OCS floppy version's data too, and the CD's demo.
ScummVM's AGOS engine is the
reference for how the game behaves; STDL runs the machine. This file holds
the rules, the design and what is still to do: read the docs for what
things are.

| For | Read |
| --- | --- |
| getting the game's files, building, `make` | [docs/building.md](docs/building.md) |
| test scripts, machines, screenshots | [docs/testing.md](docs/testing.md) |
| trying a release on a real machine | [docs/checklist.md](docs/checklist.md) |
| STDL, before writing anything that touches the machine | [.claude/skills/stdl/SKILL.md](.claude/skills/stdl/SKILL.md) |

## Rules

- **Commit or push only when Neil asks.** No `Co-Authored-By` trailer and
  no attribution lines, in commits or pull requests.
- **No game data in Git**: not the CD's files, not what they convert to,
  not a test fixture. `dist/`, `build/` and `tmp/` are ignored for this
  reason.
- **Folders**: build artifacts in `build/`; only what the Atari needs in
  `dist/` (`SIMON.TOS`, and the game's files in `dist/DATA`); the CD's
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
- **Code from ScummVM**: ScummVM is GPL-3.0-or-later, as Simon is.
  A file with code or tables translated from it says so under its
  copyright line: `Derived from ScummVM's AGOS engine (engines/agos),
  Copyright (C) the ScummVM Team, GPL-3.0-or-later`.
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
STCMD_NO_TTY=1 stcmd make        # compile dist/SIMON.TOS only (agents, CI)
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
- Converted (`tools/gmf.py`): the 35 GMF tracks to STDL's YM2149
  streams, `MUS00.STM`-`MUS34.STM` (715K in all, 46K at most). Read as
  AGOS's `MidiParser_GMF` reads them (each its size from
  `SIMON1_GMF_SIZE`, the DOS tempos, pitch bends with no data), as a
  General MIDI file: ScummVM's MT-32 to GM program map, and an MT-32's
  own instruments on channels 2-9 at each track's start, as AGOS sets
  them. stdlconv's renderer (`midi_to_frames`, imported from the
  submodule) makes the frames, cut at the end of the track's data, where
  AGOS loops it.

Added once the DOS CD played: **the Amiga's OCS floppy**, ScummVM's
English "OCS Floppy" entry (`GF_OLD_BUNDLE`, `GF_32COLOR`, `GF_PLANAR`,
`GF_CRUNCHED`), text and no speech, 32 colours.

- `tools/amiga.py` reads the nine disk images (OFS or FFS, each block's
  checksum checked) and unpacks the crunched files (AGOS's
  `decrunchFile`); `convert.py` checks the version as for the CD, and
  writes each zone's file unpacked and named as the DOS floppy names its
  own (`NNNT.VGA`), so the engine has no decruncher. A set of disks may
  carry a `TABLES05` patched past the copy protection beside the
  original: the original is kept, and the engine passes the protection
  as AGOS does (`o_freezeZones`).
- Its music, 32 ProTracker modules (`NNtune`, crunched), converted to
  `MUSnn.STM` by the number AGOS plays them by (`playModule`), through
  a MIDI file: `tools/mod2smf.py`, the converter that made Flashback's
  for the Atari ST port of REminiscence
  ([neilrackett/atarist-reminiscence](https://github.com/neilrackett/atarist-reminiscence)),
  then stdlconv as for the CD. Changed for these: the volume (a sample's own and effect C's,
  C00 ending a note), a sample that does not loop ending its note, and
  what each sample is by its name (a drum, a chord in one sample, a
  bass, a melody), which stdlconv's voices are shared out by. Its two
  sound effects, a dragon's breath in tune 20 and a door's creak in
  tune 26, are samples in the tunes: left out of the YM2149's, and
  heard where the modules play (below).
- `DATA` has a folder for each version, `DOSCD` and `OCS`. The engine
  plays the one that is there (`chooseVersion`), the CD's where both
  are unless `SIMON.CFG`'s `amiga` asks; the CD's files directly in
  `DATA`, as an earlier converter left them, still play.
- One engine for both: AGOS's own branches, by `getFeatures()` and
  `getPlatform()` as AGOS tests them, wherever Simon 1's floppy or the
  Amiga differs (the files, the opcodes' arguments, the text's timing
  and drawing, the pictures, the panel's colours, the icons). The saves
  are as they were, `SIMON1.001` and on, for either version: a save of
  one is not to be loaded in the other.

Added after the Amiga's: **the CD's demo**, ScummVM's DOS "CD Demo"
entry (`GF_TALKIE`, and `ADGF_DEMO`), which ScummVM's demos page offers
to download, as `simon1-dos-cd-demo-en.zip`. The Acorn CD's demo there
is the same files under RISC OS names. AGOS plays it as the CD but for
its saves' name.

- `convert.py` takes the zip as it is, or its files unpacked under
  either set of names, checks them as the CD's, and converts them as
  the CD's into `DATA/DEMO`. Two `SIMON.GME`s are known, ScummVM's and a
  Zork anthology's, which differ in one script (zone 123's): either is
  taken.
- The engine plays it where `DATA` has no other version, or where
  `SIMON.CFG`'s `demo` asks (`useDemo`). `_gameDemo` stands for
  `ADGF_DEMO`; its saves are `SIMONDEM.001` and on, AGOS's
  `simon1-demo` in eight letters.
- Its intro prints a line for sprite 1, whose box no script sets, with
  "fred" for its text. AGOS shows it only with subtitles, which the demo
  does not offer (`GUIO_NOSUBTITLES`), but Simon shows a line's text
  where its speech is not heard, and `printScreenText` divides by the
  box's width: a box too narrow for a letter prints nothing.
- It is the one version a GitHub runner may have: `demo.yml` fetches it
  from ScummVM's server for each run (kept in GitHub's cache), converts
  it, and plays it on the host (`make hostdemo`), where any undefined
  behaviour stops the run. It goes no further: not into the repository,
  a release or an artifact.

**The web converter** (`web/`), on the pattern of AnnihilaTTion's
([neilrackett/ataritt-annihilattion](https://github.com/neilrackett/ataritt-annihilattion)):
Vite, TypeScript and pnpm, and `convert.py` with its modules and
STDL's `stdlconv.py` run in [Pyodide](https://pyodide.org) in a web
worker, on the CD's files, the Amiga's disks or the demo's zip dropped
on the page. Pyodide is pinned in `web/src/core/convert.ts` and
`web/package.json`: change both. It zips the `DATA` folder with the
latest `SIMON.TOS` beside it, fetched once a conversion from
`downloads.neilrackett.com/atarist-simon/SIMON.TOS`, which only
`labs.neilrackett.com` may fetch; anywhere else, as under `pnpm run
dev`, the zip has the data alone and the page links to the release.
Its files are `build.sh`'s byte for byte: its tests convert each
version found in `tmp` and compare them. The page links to the demo on
ScummVM's server, which sends no CORS header, so the player downloads
it and drops it on the page; nothing re-hosts it. `pages.yml`
publishes it to `gh-pages`.

- Pyodide's Python has no `audioop` (gone from Python 3.13), so
  `voc.py` resamples by linear interpolation in Python's integers on
  every Python. The CD's speech converts in about 35 seconds on a Mac,
  where `audioop` took 3, and its samples differ a little from the
  earlier converter's: a `DATA` folder from it still plays.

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
- **The sprites drawn as they are unpacked**: AGOS unpacks each of a
  packed sprite's columns into a buffer (`vc10_depackColumn`) and draws
  the buffer. `drawVertImageCompressed` reads the runs and draws each
  straight to the screen (`rle_draw`): a run of the transparent byte
  costs an add, and the rows above and below the box are passed over a
  run at a time (`rle_skip`). A flipped sprite is unpacked straight to
  where AGOS's flip puts it (`vc10_uncompressFlip`), with no second
  pass. The host's frames are the same. In Simon's room on an ST in
  Hatari, while he stands, a sprite's drawing went from 129,000 cycles
  to 59,000, a flipped one's unpacking from 52,000 to 32,000, and a
  tick of the game from 481,000 to 317,000: 196 ticks of 200 in 10
  seconds, where it was 164.
- **The Amiga's pictures** are in its planes, five for 32 colours and
  four for the text, which AGOS converts to a byte a pixel each time it
  draws one (`convertAmigaImage`), and draws as 32 colours
  (`draw32ColorImage`): the room's at 0, the panel's own 32 at 208 below
  row 133, the text's at 192. That held an ST in Simon's room to 28% of
  the game's speed in Hatari (56 of 201 ticks in 10 seconds). Simon
  keeps what it converted, flipped where it is drawn so, in a 256K ring
  (`amigaImage`), forgotten where the zone's memory is taken
  (`allocBlock`) or the text written (`renderStringAmiga`): 63%. And
  `draw32ColorImage` draws a long of four pixels at a time where all
  four are drawn, and skips them where none is: 92% (186 of 201), where
  the CD's version runs at 64%. The host's frames are the same with
  both and without.

### Colour on an ST

- A sticky quantiser, after `extern/stdl/docs/porting.md`: 256 logical
  colours to 16 slots, weighted by what is drawn, new colours matched to
  the slot nearest the old, fades detected and done on the registers.
- **The 16 chosen as REminiscence's ST port chooses its own**
  ([neilrackett/atarist-reminiscence](https://github.com/neilrackett/atarist-reminiscence),
  `src/st_palette.cpp`), changed from a median cut and k-means: the
  colours compared in CIELAB (`lab.h`, written by `tools/lab.py`),
  merged closest pair first with the squared distance times the smaller
  weight, each slot its group's heaviest colour rather than an average,
  rounded to the machine's levels (below). A weighted median cut to 48 groups first
  keeps it quick on a 68000. On the host's pictures of the first rooms
  the mean delta E went from 9.0 to 7.2 and the worst twentieth's from
  32 to 22; in Hatari a new room's choice takes about a tenth longer.
- **A palette split** (`STDL_OpenSplit`, STDL v1.37.0): the room
  (window 4, with the sprites and the speech text) and the panel below
  it (the sentence line, bank 14's icons and arrows, the window text)
  get 16 colours each, a quantiser each (`quant_rows`), all 16
  registers set again at line 135 by Timer B. Rows 134 and 135 are
  black in every room, so a split a line late shows nothing.
  - It opens where they are black and the pointer is shown, and closes
    as soon as they are drawn in with another colour: the postcard and
    the other full-screen pictures close it. The pointer is the test
    because the intro is black between its pictures, and opening there
    chose both halves' colours and then the whole screen's again a few
    seconds later, which stopped an ST for 2.3s each time in Hatari.
  - The pointer is drawn in two parts, each through its half's map.
  - Where Timer B is refused, and on a TT or a Falcon, one choice for
    the whole screen stands in, as before.
  - On the host's pictures of the first rooms (`make hostrooms`, `-q`)
    the mean delta E went from 7.2 to 5.9 and the worst twentieth's from
    23 to 19: the room's mean from 8.5 to 7.3, the panel's from 4.4 to
    3.0. In Simon's room the fire and his robe come nearer.
  - In Hatari, Simon's room on an ST: the presenter's work a frame was
    22.6ms with the split against 22.4 without it while Simon stands
    still, and about 42 against 39.4 in a busier stretch, besides the
    split's interrupts (1.2% of an ST, STDL's SPLITCHK). A half where
    nothing was drawn costs its quantiser nothing (`quant_update`), or
    the panel's would have added 1.7ms a frame.
- **The sprites weigh more than their pixels**, as Conrad does in the
  same port, but far less. A sprite's colours are its bank's, and each
  of them on the screen counts more at a choice (`spriteBonus`,
  `Quant.bonus`): Simon's (zone 11's, bank 2 in every room) 24 counts,
  as 192 pixels would be, and another sprite's 6. Bank 0's sprites are
  scenery in the room's own colours, and get nothing. Conrad's share
  would be some 650.
  - Changed with it: a room's own black no longer takes a second slot
    beside colour 0's, which left each half 14 colours besides black,
    not 15; and the median cut weighs a group's spread squared, not as
    it is.
  - Simon's alone, at 16: on the host's pictures (`make hostrooms`,
    `-q`) the mean delta E of his own pixels went from 19.0 to 12.4, and
    in the village his robe was brown and is purple again (37 to 13).
    The whole picture's mean went from 5.9 to 5.6, the room's from 7.3
    to 6.9.
  - The other sprites' too, and Simon's at 24: the shopkeepers' hair is
    blue and orange again, not grey, and the fire in Simon's room
    yellow (25.6 to 15.6). The other sprites' pixels went from 11.9 to
    10.8, Simon's from 12.4 to 11.2, and the room's mean from 6.9 to
    7.0. The cost is the sky in Simon's doorway, which went grey (15.7
    to 27.6); on an ST in Hatari (`tests/room.txt`) it was pale green
    either way, and the fire there is yellow where it was pale with
    green, and the portrait has its face back.
  - Made fresh on 77 of the host's screens, the choices agree less:
    the room's mean 7.04 to 7.23, the other sprites' 13.4 to 12.8, the
    fire wrong (delta E over 20) in 41% of them where it was 68%.
  - At 8 for the other sprites Simon's robe took the shopkeeper's blue,
    and at 12 the portrait in Simon's room lost its face.
  - In Hatari an ST's choice takes no longer than before: about 650ms
    on average in `tests/room.txt`.
  - **The Amiga's sprites** have the same banks, but draw in the room's
    32 colours, so there the colours each one's picture shows count
    more, at the same 24 and 6. `spriteColours` gives the colours any
    sprite shows: a bank's 16, or for the Amiga's pictures those
    counted in the converted picture `amigaImage` keeps, the first time
    a choice asks, and kept with it (or taken from its flipped twin's).
    Its text is bank 12's, as the CD's.
  - On 77 of the host's pictures of the Amiga's first rooms (`make
    hostrooms` with `-a`), on an STE: the mean delta E of Simon's
    pixels went from 9.5 to 7.9, the other sprites' from 6.3 to 5.6,
    and the room's from 3.67 to 3.72. On a plain ST: Simon's from 11.7
    to 10.7, the other sprites' from 11.0 to 10.9, the room's from 8.1
    to 8.3 and its worst twentieth from 21.5 to 22.4. The shopkeepers'
    hair is blue and orange again, Simon's face and trousers have their
    colours back, and on an STE the fire in his room is yellow; on a
    plain ST the sky in his doorway is a little greyer.
  - In Hatari an ST's choices of more than 300ms in `tests/amiga.txt`
    take 450ms on average, where they took 422. Counted at every
    choice, not kept, they took 481.
  - Dither was tried on the host's pictures with the 16 as they are
    chosen (a checkerboard, 2x2 Bayer and blue noise): each is further
    from the original pixel by pixel, and a checkerboard nearer in two
    rooms of four where neighbouring pixels are blended. Left for
    later.
- **A plain ST's 8 levels a channel**: STDL's registers take an STE's
  four bits a channel, and a plain ST shows the top three. The 16 were
  chosen on an STE's levels on every machine, so on a plain ST one or
  two of each half's showed the same colour as another. The presenter
  now tells the quantiser which it is (`quant_levels`, from STDL's
  `is_ste`), and the slots are rounded to, merged on and compared at
  the machine's own levels (`lab512` beside `lab4096`). The host shows
  a plain ST's pictures with `-Q`.
  - Changed with it: each colour goes to its nearest slot by the
    CIELAB distance squared, L* counted twice, not by the channels'
    differences added (`nearest`). And a fade is followed while the
    colours are near their slots' own colours, not near the slots
    rounded: on 8 levels the rounding alone refused most of a fade's
    steps, each a new choice (58 in the host's first rooms, not 26).
  - On 77 of the host's pictures of the first rooms (`make hostrooms`
    with `-d 2500`), on a plain ST: the mean delta E went from 8.5 to
    7.6, the room's worst twentieth from 31.0 to 26.7, and Simon's
    pixels from 16.8 to 13.9. On an STE: 5.8 to 5.6, 28.5 to 25.4 and
    11.3 to 10.9. The Amiga's first rooms on a plain ST: 6.1 to 5.8.
    In Simon's room on a plain ST the walls are grey stone where they
    were green, and the sky in the doorway is blue, in Hatari too; on
    an STE the sky is blue where it was grey.
  - L* counted once, as CIELAB's delta E counts it, measured the same,
    but lost the pentagram on Simon's floor into the floor and on a
    plain ST made his walls mauve. Counted four times, the sky went
    grey.
  - Each slot moved a level at a time while that brought the colours
    nearer was tried too: on the host the mean went a further 2-3%
    lower and the worst twentieth a tenth, but Simon's pixels on a
    plain ST went from 13.7 to 15.5, and in Hatari two passes made an
    ST's choice 1.1s on average where it is 0.7s. Left out.
  - In Hatari an ST's choice takes 640ms on average in
    `tests/room.txt`, where it took 615ms.

### Sound

- **Music** on the YM2149 everywhere: `STDL_LoadMusic` and
  `STDL_PlayMusic` of the track's STM, looped when the GMF says so (all
  35 are). The Amiga's version plays its own tunes the same way on a
  plain ST, each looped from its start, as ScummVM's ProTracker player
  wraps at the end of the order list.
- **The CD's music as MIDI**, where `SIMON.CFG`'s `music` asks for it
  (`auto`, `midi` or `mt32`; `ym` never does). `sound.c` reads the
  track's GMF from `SIMON.GME` (its size from AGOS's
  `simon1_gmf_size`, 17K at most) and `gmf.c` plays it, after AGOS's
  `MidiParser_GMF`: the header's tempo, the loop, an end found by size.
  A VBL routine of its own (`music_vbl`) runs it to `_hz_200`'s time.
  The main line sets `busy` while it changes the track, the volume or
  the pause, and the VBL leaves the chip and the port alone meanwhile.
  Music volume is AGOS's 0-192, made 0-255 for both.
  - **The OPL** (`auto`): MD/SideBlaster's OPL3, through STDL's
    `STDL_OplOwnMix` and `STDL_OplRead` (STDL's OPL, not in a release
    yet: Outstanding, 4), where its
    cookie is there and the effects' ring plays. Its mix, 12,517Hz mono,
    is read into the ring first, and the speech and effects are added to
    it. `adlib_drv.c` is AGOS's Simon AdLib driver, from ScummVM: the
    game's instruments, `MT_FM.IBK` (3,204 bytes, which `convert.py`
    copies from the CD or the demo), rhythm mode, six melodic channels.
    It writes the chip through `STDL_OplWrite`, with `STDL_OplDelay`
    between events, so they keep their spacing inside a VBL. With no
    `MT_FM.IBK`, or no cookie, or no ring, it plays the YM2149.
    Recorded in EmuMD on an STE (docs/testing.md): tune 7 from the
    start, speech and effects over it, none late or starved.
  - **Its level** (`BOOST` in `adlib_drv.c`). On a real Mega STE and
    TT with MD/SideBlaster it played right, but very quietly under the
    speech (2026-12-18). As AGOS has it, the 35 tracks average rms 4.4
    of 128 (2.0 to 7.0), and tune 7 a quarter of the YM2149's version,
    against the speech's 11. Those levels were rendered on the host, through
    `adlib_drv.c` and `gmf.c` driving md-sideblaster's
    `rp/src/opl/dbopl.c` at its 25,033Hz and scale (`>> 7`).
    MD/SideBlaster's mix leaves room for all 18 of an OPL3's channels,
    and this music uses nine.
    - `level()` now adds 12 steps (9dB) to every heard operator but a
      silent one, so the music off stays off.
    - The tracks then average rms 12.1, and tune 7 is three quarters of
      the YM2149's version.
    - Only the loudest track, 33, reaches the firmware's soft knee:
      peaks of 106 of 128, in 0.007% of its samples.
    - 16 steps would match the YM2149's version, but its peaks of 120
      would clip in the sum with the speech's 103.
  - **The MIDI port** (`midi`, `mt32`), on any machine: the events go
    into a 1K ring, which the VBL writes to the ACIA at `$FFFC04`, 32
    bytes a tick at most, waiting on each byte's TDRE. A 31,250 baud
    port takes 320us a byte. `midi` sends General MIDI's on at the
    start, maps programs through ScummVM's MT-32 to GM table (not on
    channel 10's drums) and drops the MT-32's SysEx. `mt32` sends them
    as the GMF has them. Both set up channels 2-9 as AGOS does at each
    track, and scale each channel's CC7 by the music's volume. Pausing
    sends all notes off. Checked in Hatari's `--midi-out`: 552 notes in
    80 seconds of tune 7, every message whole. Nobody has heard it on
    a synth.
- **The Amiga's modules themselves** on a DMA machine: STDL's module
  player (`STDL_Module`, STDL v1.38.0) on its four voices at 6,258Hz
  (`MOD_RATE`), the DMA's lowest rate; a Falcon, which has none so low,
  plays them at 12,517Hz. `convert.py` writes each tune unpacked, `MUSnn.MOD`,
  beside its `MUSnn.STM`; `sys_music_play` plays the module where
  there is one and the voices are open, the STM where not. The voices
  are opened only where there are neither effects nor speech, as the
  Amiga's version has neither: the CD's ring would want the DMA too.
  They are paused between tunes, and `modules = 0` in `SIMON.CFG`
  plays the YM2149's instead.
  - Recorded in Hatari on an STE, a TT and a Falcon
    (`tests/amigamod.txt`): tune 7 with no gaps, and 86-88% of its rows
    with notes heard within 30ms of where the module puts them, as at
    12,517Hz (84-88%). Its level is near the YM2149's (rms 79% of it).
    6,258Hz carries nothing above 3.1kHz: there an STE's and a TT's
    recording has 3.7% of its energy, images of the tune, where at
    12,517Hz it had 2.0%. Nobody has listened to it yet.
  - The cost is the voices' mixing. In Hatari, Simon's room on an STE,
    ticks of 201 in 10 seconds: about 182 with the YM2149's tune, 186
    with the module playing and its voices silent, 150-158 with it
    heard, and 122-140 at 12,517Hz, the rate it was first played at,
    the CD's speech's. A TT and a Falcon have the time to spare (3% of
    a TT in STDL's `MODDEMO`).
  - A channel at volume 0 is not mixed, from STDL v1.38.1: a tune whose
    channels are often silent, MUS24, took 9.2% of an STE at 6,258Hz
    where it took 12.8% (`MODDEMO`, timed over 60 seconds). Tune 7,
    which Simon's room plays, keeps all four heard.
- The Amiga's floppy has **no speech or effects**: AGOS's `_speech` is
  off and `_subtitles` on there, its effects file NULL, and its zones
  have no sound files. With neither `EFFECTS.DAT` nor `SPEECH0.DAT`,
  a DMA machine sets up no ring and no mixer (`sys_sound_init`).
- **Speech and effects** on a DMA machine (`sys_sound.c`): an 8K ring in
  ST-RAM that the DMA loops at 12,517Hz (`STDL_PlaySampleLoop`), mixed
  1,536 samples (123ms) ahead of it from a VBL callback (`STDL_AddVBL`),
  after `extern/stdl/examples/mixahead.c`. Changed from mixing in the
  main loop: an ST's frame can take a second, and the VBL keeps the
  sound's pace whatever the frame does. Two channels, the speech and
  one effect at a time, each read from its file by the main loop into a
  16K buffer of its own (1.3s), so the VBL never reads a disk; a read of
  4K or more (`stream_read`) and a music load top both up first. The
  main loop reads at every pass of AGOS's loop (`sys_present`), not only
  where it sleeps: a machine slower than the game does not sleep when a
  tick is due, and the intro's first speech on an STE went without for
  44,000 samples (3.5s) when only `sys_delay` read.
  STDL's voices would mix in the VBL too, but they cannot stream: a
  voice plays at most 64K and says nothing of where it is.
- **Summed and clamped**, not `(a+b)>>1` as first planned: the speech
  peaks at 103 of 128 (rms 11) and the effects are seldom loud, so a sum
  keeps each at its own level and seldom clips, where halving would make
  the speech quieter. The add is assembly (38 cycles a sample, gcc's C
  about 70), checked against the C on an ST in Hatari for every pair of
  bytes.
- `isVoiceActive` is the speech channel's, and AGOS's `pauseAll` holds
  both channels (`sys_sound_pause`).
- **The game always speaks** (`_speech`): the English CD's scripts wait
  for each line's speech to end. Where it is not heard (a plain ST, or
  speech turned off) it is timed by its length in `SPEECH.IDX`, unheard.
  `_subtitles` stays off for English, as in AGOS; `_speechText` shows a
  line's text where its speech is not heard, or where `SIMON.CFG`
  asks for subtitles. AGOS's T and V do nothing on the English CD, so
  `speech` and `subtitles` in `SIMON.CFG` stand in for them.
- **A plain ST** has no DMA sound: no effects, the speech timed and its
  text shown where there is any. **There is little**: the English CD's
  scripts print 3,103 lines with their speech (opcode 162,
  `os1_screenTextMsg`), and 3,095 of them have no string, the other 8
  a blank (found by Alt+U's dump of every subroutine). Only Simon's
  replies in conversations (opcode 179) and a few descriptions have
  text. Where the speech is not heard, the other characters cannot be
  followed, nor on a DMA machine without `SPEECH0.DAT` (`convert.py
  --no-speech`, `sys_has_speech`): left for the next version
  (Outstanding, 7).

### Timing and memory

- AGOS's own loop (`delay`): `timerProc` every 50ms, its VGA events run
  2 or 3 times as AGOS alternates. A machine slower than the game does
  not sleep when a tick is due, wakes for the next tick rather than
  sleep a whole 20ms step past it (`sys_delay_tick`), and after falling
  two ticks behind keeps one more due at once, where AGOS puts the next
  a period on and a slow machine sleeps till it. The host keeps
  ScummVM's 20ms steps, and its trace is still ScummVM's.
- About 1.4MB once started, besides the program's own 198K: AGOS's
  1,000,000-byte zone pool (keep it until its high-water mark is
  measured: smaller, `allocBlock` can loop for ever), its tables, its
  screens a byte a pixel, the presenter's planar copy and three pages,
  the music's track (46K at most), and on a DMA machine 41K for the
  sound (the ring and the two channels' buffers) where there are
  effects or speech, or for the Amiga's modules 25K for the voices
  (their volume rows, a buffer each for short loops, and a 512-byte
  ring in ST-RAM, 1K on a Falcon) and the tune's module, 47K at most. The largest free
  block once the engine has started, before the first track, in Hatari
  under EmuTOS (December 2026): ST 2282K of 3657K, Falcon 1674K of
  3316K, with 4MB; a TT with 2MB of ST-RAM and 4MB of TT-RAM 1295K of
  1754K ST-RAM (the pages and the ring) and 2331K of 3755K TT-RAM
  (everything else).
  The Amiga's version, on an ST: 2233K, before the ring takes its 256K.

## Outstanding

In order; each step ends running.

1. **Resources and logic**: done. The GME index, GAMEPC, TBLLIST and
   TABLES, STRIPPED and TEXT, the items, and the 133 logic opcodes; the
   host run's trace (`make hosttest`) is ScummVM's, line for line, over
   the first 125 seconds.
2. **Pictures**: zones and their pool, the 56 VGA opcodes, the decoders,
   the drawing, the palettes and fades. Done as far as the first room,
   which Esc reaches on an ST, a TT and a Falcon (`tests/room.txt`); the
   VGA trace is ScummVM's until speech decides a wait. The palette split
   is done (STDL v1.37.0). Still to do: an ST's speed. In Hatari (which
   compares builds, and does not budget a real ST's frame) a TT and a
   Falcon run the first room at the game's speed, and an ST at 98% of
   it while Simon stands and about 80% where more moves, and the CD
   demo's dungeon at about 47% (`tests/demo.txt`, some 97 groups
   converted a frame); each new choice of an ST's colours stops it for
   about 1.3s. The conversion
   (`convert_rows`), the sprites, window 4's copy (`displayScreen`) and
   the rows `memcpy` copies take most of a frame (`tests/profile.txt`).
3. **The interface**: done as far as the first rooms, on the host
   (`tests/host/rooms.txt`, `make hostrooms`): Simon picks up the
   magnet, goes outside, takes the map to the village, opens the shop
   and goes in, talks to the shopkeeper and picks a reply. The same
   clicks in Hatari on an ST, a TT and a Falcon (`tests/rooms.txt`), in
   the fork of Hatari that EmuMD builds, which can move the mouse.
4. **Sound**: done. Music on every machine; effects and speech on an
   STE, a TT and a Falcon, recorded in Hatari (`tests/sound.txt`) and
   found in the recording, in the host's order and at its intervals.
   Nobody has listened to the YM2149's arrangement of the music yet.
   The CD's music as MIDI, on MD/SideBlaster's OPL3 or the MIDI port
   (Sound, above), runs in EmuMD and Hatari, with STDL's OPL from
   v1.42.0. On a real MD/SideBlaster, on a Mega STE and a TT, it sounds
   right. Still to do: listening to it on a synth.
5. **Saving and loading**: done. AGOS's own: the postcard's screen and
   Alt or Ctrl with a digit, to `SIMON1.001`.. beside the program,
   checked in Hatari on an ST, a TT and a Falcon (`tests/save.txt`).
   The keys are AGOS's, and an Atari's keypad - and + as well.
   `SIMON.CFG` sets the volumes, the speech and the subtitles
   (`SIMON.CFG.template`).
6. **A release**: the picture, the workflows (`pr.yml`, and
   `release.yml`'s rolling `latest`: the program, its settings'
   template and the converter as `tools.zip`, never the game's data),
   the web converter (`pages.yml`) and the checklist are done. Still to
   do: the checklist played on a real ST, STE, TT and Falcon, and
   `SIMON.TOS` put on `downloads.neilrackett.com`, where the web
   converter fetches it.
7. **The next version**: the other characters' lines on a plain ST,
   where the CD's text does not stand in for the speech (above). They
   could be played on the YM2149 from a timer (a new STDL call, the
   music held while a line plays, its cost on an 8MHz ST to be
   measured), or their text taken from the DOS floppy version's files
   where the player has them. The Amiga's version (below) has every
   line's text.
8. **The Amiga's version**: plays as far as the first rooms, on the
   host (`make hostrooms` with `-a`: the same clicks reach the shop)
   and in Hatari on an ST, a TT and a Falcon (`tests/amiga.txt`, and
   the same clicks with the mouse, `tests/amigarooms.txt`), with
   its own music on the YM2149 on a plain ST
   (`tests/amigamusic.txt` records it) and its modules on an STE, a TT
   and a Falcon (`tests/amigamod.txt`). Still to do: listening to the
   music, both the YM2149's arrangement and the modules; whether an
   STE's modules are worth the 15% of its speed they take in Simon's
   room; the intro on an ST, which stops for 40-50 seconds in Hatari,
   its timer still while the colours are chosen again every frame;
   comparing its pictures with ScummVM's; playing it through.
9. **The CD's demo**: plays its dungeon, on the host (`make hostdemo`,
   on GitHub too) and in Hatari on an ST, an STE, a TT and a Falcon
   (`tests/demo.txt`): Simon looks at the guard and talks to him, the
   speech heard on an STE, a TT and a Falcon. Still to do: playing it
   to its end, and its speed on an ST (above).
