# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later
# Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
# ScummVM Team, GPL-3.0-or-later: decrunch() is AGOSEngine::decrunchFile.
"""
amiga.py: the Amiga version's files, for convert.py.

read_adf(path) reads the files of an Amiga disk image (an ADF, 880K,
the Original File System or the Fast File System), checking each
block's checksum. files(src) gives the files of a folder of disk
images, or of a folder the files were copied into. decrunch(data)
unpacks a file the game packed (its .pkd pictures and its tunes).

Needs only Python 3's standard library.
"""

import hashlib
import os
import struct

BLOCK = 512
BLOCKS = 1760              # a double-density disk: 880K
ROOT = 880


class AdfError(Exception):
    pass


def _long(b, off):
    return struct.unpack_from(">I", b, off)[0]


def _slong(b, off):
    return struct.unpack_from(">i", b, off)[0]


def _checked(disk, n, name):
    """Block N of DISK, its checksum (every long summed to 0) checked."""
    if not 0 < n < BLOCKS:
        raise AdfError("%s: block %d is off the disk" % (name, n))
    b = disk[n * BLOCK:(n + 1) * BLOCK]
    if sum(struct.unpack(">128I", b)) & 0xFFFFFFFF:
        raise AdfError("%s: block %d's checksum is wrong" % (name, n))
    return b


def _name(b):
    return b[433:433 + b[432]].decode("latin-1")


def read_adf(path):
    """The files in the root of the disk image PATH: {name: bytes}."""
    with open(path, "rb") as f:
        disk = f.read()
    label = os.path.basename(path)
    if len(disk) != BLOCKS * BLOCK or disk[:3] != b"DOS":
        raise AdfError("%s is not an 880K Amiga disk image" % label)
    ffs = disk[3] & 1
    root = _checked(disk, ROOT, label)
    if _long(root, 0) != 2 or _slong(root, 508) != 1:
        raise AdfError("%s: no root directory" % label)
    out = {}
    for slot in range(72):
        n = _long(root, 24 + slot * 4)
        while n:
            h = _checked(disk, n, label)
            if _slong(h, 508) == -3:                # a file
                name = _name(h)
                out[name] = _file(disk, h, ffs, "%s: %s" % (label, name))
            n = _long(h, 496)                       # the next in the hash chain
    return out


def _file(disk, h, ffs, label):
    size = _long(h, 324)
    keys = []
    block = h
    while True:                                     # the data blocks, from the
        count = _long(block, 8)                     # header and its extensions
        keys += [_long(block, 24 + (71 - i) * 4) for i in range(count)]
        ext = _long(block, 504)
        if not ext:
            break
        block = _checked(disk, ext, label)
    data = bytearray()
    for k in keys:
        if ffs:
            data += disk[k * BLOCK:(k + 1) * BLOCK]
        else:
            b = _checked(disk, k, label)
            data += b[24:24 + _long(b, 12)]
    if len(data) < size:
        raise AdfError("%s: %d bytes of %d" % (label, len(data), size))
    return bytes(data[:size])


def is_source(src):
    """Whether the folder SRC holds the Amiga version: disk images, or
    the files copied off them."""
    names = [f.lower() for f in os.listdir(src)]
    return any(f.endswith(".adf") for f in names) or "gameamiga" in names


def files(src, prefer=()):
    """{name in lower case: bytes}: every disk image's files in SRC, or
    the files copied into it. A file on two disks, in either case, must
    be the same on both, unless one copy's SHA-256 is in PREFER: that
    one is kept (a set of disks may carry a file patched since)."""
    images = sorted(f for f in os.listdir(src) if f.lower().endswith(".adf"))
    out = {}

    def add(name, data):
        name = name.lower()
        if name in out and out[name] != data:
            if hashlib.sha256(data).hexdigest() in prefer:
                out[name] = data
            elif hashlib.sha256(out[name]).hexdigest() not in prefer:
                raise AdfError("%s differs between two disks" % name)
            return
        out[name] = data

    if images:
        for f in images:
            for name, data in read_adf(os.path.join(src, f)).items():
                add(name, data)
    else:
        for f in os.listdir(src):
            p = os.path.join(src, f)
            if os.path.isfile(p):
                with open(p, "rb") as fh:
                    add(f, fh.read())
    return out


def decrunch(src):
    """SRC unpacked: its last long is the unpacked size, and the bits
    are read backwards from the long before it, the data written from
    the end. As ScummVM's decrunchFile."""
    s = len(src) - 4
    destlen = _long(src, s)
    dst = bytearray(destlen)
    d = destlen
    s -= 4
    bb = x = _long(src, s)
    bits = 0
    while True:
        x >>= 1
        bits += 1
        if not x:
            break
    bits -= 1

    def bit():
        nonlocal s, bb, bits
        if bits == 0:
            s -= 4
            if s < 0:
                raise ValueError("decrunch: ran out of data")
            bb = _long(src, s)
            bits = 32
        bits -= 1
        v = bb & 1
        bb >>= 1
        return v

    def getbits(n):
        v = 0
        for _ in range(n):
            v = (v << 1) | bit()
        return v

    while d > 0:
        if bit():
            x = getbits(2)
            if x == 0:
                literal, x, y = False, 9, 2
            elif x == 1:
                literal, x, y = False, 10, 3
            elif x == 2:
                literal, x, y = False, 12, getbits(8)
            else:
                literal, x, y = True, 8, 8
        elif bit():
            literal, x, y = False, 8, 1
        else:
            literal, x, y = True, 3, 0
        if literal:
            y += getbits(x)
            if y + 1 > d:
                raise ValueError("decrunch: overflow")
            for _ in range(y + 1):
                d -= 1
                dst[d] = getbits(8)
        else:
            if y + 1 > d:
                raise ValueError("decrunch: overflow")
            off = getbits(x)
            if d + off > destlen:
                raise ValueError("decrunch: offset overflow")
            for _ in range(y + 1):
                d -= 1
                dst[d] = dst[d + off]
    return bytes(dst)
