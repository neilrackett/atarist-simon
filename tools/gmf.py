#!/usr/bin/env python3
# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Derived from ScummVM's AGOS engine (engines/agos) and its MIDI drivers
# (audio), Copyright (C) the ScummVM Team, GPL-3.0-or-later
"""
gmf.py: Simon the Sorcerer's DOS CD music, the GME's 35 GMF tracks, read
as ScummVM's AGOS reads them (engines/agos/midiparser_gmf.cpp) and
written as Standard MIDI Files for General MIDI, which STDL's stdlconv
turns into YM2149 register streams.

A GMF track is a 7-byte header ("GMF", a version, a tempo of 2-8 and a
loop byte) and one track of SMF events, with no end-of-track event: its
size comes from a list in the original program (SIMON1_GMF_SIZE), and
the CD's have zero bytes at their ends. Its pitch bends have no data
bytes. The music was written for a Roland MT-32: its programs go through
ScummVM's MT-32 to General MIDI map (audio/mididrv.cpp's _mt32ToGm), and
channels 2-9, which an MT-32 starts with instruments of its own, get
those (audio/mt32gm.cpp) at the start of every track, as AGOS gives them
where a track sets none.

Each track becomes MUSnn.STM (stm()): stdlconv's own MIDI renderer
(midi_to_frames) gives the YM2149's registers fifty times a second,
which are cut at the end of the track's data, where AGOS loops it, and
loop from the first frame.

  gmf.py SIMON.GME [DIR]   lists the tracks, and writes MUSnn.MID and
                           MUSnn.STM to DIR
"""

import os
import struct
import sys
import tempfile

# STDL's converter, from the submodule
STDLCONV = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                        "..", "extern", "stdl", "tools", "stdlconv")

# the GME's index: the music's first entry, and the 35 tracks
MUSIC_INDEX_BASE = 329
TRACKS = 35

# engines/agos/res_snd.cpp: the tracks' sizes, from the original program
SIMON1_GMF_SIZE = (
    8900, 12166, 2848, 3442, 4034, 4508, 7064, 9730, 6014, 4742,
    3138, 6570, 5384, 8909, 6457, 16321, 2742, 8968, 4804, 8442,
    7717, 9444, 5800, 1381, 5660, 6684, 2456, 4744, 2455, 1177,
    1232, 17256, 5103, 8794, 4884, 16,
)

# GMF's pulses a quarter note
PPQN = 192

# audio/mididrv.cpp: MidiDriver::_mt32ToGm
MT32_TO_GM = (
    0, 1, 0, 2, 4, 4, 5, 3, 16, 17, 18, 16, 16, 19, 20, 21,
    6, 6, 6, 7, 7, 7, 8, 112, 62, 62, 63, 63, 38, 38, 39, 39,
    88, 95, 52, 98, 97, 99, 14, 54, 102, 96, 53, 102, 81, 100, 14, 80,
    48, 48, 49, 45, 41, 40, 42, 42, 43, 46, 45, 24, 25, 28, 27, 104,
    32, 32, 34, 33, 36, 37, 35, 35, 79, 73, 72, 72, 74, 75, 64, 65,
    66, 67, 71, 71, 68, 69, 70, 22, 56, 59, 57, 57, 60, 60, 58, 61,
    61, 11, 11, 98, 14, 9, 14, 13, 12, 107, 107, 77, 78, 78, 76, 76,
    47, 117, 127, 118, 118, 116, 115, 119, 115, 112, 55, 124, 123, 0, 14, 117,
)

# audio/mt32gm.cpp: an MT-32's own instruments on channels 2-9 (1-8
# counted from 0) when it starts
MT32_DEFAULT_INSTRUMENTS = (0x44, 0x30, 0x5F, 0x4E, 0x29, 0x03, 0x6E, 0x7A)

# the rhythm channel, counted from 0
RHYTHM = 9


class GmfError(Exception):
    pass


def le32(d, i):
    return struct.unpack_from("<I", d, i)[0]


def tracks(gme):
    """The 35 tracks' bytes from SIMON.GME's contents, each its
    SIMON1_GMF_SIZE bytes from its index entry, as AGOS loads them."""
    out = []
    for n in range(TRACKS):
        off = le32(gme, (MUSIC_INDEX_BASE + n) * 4)
        out.append(gme[off:off + SIMON1_GMF_SIZE[n]])
    return out


def tempo_us(header_tempo):
    """midiparser_gmf.cpp's DOS tempos: microseconds a quarter note,
    measured from the DOS version in DOSBox."""
    if header_tempo < 6:
        return 330000 + (header_tempo - 2) * 105000
    return 750000 + (header_tempo - 6) * 125000


def read_vlq(d, i):
    v = 0
    while True:
        if i >= len(d):
            raise GmfError("a delta runs past the end")
        b = d[i]
        i += 1
        v = (v << 7) | (b & 0x7F)
        if not b & 0x80:
            return v, i


def parse(data):
    """A GMF track's events: (loop, tempo, end tick, [(tick, bytes)]),
    each event's bytes as an SMF would hold them, status and all; meta
    events as FF type length data. Read as MidiParser_GMF reads it."""
    if len(data) < 8 or data[:3] != b"GMF":
        raise GmfError("not a GMF track")
    tempo = tempo_us(data[5])
    loop = data[6] == 1
    end = len(data)
    i = 7
    tick = 0
    running = 0
    events = []
    while True:
        dt, i = read_vlq(data, i)
        tick += dt
        # the end: within 5 bytes of the size, with nothing but zeros left
        if i > end - 5 and not any(data[i:end]):
            return loop, tempo, tick, events
        if i >= end:
            raise GmfError("an event runs past the end")
        b = data[i]
        if b >= 0x80:
            i += 1
            if (b & 0xF0) == 0xE0:
                # a pitch bend with no data: AGOS skips it, and leaves
                # the running status as it was
                continue
            if b < 0xF0:
                running = b
            status = b
        else:
            if running == 0:
                raise GmfError("data with no status at %d" % i)
            status = running
        kind = status & 0xF0
        if status == 0xFF:
            mtype = data[i]
            n, j = read_vlq(data, i + 1)
            events.append((tick, bytes([0xFF, mtype]) + encode_vlq(n) + data[j:j + n]))
            i = j + n
            if mtype == 0x2F:
                return loop, tempo, tick, events
        elif status in (0xF0, 0xF7):
            n, j = read_vlq(data, i)
            events.append((tick, bytes([status]) + encode_vlq(n) + data[j:j + n]))
            i = j + n
        elif kind in (0xC0, 0xD0):
            events.append((tick, bytes([status, data[i]])))
            i += 1
        else:
            events.append((tick, bytes([status, data[i], data[i + 1]])))
            i += 2


def encode_vlq(v):
    out = [v & 0x7F]
    v >>= 7
    while v:
        out.append(0x80 | (v & 0x7F))
        v >>= 7
    return bytes(reversed(out))


def smf(events, ppq):
    """A type 0 Standard MIDI File of EVENTS, (tick, bytes) in order, at
    PPQ ticks a quarter note."""
    body = bytearray()
    prev = 0
    for tick, ev in events:
        body += encode_vlq(tick - prev) + ev
        prev = tick
    return (b"MThd" + struct.pack(">IHHH", 6, 0, 1, ppq)
            + b"MTrk" + struct.pack(">I", len(body)) + body)


def to_smf(data):
    """A GMF track as a type 0 Standard MIDI File for General MIDI, and
    its length in seconds (to the end of its data, where AGOS loops)."""
    loop, tempo, end, events = parse(data)
    out = [(0, bytes([0xFF, 0x51, 3]) + tempo.to_bytes(3, "big"))]
    # MidiDriver_MT32GM's defaults, set at a track's start; the track's
    # own program changes come after them
    for ch in range(1, 9):
        out.append((0, bytes([0xC0 | ch, MT32_TO_GM[MT32_DEFAULT_INSTRUMENTS[ch - 1]]])))
    seconds = 0.0
    last, us = 0, tempo
    for tick, ev in events:
        if ev[0] == 0xFF and ev[1] == 0x51:
            seconds += (tick - last) * us / PPQN / 1e6
            last, us = tick, int.from_bytes(ev[3:6], "big")
        if (ev[0] & 0xF0) == 0xC0 and (ev[0] & 0x0F) != RHYTHM:
            ev = bytes([ev[0], MT32_TO_GM[ev[1]]])
        out.append((tick, ev))
    seconds += (end - last) * us / PPQN / 1e6
    out.append((end, bytes([0xFF, 0x2F, 0])))
    return smf(out, PPQN), seconds, loop


def stdlconv_dir():
    """Where STDL's stdlconv.py is: beside this file, as the release's
    tools.zip has it, or else in the submodule."""
    here = os.path.dirname(os.path.abspath(__file__))
    if os.path.isfile(os.path.join(here, "stdlconv.py")):
        return here
    return STDLCONV


def stdlconv():
    """STDL's stdlconv, imported from stdlconv_dir()."""
    where = stdlconv_dir()
    if where not in sys.path:
        sys.path.insert(0, where)
    import stdlconv as conv
    return conv


def smf_to_stm(smf, seconds, loop=0.0):
    """A Standard MIDI File as an STM for STDL_LoadMusic, SECONDS long,
    looping from LOOP seconds in. stdlconv plays on half a second past
    the last event; the music loops at its end."""
    conv = stdlconv()
    fd, path = tempfile.mkstemp(suffix=".mid")
    try:
        with os.fdopen(fd, "wb") as f:
            f.write(smf)
        frames = conv.midi_to_frames(path)
    finally:
        os.remove(path)
    want = max(1, int(seconds * conv.TICK_HZ + 0.5))
    frames = frames[:want] + [frames[-1]] * (want - len(frames))
    first = min(want - 1, int(loop * conv.TICK_HZ + 0.5))
    blob = conv.delta_encode(frames, (first,))
    head = b"STM1" + struct.pack(">HHHH", conv.TICK_HZ, len(frames), first, 0)
    return head + bytes(blob)


def stm(data):
    """A GMF track as an STM for STDL_LoadMusic. AGOS loops it at the end
    of its data, from the start."""
    smf, seconds, _ = to_smf(data)
    return smf_to_stm(smf, seconds)


def main(argv):
    if len(argv) not in (2, 3):
        sys.stderr.write(__doc__)
        return 2
    with open(argv[1], "rb") as f:
        gme = f.read()
    for n, data in enumerate(tracks(gme)):
        loop, tempo, end, events = parse(data)
        chans = sorted({ev[0] & 0x0F for _, ev in events if ev[0] < 0xF0})
        progs = sorted({(ev[0] & 0x0F, ev[1]) for _, ev in events if (ev[0] & 0xF0) == 0xC0})
        smf, seconds, loop = to_smf(data)
        print("%2d: tempo %d, loop %d, %d events, %.1fs, channels %s, programs %s"
              % (n, data[5], loop, len(events), seconds, chans, progs))
        if len(argv) == 3:
            with open(os.path.join(argv[2], "MUS%02d.MID" % n), "wb") as f:
                f.write(smf)
            with open(os.path.join(argv[2], "MUS%02d.STM" % n), "wb") as f:
                f.write(stm(data))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
