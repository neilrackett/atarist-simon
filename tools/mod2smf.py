#!/usr/bin/env python3
# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later
"""
mod2smf.py: a ProTracker module as a Standard MIDI File, which STDL's
stdlconv makes into a YM2149 register stream. It is the converter of
the same name from the Atari ST port of REminiscence
(neilrackett/atarist-reminiscence, tools/mod2smf.py), which made
Flashback's Amiga music, changed for Simon the Sorcerer's Amiga tunes
(convert.py).

The YM2149 has three square-wave voices and a noise generator, and no
samples. A module is note data already: four channels, each a period,
a sample and an effect a row. This reads the patterns, not the sounds:
a period becomes a MIDI note, the order list is followed as a player
follows it, and the tempo comes from the speed and BPM effects (F).

What it reads besides, changed from REminiscence's:

- The volume: a sample's own, and effect C's, each MOD channel's as its
  MIDI channel's expression (controller 11), or a drum's velocity. A
  module's volume is linear and MIDI's curve squared, so it goes
  through the square root. C00 ends the note.
- A sample that does not loop ends its note when it would have played
  out, at its period's rate.
- The samples' names, where they say what a sample is: a drum is a hit
  on MIDI channel 10 at its General MIDI key, a whole chord in one
  sample ("_Maj", "_Min_1st", "_RBass") a pad, a bass a bass, and the
  rest a melody, held if its sample loops and struck if not, as a
  General MIDI program that stdlconv knows the kind and loudness of.
  stdlconv gives its three voices to a bass first, then a melody, then
  a pad. A sound effect in the music ("DoorCreak") is left out.
- Where no sample's name says what it is, the channel whose samples
  are short and close in pitch is the drums, all on one key, as
  before.
- Where the music loops: the start, as a player wraps at the end of the
  order list, or where a jump (B) goes back to.

Effects other than B, C, D and F are not read.

  mod2smf.py IN.mod OUT.mid [--drums auto|N|none] [--verbose]

  --drums auto   the drums by name, or where no sample has a name it
                 knows, the channel that looks like them (the default)
  --drums N      MOD channel N (0-3) as the drums
  --drums none   no drums found by channel
"""

import argparse
import math
import re
import struct
import sys

# ProTracker's periods, note 0 = C-1 .. 35 = B-3, finetune 0
PERIODS = [
    856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453,
    428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226,
    214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113,
]
# MOD note 0 (period 856) is C-2 in the usual reckoning; MIDI 36 is
# C2, which puts the three octaves in a comfortable YM range
MIDI_BASE = 36

PPQ = 96                 # MIDI ticks a quarter note: a row is a 16th at speed 6
PAULA_HZ = 3546895       # a PAL Amiga's clock: a period plays at this over it
DRUM_CH = 9              # MIDI channel 10

# what a sample's name may say it is, in lower case, searched in its
# words (split at anything not a letter or a digit)

# drums, at General MIDI's keys, the first found taken ("BDrum&HiHatOp"
# is a kick); a key found in a word, or for the short ones at a word's
# start or end
DRUMS = (("bdrum", 36), ("bassdrum", 36), ("kick", 36),
         ("snare", 38), ("rimshot", 37), ("clap", 39),
         ("hihatop", 46), ("openhat", 46), ("hihat", 42),
         ("crash", 49), ("cymbal", 49), ("quijada", 58), ("vibraslap", 58))
SHORT_DRUMS = (("tom", 45), ("hat", 42), ("rim", 37), ("ride", 51))
# a chord or an interval in one sample: its quality, its inversion or
# interval ("1st", "4th"), or its bass under it ("RBass", "51Bass")
CHORD = re.compile(r"^(maj|min|sus|dim|aug|dom)\d*$|^\d+(st|sr|nd|rd|th)$|"
                   r"^b?fifth$|^(r|\d+)-?\d*bas")
BASS = re.compile(r"bass(?!oon)|fretless")
# melodies, by name: General MIDI programs, 0-based
MELODIES = (("organ", 16), ("pizz", 45), ("harp", 46), ("timpani", 47),
            ("violin", 40), ("voilin", 40), ("viola", 41), ("cello", 42),
            ("string", 40), ("panpipe", 75), ("pipe", 75), ("flute", 73),
            ("bassoon", 70), ("oboe", 68), ("clar", 71), ("sax", 65),
            ("trumpet", 56), ("brass", 61), ("horn", 60), ("vibe", 11),
            ("marimba", 12), ("mallet", 12), ("xylo", 13), ("bell", 14),
            ("sitar", 104), ("koto", 107), ("guitar", 24),
            ("elecpiano", 4), ("piano", 0), ("honk", 3), ("vox", 85),
            ("choir", 52), ("chorale", 52))
# sound effects, left out: the YM2149 has nothing like them
EFFECTS = ("creak", "breath")

PAD_PROGRAM = 48         # a chord: string ensemble, a pad to stdlconv
BASS_PROGRAM = 32        # acoustic bass
FRETLESS_PROGRAM = 35
# a melody of no name: held where its sample loops (square lead), struck
# where it does not (vibraphone), the flattest of their kinds in
# stdlconv's loudness table, so the module's own volumes stand
HELD_PROGRAM, STRUCK_PROGRAM = 80, 11

# what classify() gives: a drum's key, a program, or left out
DRUM, PROGRAM, LEFT_OUT = range(3)


def period_to_note(period):
    """Nearest table entry, so finetuned or slid periods still map."""
    if period <= 0:
        return None
    best, bestd = None, None
    for i, p in enumerate(PERIODS):
        d = abs(p - period)
        if bestd is None or d < bestd:
            best, bestd = i, d
    return MIDI_BASE + best


class Sample(object):
    __slots__ = ("name", "length", "finetune", "volume",
                 "repeat_point", "repeat_len")

    def loops(self):
        return self.repeat_len > 2


def read_module(data):
    if len(data) < 1084:
        raise ValueError("too short to be a module")
    tag = data[1080:1084]
    if tag not in (b"M.K.", b"M!K!", b"4CHN", b"FLT4", b"M&K!"):
        raise ValueError("not a 4-channel ProTracker module (tag %r)" % tag)

    title = data[0:20].split(b"\0")[0].decode("latin-1", "replace")
    samples = []
    off = 20
    for _ in range(31):
        s = Sample()
        s.name = data[off:off + 22].split(b"\0")[0].decode("latin-1", "replace")
        s.length = struct.unpack(">H", data[off + 22:off + 24])[0] * 2
        s.finetune = data[off + 24] & 15
        s.volume = min(64, data[off + 25])
        s.repeat_point = struct.unpack(">H", data[off + 26:off + 28])[0] * 2
        s.repeat_len = struct.unpack(">H", data[off + 28:off + 30])[0] * 2
        samples.append(s)
        off += 30

    song_len = data[off]
    order = list(data[off + 2:off + 2 + 128])[:song_len]
    npat = max(order) + 1 if order else 0
    pat_off = 1084
    patterns = []
    for p in range(npat):
        rows = []
        base = pat_off + p * 1024
        if base + 1024 > len(data):
            break
        for r in range(64):
            row = []
            for c in range(4):
                i = base + r * 16 + c * 4
                b0, b1, b2, b3 = data[i], data[i + 1], data[i + 2], data[i + 3]
                period = ((b0 & 0x0F) << 8) | b1
                sample = (b0 & 0xF0) | (b2 >> 4)
                effect = b2 & 0x0F
                param = b3
                row.append((period, sample, effect, param))
            rows.append(row)
        patterns.append(rows)
    return title, samples, order, patterns


def classify(sample):
    """What a sample is, by its name: (DRUM, key), (PROGRAM, program)
    or (LEFT_OUT, None), and whether its name said so."""
    name = sample.name.lower()
    words = [w for w in re.split(r"[^a-z0-9]+", name) if w]
    for key, note in DRUMS:
        if any(key in w for w in words):
            return DRUM, note, True
    for key, note in SHORT_DRUMS:
        if any(w.startswith(key) or w.endswith(key) for w in words):
            return DRUM, note, True
    if any(key in w for w in words for key in EFFECTS):
        return LEFT_OUT, None, True
    if any(CHORD.search(w) for w in words):
        return PROGRAM, PAD_PROGRAM, True
    joined = "".join(words)
    if BASS.search(joined):
        return PROGRAM, FRETLESS_PROGRAM if "fretless" in joined else BASS_PROGRAM, True
    for key, program in MELODIES:
        if key in joined:
            return PROGRAM, program, True
    return PROGRAM, HELD_PROGRAM if sample.loops() else STRUCK_PROGRAM, False


def pick_drum_channel(patterns, order, samples):
    """
    A percussion channel plays short unpitched samples over a narrow
    range of notes. Score each channel on those two properties and
    take the clear winner, if there is one.
    """
    stats = [{"notes": 0, "pitches": set(), "shortsam": 0, "sams": set()}
             for _ in range(4)]
    for pi in order:
        if pi >= len(patterns):
            continue
        for row in patterns[pi]:
            for c in range(4):
                period, sample, _, _ = row[c]
                if period:
                    st = stats[c]
                    st["notes"] += 1
                    st["pitches"].add(period)
                    if sample:
                        st["sams"].add(sample)
                        s = samples[sample - 1]
                        # a drum hit is short and does not loop
                        if s.length and s.length < 4000 and s.repeat_len <= 4:
                            st["shortsam"] += 1
    best, bestscore = None, 0.0
    for c in range(4):
        st = stats[c]
        if st["notes"] < 16:
            continue
        short_ratio = st["shortsam"] / float(st["notes"])
        pitch_spread = len(st["pitches"])
        # heavily short samples, few distinct pitches
        score = short_ratio * (1.0 if pitch_spread <= 6 else
                               0.5 if pitch_spread <= 12 else 0.15)
        if score > bestscore:
            best, bestscore = c, score
    return best if bestscore >= 0.5 else None


def var_len(n):
    out = bytearray()
    out.append(n & 0x7F)
    n >>= 7
    while n:
        out.insert(0, (n & 0x7F) | 0x80)
        n >>= 7
    return bytes(out)


def curve(volume):
    """A module's volume (0-64, linear) as MIDI's (0-127, squared)."""
    if volume <= 0:
        return 0
    return max(1, min(127, int(127 * math.sqrt(volume / 64.0) + 0.5)))


def build_smf(title, samples, order, patterns, drums="auto", verbose=False):
    """
    One MIDI track: each MOD channel on its own MIDI channel, drums on
    10. Rows are walked in play order, so pattern breaks and jumps land
    where the player would put them. Gives the SMF, the music's length
    in seconds, and where it loops, in seconds.
    """
    kinds = [classify(s) for s in samples]
    used = {s for pi in order if pi < len(patterns)
            for row in patterns[pi] for (_, s, _, _) in row if s}
    # the drums by channel only where no sample's name says what it is
    named = any(kinds[s - 1][2] for s in used if s <= len(samples))
    if drums == "auto":
        drum_ch = None if named else pick_drum_channel(patterns, order, samples)
    elif drums == "none":
        drum_ch = None
    else:
        drum_ch = int(drums)

    events = []          # (tick, priority, bytes): offs, then the rest, then ons
    tick = 0
    seconds = 0.0
    speed = 6            # ticks a row, ProTracker's default
    bpm = 125
    ticks_per_row = PPQ // 4

    sample = [0] * 4     # each channel's sample, as the player keeps it
    volume = [0] * 4
    playing = [None] * 4     # each channel's note: [MIDI channel, note, end, sample]
    silenced = [None] * 4    # a note at volume 0: (sample, note, end)
    program = [None] * 16
    expression = [127] * 16

    def at(t, prio, data):
        events.append((t, prio, data))

    def stop(c, t):
        p = playing[c]
        if p is not None:
            end = t if p[2] is None else min(p[2], t)
            at(end, 0, bytes([0x80 | p[0], p[1], 0]))
            playing[c] = None

    def natural_end(s, period, t):
        """Where a sample that does not loop has played out, in MIDI
        ticks at this tempo; None for one that loops."""
        smp = samples[s - 1]
        if smp.loops():
            return None
        secs = smp.length * period / float(PAULA_HZ)
        return t + max(1, int(secs * bpm * PPQ / 60.0 + 0.5))

    def start(c, s, note, t, end):
        kind, value, _ = kinds[s - 1]
        if c == drum_ch:
            kind, value = DRUM, value if kind == DRUM else 38
        if kind == LEFT_OUT or samples[s - 1].length == 0:
            return
        if kind == DRUM:
            at(t, 2, bytes([0x90 | DRUM_CH, value, curve(volume[c])]))
            playing[c] = [DRUM_CH, value, end, s]
            return
        ch = c
        if program[ch] != value:
            program[ch] = value
            at(t, 1, bytes([0xC0 | ch, value]))
        express(ch, volume[c], t)
        at(t, 2, bytes([0x90 | ch, note, 127]))
        playing[c] = [ch, note, end, s]

    def express(ch, vol, t):
        v = curve(vol)
        if ch != DRUM_CH and expression[ch] != v:
            expression[ch] = v
            at(t, 1, bytes([0xB0 | ch, 11, v]))

    at(0, 1, b"\xff\x51\x03" + struct.pack(">I", 60000000 // bpm)[1:])
    if title:
        t = title.encode("latin-1", "replace")[:127]
        at(0, 1, b"\xff\x03" + bytes([len(t)]) + t)

    # A module ends by running off the order list, where a player starts
    # it again, or by jumping back into it (B). The walk stops at the
    # first position played twice: the game loops the track itself, and
    # following the jump would render the same music forever.
    started = {}         # order position -> seconds where it was first played
    pos, row = 0, 0
    loop = 0.0
    while order:
        if pos >= len(order):
            pos, row = 0, 0
        if row == 0 or pos not in started:
            if pos in started:
                loop = started[pos]
                break
            started[pos] = seconds
        if order[pos] >= len(patterns):
            pos, row = pos + 1, 0
            continue
        cells = patterns[order[pos]][row]
        jump = brk = None
        for c in range(4):
            period, s, effect, param = cells[c]
            if effect == 0x0F:
                if param < 0x20:
                    speed = max(1, param)
                    ticks_per_row = max(1, (PPQ // 4) * speed // 6)
                else:
                    bpm = param
                    at(tick, 1, b"\xff\x51\x03" + struct.pack(">I", 60000000 // bpm)[1:])
            elif effect == 0x0B:
                jump = param
            elif effect == 0x0D:
                brk = (param >> 4) * 10 + (param & 15)
            if s and s <= len(samples):
                sample[c] = s
                volume[c] = samples[s - 1].volume
            if effect == 0x0C:
                volume[c] = min(64, param)
            note = period_to_note(period) if period else None
            if note is not None and sample[c]:
                stop(c, tick)
                silenced[c] = None
                end = natural_end(sample[c], period, tick)
                if volume[c]:
                    start(c, sample[c], note, tick, end)
                else:
                    silenced[c] = (sample[c], note, end)
            elif s or effect == 0x0C:
                p = playing[c]
                if p is not None and p[2] is not None and p[2] <= tick:
                    stop(c, tick)
                    p = None
                if p is not None and volume[c] == 0:
                    silenced[c] = (p[3], p[1], p[2])
                    stop(c, tick)
                elif p is not None:
                    express(p[0], volume[c], tick)
                elif volume[c] and silenced[c] is not None:
                    # heard again, if its sample still plays
                    q, silenced[c] = silenced[c], None
                    if q[2] is None or q[2] > tick:
                        start(c, q[0], q[1], tick, q[2])
        tick += ticks_per_row
        seconds += ticks_per_row * 60.0 / (bpm * PPQ)
        if jump is not None:
            pos, row = jump, 0
        elif brk is not None:
            pos, row = pos + 1, min(63, brk)
        else:
            row += 1
            if row >= 64:
                pos, row = pos + 1, 0

    for c in range(4):
        stop(c, tick)
    at(tick, 3, b"\xff\x2f\x00")

    events.sort(key=lambda e: (e[0], e[1]))
    track = bytearray()
    last = 0
    for t, _, payload in events:
        track += var_len(t - last)
        track += payload
        last = t

    header = b"MThd" + struct.pack(">IHHH", 6, 0, 1, PPQ)
    chunk = b"MTrk" + struct.pack(">I", len(track)) + bytes(track)
    if verbose:
        print("  %d events, %.1fs, looping at %.1fs, drums %s"
              % (len(events), seconds, loop,
                 "on MOD channel %d" % drum_ch if drum_ch is not None else
                 "by name" if named else "none"))
        for s in sorted(used):
            if s <= len(samples):
                kind, value, _ = kinds[s - 1]
                print("  %2d %-22s %s" % (s, samples[s - 1].name,
                                          "drum %d" % value if kind == DRUM else
                                          "program %d" % value if kind == PROGRAM
                                          else "left out"))
    return header + chunk, seconds, loop


def convert(data, drums="auto", verbose=False):
    """A module's bytes as (SMF, length in seconds, loop in seconds)."""
    title, samples, order, patterns = read_module(data)
    return build_smf(title, samples, order, patterns, drums, verbose)


def main():
    ap = argparse.ArgumentParser(description="ProTracker MOD to Standard MIDI File")
    ap.add_argument("input")
    ap.add_argument("output")
    ap.add_argument("--drums", default="auto",
                    help="auto (default), a channel number 0-3, or none")
    ap.add_argument("--verbose", action="store_true")
    args = ap.parse_args()

    with open(args.input, "rb") as f:
        data = f.read()
    smf, _, _ = convert(data, args.drums, args.verbose)
    with open(args.output, "wb") as f:
        f.write(smf)
    if args.verbose:
        print("%s -> %s (%d bytes)" % (args.input, args.output, len(smf)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
