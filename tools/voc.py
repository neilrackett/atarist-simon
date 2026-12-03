# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later
"""
voc.py: the game's sound effects and speech, from its Creative Voice
files to what STregone plays on the DMA sound of an STE, a TT or a
Falcon: signed 8-bit mono at 12,517Hz, a rate all three have. Used by
convert.py; docs/data-format.md has the files it writes.

EFFECTS.VOC and SIMON.VOC are each a table of little-endian offsets, its
size the second of them, and at each offset a VOC file of its own: one
block of unsigned 8-bit samples, at 21,739Hz (one speech clip is at
22,222Hz). Entry 0 is the table itself, and several entries can share a
clip.

A clip's length at 12,517Hz is worked out from its own length alone
((n * 12517) // rate, then made even), so SPEECH.IDX is the same whether
or not the samples are converted (--no-speech): a machine with no DMA
sound times each line by it, as the game's scripts wait for its speech.

Resampled through audioop where Python has it (up to 3.12), and by
linear interpolation in Python where it has not, which takes minutes.
"""

import os
import struct
import sys

try:
    import audioop
except ImportError:
    audioop = None

RATE = 12517
SPEECH_MAX = 15 * 1024 * 1024       # the most in one SPEECHn.DAT

# unsigned to signed: the top bit flipped
TO_SIGNED = bytes((i ^ 0x80) for i in range(256))


def clips(path):
    """The file's entries: a list of (offset, rate, samples) or None for
    an entry with no clip, and the file's bytes."""
    with open(path, "rb") as f:
        data = f.read()
    size = struct.unpack_from("<I", data, 4)[0]
    n = size // 4
    offs = struct.unpack_from("<%dI" % n, data, 0)
    out = []
    for i, o in enumerate(offs):
        if (i == 0 and o == 0) or data[o:o + 19] != b"Creative Voice File":
            out.append(None)
            continue
        p = o + struct.unpack_from("<H", data, o + 20)[0]
        rate = None
        parts = []
        while p < len(data) and data[p] != 0:
            kind = data[p]
            blen = data[p + 1] | (data[p + 2] << 8) | (data[p + 3] << 16)
            if kind == 1:
                if data[p + 5] != 0:
                    raise ValueError("%s: entry %d is not 8-bit PCM" % (path, i))
                r = 1000000 // (256 - data[p + 4])
                if rate is not None and r != rate:
                    raise ValueError("%s: entry %d changes rate" % (path, i))
                rate = r
                parts.append((p + 6, blen - 2))
            p += 4 + blen
        if rate is None:
            out.append(None)
            continue
        out.append((o, rate, parts))
    return out, data


def out_length(samples, rate):
    """A clip's length at RATE, even, as the DMA wants."""
    n = (samples * RATE) // rate
    return (n + 1) & ~1


def resample(raw, rate, n):
    """RAW (unsigned, at RATE) to N signed samples at 12,517Hz."""
    signed = raw.translate(TO_SIGNED)
    if audioop is not None:
        out, _ = audioop.ratecv(signed, 1, 1, rate, RATE, None)
    else:
        src = [b - 256 if b > 127 else b for b in signed]
        last = len(src) - 1
        step = (rate << 16) // RATE
        acc = 0
        vals = []
        for _ in range(n):
            j = acc >> 16
            if j >= last:
                vals.append(src[last] if last >= 0 else 0)
            else:
                f = acc & 0xFFFF
                a = src[j]
                vals.append(a + (((src[j + 1] - a) * f) >> 16))
            acc += step
        out = bytes(v & 0xFF for v in vals)
    if len(out) < n:
        out += bytes(n - len(out))
    return out[:n]


def samples_of(entry):
    return sum(length for _, length in entry[2])


def raw_of(data, entry):
    return b"".join(data[p:p + length] for p, length in entry[2])


def effects(src, dst):
    """EFFECTS.VOC to EFFECTS.DAT: a count, an offset and a length a
    clip, then the clips, each at an even offset."""
    entries, data = clips(src)
    n = len(entries)
    pos = 2 + 8 * n
    table = []
    body = bytearray()
    done = {}
    for e in entries:
        if e is None:
            table.append((0, 0))
            continue
        if e[0] not in done:
            length = out_length(samples_of(e), e[1])
            done[e[0]] = (pos + len(body), length)
            body += resample(raw_of(data, e), e[1], length)
        table.append(done[e[0]])
    with open(dst, "wb") as f:
        f.write(struct.pack(">H", n))
        for off, length in table:
            f.write(struct.pack(">II", off, length))
        f.write(body)
    return n, len(done)


def speech(src, out, samples=True):
    """SIMON.VOC to SPEECH.IDX and, with SAMPLES, SPEECH0.DAT and on:
    the index a count, then a file number, a byte of nothing, an offset
    and a length a clip; a clip never crosses two files."""
    entries, data = clips(src)
    n = len(entries)
    index = []
    done = {}
    fileno, pos = 0, 0
    f = None
    if samples:
        f = open(os.path.join(out, "SPEECH0.DAT"), "wb")
    for i, e in enumerate(entries):
        if e is None:
            index.append((0, 0, 0))
            continue
        if e[0] not in done:
            length = out_length(samples_of(e), e[1])
            if pos + length > SPEECH_MAX:
                fileno += 1
                pos = 0
                if f is not None:
                    f.close()
                    f = open(os.path.join(out, "SPEECH%d.DAT" % fileno), "wb")
            done[e[0]] = (fileno, pos, length)
            if f is not None:
                f.write(resample(raw_of(data, e), e[1], length))
            pos += length
            if f is not None and i % 200 == 0 and sys.stdout.isatty():
                sys.stdout.write("\rconvert.py: speech %d of %d" % (i, n))
                sys.stdout.flush()
        index.append(done[e[0]])
    if f is not None:
        f.close()
        if sys.stdout.isatty():
            sys.stdout.write("\r")
    with open(os.path.join(out, "SPEECH.IDX"), "wb") as idx:
        idx.write(struct.pack(">H", n))
        for fn, off, length in index:
            idx.write(struct.pack(">BxII", fn, off, length))
    # files from a longer conversion before
    k = fileno + 1 if samples else 0
    while os.path.exists(os.path.join(out, "SPEECH%d.DAT" % k)):
        os.remove(os.path.join(out, "SPEECH%d.DAT" % k))
        k += 1
    return n, len(done), fileno + 1
