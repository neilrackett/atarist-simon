#!/usr/bin/env python3
# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later
"""
convert.py SRC OUT

Makes STregone's DATA folder (OUT, usually dist/DATA) from the game's
own files in SRC (usually tmp/Simon1): the DOS CD version of Simon the
Sorcerer, copied from your own CD.

1. Checks that SRC holds a version STregone plays: the files ScummVM
   identifies the game by are compared by the MD5 of their first 5000
   bytes, as its detection table does, and then by size and SHA-256.
   Names are found whatever their case.
2. Copies the files the engine reads as they are: SIMON.GME (the zones,
   music, text and tables), GAMEPC, ICON.DAT, TBLLIST and STRIPPED.TXT.
   Their scripts and pictures are big-endian already, which suits a
   68000; only the GME's index is little-endian, and the engine swaps
   it when it loads it.

Music (the GME's GMF tracks to STDL's YM streams), sound effects and
speech (EFFECTS.VOC and SIMON.VOC to signed samples at a DMA rate) are
converted by later steps of this script, still to come.

Needs only Python 3's standard library. A file is copied again only when
its size or time differs, so a second run is quick.
"""

import hashlib
import os
import shutil
import sys

# ScummVM's detection (engines/agos/detection_tables.h): the MD5 of each
# file's first 5000 bytes, and what STregone has been checked against in
# full. One version for now: the English DOS CD, ScummVM's "Infocom CD".
VERSIONS = [
    {
        "name": "Simon the Sorcerer, English DOS CD (ScummVM's \"Infocom CD\")",
        "files": {
            "GAMEPC": ("c0b948b6821d2140f8b977144f21027a", 29185,
                       "82118800d61fb864ad484b66025f92d3d72332e86a0f9fbe7af5244e246ccb2e"),
            "ICON.DAT": ("22107c24dfb31b66ac503c28a6e20b19", 14361,
                         "91ee65f54e4b3c2db3d2ddba7f67c620db5abc8f9a4c1776f510d72cf07089c5"),
            "SIMON.GME": ("64f73e94639b63af846ac4a8a94a23d8", 6903345,
                          "ff9b6a11d86d3a69aadcb6cb35373e8d40111fcc24ca9d499929961871fe968e"),
            "STRIPPED.TXT": ("f3b27a3fbb45dcd323a48159496e45e8", 252,
                             "1144f845330f4fac726d8cb29219da8830b998ebfbc0df23b5565b60d2e75653"),
            "TBLLIST": ("d198a80de2c59e4a0cd24b98814849e8", 711,
                        "f5b444184eaed239c852ac4ca5b1438a1c077e4cd1efe92469d6bc55816236c0"),
        },
    },
]

# what the engine reads, copied as it is
COPIED = ["SIMON.GME", "GAMEPC", "ICON.DAT", "TBLLIST", "STRIPPED.TXT"]


def die(msg):
    sys.stderr.write("convert.py: %s\n" % msg)
    sys.exit(1)


def find(src, name):
    """SRC's file called NAME in any case, or None."""
    want = name.lower()
    for f in os.listdir(src):
        if f.lower() == want and os.path.isfile(os.path.join(src, f)):
            return os.path.join(src, f)
    return None


def md5_head(path):
    with open(path, "rb") as f:
        return hashlib.md5(f.read(5000)).hexdigest()


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def identify(src):
    """The version SRC holds, or a message saying why none."""
    paths = {}
    for name in VERSIONS[0]["files"]:
        p = find(src, name)
        if p is None:
            die("no %s in %s: copy the game's files from its CD there" % (name, src))
        paths[name] = p
    for v in VERSIONS:
        if all(md5_head(paths[n]) == want[0] for n, want in v["files"].items()):
            for n, (_, size, digest) in v["files"].items():
                if os.path.getsize(paths[n]) != size or sha256(paths[n]) != digest:
                    die("%s is %s's, but not as STregone was checked against "
                        "(size or SHA-256): is the copy damaged?" % (n, v["name"]))
            return v, paths
    die("the files in %s are not a version STregone plays (it plays %s)"
        % (src, "; ".join(v["name"] for v in VERSIONS)))


def copy(path, out, name):
    dst = os.path.join(out, name)
    st = os.stat(path)
    if os.path.exists(dst):
        dt = os.stat(dst)
        if dt.st_size == st.st_size and int(dt.st_mtime) == int(st.st_mtime):
            return False
    shutil.copyfile(path, dst)
    shutil.copystat(path, dst)
    return True


def main(argv):
    if len(argv) != 3:
        sys.stderr.write(__doc__)
        return 2
    src, out = argv[1], argv[2]
    if not os.path.isdir(src):
        die("no folder %s" % src)
    version, paths = identify(src)
    print("convert.py: %s" % version["name"])

    os.makedirs(out, exist_ok=True)
    copied = 0
    for name in COPIED:
        p = paths.get(name) or find(src, name)
        if p is None:
            die("no %s in %s" % (name, src))
        copied += copy(p, out, name)
    print("convert.py: %d of %d files copied into %s" % (copied, len(COPIED), out))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
