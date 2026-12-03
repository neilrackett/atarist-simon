#!/usr/bin/env python3
# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later
"""
convert.py [--no-speech] SRC OUT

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

3. Converts the sound effects (EFFECTS.VOC to EFFECTS.DAT) and the
   speech (SIMON.VOC to SPEECH.IDX and SPEECH0.DAT..) to signed samples
   at 12,517Hz, for the DMA sound of an STE, a TT or a Falcon
   (tools/voc.py). --no-speech writes only SPEECH.IDX, the clips'
   lengths, which time the speech where it is not heard: about 100MB
   less. Without SIMON.VOC or EFFECTS.VOC that part is left out.

4. Converts the music, the GME's 35 GMF tracks, to STDL's YM2149
   register streams, MUS00.STM to MUS34.STM (tools/gmf.py, through
   STDL's stdlconv in extern/stdl, or beside this script as the
   release's tools.zip has it).

Needs only Python 3's standard library. A file is copied or converted
again only when its source or this script changed, so a second run is
quick.
"""

import hashlib
import os
import shutil
import sys

# its own modules, beside it: python3 -I, as build.sh runs it, leaves
# the script's folder off the path
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gmf  # noqa: E402
import voc  # noqa: E402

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

# the sound, checked by size and SHA-256 where it is there (it is not in
# ScummVM's detection)
SOUNDS = {
    "EFFECTS.VOC": (3516600,
                    "6061ec89ceced509c34776fc53ad229322b17e9e91ac4b618f983a9b7ec92bc2"),
    "SIMON.VOC": (170329792,
                  "2ed91cc60cd7a6bb0d0a30e06d749acefecdcfa724dca871f2ef19de52ebbf48"),
}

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


def stale(outputs, inputs):
    """Whether any of OUTPUTS is missing or older than any of INPUTS."""
    newest = max(os.path.getmtime(p) for p in inputs)
    for p in outputs:
        if not os.path.exists(p) or os.path.getmtime(p) < newest:
            return True
    return False


def sound(src, out, with_speech):
    here = [os.path.abspath(__file__), voc.__file__]
    for name, (size, digest) in SOUNDS.items():
        p = find(src, name)
        if p is None:
            print("convert.py: no %s, so no %s" % (name, "speech" if name == "SIMON.VOC"
                                                     else "sound effects"))
            continue
        if os.path.getsize(p) != size or sha256(p) != digest:
            die("%s is not as STregone was checked against (size or SHA-256): "
                "is the copy damaged?" % name)
        if name == "EFFECTS.VOC":
            dst = os.path.join(out, "EFFECTS.DAT")
            if stale([dst], [p] + here):
                n, k = voc.effects(p, dst)
                print("convert.py: %d sound effects (%d entries) into EFFECTS.DAT" % (k, n))
        else:
            outs = [os.path.join(out, "SPEECH.IDX")]
            if with_speech:
                outs.append(os.path.join(out, "SPEECH0.DAT"))
            # a conversion with speech, then one without, or the reverse
            had = os.path.exists(os.path.join(out, "SPEECH0.DAT"))
            if stale(outs, [p] + here) or had != with_speech:
                n, k, files = voc.speech(p, out, with_speech)
                if with_speech:
                    print("convert.py: %d speech clips (%d entries) into SPEECH.IDX and "
                          "%d SPEECHn.DAT" % (k, n, files))
                else:
                    print("convert.py: %d speech clips' lengths (%d entries) into "
                          "SPEECH.IDX, no speech" % (k, n))


def music(gme, out):
    here = [os.path.abspath(__file__), gmf.__file__,
            os.path.join(gmf.stdlconv_dir(), "stdlconv.py")]
    outs = [os.path.join(out, "MUS%02d.STM" % n) for n in range(gmf.TRACKS)]
    if not stale(outs, [gme] + here):
        return
    with open(gme, "rb") as f:
        data = f.read()
    size = 0
    for n, track in enumerate(gmf.tracks(data)):
        stm, frames = gmf.stm(track)
        with open(outs[n], "wb") as f:
            f.write(stm)
        size += len(stm)
    print("convert.py: %d music tracks into MUS00.STM-MUS%02d.STM, %dK"
          % (gmf.TRACKS, gmf.TRACKS - 1, size // 1024))


def main(argv):
    args = argv[1:]
    with_speech = "--no-speech" not in args
    args = [a for a in args if a != "--no-speech"]
    if len(args) != 2 or any(a.startswith("-") for a in args):
        sys.stderr.write(__doc__)
        return 2
    src, out = args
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
    sound(src, out, with_speech)
    music(paths["SIMON.GME"], out)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
