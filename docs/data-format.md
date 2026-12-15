# Simon's data

What `tools/convert.py` puts in `dist/DATA`, from the game's own files
([Building](building.md)): the DOS CD's, from `tmp/Simon1`, in
`DATA/DOSCD`, and the Amiga's, from its disks in `tmp/amiga`, in
`DATA/OCS`. The CD's demo, from its zip in `tmp/demo`, is in
`DATA/DEMO`, in the same files as the CD's: 27 zones in its
`SIMON.GME` where the CD's has 162, five `TEXT` files of 29, and a
fifth of the speech. Every word and long is big-endian, as a 68000
reads them; the engine reads them a byte at a time all the same.

## The DOS CD's, copied as they are

| File | What the engine reads in it |
| --- | --- |
| `SIMON.GME` | 425 little-endian offsets (swapped at load), then the zones' scripts, headers, palettes and pictures, the beard, the music, the text and the tables |
| `GAMEPC` | the items, their text and the scripts |
| `ICON.DAT` | the inventory's icons |
| `TBLLIST` | which TABLES file each script is in |
| `STRIPPED.TXT` | which TEXT file each string is in |

## Music

`MUS00.STM` to `MUS34.STM`: the 35 music tracks, about 715K in all,
from the GMF tracks in `SIMON.GME` (`tools/gmf.py`). Each is a YM2149
register stream in STDL's STM format (STDL's `docs/format.md`), fifty
frames a second, which loops from its first frame.

A GMF track is a 7-byte header (`GMF`, a version, a tempo of 2 to 8, a
loop byte) and one track of MIDI events with no end-of-track event: its
length comes from a list in the original program, as ScummVM has it.
The tracks were written for a Roland MT-32, so their instruments go
through ScummVM's MT-32 to General MIDI map before STDL's converter
arranges them for the YM2149's three voices. `tools/gmf.py SIMON.GME
DIR` writes each track as a MIDI file and an STM, to listen to on the
computer.

Where the music is played as MIDI (an OPL or the MIDI port,
`SIMON.CFG`'s `music`), the game reads each GMF track from `SIMON.GME`
as it plays, and the STM is not used.

`MT_FM.IBK`, copied as it is from the CD or the demo, holds the
instruments AGOS's AdLib driver gives the OPL: `IBK` and `$1A`, then
128 instruments of 16 bytes each, then their names, 3,204 bytes in all.
The CD's and the demo's differ.

## Sound

`EFFECTS.VOC` and `SIMON.VOC` hold clips of unsigned 8-bit samples at
21,739Hz (one speech clip is at 22,222Hz). `tools/voc.py` converts them
to signed 8-bit mono at 12,517Hz, a rate the DMA sound of an STE, a TT
and a Falcon all have. A clip's length at 12,517Hz is worked out from
its own length alone, `n * 12517 // rate`, then rounded up to even, as
the DMA wants. Several entries can share a clip.

### EFFECTS.DAT

The 127 sound effects, about 2MB.

| Offset | Size | What |
| --- | --- | --- |
| 0 | 2 | N, the entries |
| 2 | 8 each | N entries: the clip's offset from the file's start (4 bytes), then its length in bytes (4); 0 and 0 for an entry with no clip |
| 2 + 8N | | the clips, each at an even offset |

### SPEECH.IDX and SPEECHn.DAT

The 3,596 lines of speech: an index, and the clips in files of at most
15MB each, about 98MB in all. A clip never crosses two files.

`SPEECH.IDX`:

| Offset | Size | What |
| --- | --- | --- |
| 0 | 2 | N, the entries |
| 2 | 10 each | N entries: the file the clip is in (1 byte: 0 is `SPEECH0.DAT`), a byte of 0, the clip's offset in it (4 bytes) and its length in bytes (4); all 0 for an entry with no clip |

`SPEECH0.DAT`, `SPEECH1.DAT` and on are the clips, one after another.

`convert.py --no-speech` writes `SPEECH.IDX` alone, the same file, and
no `SPEECHn.DAT`. The engine times each line by its length where the
speech is not heard (a plain ST, or speech turned off), as the game's
scripts wait for their speech to end. The CD has text for few of its
lines (Simon's replies), so there the other characters' are lost.

## The Amiga's

The OCS floppy version keeps each zone's script and pictures in files
of their own, crunched on its disks. The converter reads the nine disk
images (`tools/amiga.py`: the Amiga's Original or Fast File System,
each block's checksum checked) and writes:

| File | From | What the engine reads in it |
| --- | --- | --- |
| `GAMEPC` | `gameamiga` | the items, their text and the scripts |
| `ICON.DAT` | `icon.pkd`, not crunched | the inventory's icons: a long offset to each, then four planes of 24 by 24, run-length packed |
| `TBLLIST`, `STRIPPED.TXT` | the same | as the CD's |
| `TABLES01`-`TABLES29` | the same | the tables, a file each |
| `TEXT02`-`TEXT29` | the same | the text, a file each |
| `NNNT.VGA` | `NNNT.pkd`, unpacked | zone `NNN`'s scripts and palettes (`T` 1) or pictures (`T` 2), as the GME's are; `0112.VGA` and `0119.VGA` are the beard's |

A crunched file is read backwards, a bit at a time, from its end, whose
last long is its size unpacked (ScummVM's `decrunchFile`). The pictures
are in the Amiga's planes: five for the room and the sprites, the 32
colours of `vc22`'s palette (and the panel's own 32, at 208), and four
for the text; each plane is packed on its own, a byte n then n+1 copies
of a word or -n words as they are. The engine makes them a byte a pixel
as it draws them (`convertAmigaImage`), and keeps what it made.

The tunes, `NNtune`, are crunched ProTracker modules: 32 of them, 0 to
33 without 9 and 13, which AGOS plays by number (`playModule`). The
converter unpacks each and writes it as `MUSnn.STM`, as the CD's tracks
are written, 434K in all (33K at most). It goes through a MIDI file on
the way (`tools/mod2smf.py`, from the Atari ST port of REminiscence):
each row's period a note, the volume (a sample's own, and effect C's)
the note's loudness, and a sample that does not loop a note that ends
when the sample would have played out. The samples' names say what
they are, and so what kind of part each note is for STDL's converter,
which shares out the three voices: a drum (`BDrum`, `SnareDrum`,
`HiHatCl`) a noise or a falling tone, a whole chord in one sample
(`Organ_Maj_Root`, `String49_Min_1st_RBass`) a pad, a bass a bass, the
rest a melody. Every tune plays on three of a module's four channels, as the YM2149
has three voices.
The two sound effects in them, `DRAGONBREATH` in tune 20 and
`DoorCreak` in tune 26, are left out of the YM2149's: the modules play
them. Each tune loops from its start, as ScummVM's player wraps at the end
of the order list. `tools/mod2smf.py IN.mod OUT.mid --verbose` writes
a module (unpacked) as a MIDI file, to listen to on the computer, and
lists what it took each sample for.

The converter writes each module unpacked too, as `MUSnn.MOD` (833K in
all, 47K at most), for an STE, a TT or a Falcon to play itself on the
DMA sound, with STDL's module player. All 32 are four-channel "M.K."
modules of 31 samples, none longer than 64K, and use only ProTracker's
effects 3, 5, C, D and F. A plain ST plays the STM, as does any
machine with `modules = 0` in `SIMON.CFG`.
