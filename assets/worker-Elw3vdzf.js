var e=`# Copyright (C) 2026 Neil Rackett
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
`,t=`#!/usr/bin/env python3
# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later
"""
convert.py [--no-speech] SRC OUT

Makes Simon's DATA folder (OUT, usually dist/DATA) from the game's
own files in SRC: the DOS CD version of Simon the Sorcerer, copied from
your own CD (usually tmp/Simon1), into OUT/DOSCD; the Amiga OCS
version, the images of your own nine floppy disks or the files copied
off them (usually tmp/amiga), into OUT/OCS; or the CD's demo, the zip
ScummVM's demos page has for DOS or for the Acorn, as it is or
unpacked (usually tmp/demo), into OUT/DEMO.

The DOS CD, and its demo:

1. Checks that SRC holds a version Simon plays: the files ScummVM
   identifies the game by are compared by the MD5 of their first 5000
   bytes, as its detection table does, and then by size and SHA-256.
   Names are found whatever their case, in SRC or a folder in it, and
   by the Acorn's names too (DATA for SIMON.GME, GAMEBASE for GAMEPC,
   ICONDATA, STRIPPED, EFFECTS and SIMON). A zip, SRC itself or one in
   SRC where SRC has no SIMON.GME, is unpacked first.
2. Copies the files the engine reads as they are: SIMON.GME (the zones,
   music, text and tables), GAMEPC, ICON.DAT, TBLLIST and STRIPPED.TXT.
   Their scripts and pictures are big-endian already, which suits a
   68000; only the GME's index is little-endian, and the engine swaps
   it when it loads it. And MT_FM.IBK where there is one (the CD's and
   the demo's differ): the game's AdLib instruments, for its music on
   MD/SideBlaster's OPL.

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

The Amiga OCS version (English, 32 colours, text and no speech):

1. Checks it as ScummVM's detection does, and then by size and
   SHA-256, as for the CD.
2. Copies its game file as GAMEPC, ICON.PKD as ICON.DAT, TBLLIST,
   STRIPPED.TXT and the TABLESnn and TEXTnn files, and unpacks its
   pictures and scripts, NNNT.PKD to NNNT.VGA (tools/amiga.py).
3. Unpacks its music, the ProTracker modules NNtune, as MUS00.MOD and
   on, numbered as the game plays them, for a machine with DMA sound to
   play as they are; and converts each to a YM2149 register stream,
   MUS00.STM and on, for a plain ST (tools/mod2smf.py, then STDL's
   stdlconv as for the CD).

Needs only Python 3's standard library. A file is copied or converted
again only when its source or this script changed, so a second run is
quick.
"""

import hashlib
import os
import shutil
import sys
import tempfile
import zipfile

# its own modules, beside it: python3 -I, as build.sh runs it, leaves
# the script's folder off the path
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import amiga  # noqa: E402
import gmf  # noqa: E402
import mod2smf  # noqa: E402
import voc  # noqa: E402

# ScummVM's detection (engines/agos/detection_tables.h): the MD5 of each
# file's first 5000 bytes, and what Simon has been checked against in
# full, with its sound (which is not in the detection), and the folder
# in OUT it goes to. SIMON.GME may be one of several.
VERSIONS = [
    {
        "name": "Simon the Sorcerer, English DOS CD (ScummVM's \\"Infocom CD\\")",
        "folder": "DOSCD",
        "files": {
            "GAMEPC": ("c0b948b6821d2140f8b977144f21027a", 29185,
                       "82118800d61fb864ad484b66025f92d3d72332e86a0f9fbe7af5244e246ccb2e"),
            "ICON.DAT": ("22107c24dfb31b66ac503c28a6e20b19", 14361,
                         "91ee65f54e4b3c2db3d2ddba7f67c620db5abc8f9a4c1776f510d72cf07089c5"),
            "SIMON.GME": [("64f73e94639b63af846ac4a8a94a23d8", 6903345,
                           "ff9b6a11d86d3a69aadcb6cb35373e8d40111fcc24ca9d499929961871fe968e")],
            "STRIPPED.TXT": ("f3b27a3fbb45dcd323a48159496e45e8", 252,
                             "1144f845330f4fac726d8cb29219da8830b998ebfbc0df23b5565b60d2e75653"),
            "TBLLIST": ("d198a80de2c59e4a0cd24b98814849e8", 711,
                        "f5b444184eaed239c852ac4ca5b1438a1c077e4cd1efe92469d6bc55816236c0"),
        },
        "sounds": {
            "EFFECTS.VOC": (3516600,
                            "6061ec89ceced509c34776fc53ad229322b17e9e91ac4b618f983a9b7ec92bc2"),
            "SIMON.VOC": (170329792,
                          "2ed91cc60cd7a6bb0d0a30e06d749acefecdcfa724dca871f2ef19de52ebbf48"),
        },
    },
    {
        # the DOS CD demo and the Acorn's (its files the DOS demo's, with
        # the Acorn's names); the Zork Anthology's has a SIMON.GME of its
        # own, zone 123's script another
        "name": "Simon the Sorcerer, English CD demo (ScummVM's DOS or Acorn \\"CD Demo\\")",
        "folder": "DEMO",
        "files": {
            "GAMEPC": ("425c7d1957699d35abca7e12a08c7422", 30879,
                       "72ec658efc00c70cf89c07b4d7af8a5c6c8f2a77ea6bef22beca9ba3b14e1bf8"),
            "ICON.DAT": ("22107c24dfb31b66ac503c28a6e20b19", 14361,
                         "91ee65f54e4b3c2db3d2ddba7f67c620db5abc8f9a4c1776f510d72cf07089c5"),
            "SIMON.GME": [("b4a7526ced425ba8ad0d548d0ec69900", 1237886,
                           "fc092db7bbbd08541104f4492f812d1512478a56261ad018a11303c45413418c"),
                          ("a8c91fe4f316b3e047d6782811eb1b70", 1236298,
                           "1556661d51b70da9f968229be6024c12f1cfc59405502bc4c6773b6544c50ac7")],
            "STRIPPED.TXT": ("d9de7542612d9f4e0819ad0df5eac56b", 252,
                             "f4201669d68bfece1212829d53ee77d978c3435c10e8bfebf350ee053a9e69aa"),
            "TBLLIST": ("d198a80de2c59e4a0cd24b98814849e8", 711,
                        "f5b444184eaed239c852ac4ca5b1438a1c077e4cd1efe92469d6bc55816236c0"),
        },
        "sounds": {
            "EFFECTS.VOC": (489177,
                            "018f1d4b5fbb9b8a2c708529fd72b0d18e320299a50709b1af10f2a1534a7971"),
            "SIMON.VOC": (34687810,
                          "510e50710203b3fccf61bf7f6ca91cb60a5fbfbf683c9520625113de30f55476"),
        },
    },
]

# what each of the CD's files may be called: its own name, then the
# Acorn CD's
NAMES = {
    "SIMON.GME": ("SIMON.GME", "DATA"),
    "GAMEPC": ("GAMEPC", "GAMEBASE"),
    "ICON.DAT": ("ICON.DAT", "ICONDATA"),
    "STRIPPED.TXT": ("STRIPPED.TXT", "STRIPPED"),
    "TBLLIST": ("TBLLIST",),
    "EFFECTS.VOC": ("EFFECTS.VOC", "EFFECTS"),
    "SIMON.VOC": ("SIMON.VOC", "SIMON"),
}

# the Amiga OCS version, as ScummVM's detection has it ("OCS Floppy"),
# its names in lower case
OCS = {
    "name": "Simon the Sorcerer, English Amiga OCS floppy (ScummVM's \\"OCS Floppy\\")",
    "files": {
        "gameamiga": ("bb94a688e247695d912cce9d0173d73a", 37991,
                      "1f94511c89b070621969cf318aa1078a0d13a84b74718d2dcee582d78dca48f3"),
        "icon.pkd": ("565ef7a98dcc21ef526a2bb10b6f42ed", 18979,
                     "3d0de6652b70fbd0f6cf8df98ce7c46a18ee532150927da5bcd26bb2bc494648"),
        "stripped.txt": ("f5fc67db3b8c5283cda51c43b98a74f8", 243,
                         "ce8f28dbfcd9fd83410d0c28dd2c9b920ed5c9ef60215939c7ab2b2c0901e607"),
        "tbllist": ("f9d5bf2ce09f82289c791c3ca26e1e4b", 696,
                    "98b3e8cc048608b8c60e12a32d63f07f54dca1d5fedee19bafa5db7e39ae9b82"),
    },
    # where a set of disks has a file twice, and the two differ, the
    # original's SHA-256: a copy of TABLES05 patched past the game's copy
    # protection, which the engine passes as ScummVM does (o_freezeZones)
    "originals": {
        "744c83eb00f3117c705cc837b8a14146557cde07329caac9792629c678c600e8",
    },
}

# what the engine reads, copied as it is
COPIED = ["SIMON.GME", "GAMEPC", "ICON.DAT", "TBLLIST", "STRIPPED.TXT"]

# the AdLib driver's instruments, copied where they are: "IBK", $1A, and
# 128 instruments of 16 bytes, then their names
IBK = "MT_FM.IBK"
IBK_SIZE = 3204


def die(msg):
    sys.stderr.write("convert.py: %s\\n" % msg)
    sys.exit(1)


def find(src, name):
    """SRC's file called NAME, or one of the names NAMES gives it, in any
    case: in SRC itself first, then in its folders, or None."""
    for want in NAMES.get(name, (name,)):
        want = want.lower()
        for top, dirs, files in os.walk(src):
            dirs.sort()
            for f in sorted(files):
                if f.lower() == want:
                    return os.path.join(top, f)
    return None


def head(path):
    with open(path, "rb") as f:
        return f.read(5000)


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def choices(want):
    """The (MD5, size, SHA-256) a file may be: one, or a list of them."""
    return want if isinstance(want, list) else [want]


def is_version(v, first):
    """Whether the files are V's, as ScummVM's detection tells: by the
    MD5 of their first 5000 bytes, FIRST(name)."""
    return all(hashlib.md5(first(n)).hexdigest() in [c[0] for c in choices(want)]
               for n, want in v["files"].items())


def check(v, size, digest):
    """V's files each the size and SHA-256 it should be, SIZE(name) and
    DIGEST(name), or a message saying which is not."""
    for n, want in v["files"].items():
        if (size(n), digest(n)) not in [(c[1], c[2]) for c in choices(want)]:
            die("%s is %s's, but not as Simon was checked against "
                "(size or SHA-256): is the copy damaged?" % (n, v["name"]))


def identify(src):
    """The version SRC holds, or a message saying why none."""
    paths = {}
    for name in VERSIONS[0]["files"]:
        p = find(src, name)
        if p is None:
            die("no %s in %s: Simon wants the DOS CD's files, the Amiga's disk "
                "images or the CD demo's zip" % (name, src))
        paths[name] = p
    for v in VERSIONS:
        if is_version(v, lambda n: head(paths[n])):
            check(v, lambda n: os.path.getsize(paths[n]), lambda n: sha256(paths[n]))
            return v, paths
    die("the files in %s are not a version Simon plays (it plays %s)"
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


def sound(v, src, out, with_speech):
    here = [os.path.abspath(__file__), voc.__file__]
    for name, (size, digest) in v["sounds"].items():
        p = find(src, name)
        if p is None:
            print("convert.py: no %s, so no %s" % (name, "speech" if name == "SIMON.VOC"
                                                     else "sound effects"))
            continue
        if os.path.getsize(p) != size or sha256(p) != digest:
            die("%s is not as Simon was checked against (size or SHA-256): "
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


def instruments(src, out):
    p = find(src, IBK)
    if p is None:
        print("convert.py: no %s, so no music on the OPL" % IBK)
        return
    with open(p, "rb") as f:
        head = f.read(4)
    if head != b"IBK\\x1a" or os.path.getsize(p) != IBK_SIZE:
        die("%s is not an instrument bank as Simon was checked against: "
            "is the copy damaged?" % IBK)
    copy(p, out, IBK)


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
        stm = gmf.stm(track)
        with open(outs[n], "wb") as f:
            f.write(stm)
        size += len(stm)
    print("convert.py: %d music tracks into MUS00.STM-MUS%02d.STM, %dK"
          % (gmf.TRACKS, gmf.TRACKS - 1, size // 1024))


def ocs_name(name):
    """What the engine calls the Amiga file NAME (in lower case), and
    whether it is to be unpacked; None for a file it does not read."""
    fixed = {"gameamiga": "GAMEPC", "icon.pkd": "ICON.DAT",
             "stripped.txt": "STRIPPED.TXT", "tbllist": "TBLLIST"}
    if name in fixed:
        return fixed[name], False
    base, _, ext = name.partition(".")
    if ext == "pkd" and len(base) == 4 and base.isdigit():
        return base + ".VGA", True
    for prefix in ("tables", "text"):
        if name.startswith(prefix) and name[len(prefix):].isdigit() and not ext:
            return name.upper(), False
    return None


def ocs(src, out):
    """The Amiga OCS version in SRC, into OUT/OCS."""
    here = [os.path.abspath(__file__), amiga.__file__]
    try:
        files = amiga.files(src, OCS["originals"])
    except amiga.AdfError as e:
        die(str(e))
    for n in OCS["files"]:
        if n not in files:
            die("no %s in %s: put the images of the Amiga version's nine disks there, "
                "or the files on them" % (n, src))
    if not is_version(OCS, lambda n: files[n][:5000]):
        die("the files in %s are not a version Simon plays" % src)
    check(OCS, lambda n: len(files[n]), lambda n: hashlib.sha256(files[n]).hexdigest())
    print("convert.py: %s" % OCS["name"])
    out = os.path.join(out, "OCS")
    os.makedirs(out, exist_ok=True)
    wanted = {}
    for n in sorted(files):
        m = ocs_name(n)
        if m is not None:
            wanted[n] = m
    inputs = [os.path.join(src, f) for f in os.listdir(src)] + here
    outs = [os.path.join(out, m[0]) for m in wanted.values()]
    if stale(outs, inputs):
        unpacked = 0
        for n, (name, packed) in wanted.items():
            data = files[n]
            if packed:
                try:
                    data = amiga.decrunch(data)
                except ValueError as e:
                    die("%s: %s" % (n, e))
                unpacked += 1
            with open(os.path.join(out, name), "wb") as f:
                f.write(data)
        print("convert.py: %d files into %s, %d of them unpacked"
              % (len(wanted), out, unpacked))
    else:
        print("convert.py: %d files in %s, as they were" % (len(outs), out))
    ocs_music(files, out, inputs)
    return 0


def ocs_music(files, out, inputs):
    """The Amiga's tunes, NNtune (ProTracker modules, packed), as
    MUSnn.MOD, unpacked, and MUSnn.STM in OUT: AGOS plays tune NN by its
    number (playModule)."""
    here = [mod2smf.__file__, gmf.__file__,
            os.path.join(gmf.stdlconv_dir(), "stdlconv.py")]
    tunes = {}
    for n in files:
        if n.endswith("tune") and n[:-4].isdigit():
            tunes[int(n[:-4])] = n
    outs = [os.path.join(out, "MUS%02d.%s" % (k, x)) for k in tunes
            for x in ("MOD", "STM")]
    if not stale(outs, inputs + here):
        return
    size = mods = 0
    for k, n in sorted(tunes.items()):
        mod = amiga.decrunch(files[n])
        try:
            smf, seconds, loop = mod2smf.convert(mod)
        except ValueError as e:
            die("%s: %s" % (n, e))
        stm = gmf.smf_to_stm(smf, seconds, loop)
        with open(os.path.join(out, "MUS%02d.MOD" % k), "wb") as f:
            f.write(mod)
        with open(os.path.join(out, "MUS%02d.STM" % k), "wb") as f:
            f.write(stm)
        size += len(stm)
        mods += len(mod)
    print("convert.py: %d tunes into MUSnn.MOD, %dK, and MUSnn.STM, %dK"
          % (len(tunes), mods // 1024, size // 1024))


def main(argv):
    args = argv[1:]
    with_speech = "--no-speech" not in args
    args = [a for a in args if a != "--no-speech"]
    if len(args) != 2 or any(a.startswith("-") for a in args):
        sys.stderr.write(__doc__)
        return 2
    src, out = args
    if os.path.isfile(src) and zipfile.is_zipfile(src):
        with tempfile.TemporaryDirectory() as tmp:
            return cd(unzip(src, tmp), out, with_speech)
    if not os.path.isdir(src):
        die("no folder %s" % src)
    if amiga.is_source(src):
        return ocs(src, out)
    if find(src, "SIMON.GME") is None:
        # a folder with the demo's zip in it, as it was downloaded
        for f in sorted(os.listdir(src)):
            z = os.path.join(src, f)
            if f.lower().endswith(".zip") and zipfile.is_zipfile(z):
                with tempfile.TemporaryDirectory() as tmp:
                    return cd(unzip(z, tmp), out, with_speech)
    return cd(src, out, with_speech)


def unzip(path, tmp):
    """The zip PATH's files, unpacked into TMP, each dated as the zip is,
    so that a second run finds what it made from them up to date; TMP."""
    when = os.path.getmtime(path)
    with zipfile.ZipFile(path) as z:
        # zipfile keeps each name inside TMP, whatever the zip says
        z.extractall(tmp)
    for top, _, files in os.walk(tmp):
        for f in files:
            os.utime(os.path.join(top, f), (when, when))
    return tmp


def cd(src, out, with_speech):
    """The DOS CD, or its demo, in SRC, into OUT/DOSCD or OUT/DEMO."""
    version, paths = identify(src)
    print("convert.py: %s" % version["name"])
    out = os.path.join(out, version["folder"])

    os.makedirs(out, exist_ok=True)
    copied = 0
    for name in COPIED:
        p = paths.get(name) or find(src, name)
        if p is None:
            die("no %s in %s" % (name, src))
        copied += copy(p, out, name)
    print("convert.py: %d of %d files copied into %s" % (copied, len(COPIED), out))
    instruments(src, out)
    sound(version, src, out, with_speech)
    music(paths["SIMON.GME"], out)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
`,n=`#!/usr/bin/env python3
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
`,r=`#!/usr/bin/env python3
# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later
"""
hatari_profile.py PROFILE [N]

The N functions (30 if not given) that took the most cycles in a profile
Hatari's debugger saved (\`profile save PATH\`): each one's own cycles and
share, and its cycles with what it called. tests/profile.txt makes one;
docs/testing.md says how.

Read from the profile's callee lines, which sum each call's cycles: code
a function reaches without a call (inlined, or a jump) counts as its
caller's.
"""

import re
import sys


def main(argv):
    if len(argv) not in (2, 3):
        sys.stderr.write(__doc__)
        return 2
    top = int(argv[2]) if len(argv) == 3 else 30
    own, total = {}, {}
    hz = 8021247
    call = re.compile(r"= (\\d+) s (\\d+)/(\\d+)/(\\d+) (\\d+)/(\\d+)/(\\d+)")
    with open(argv[1]) as f:
        for line in f:
            if line.startswith("Cycles/second:"):
                hz = int(line.split()[1])
            if not line.startswith("0x"):
                continue
            name = line.rstrip().split(", ")[-1]
            for m in call.finditer(line):
                total[name] = total.get(name, 0) + int(m.group(4))
                own[name] = own.get(name, 0) + int(m.group(7))
    cycles = sum(own.values())
    if cycles == 0:
        sys.stderr.write("hatari_profile.py: no calls in %s\\n" % argv[1])
        return 1
    print("%d cycles, %.1fs at %dHz" % (cycles, cycles / hz, hz))
    for name, c in sorted(own.items(), key=lambda kv: -kv[1])[:top]:
        print("%-28s %6.2f%% %12d own %12d with calls"
              % (name, 100.0 * c / cycles, c, total[name]))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
`,i=`#!/usr/bin/env python3
# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later
"""
lab.py: writes src/lab.h, the CIELAB of each of the STE's 4096 colours
and of a plain ST's 512, for the ST's quantiser (src/quant.c) to compare
colours as the eye does without floating point: L* times 2, a* and b*
plus 128, a byte each.

  tools/lab.py > src/lab.h
"""


def lin(c, top):
    """a channel, 0 to top (an STE's 15, a plain ST's 7), as linear
    light"""
    c = c / top
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def lab(r, g, b, top):
    """sRGB (D65) to CIELAB"""
    r, g, b = lin(r, top), lin(g, top), lin(b, top)
    x = (0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047
    y = 0.2126 * r + 0.7152 * g + 0.0722 * b
    z = (0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883

    def f(t):
        return t ** (1 / 3) if t > 0.008856 else 7.787 * t + 16 / 116

    return 116 * f(y) - 16, 500 * (f(x) - f(y)), 200 * (f(y) - f(z))


def clamp(v):
    return max(0, min(255, round(v)))


def table(name, bits):
    """the CIELAB of every colour of BITS bits a channel"""
    n = 1 << (bits * 3)
    top = (1 << bits) - 1
    print("static const byte %s[%d][3] = {" % (name, n))
    row = []
    for c in range(n):
        L, a, b = lab((c >> bits * 2) & top, (c >> bits) & top, c & top, top)
        row.append("{%d,%d,%d}" % (clamp(L * 2), clamp(a + 128), clamp(b + 128)))
        if len(row) == 8:
            print("    " + ",".join(row) + ",")
            row = []
    print("};")
    print()


def main():
    print("/*")
    print(" * Copyright (C) 2026 Neil Rackett")
    print(" * SPDX-License-Identifier: GPL-3.0-or-later")
    print(" */")
    print()
    print("/*")
    print(" * lab.h: written by tools/lab.py; do not edit. The CIELAB of each")
    print(" * of the STE's 4096 colours, 0xRGB, and of a plain ST's 512, its")
    print(" * channels 3 bits each: L* times 2, a* + 128, b* + 128.")
    print(" */")
    print()
    print("#ifndef SIMON_LAB_H")
    print("#define SIMON_LAB_H")
    print()
    table("lab4096", 4)
    table("lab512", 3)
    print("#endif /* SIMON_LAB_H */")


if __name__ == "__main__":
    main()
`,a=`#!/usr/bin/env python3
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
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gmf  # noqa: E402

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
CHORD = re.compile(r"^(maj|min|sus|dim|aug|dom)\\d*$|^\\d+(st|sr|nd|rd|th)$|"
                   r"^b?fifth$|^(r|\\d+)-?\\d*bas")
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
    __slots__ = ("name", "length", "volume", "repeat_len")

    def loops(self):
        return self.repeat_len > 2


def read_module(data):
    if len(data) < 1084:
        raise ValueError("too short to be a module")
    tag = data[1080:1084]
    if tag not in (b"M.K.", b"M!K!", b"4CHN", b"FLT4", b"M&K!"):
        raise ValueError("not a 4-channel ProTracker module (tag %r)" % tag)

    title = data[0:20].split(b"\\0")[0].decode("latin-1", "replace")
    samples = []
    off = 20
    for _ in range(31):
        s = Sample()
        s.name = data[off:off + 22].split(b"\\0")[0].decode("latin-1", "replace")
        s.length = struct.unpack(">H", data[off + 22:off + 24])[0] * 2
        s.volume = min(64, data[off + 25])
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
        if program[c] != value:
            program[c] = value
            at(t, 1, bytes([0xC0 | c, value]))
        express(c, volume[c], t)
        at(t, 2, bytes([0x90 | c, note, 127]))
        playing[c] = [c, note, end, s]

    def express(ch, vol, t):
        v = curve(vol)
        if ch != DRUM_CH and expression[ch] != v:
            expression[ch] = v
            at(t, 1, bytes([0xB0 | ch, 11, v]))

    def tempo(t):
        at(t, 1, b"\\xff\\x51\\x03" + struct.pack(">I", 60000000 // bpm)[1:])

    tempo(0)
    if title:
        t = title.encode("latin-1", "replace")[:127]
        at(0, 1, b"\\xff\\x03" + bytes([len(t)]) + t)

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
                    tempo(tick)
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
    at(tick, 3, b"\\xff\\x2f\\x00")

    events.sort(key=lambda e: (e[0], e[1]))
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
    return gmf.smf([(t, payload) for t, _, payload in events], PPQ), seconds, loop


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
`,o=`# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later
"""
voc.py: the game's sound effects and speech, from its Creative Voice
files to what Simon plays on the DMA sound of an STE, a TT or a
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

Resampled by linear interpolation in Python's integers, the same on
every Python and in Pyodide (the web converter), so each makes the same
files: about 35 seconds for the CD's speech on a Mac. audioop's ratecv,
which Python had up to 3.12, rounds its own way, and took 3.
"""

import os
import struct
import sys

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
    src = [b - 256 if b > 127 else b for b in raw.translate(TO_SIGNED)]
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
    return bytes(v & 0xFF for v in vals)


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
                sys.stdout.write("\\rconvert.py: speech %d of %d" % (i, n))
                sys.stdout.flush()
        index.append(done[e[0]])
    if f is not None:
        f.close()
        if sys.stdout.isatty():
            sys.stdout.write("\\r")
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
`,s=`#!/usr/bin/env python3
# STDL - Planar Display Library for Atari ST
# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: LGPL-2.1-or-later
"""
stdlconv - host-side asset converter for STDL.

Subcommands:

  bmp16 IN OUT [--colors N] [--st-palette] [--keycolor RRGGBB]
      Quantise any image Pillow can read to an indexed 4bpp BMP
      (loadable by STDL_LoadBMP on the ST). --st-palette snaps
      colours to the ST's 3-bit grid; --keycolor keeps that exact
      colour at index 15, excluded from quantisation.

  bmp8 IN [IN...] [-o DIR] [--colors N] [--tt] [--key RRGGBB[=N]]
       [--zero RRGGBB] [--border X] [--dither] [--pal FILE]
      Images Pillow can read to uncompressed 8-bit BMPs, DIR/STEM.BMP,
      for the SDL2 add-on's SDL_LoadBMP on a TT or a Falcon. They all
      share ONE palette of up to N colours (256), quantised together,
      since the screen has one: the art's own colours when they fit,
      else a median cut over every image at once. Art already indexed
      through one palette keeps its indices, unless an option below
      needs entries of its own. Every BMP carries the whole palette.
        --tt        snap the palette to a TT's 4 bits a channel (n * 17,
                    rounded, which its registers show as written). A
                    Falcon keeps 6 bits and shows each of those 16
                    levels within 2.4 of 255. Without --tt a TT shows a
                    channel's top 4 bits, up to 15 of 255 darker than
                    the file says, and a Falcon its top 6.
        --key       pixels of exactly this colour, and transparent ones,
                    as index N (default N-1), which no other colour
                    takes: the colour key for SDL_SetColorKey
        --zero      index 0 this colour, otherwise one like the rest.
                    Register 0 is also the border round a TT's or a
                    Falcon's picture, so 000000 makes it black
        --border    index X (a multiple of 16) left unused and black,
                    for art whose colour 0 is not black: the add-on's
                    STDL_SDL2_SetBorderIndex(renderer, X)
        --dither    Floyd-Steinberg onto the palette (default none)
        --pal       the palette alone too, 4 bytes an entry (r, g, b,
                    255), to read into SDL_Color[] for
                    SDL_SetPaletteColors

  pi1 IN OUT
      Convert an image to a Degas PI1 (320x200, 16 colours) for
      STDL_LoadDegas / STDL_ShowDegas.

  embed IN OUT.c [--name SYMBOL]
      Embed any file as a C array (linked-in splashes etc.).

  wav IN OUT [--rate HZ]
      Decode a WAV (PCM or mono MS ADPCM) to unsigned 8-bit mono at
      an exact STE DMA rate for STDL_LoadWAV.

  midi IN OUT [--loop FRAME]
      Render a General MIDI file (SMF) to a YM2149 register stream
      (STM) for STDL_Music: one voice per instrument before chords,
      going by its program (bass, melody, then pads), envelopes and
      vibrato, and drums as noise or falling-tone bursts.

  opm IN OUT [-v]
      Reduce a YM2151 (OPM) VGM or VGZ log to a YM2149 register
      stream (STM) for STDL_Music: each FM channel's loudness from
      its envelopes and its pitch from its key code and operator
      multiples, the loudest parts on the three voices (the two most
      important on A and B, the third on C), and instruments that
      keep to one or two pitches, or are tuned inharmonically, as
      noise or falling-tone drums on C. The VGM's loop is the
      stream's. -v lists the instruments taken for drums.

  bank OUT SPEC [SPEC...]
      Build an STDL asset bank. Each SPEC is one chunk:
        surface:ID:FILE[:key=N]
        sprite:ID:FILE:framew=N[:key=N]
        tileset:ID:FILE:tile=WxH[:key=N]
        palette:ID:FILE            (palette taken from image)
        font:ID:FILE:cell=WxH[:first=N][:last=N][:prop][:outline=COL]
             [:prop[:gap=N][:space=N]][:outline=COL]
      Images must already be <= 16 colours (use bmp16 first).
      A font's prop makes it proportional: each glyph's advance is its
      ink's (and outline's) width and gap pixels (1), an inkless one's
      space (half the cell); outline=COL adds a layer one pixel round
      each glyph's ink, drawn under it in colour COL (the cell must
      leave it room).
      Pre-shifting happens on the ST at load (STDL_PRESHIFT).

      A TT's or a Falcon's 256 colours (STDL_RESPONSIVE_BANKS): a
      surface, sprite, tileset or palette SPEC may take, from art of up
      to 256 colours (docs/format.md section 6):
        :depth=8    the 8-plane chunk and palette as they are; the
                    ST's of the same ID from the same art with
                    :map=PAL, every colour on the nearest of PAL's 16
                    (an image), the key keeping a colour of its own
        :depth=hi   planes 4-7 alone, of art made of 16 families of 16
                    (index = shade << 4 | ST colour); the ST's chunk of
                    the same ID is :low, the art's low nibbles and its
                    palette's first 16, keyed on an ST colour
      An ST loads only its own chunks.

Everything in a bank is big-endian, matching the 68000.
"""

import argparse
import gzip
import math
import os
import struct
import sys
from collections import Counter

try:
    # only the image subcommands (bmp16, bmp8, pi1, bank) need Pillow;
    # wav, midi, opm and embed run on the standard library alone
    from PIL import Image
except ImportError:
    Image = None

# ------------------------------------------------------------------
# audio

STE_RATES = (6258, 12517, 25033, 50066)

MSADPCM_COEFS = ((256, 0), (512, -256), (0, 0), (192, 64),
                 (240, 0), (460, -208), (392, -232))
MSADPCM_ADAPT = (230, 230, 230, 230, 307, 409, 512, 614,
                 768, 614, 512, 409, 307, 230, 230, 230)


def clamp16(v):
    return -32768 if v < -32768 else (32767 if v > 32767 else v)


def msadpcm_decode_mono(data, block_align):
    """Decode mono MS ADPCM blocks to a list of 16-bit samples."""
    out = []
    for boff in range(0, len(data) - 6, block_align):
        block = data[boff : boff + block_align]
        if len(block) < 7:
            break
        pred = block[0]
        if pred > 6:
            pred = 6
        c1, c2 = MSADPCM_COEFS[pred]
        delta, s1, s2 = struct.unpack("<hhh", block[1:7])
        out.append(s2)
        out.append(s1)
        for byte in block[7:]:
            for nib in (byte >> 4, byte & 0x0F):
                signed = nib - 16 if nib >= 8 else nib
                predicted = (s1 * c1 + s2 * c2) >> 8
                sample = clamp16(predicted + signed * delta)
                out.append(sample)
                s2, s1 = s1, sample
                delta = max(16, (MSADPCM_ADAPT[nib] * delta) >> 8)
    return out


def load_wav_samples(path):
    """Read a WAV (PCM 8/16-bit or mono MS ADPCM) as mono 16-bit."""
    d = open(path, "rb").read()
    if d[:4] != b"RIFF" or d[8:12] != b"WAVE":
        die(path + " is not a WAV file")
    fmt = None
    data = None
    i = 12
    while i < len(d) - 8:
        cid = d[i : i + 4]
        sz = struct.unpack("<I", d[i + 4 : i + 8])[0]
        body = d[i + 8 : i + 8 + sz]
        if cid == b"fmt ":
            fmt = struct.unpack("<HHIIHH", body[:16])
        elif cid == b"data":
            data = body
        i += 8 + sz + (sz & 1)
    if fmt is None or data is None:
        die(path + ": missing fmt/data chunk")
    wformat, channels, rate, _bps, align, bits = fmt

    if wformat == 2:
        if channels != 1:
            die("MS ADPCM: only mono supported")
        samples = msadpcm_decode_mono(data, align)
    elif wformat == 1 and bits == 8:
        samples = [(b - 128) << 8 for b in data]
    elif wformat == 1 and bits == 16:
        samples = list(struct.unpack("<%dh" % (len(data) // 2), data))
    else:
        die("unsupported WAV format %d/%d-bit" % (wformat, bits))

    if channels == 2:
        samples = [(samples[j] + samples[j + 1]) // 2
                   for j in range(0, len(samples) - 1, 2)]
    return rate, samples


def cmd_wav(args):
    rate, samples = load_wav_samples(args.input)
    out_rate = args.rate
    if out_rate not in STE_RATES:
        die("rate must be one of %s (STE DMA rates)"
            % ", ".join(map(str, STE_RATES)))
    n_out = int(len(samples) * out_rate / rate)
    out = bytearray()
    for j in range(n_out):
        s = samples[(j * rate) // out_rate]
        out.append(((s >> 8) + 128) & 0xFF)      # unsigned 8-bit
    if len(out) & 1:                             # DMA wants even counts
        out.append(128)
    with open(args.output, "wb") as f:
        datalen = len(out)
        f.write(b"RIFF" + struct.pack("<I", 36 + datalen) + b"WAVE")
        f.write(b"fmt " + struct.pack("<IHHIIHH", 16, 1, 1, out_rate,
                                      out_rate, 1, 8))
        f.write(b"data" + struct.pack("<I", datalen))
        f.write(out)
    print("wrote %s (%d Hz u8 mono, %d samples, %.1fs)"
          % (args.output, out_rate, datalen, datalen / out_rate))

CHUNK_PALETTE = 1
CHUNK_SURFACE = 2
CHUNK_SPRITE = 3
CHUNK_TILESET = 4
CHUNK_FONT = 5
# an 8-plane screen's own (stdl_responsive.h, STDL_RESPONSIVE_BANKS)
CHUNK_SURFACE8 = 6
CHUNK_SPRITE8 = 7
CHUNK_PALETTE8 = 8
CHUNK_TILESET8 = 9
# a surface8's form byte: its own art, keyed or not, or planes 4-7 over
# the 4-plane chunk of the same id
FORM_OWN, FORM_KEYED, FORM_OVER = 0, 1, 2


def die(msg):
    sys.exit("stdlconv: " + msg)


def need_pillow():
    if Image is None:
        die("this subcommand needs Pillow (pip install pillow)")


def load_indexed(path, max_colors=16):
    """Load an image as (width, height, index-array, palette[(r,g,b)])."""
    need_pillow()
    img = Image.open(path)
    if img.mode != "P":
        img = img.convert("RGB").quantize(colors=max_colors)
    pal = img.getpalette()[: 256 * 3]
    px = list(img.getdata())
    used = max(px) + 1
    if used > max_colors:
        die("%s uses %d colours (max %d); run bmp16 first"
            % (path, used, max_colors))
    palette = [tuple(pal[i * 3 : i * 3 + 3]) for i in range(used)]
    return img.width, img.height, px, palette


def to_planar(w, h, px, planes=4, shift=0):
    """Convert an index array to interleaved planar rows: \`planes\`
    words a group (4, the ST's; 8, a TT's or a Falcon's 256 colours),
    plane p from bit shift + p of each index (shift 4: planes 4-7)."""
    groups = (w + 15) // 16
    gbytes = planes * 2
    out = bytearray(groups * gbytes * h)
    for y in range(h):
        base = y * groups * gbytes
        for g in range(groups):
            words = [0] * planes
            for b in range(16):
                x = g * 16 + b
                if x >= w:
                    continue
                v = px[y * w + x] >> shift
                bit = 0x8000 >> b
                for p in range(planes):
                    if v & (1 << p):
                        words[p] |= bit
            for p in range(planes):
                struct.pack_into(">H", out, base + g * gbytes + p * 2,
                                 words[p])
    return bytes(out)


def snap_st(c):
    """Snap an 8-bit channel to the ST's 3-bit grid."""
    return (c >> 5) * 255 // 7


def cmd_bmp16(args):
    need_pillow()
    img = Image.open(args.input).convert("RGB")
    keyrgb = None
    if args.keycolor:
        keyrgb = parse_rgb(args.keycolor)

    if keyrgb is None:
        q = img.quantize(colors=args.colors)
        if args.st_palette:
            pal = q.getpalette()[: args.colors * 3]
            pal = [snap_st(c) for c in pal]
            q.putpalette(pal + [0] * (768 - len(pal)))
        write_bmp4(args.output, q)
    else:
        # reserve index 15 for the exact key colour so colour-keyed
        # blits survive quantisation; key pixels are excluded from
        # the quantiser so no palette slot is wasted on (or left
        # near) the key colour
        ncol = min(args.colors, 15)
        data = list(img.getdata())
        keymask = [1 if p == keyrgb else 0 for p in data]
        opaque = [p for p, m in zip(data, keymask) if not m]
        filler = (Counter(opaque).most_common(1)[0][0] if opaque
                  else (0, 0, 0))
        cleaned = Image.new("RGB", img.size)
        cleaned.putdata([filler if m else p
                         for p, m in zip(data, keymask)])
        q = cleaned.quantize(colors=ncol)
        pal = q.getpalette()[: ncol * 3]
        if args.st_palette:
            pal = [snap_st(c) for c in pal]
        px = list(q.getdata())
        for i, m in enumerate(keymask):
            if m:
                px[i] = 15
        out = Image.new("P", img.size)
        out.putdata(px)
        # pad the palette so the key colour sits exactly at index 15
        pal = pal + [0] * (45 - len(pal))
        out.putpalette(pal + list(keyrgb) + [0] * 720)
        write_bmp4(args.output, out)
    print("wrote %s (%dx%d)" % (args.output, img.width, img.height))


def write_bmp(path, w, h, bits, data, palette, important):
    """An uncompressed BMP, bottom-up, BITMAPINFOHEADER: \`data\` its
    rows already packed and padded, \`palette\` (r, g, b) entries, whose
    length is the file's colour count."""
    off = 14 + 40 + 4 * len(palette)
    with open(path, "wb") as f:
        f.write(b"BM" + struct.pack("<IHHI", off + len(data), 0, 0, off))
        f.write(struct.pack("<IiiHHIIiiII", 40, w, h, 1, bits, 0, len(data),
                            2835, 2835, len(palette), important))
        for r, g, b in palette:
            f.write(bytes((b, g, r, 0)))
        f.write(data)


def write_bmp4(path, img):
    """Write a P-mode image (<=16 colours) as an uncompressed 4bpp BMP."""
    w, h = img.width, img.height
    px = list(img.getdata())
    if max(px) > 15:
        die("more than 16 colours after quantise?")
    pal = img.getpalette()[: 16 * 3]
    pal += [0] * (48 - len(pal))
    rowbytes = (w * 4 + 31) // 32 * 4
    data = bytearray()
    for y in range(h - 1, -1, -1):
        row = bytearray(rowbytes)
        for x in range(w):
            v = px[y * w + x] & 15
            if x % 2 == 0:
                row[x // 2] |= v << 4
            else:
                row[x // 2] |= v
        data += row
    write_bmp(path, w, h, 4, data,
              [tuple(pal[i * 3 : i * 3 + 3]) for i in range(16)], 16)


# ------------------------------------------------------------------
# 8-bit BMPs for the SDL2 add-on (addons/sdl2, SDL_LoadBMP): a TT's or
# a Falcon's one palette of 256, shared by every image converted
# together


def parse_rgb(text):
    """RRGGBB (or #RRGGBB) as an (r, g, b) tuple."""
    t = text.lstrip("#")
    try:
        if len(t) == 6:
            return tuple(int(t[i : i + 2], 16) for i in (0, 2, 4))
    except ValueError:
        pass
    die("not a colour (RRGGBB): " + text)


def snap_tt(c):
    """An 8-bit channel on a TT's 4-bit grid, rounded: n * 17, whose
    top 4 bits (all a TT's register keeps) are n, so the TT shows it
    as written. A Falcon keeps 6 bits and shows n * 17 within 2.4."""
    return (c * 15 + 127) // 255 * 17


def write_bmp8(path, w, h, px, palette):
    """An uncompressed 8-bit BMP of \`px\`, one index a pixel."""
    pad = bytes(((w + 3) & ~3) - w)
    data = bytearray()
    for y in range(h - 1, -1, -1):
        data += bytes(px[y * w : (y + 1) * w]) + pad
    write_bmp(path, w, h, 8, data, palette, 0)


def bmp8_name(outdir, path):
    """DIR/STEM.BMP, upper case as TOS keeps names; a stem past 8
    characters is said, since TOS cuts it."""
    stem = os.path.splitext(os.path.basename(path))[0].upper()
    if len(stem) > 8 or not stem:
        print("stdlconv: %s.BMP is not an 8.3 name; TOS will cut it"
              % stem, file=sys.stderr)
    return os.path.join(outdir, stem + ".BMP")


def cmd_bmp8(args):
    need_pillow()
    ncol = args.colors
    if not 2 <= ncol <= 256:
        die("--colors is 2-256")
    snap = ((lambda c: tuple(snap_tt(v) for v in c)) if args.tt
            else (lambda c: tuple(c)))
    names = [bmp8_name(args.out_dir, p) for p in args.input]
    if len(set(names)) < len(names):
        die("two inputs would both be written as one STEM.BMP")
    os.makedirs(args.out_dir, exist_ok=True)
    imgs = [Image.open(p) for p in args.input]

    # entries no quantiser chooses: index 0's colour, the key's (which
    # nothing else maps to) and the border index (unused, black)
    fixed = {}
    keyidx = keyrgb = border = None

    def reserve(i, c, what):
        if not 0 <= i < ncol:
            die("%s index %d is outside the %d colours" % (what, i, ncol))
        if i in fixed:
            die("%s index %d is taken" % (what, i))
        fixed[i] = c

    if args.zero:
        reserve(0, snap(parse_rgb(args.zero)), "--zero's")
    if args.key:
        rgb, _, idx = args.key.partition("=")
        keyrgb = parse_rgb(rgb)
        keyidx = int(idx, 0) if idx else ncol - 1
        reserve(keyidx, snap(keyrgb), "--key's")
    if args.border is not None:
        border = int(args.border, 0)
        if border % 16 or not 16 <= border <= 0xF0:
            die("--border is a multiple of 16, 0x10-0xF0 (the add-on's "
                "border index)")
        reserve(border, (0, 0, 0), "--border's")

    # art already indexed through one palette keeps its indices: a
    # program may count on them (a key, a range it cycles)
    pals = {bytes(i.getpalette() or b"") for i in imgs}
    if (all(i.mode == "P" for i in imgs) and len(pals) == 1
            and not fixed and ncol == 256):
        flat = imgs[0].getpalette()
        palette = [snap(flat[i : i + 3]) for i in range(0, len(flat), 3)]
        outs = []
        for path, im in zip(args.input, imgs):
            px = list(im.getdata())
            if max(px) >= len(palette):
                die(path + " uses an index past its palette")
            note = None
            if isinstance(im.info.get("transparency"), int):
                note = ("  its transparent index, %d, is the colour key to"
                        " give SDL_SetColorKey" % im.info["transparency"])
            outs.append((im.width, im.height, px, note))
        summary = ("kept the art's own indices and palette (%d entries%s)"
                   % (len(palette), ", snapped to a TT's" if args.tt else ""))
        bmp8_write(args, names, outs, palette, summary)
        return

    # every pixel as a colour, or None for the key's: its exact colour,
    # or a transparent pixel when a key is given
    arts = []
    for path, im in zip(args.input, imgs):
        alpha = im.mode in ("RGBA", "LA", "PA") or "transparency" in im.info
        rgba = list(im.convert("RGBA").getdata())
        if alpha and keyrgb is None and any(p[3] < 128 for p in rgba):
            print("stdlconv: %s has transparent pixels; give --key to keep"
                  " them so" % path, file=sys.stderr)
        px = [None if keyrgb is not None and (p[3] < 128 or p[:3] == keyrgb)
              else snap(p[:3]) for p in rgba]
        arts.append((path, im.width, im.height, px))

    # the rest of the palette: the art's own colours when they fit,
    # else a median cut over every image at once (so they share it)
    slots = [i for i in range(ncol) if i not in fixed]
    taken = set(c for i, c in fixed.items() if i != keyidx and i != border)
    counts = Counter(c for _p, _w, _h, px in arts for c in px
                     if c is not None and c not in taken)
    if len(counts) <= len(slots):
        chosen = sorted(counts, key=lambda c: (-counts[c], c))
        how = "the art's %d colours, exact" % len(counts)
    else:
        every = [c for c in counts.elements()]
        sheet = Image.new("RGB", (len(every), 1))
        sheet.putdata(every)
        # k-means after the median cut halved its error on a picture of
        # 74,931 colours (a mean square of 645 to 300, 0.1s to 0.5)
        q = sheet.quantize(colors=len(slots), method=Image.Quantize.MEDIANCUT,
                           kmeans=1, dither=Image.Dither.NONE)
        flat = q.getpalette()
        used = sorted(q.getcolors(len(slots)), reverse=True)
        chosen = []
        for _n, i in used:
            c = snap(flat[i * 3 : i * 3 + 3])
            if c not in chosen and c not in taken:
                chosen.append(c)
        how = "%d colours quantised from %d" % (len(chosen), len(counts))
    palette = dict(fixed)
    palette.update(zip(slots, chosen))
    size = max(palette) + 1
    palette = [palette.get(i, (0, 0, 0)) for i in range(size)]

    # each pixel on its nearest entry, never the key's or the border's,
    # the lowest of equals
    given = set(fixed) | set(slots[: len(chosen)])
    cand = [(i, palette[i]) for i in sorted(given)
            if i != keyidx and i != border]
    near = {}
    for i, c in reversed(cand):
        near[c] = i
    # Pillow maps onto those entries alone (the rest padded with the
    # first), for the colours not in the palette and for dithering.
    # Its nearest is to 6 bits a channel, so a colour that is in the
    # palette is looked up instead. On a picture of 74,931 colours the
    # exact nearest in Python took 14.8s and this 0.2, its error 1.2%
    # more (a mean square of 622 against 615)
    sub = Image.new("P", (1, 1))
    flat = [v for _i, c in cand for v in c]
    if cand:
        sub.putpalette(flat + flat[:3] * (256 - len(cand)))

    def onto(colours, dither):
        im = Image.new("RGB", (len(colours), 1))
        im.putdata(colours)
        return [cand[g if g < len(cand) else 0][0]
                for g in im.quantize(palette=sub, dither=dither).getdata()]

    outs = []
    for path, w, h, px in arts:
        if not cand:
            out = [keyidx] * len(px)
        elif args.dither:
            got = onto([c if c is not None else cand[0][1] for c in px],
                       Image.Dither.FLOYDSTEINBERG)
            out = [keyidx if c is None else g for c, g in zip(px, got)]
        else:
            new = list(set(c for c in px if c is not None and c not in near))
            if new:
                near.update(zip(new, onto(new, Image.Dither.NONE)))
            out = [keyidx if c is None else near[c] for c in px]
        outs.append((w, h, out, None))
    notes = []
    if keyidx is not None:
        notes.append("key at %d" % keyidx)
    if border is not None:
        notes.append("border index 0x%02X" % border)
    if args.tt:
        notes.append("snapped to a TT's 4 bits a channel")
    bmp8_write(args, names, outs, palette,
               "palette: %d entries, %s%s"
               % (size, how, "".join("; " + n for n in notes)))


def bmp8_write(args, names, outs, palette, summary):
    """The files: each image, what was done, and with --pal the
    palette alone, 4 bytes an entry in SDL_Color's order (r, g, b,
    255), to read into an SDL_Color array."""
    for name, (w, h, px, note) in zip(names, outs):
        write_bmp8(name, w, h, px, palette)
        print("wrote %s (%dx%d)" % (name, w, h))
        if note:
            print(note)
    print(summary)
    if args.pal:
        with open(args.pal, "wb") as f:
            for r, g, b in palette:
                f.write(bytes((r, g, b, 255)))
        print("wrote %s (%d entries)" % (args.pal, len(palette)))


def pack_group(px, w, y, x0, key):
    """One 16px group as (mask, planes[4]): mask bit set =
    transparent (key pixel), plane bits cleared under the mask."""
    mask = 0
    planes = [0, 0, 0, 0]
    for b in range(16):
        x = x0 + b
        v = px[y * w + x]
        bit = 0x8000 >> b
        if key is not None and v == key:
            mask |= bit
        else:
            for p in range(4):
                if v & (1 << p):
                    planes[p] |= bit
    return mask, planes


def pack_words(words):
    return struct.pack(">%dH" % len(words), *words)


# ------------------------------------------------------------------
# 256-colour art for a TT or a Falcon (docs/format.md section 6.1;
# the options in the usage above)


def nearest(c, pal, skip=None):
    """The index of pal's colour nearest c, never \`skip\`."""
    best, bi = None, 0
    for i, t in enumerate(pal):
        if i == skip:
            continue
        d = sum((a - b) * (a - b) for a, b in zip(c, t))
        if best is None or d < best:
            best, bi = d, i
    return bi


def load_art(spec):
    """The spec's image as (w, h, px, palette, key): up to 16 colours,
    or 256 for depth=, low and map=, the last two made the ST's."""
    w, h, px, pal = load_indexed(spec["file"],
                                 256 if spec["deep"] else 16)
    key = spec.get("key")
    if spec.get("low"):
        return w, h, [v & 15 for v in px], pal[:16], key
    if "map" in spec:
        target = load_indexed(spec["map"])[3]
        # the key's colour keeps an ST colour of its own: another
        # landing on it would turn transparent there
        tkey = None if key is None else nearest(pal[key], target)
        lut = [tkey if i == key else nearest(c, target, tkey)
               for i, c in enumerate(pal)]
        return w, h, [lut[v] for v in px], target, tkey
    return w, h, px, pal, key


def surface8(spec, w, h, px, key):
    """A surface8 payload: its own 8-plane rows (depth=8), keyed or
    not, or planes 4-7 over the ST's chunk (depth=hi)."""
    if spec["depth"] == "hi":
        return struct.pack(">HHBB", w, h, FORM_OVER, 0) \\
            + to_planar(w, h, px, 4, 4)
    form = FORM_OWN if key is None else FORM_KEYED
    return struct.pack(">HHBB", w, h, form, key or 0) \\
        + to_planar(w, h, px, 8)


def chunk_surface(spec):
    w, h, px, _pal, key = load_art(spec)
    if spec.get("depth"):
        return CHUNK_SURFACE8, surface8(spec, w, h, px, key)
    payload = struct.pack(">HHBB", w, h, 1 if key is not None else 0,
                          key or 0)
    return CHUNK_SURFACE, payload + to_planar(w, h, px)


def chunk_palette(spec):
    _w, _h, _px, pal, _key = load_art(spec)
    payload = struct.pack(">H", len(pal))
    for r, g, b in pal:
        payload += struct.pack(">BBBB", r, g, b, 0)
    return (CHUNK_PALETTE8 if spec.get("depth") == "8"
            else CHUNK_PALETTE), payload


def chunk_sprite(spec):
    w, h, px, _pal, key = load_art(spec)
    fw = spec["framew"]
    if fw % 16:
        die("sprite frame width must be a multiple of 16")
    if w % fw:
        die("image width %d is not a multiple of frame width %d"
            % (w, fw))
    if spec.get("depth"):
        return CHUNK_SPRITE8, (struct.pack(">H", fw)
                               + surface8(spec, w, h, px, key))
    nframes = w // fw
    groups = fw // 16
    words = []
    for f in range(nframes):
        for y in range(h):
            for g in range(groups):
                mask, planes = pack_group(px, w, y, f * fw + g * 16,
                                          key)
                words.append(mask)
                words.extend(planes)
    framesize = groups * 5 * h
    payload = struct.pack(">HHHBBHI", fw, h, nframes, 1, 4, groups,
                          framesize)
    return CHUNK_SPRITE, payload + pack_words(words)


def chunk_tileset(spec):
    w, h, px, _pal, key = load_art(spec)
    tw, th = spec["tile"]
    if tw % 16:
        die("tile width must be a multiple of 16")
    cols, rows = w // tw, h // th
    if spec.get("depth"):
        if cols < 1 or rows < 1:
            die("image smaller than one tile")
        # the art's whole tiles, so that tile for tile it is the ST's
        cw, ch = cols * tw, rows * th
        art = [px[y * w + x] for y in range(ch) for x in range(cw)]
        return CHUNK_TILESET8, (struct.pack(">HH", tw, th)
                                + surface8(spec, cw, ch, art, key))
    ntiles = cols * rows
    groups = tw // 16
    masked = 1 if key is not None else 0
    words = []
    for t in range(ntiles):
        tx, ty = (t % cols) * tw, (t // cols) * th
        for y in range(th):
            for g in range(groups):
                mask, planes = pack_group(px, w, ty + y,
                                          tx + g * 16, key)
                if masked:
                    words.append(mask)
                words.extend(planes)
    tilesize = groups * (5 if masked else 4) * th
    payload = struct.pack(">HHHHBBI", tw, th, ntiles, groups, masked,
                          4, tilesize)
    return CHUNK_TILESET, payload + pack_words(words)


def chunk_font(spec):
    """Glyphs in a horizontal strip, non-background = ink."""
    w, h, px, _pal = load_indexed(spec["file"])
    cw, ch = spec["cell"]
    first = spec.get("first", 32)
    nglyphs = w // cw
    last = spec.get("last", first + nglyphs - 1)
    if h < ch:
        die("font image shorter than cell height")
    bpr = (cw + 7) // 8
    outline = spec.get("outline")
    if outline is not None and not 0 <= outline <= 255:
        die("outline= is a colour, 0-255")

    def pack(cells):
        out = bytearray()
        for cell in cells:
            for y in range(ch):
                row = bytearray(bpr)
                for x in range(cw):
                    if cell[y][x]:
                        row[x // 8] |= 0x80 >> (x % 8)
                out += row
        return out

    ink = [[[px[y * w + gl * cw + x] != 0 for x in range(cw)]
            for y in range(ch)] for gl in range(last - first + 1)]
    # the outline: the eight pixels round the ink that are not ink
    ring = []
    for cell in ink:
        ring.append([[not cell[y][x] and any(
            cell[y + dy][x + dx]
            for dy in (-1, 0, 1) for dx in (-1, 0, 1)
            if 0 <= y + dy < ch and 0 <= x + dx < cw)
            for x in range(cw)] for y in range(ch)])
    payload = (struct.pack(">HHBBH", cw, ch, first, last, bpr)
               + bytes(pack(ink)))
    if spec.get("prop"):
        gap, space = spec.get("gap", 1), spec.get("space", max(1, cw // 2))
        adv = bytearray()
        for gl, cell in enumerate(ink):
            cols = [x for x in range(cw) for y in range(ch)
                    if cell[y][x] or (outline is not None and ring[gl][y][x])]
            a = max(cols) + 1 + gap if cols else space
            if not 0 < a < 256:
                die("a glyph's advance must be 1-255")
            adv.append(a)
        if len(adv) & 1:
            adv.append(0)
        payload += b"PROP" + bytes(adv)
    if outline is not None:
        payload += b"OUTL" + bytes([outline, 0]) + bytes(pack(ring))
    return CHUNK_FONT, payload


# ------------------------------------------------------------------
# Degas PI1

def rot_nibble(v):
    """4-bit channel value -> ST/STE rotated hardware nibble."""
    return ((v >> 1) | ((v & 1) << 3)) & 0x0F


def cmd_pi1(args):
    need_pillow()
    img = Image.open(args.input).convert("RGB")
    if img.size != (320, 200):
        img = img.resize((320, 200))
    q = img.quantize(colors=16)
    pal = q.getpalette()[: 48] + [0] * 48
    px = list(q.getdata())
    planar = to_planar(320, 200, px)
    with open(args.output, "wb") as f:
        f.write(struct.pack(">H", 0))            # low resolution
        for i in range(16):
            r, g, b = pal[i * 3 : i * 3 + 3]
            f.write(struct.pack(">H",
                    (rot_nibble(r >> 4) << 8)
                    | (rot_nibble(g >> 4) << 4)
                    | rot_nibble(b >> 4)))
        f.write(planar)
    print("wrote %s (Degas PI1, 32034 bytes)" % args.output)


def cmd_embed(args):
    data = open(args.input, "rb").read()
    name = args.name
    with open(args.output, "w") as f:
        f.write("/* generated by stdlconv embed from %s */\\n"
                % args.input.replace("\\\\", "/").split("/")[-1])
        f.write("const unsigned char %s[%d] = {\\n" % (name, len(data)))
        for i in range(0, len(data), 16):
            f.write(",".join(str(b) for b in data[i : i + 16]) + ",\\n")
        f.write("};\\n")
    print("wrote %s (%d bytes embedded as %s[])"
          % (args.output, len(data), name))


# ------------------------------------------------------------------
# MIDI -> YM register stream (STM)
#
# A General MIDI score reduced to the YM2149's 3 square voices and
# noise, tuned by ear against a GeneralUser GS rendering of a game
# score. Each instrument (channel) gets one voice before any gets
# two, going by its General MIDI program: the bass first, then the
# melodic instruments, then the pads, and only then a second note
# of a chord; a part plays its lowest note if a bass, else its
# highest, and a note keeps the voice it has. Notes below C2 play an
# octave up (a lower square wave is a buzz more than a note), with a
# short accent, a settle on long melodic notes, a swell on pads, a
# fade on plucked and struck notes and a vibrato on held ones. Drums
# are short noise or falling-tone bursts over a free voice, else
# over the bass (a kick or tom) or the least important note, so the
# parts play on. Levels follow the perceived loudness of each
# program and octave. The synth runs on a 120Hz clock, sampled at
# the stream's frame rate.

YM_CLOCK = 125000            # 2MHz / 16: tone period unit
TICK_HZ = 50
SYNTH_HZ = 120               # the clock the times below count in

NOTE_FLOOR = 36              # C2: lower notes play an octave up
ACCENT = 6                   # ticks of the accent starting a note
SETTLE = 30                  # ticks after which a melodic note settles
SWELL = 6                    # ticks per level of a pad's swell, 3 levels
VIBRATO_DELAY = 40           # ticks before a held note gets a vibrato
VIBRATO_TOP = 80             # notes from G#5 up get none
CRASH_OVER = 8               # ticks a cymbal may replace a melody/bass
HEADROOM = 2                 # levels under full scale, so the loudest
                             # program still fits in 15
VIBRATO = (0, 1, 2, 1, 0, -1, -2, -1)   # in 1/16 semitone

# levels of a note velocity, and taken off by a channel's volume or
# expression: about 3dB a level
VEL_LEVEL = [0] + [max(0, 15 - round(-40 * math.log10(v / 127) / 3))
                   for v in range(1, 128)]
ATTENUATION = [15] + [min(15, round(-40 * math.log10(v / 127) / 3))
                      for v in range(1, 128)]

# what a General MIDI program is, for the voice allocation
PAD, LEAD, BASS = 1, 2, 3
PRIORITY = 0x07
DECAY = 0x08                 # plucked or struck: the note fades
DRUM = 0x10                  # percussion: played as a drum
_L, _LD, _B, _P, _D = LEAD, LEAD | DECAY, BASS, PAD, DRUM
PROGRAMS = ([_LD] * 8                             # pianos
            + [_LD] * 8                           # chromatic percussion
            + [_L] * 8                            # organs
            + [_LD] * 8                           # guitars
            + [_B] * 8                            # basses
            + [_L, _L, _L, _B, _L, _LD, _LD, _D]  # strings, harp, timpani
            + [_P] * 7 + [_LD]                    # ensembles, orchestra hit
            + [_L] * 32                           # brass, reeds, pipes, leads
            + [_P] * 16                           # synth pads and effects
            + [_LD] * 5 + [_L] * 3                # ethnic
            + [_D] * 8                            # percussive
            + [0] * 8)                            # sound effects: left out

KICK, SNARE, CLAP, TOM, HIHAT, OPEN_HIHAT, CYMBAL, CLICK = range(8)
# noise period (0 none), ticks, level lost per tick in 1/4, level
# added to the velocity's, tone period (0 none), period added per
# tick (1 = a 16th of the period): kick and tom are falling tones
DRUM_KINDS = ((0, 8, 4, 0, 400, 160), (10, 10, 5, 0, 0, 0),
              (6, 5, 8, -1, 0, 0), (0, 12, 4, 0, 700, 1),
              (1, 3, 10, -3, 0, 0), (1, 14, 3, -3, 0, 0),
              (2, 36, 1, -1, 0, 0), (4, 4, 8, -2, 0, 0))
# the drum of General MIDI percussion notes 35 to 81
DRUM_NOTES = (
    KICK, KICK, CLAP, SNARE, CLAP, SNARE,                          # 35
    TOM, HIHAT, TOM, HIHAT, TOM, OPEN_HIHAT,                       # 41
    TOM, TOM, CYMBAL, TOM, OPEN_HIHAT, CYMBAL,                     # 47
    OPEN_HIHAT, HIHAT, CYMBAL, CLICK, CYMBAL, CLICK,               # 53
    OPEN_HIHAT, CLICK, CLICK, CLICK, CLICK, CLICK,                 # 59
    CLICK, CLICK, CLICK, CLICK, HIHAT, HIHAT,                      # 65
    CLICK, CLICK, HIHAT, HIHAT, CLICK, CLICK,                      # 71
    CLICK, CLICK, CLICK, HIHAT, HIHAT)                             # 77

# level of each program at C1 C2 .. C7 next to a lead instrument: its
# perceived (A-weighted) loudness in the GeneralUser GS SoundFont,
# minus that of the square wave playing the note, over 3dB a level.
# Deep strings and pads sit in the background, high notes, where
# square waves are harshest, lower.
LOUDNESS = (
    (0, 1, 1, -1, -2, -4, -8), (0, 1, 0, -1, -2, -4, -7),
    (-2, -1, -1, -1, -3, -2, -3), (0, 1, 0, -1, -2, -4, -7),
    (-4, -1, -2, 0, -1, -1, -2), (-3, -2, -2, -1, -2, -2, -2),
    (-1, 0, 0, -2, -3, -2, -4), (1, 1, 1, 0, 0, -1, -3),
    (-8, -4, -2, -1, -2, -2, -3), (-2, 0, 0, -1, -2, -5, -6),
    (-7, -4, -3, -3, -3, -4, -5), (0, 1, 1, 0, 0, 0, 0),
    (-1, -2, -2, -1, -2, -4, -7), (-1, -2, -4, -5, -8, -8, -8),
    (0, 2, 2, 1, -1, -2, -4), (-1, 0, 0, -2, -2, -5, -4),
    (-3, 0, 0, -1, -1, -1, -1), (-3, -1, -1, 0, -1, -1, -1),
    (-3, -1, 0, -1, -1, -1, 0), (-2, -1, 0, 0, -1, -1, -2),
    (-1, 0, 0, 1, -1, 0, -4), (-2, 0, 0, -1, -1, -1, -2),
    (-8, -3, -1, 0, -1, 0, 0), (-2, 0, 0, 0, -1, 0, 0),
    (0, 0, 0, -2, -3, -4, -4), (0, 0, -2, -1, -2, -4, -6),
    (-2, 0, -1, -2, -1, -2, -2), (-2, 0, 0, 0, -1, -2, -3),
    (-3, -1, -6, -7, -8, -8, -8), (1, 2, 1, 0, 0, 0, 1),
    (2, 2, 2, 1, 1, 0, -1), (-2, 2, 2, 2, 2, 1, -4),
    (-3, -2, -2, -3, -3, -4, -7), (-2, 0, 0, 0, -1, -2, -5),
    (-2, 0, -1, -2, -3, -3, -5), (-1, -1, 1, 1, 0, -1, -8),
    (-1, -1, 0, 0, -1, -2, -8), (-1, -1, -2, -2, -5, -7, -8),
    (-1, 0, 0, 0, -1, -2, -6), (0, 1, -1, -2, -3, -8, -8),
    (-4, -1, 1, 2, 1, 0, -1), (0, 2, 1, -1, -1, -1, -4),
    (-2, 1, 0, 0, 0, -1, 0), (-2, -1, -1, 0, 0, -1, -1),
    (-2, 0, -1, -1, -2, -1, -2), (-7, -4, -4, -5, -7, -8, -8),
    (-4, -2, 0, -1, -2, -2, -6), (-1, 0, -1, -1, -3, -4, -8),
    (-2, 0, 0, 0, -1, -1, -2), (-2, 0, -1, -1, -2, -1, -2),
    (-2, -1, 0, -1, -1, -2, -3), (-6, -6, -4, -3, -4, -4, -5),
    (-3, -1, -1, -1, -1, -1, -1), (-4, -2, -1, -1, 0, -1, 0),
    (-4, -3, -2, -2, -2, -2, -1), (-4, -2, 0, -1, -2, -5, -8),
    (-3, 1, 1, 1, 1, -2, -3), (-1, 1, 1, 1, 0, 0, 0),
    (-1, 0, 1, 1, 1, -3, -5), (-2, 1, -1, -2, 0, -2, -2),
    (-2, 1, 2, 2, 1, 1, 1), (-1, 2, 2, 1, 0, 0, -1),
    (-1, 0, 0, 0, -1, -1, -1), (-1, 0, 0, -1, 0, -1, -1),
    (-7, -1, 0, -1, 0, 1, 0), (0, 1, 1, 0, 0, 1, 1),
    (-1, 1, 1, 1, 1, -1, -1), (0, 1, 0, 0, 0, 0, -1),
    (-3, 1, 1, 0, 0, 1, 1), (-6, -1, 0, 0, 0, 1, 1),
    (1, 2, 2, 2, 1, 0, 0), (-6, 1, 2, 1, 1, 1, 1),
    (-8, -6, -3, 0, 1, 2, 1), (-8, -2, 0, 0, 1, 2, 0),
    (-8, -5, -2, -1, 0, 1, 1), (-8, -5, -2, -1, 0, 0, 0),
    (-1, -1, -2, -1, 0, 0, -2), (-1, 2, 2, 0, -2, -1, -2),
    (-6, -2, 0, 2, 2, 2, 2), (-8, -2, 0, 1, 1, 2, 2),
    (-1, 0, 0, 0, 0, -1, -1), (-1, 0, 0, 0, 0, 0, -1),
    (0, 0, 0, 1, 1, 1, -3), (-3, -2, -1, 0, -1, -1, -1),
    (0, 0, 0, 0, -1, -1, -4), (-2, 0, 1, 1, 2, 0, 1),
    (-2, -1, -1, -1, -1, -2, -1), (-1, 0, 0, 1, 0, 1, 1),
    (-1, 0, 0, 0, 0, -1, -2), (-4, -2, -3, -4, -6, -5, -6),
    (-2, -1, -1, -1, -1, -2, -2), (-2, 0, 0, 0, -1, -1, -1),
    (-2, -2, -2, 0, -2, -3, -4), (0, 1, -2, 0, -1, -1, -2),
    (-2, -1, -1, -1, -2, -3, -3), (-3, -2, -2, -3, -3, -4, -4),
    (-1, -2, -2, -2, -2, -2, -3), (-2, -2, -1, -2, -1, -6, -8),
    (-2, -1, -1, -1, 0, 0, 0), (-1, 0, 0, 0, -1, -3, -4),
    (-1, 0, 1, 0, 0, 0, -1), (-4, -7, -8, -6, -5, -3, -5),
    (-1, 0, 1, 1, 0, -1, -3), (-3, -1, 0, 1, 0, 1, 0),
    (1, 2, 2, 1, -2, -5, -8), (0, 0, -1, -2, -5, -8, -8),
    (-3, -3, -3, -4, -5, -8, -8), (2, 2, 1, 0, -2, -6, -8),
    (-4, -5, -4, -3, -3, -2, -2), (-1, 1, 1, 2, 1, 0, -2),
    (-4, 0, 1, 2, 0, 0, -1), (1, 2, 2, 2, 0, -1, -2),
    (-3, 0, 0, 0, -1, -2, -4), (-2, -1, -2, -5, -8, -8, -8),
    (-3, 1, 2, 0, -3, -8, -8), (-7, -8, -8, -8, -8, -8, -8),
    (-3, -3, -3, -4, -5, -7, -4), (-5, -5, -6, -6, -8, -8, -8),
    (-2, -3, -5, -6, -8, -8, -8), (-4, -3, -4, -5, -5, -5, -5),
    (1, 1, 0, -3, -6, -8, -8), (-8, -8, -8, -8, -8, -8, -8),
    (-2, 0, -1, -2, -4, -5, -5), (2, 2, 1, 0, -2, -3, -3),
    (2, 2, 1, 0, -2, -2, -2), (-7, -8, -8, -8, -8, -8, -8),
    (-4, -1, -2, -3, -4, -5, -5), (2, 1, -1, -3, -5, -7, -8),
)


def read_varint(d, i):
    v = 0
    while True:
        b = d[i]
        i += 1
        v = (v << 7) | (b & 0x7F)
        if not (b & 0x80):
            return v, i


def parse_smf(path):
    """Parse an SMF file into (division, [(tick, kind, ...)])."""
    d = open(path, "rb").read()
    if d[:4] != b"MThd":
        die(path + " is not a MIDI file")
    fmt, ntrk, division = struct.unpack(">HHH", d[8:14])
    if division & 0x8000:
        die("SMPTE-timed MIDI not supported")
    events = []
    i = 14
    for _ in range(ntrk):
        if d[i : i + 4] != b"MTrk":
            die("bad MIDI track header")
        length = struct.unpack(">I", d[i + 4 : i + 8])[0]
        j = i + 8
        end = j + length
        tick = 0
        status = 0
        while j < end:
            dt, j = read_varint(d, j)
            tick += dt
            b = d[j]
            if b & 0x80:
                status = b
                j += 1
            if status == 0xFF:                    # meta
                mtype = d[j]
                mlen, j2 = read_varint(d, j + 1)
                if mtype == 0x51:                 # set tempo
                    us = (d[j2] << 16) | (d[j2 + 1] << 8) | d[j2 + 2]
                    events.append((tick, "tempo", us))
                j = j2 + mlen
            elif status in (0xF0, 0xF7):          # sysex
                slen, j2 = read_varint(d, j)
                j = j2 + slen
            else:
                kind = status & 0xF0
                ch = status & 0x0F
                if kind in (0x80, 0x90, 0xA0, 0xB0, 0xE0):
                    a, b2 = d[j], d[j + 1]
                    j += 2
                    if kind == 0x90 and b2 > 0:
                        events.append((tick, "on", ch, a, b2))
                    elif kind == 0x80 or (kind == 0x90 and b2 == 0):
                        events.append((tick, "off", ch, a))
                    elif kind == 0xB0:
                        events.append((tick, "cc", ch, a, b2))
                    elif kind == 0xE0:
                        bend = ((b2 << 7) | a) - 8192
                        events.append((tick, "bend", ch, bend))
                elif kind in (0xC0, 0xD0):
                    if kind == 0xC0:
                        events.append((tick, "prog", ch, d[j]))
                    j += 1
        i = end
    # stable sort; note-offs first and note-ons last at the same tick
    order = {"tempo": 0, "off": 1, "cc": 2, "prog": 3, "bend": 4, "on": 5}
    events.sort(key=lambda e: (e[0], order[e[1]]))
    return division, events


class _Note:
    """A keyed note."""
    __slots__ = ("count", "ch", "note", "vel", "level", "kind", "stamp",
                 "tick")


def _period(pitch):
    """YM period of a pitch in (fractional) MIDI notes."""
    p = round(YM_CLOCK / (440.0 * 2.0 ** ((pitch - 69) / 12.0)))
    return max(1, min(0xFFF, p))


def _note_first(kind, n1, n2):
    """Whether a part plays note n1 before n2: a bass its lowest,
    the others their highest."""
    return n1 < n2 if (kind & PRIORITY) == BASS else n1 > n2


def midi_to_frames(path):
    """Render a MIDI file to a list of 14-byte YM register frames."""
    division, events = parse_smf(path)

    # event times in synth ticks, through the tempo map
    us_per_qn = 500000
    timed = []
    last_tick = 0
    t_us = 0.0
    for ev in events:
        t_us += (ev[0] - last_tick) * us_per_qn / division
        last_tick = ev[0]
        if ev[1] == "tempo":
            us_per_qn = ev[2]
            continue
        timed.append((int(t_us * SYNTH_HZ / 1e6 + 0.5),) + ev[1:])
    if not timed:
        die("no notes in MIDI file")
    total = timed[-1][0] * TICK_HZ // SYNTH_HZ + TICK_HZ // 2 + 1

    program = [0] * 16
    volume = [100] * 16          # General MIDI's defaults
    expression = [127] * 16
    bend = [0.0] * 16            # in 1/16 semitone
    notes = []                   # keyed notes
    voices = [None, None, None]  # the note each voice plays
    periods = [0, 0, 0]
    noise = 0
    drum = None
    stamp = 0

    def level_of(ch, vel):
        return (VEL_LEVEL[vel] - ATTENUATION[volume[ch]]
                - ATTENUATION[expression[ch]] - HEADROOM)

    def rank(n):
        # higher priority, then louder when keyed, then the part's own
        # order (see _note_first), then newer
        return (n.kind & PRIORITY, n.level,
                -n.note if (n.kind & PRIORITY) == BASS else n.note,
                n.stamp)

    def drum_level(now):
        """The drum's level now, 0 once over or faded out."""
        if drum is None:
            return 0
        age = now - drum["tick"]
        fade = DRUM_KINDS[drum["kind"]][2] * age
        if age >= drum["ticks"] or drum["level"] <= fade:
            return 0
        return (drum["level"] - fade) >> 2

    def drum_hit(t, ch, note, vel, kind):
        nonlocal drum
        # a hi-hat does not cut a kick or a snare short
        if drum_level(t) and drum["kind"] <= TOM < kind:
            return
        k = DRUM_KINDS[kind]
        level = level_of(ch, vel) + k[3]
        if level <= 0:
            return
        period = k[4]
        if kind == TOM and ch != 9:
            # a timpani is tuned
            while note < NOTE_FLOOR:
                note += 12
            period = _period(note)
        # timed from the next frame, so a drum shorter than a frame
        # still sounds its attack
        t = -(-t * TICK_HZ // SYNTH_HZ) * SYNTH_HZ // TICK_HZ
        drum = {"kind": kind, "ch": ch, "level": level << 2,
                "period": period, "ticks": k[1], "tick": t,
                "sweep": (period >> 4) if k[5] == 1 else k[5]}

    def note_on(t, ch, note, vel):
        nonlocal stamp
        if ch == 9:
            drum_hit(t, ch, note, vel, DRUM_NOTES[note - 35]
                     if 35 <= note < 35 + len(DRUM_NOTES) else HIHAT)
            return
        prog = program[ch]
        kind = PROGRAMS[prog]
        if kind & DRUM:
            # timpani, taiko / melodic tom / synth drum, reverse
            # cymbal, or bells and blocks
            drum_hit(t, ch, note, vel,
                     TOM if prog == 47 else
                     KICK if 116 <= prog <= 118 else
                     CYMBAL if prog == 119 else HIHAT)
            return
        if kind == 0:
            return
        for n in notes:
            if n.ch == ch and n.note == note:
                n.count += 1
                break
        else:
            n = _Note()
            n.count, n.ch, n.note = 1, ch, note
            notes.append(n)
        stamp += 1
        n.vel, n.level = vel, level_of(ch, vel)
        n.kind, n.stamp, n.tick = kind, stamp, t

    def note_off(ch, note):
        for n in notes:
            if n.ch == ch and n.note == note:
                n.count -= 1
                if n.count == 0:
                    notes.remove(n)
                return

    def channel_off(ch):
        nonlocal drum
        notes[:] = [n for n in notes if n.ch != ch]
        if drum is not None and drum["ch"] == ch:
            drum = None

    def allocate():
        # one voice per part first, then the other notes
        parts = {}
        for n in notes:
            p = parts.get(n.ch)
            if p is None or _note_first(n.kind, n.note, p.note):
                parts[n.ch] = n
        chosen = []
        while len(chosen) < 3:
            pool = [n for n in parts.values() if n not in chosen]
            if not pool:
                pool = [n for n in notes if n not in chosen]
            if not pool:
                break
            chosen.append(max(pool, key=rank))
        # a note keeps its voice; the others take a free one from A up
        for v in range(3):
            if voices[v] not in chosen:
                voices[v] = None
        for n in chosen:
            if n not in voices:
                voices[voices.index(None)] = n

    def drum_voice():
        # a free voice, else for a kick or tom the bass, else the one
        # playing the least important note
        host, host_prio = 0, 0xFF
        for v in (2, 1, 0):
            n = voices[v]
            if n is None:
                return v
            p = n.kind & PRIORITY
            if drum["period"] and p == BASS:
                p = 0
            if p < host_prio:
                host, host_prio = v, p
        return host

    # the synth runs tick by tick, sharing the voices again after each
    # tick's messages; the frames sample its registers
    ei = 0
    out = []
    for now in range((total - 1) * SYNTH_HZ // TICK_HZ + 1):
        while ei < len(timed) and timed[ei][0] <= now:
            ev = timed[ei]
            ei += 1
            kind, ch = ev[1], ev[2]
            if kind == "on":
                note_on(ev[0], ch, ev[3], ev[4])
            elif kind == "off":
                note_off(ch, ev[3])
            elif kind == "cc":
                if ev[3] == 7:
                    volume[ch] = ev[4]
                elif ev[3] == 11:
                    expression[ch] = ev[4]
                elif ev[3] in (120, 123):       # sound / notes off
                    channel_off(ch)
                elif ev[3] == 121:              # reset controllers
                    expression[ch] = 127
                    bend[ch] = 0.0
            elif kind == "prog":
                program[ch] = ev[3]
            elif kind == "bend":                # +/- 2 semitones
                bend[ch] = ev[3] / 256.0
        allocate()
        if now != len(out) * SYNTH_HZ // TICK_HZ:
            continue

        levels = [0, 0, 0]
        mix = 0x3F                       # all off (1 = disabled)
        for v in range(3):
            mix &= ~(1 << v)             # tone on: silent at level 0
            n = voices[v]
            if n is None:
                continue
            age = now - n.tick
            prio = n.kind & PRIORITY

            # a held melodic note gets a vibrato after a while
            vib = 0
            if (not n.kind & DECAY and prio in (LEAD, PAD)
                    and n.note < VIBRATO_TOP and age >= VIBRATO_DELAY):
                vib = VIBRATO[((age - VIBRATO_DELAY) * 3 >> 3) & 7]
            note = n.note
            while note < NOTE_FLOOR:
                note += 12
            periods[v] = _period(note + (bend[n.ch] + vib) / 16.0)

            octave = 0
            nn = n.note
            while nn >= 30 and octave < 6:
                nn -= 12
                octave += 1
            level = level_of(n.ch, n.vel) + LOUDNESS[program[n.ch]][octave]

            # plucked and struck notes fade, the others have an
            # accent, melodic notes settle and pads swell
            if n.kind & DECAY:
                level -= min(age >> 4, 6)
            elif prio == PAD:
                level -= 1 + sum(age < SWELL * i for i in (1, 2, 3))
            elif prio == LEAD:
                level -= (age >= ACCENT) + (age >= SETTLE)
            elif prio == BASS:
                level -= age >= ACCENT
            levels[v] = max(0, min(15, level))

        # the drum sounds over a voice
        dl = drum_level(now)
        if drum is not None and dl == 0:
            drum = None
        if drum is not None:
            k = DRUM_KINDS[drum["kind"]]
            age = now - drum["tick"]
            v = drum_voice()
            if drum["period"]:
                # a kick or tom: its own falling tone
                periods[v] = min(drum["period"] + drum["sweep"] * age,
                                 0xFFF)
                levels[v] = min(15, dl)
                if k[0]:
                    mix &= ~(8 << v)
            else:
                # noise: on a free voice, or instead of the least
                # important note (noise over a tone sounds its pitch),
                # a cymbal only briefly instead of a melody or the bass
                n = voices[v]
                if (n is None or age < CRASH_OVER
                        or (n.kind & PRIORITY) < LEAD
                        or drum["kind"] < OPEN_HIHAT):
                    mix |= 1 << v
                    mix &= ~(8 << v)
                    levels[v] = min(15, dl)
            if mix & 0x38 != 0x38:
                noise = k[0]

        regs = [0] * 14
        for v in range(3):
            regs[2 * v] = periods[v] & 0xFF
            regs[2 * v + 1] = (periods[v] >> 8) & 0x0F
            regs[8 + v] = levels[v]
        regs[6] = noise
        regs[7] = mix
        out.append(regs)
    return out


def delta_encode(frames, keyframes=()):
    """Pack register frames as (mask, changed bytes) deltas. A keyframe
    (the loop's start) sets registers 0-12 whether they changed or not,
    so the song loops back to exactly its state."""
    shadow = [None] * 14
    blob = bytearray()
    for n, regs in enumerate(frames):
        if n in keyframes:
            shadow[:13] = [None] * 13
        mask = 0
        payload = bytearray()
        for r in range(14):
            if regs[r] != shadow[r]:
                mask |= 1 << r
                payload.append(regs[r])
                shadow[r] = regs[r]
        blob += struct.pack(">H", mask) + payload
    return blob


def cmd_midi(args):
    frames = midi_to_frames(args.input)
    loop = min(args.loop, len(frames) - 1)
    blob = delta_encode(frames, (loop,))
    with open(args.output, "wb") as f:
        f.write(b"STM1")
        f.write(struct.pack(">HHHH", TICK_HZ, len(frames), loop, 0))
        f.write(blob)
    print("wrote %s (%d frames = %.1fs at %dHz, %d bytes)"
          % (args.output, len(frames), len(frames) / TICK_HZ,
             TICK_HZ, 12 + len(blob)))


# ------------------------------------------------------------------
# YM2151 (OPM) music
#
# \`opm\` reads a VGM log of a YM2151 (eight FM channels of four
# operators) and reduces it to the YM2149's three square-wave voices
# and noise. It models each channel frame by frame: its loudness from
# its carrier operators' total levels and envelopes (the envelope
# generator worked out stage by stage from its rates), and its pitch
# from the key code and fraction, the operators' multiples and coarse
# detunes. Each instrument (a channel's operator settings at a key-on)
# that keeps to one or two pitches, or whose operators are tuned
# inharmonically, is a drum, played by kind as noise or a falling tone
# with the FM envelope's level. The voices go, frame by frame, to the
# loudest melodic parts, a part keeping its rank while its note
# sounds; a unison or an octave doubling counts once. The two most
# important parts play on voices A and B, each keeping its voice, the
# third on C, where a drum sounds over it (or on a free voice): a
# player whose YM2149 also plays sound effects can give them voice C
# and lose the least. The writes take effect in order, as on a chip
# they reach with time between them: a key off then on restarts a note
# even within one VGM sample (a log made a tick at a time often has
# them so).

OPM_REF_CLOCK = 3579545      # the clock the YM2151's note table is for
VGM_RATE = 44100
OPM_SUB = 8                  # envelope samples per frame (peak taken)
OPM_FLOOR = 42               # dB under the song's peak: silent
OPM_HELD = 6                 # dB of rank a sounding part keeps its voice by
OPM_KEYED = 6                # dB of rank a keyed note has over a tail
OPM_MOD_ACTIVE = 0x1C0       # attenuation under which a modulator counts
OPM_KICK_TOP = 36            # MIDI note: drums under it kick, harmonic
                             # ones over it are toms
OPM_HAT_HZ = 2000            # noisy drums brighter than this are hats

# the envelope generator's attenuation increments: per rate, eight
# steps of four bits (the YM2151's table, as documented by ymfm)
OPM_EG_STEPS = (
    0x00000000, 0x00000000, 0x10101010, 0x10101010,
    0x10101010, 0x10101010, 0x11101110, 0x11101110) + (
    0x10101010, 0x10111010, 0x11101110, 0x11111110) * 10 + (
    0x11111111, 0x21112111, 0x21212121, 0x22212221,
    0x22222222, 0x42224222, 0x42424242, 0x44424442,
    0x44444444, 0x84448444, 0x84848484, 0x88848884,
    0x88888888, 0x88888888, 0x88888888, 0x88888888)
OPM_EG_STEP = [sum((v >> (4 * i)) & 15 for i in range(8)) / 8
               for v in OPM_EG_STEPS]
OPM_EG_PERIOD = [1 << max(0, 11 - (r >> 2)) for r in range(64)]

# per algorithm: each carrier and the operators modulating it, as
# register slot offsets (M1 0, M2 8, C1 16, C2 24)
OPM_CHAINS = ({24: (0, 16, 8)},) * 4 + (
    {16: (0,), 24: (8,)}, {8: (0,), 16: (0,), 24: (0,)},
    {16: (0,), 8: (), 24: ()}, {0: (), 8: (), 16: (), 24: ()})
OPM_KEYON = (0, 16, 8, 24)   # register $08 bits 3-6: M1 C1 M2 C2
# a key code's note in semitones over C#: twelve over sixteen codes, the
# gaps sounding the note above (15 the next octave's C#)
OPM_NOTE = tuple(c - (c >> 2) for c in range(16))
OPM_DT2 = (0, 600, 781, 950)  # coarse detune, cents
EG_ATTACK, EG_DECAY, EG_SUSTAIN, EG_RELEASE = range(4)


def read_vgm(path):
    """YM2151 writes of a VGM (or gzipped VGZ) file: (clock,
    [(seconds, register, value)], loop start in seconds or None,
    length in seconds)."""
    d = open(path, "rb").read()
    if d[:2] == b"\\x1f\\x8b":
        d = gzip.decompress(d)
    if d[:4] != b"Vgm ":
        die(path + " is not a VGM file")
    version = struct.unpack("<I", d[8:12])[0]
    total, loop_off, loop_samples = struct.unpack("<III", d[0x18:0x24])
    clock = struct.unpack("<I", d[0x30:0x34])[0] & 0x3FFFFFFF \\
        if version >= 0x110 else 0
    if not clock:
        die(path + " has no YM2151")
    start = 0x34 + struct.unpack("<I", d[0x34:0x38])[0] \\
        if version >= 0x150 else 0x40
    loop_at = 0x1C + loop_off if loop_off else None
    loop = None
    events = []
    t = 0
    i = start
    # operand bytes of the commands that are not the YM2151's
    sizes = {0x4F: 1, 0x50: 1, 0x90: 4, 0x91: 4, 0x92: 5, 0x93: 10,
             0x94: 1, 0x95: 4}
    while i < len(d):
        if i == loop_at:
            loop = t
        c = d[i]
        if c == 0x54:
            events.append((t / VGM_RATE, d[i + 1], d[i + 2]))
            i += 3
        elif c == 0x61:
            t += d[i + 1] | d[i + 2] << 8
            i += 3
        elif c in (0x62, 0x63):
            t += 735 if c == 0x62 else 882
            i += 1
        elif 0x70 <= c <= 0x8F:
            t += (c & 15) + (c < 0x80)
            i += 1
        elif c == 0x66:
            break
        elif c == 0x67:
            i += 7 + struct.unpack("<I", d[i + 3:i + 7])[0]
        elif c in sizes:
            i += 1 + sizes[c]
        elif 0x30 <= c <= 0x3F:
            i += 2
        elif 0x40 <= c <= 0x5F or 0xA0 <= c <= 0xBF:
            i += 3
        elif 0xC0 <= c <= 0xDF:
            i += 4
        elif c >= 0xE0:
            i += 5
        else:
            die("unknown VGM command 0x%02X at 0x%X" % (c, i))
    return (clock, events, None if loop is None else loop / VGM_RATE,
            max(t, total) / VGM_RATE)


class _OpmOp:
    __slots__ = ("att", "state", "key")

    def __init__(self):
        self.att = 1023.0
        self.state = EG_RELEASE
        self.key = False


class _Opm:
    """The registers, and each operator's envelope."""

    def __init__(self, clock):
        self.clock = clock
        self.reg = [0] * 256
        self.ops = [_OpmOp() for _ in range(32)]
        self.eg_hz = clock / 192.0    # one envelope step per 3 samples

    def rate(self, slot, state):
        r = self.reg
        ksr = (r[0x28 + (slot & 7)] >> 2 & 31) >> (r[0x80 + slot] >> 6 ^ 3)
        if state == EG_RELEASE:
            raw = (r[0xE0 + slot] & 15) * 4 + 2
        else:
            raw = (r[(0x80, 0xA0, 0xC0)[state] + slot] & 31) * 2
        return min(63, raw + ksr) if raw else 0

    def write(self, a, v):
        """Returns whether a carrier was keyed on (a note starts)."""
        r = self.reg
        r[a] = v
        if a != 0x08:
            return False
        ch = v & 7
        chains = OPM_CHAINS[r[0x20 + ch] & 7]
        started = False
        for i, base in enumerate(OPM_KEYON):
            op = self.ops[base + ch]
            on = bool(v & (8 << i))
            if on and not op.key:
                op.state = EG_ATTACK
                if self.rate(base + ch, EG_ATTACK) >= 62:
                    op.att = 0.0
                started |= base in chains
            elif op.key and not on:
                op.state = EG_RELEASE
            op.key = on
        return started

    def advance(self, seconds):
        """Run every envelope on by this time, each stage in closed
        form from its average step."""
        ticks = seconds * self.eg_hz
        for slot, op in enumerate(self.ops):
            t = ticks
            while t > 0 and (op.att < 1023 or op.state == EG_ATTACK):
                rate = self.rate(slot, op.state)
                if op.state == EG_ATTACK:
                    if rate >= 62 or op.att <= 0:
                        op.att = 0.0
                        op.state = EG_DECAY
                        continue
                    if not rate:
                        break
                    k = 1 - OPM_EG_STEP[rate] / 16   # per step taken
                    p = OPM_EG_PERIOD[rate]
                    need = math.log(op.att + 1) / -math.log(k) * p
                    if need >= t:
                        op.att = (op.att + 1) * k ** (t / p) - 1
                        break
                    t -= need
                    op.att = 0.0
                    op.state = EG_DECAY
                    continue
                slope = OPM_EG_STEP[rate] / OPM_EG_PERIOD[rate]
                if op.state == EG_DECAY:
                    sl = self.reg[0xE0 + slot] >> 4
                    sl = (31 if sl == 15 else sl) << 5
                    if op.att >= sl:
                        op.state = EG_SUSTAIN
                        continue
                    if not slope:
                        break
                    need = (sl - op.att) / slope
                    if need < t:
                        t -= need
                        op.att = float(sl)
                        op.state = EG_SUSTAIN
                        continue
                op.att = min(1023.0, op.att + slope * t)
                break

    def attenuation(self, slot):
        return min(1023.0, self.ops[slot].att
                   + (self.reg[0x60 + slot] & 127) * 8)

    def channel(self, ch):
        """(amplitude, pitch as a MIDI note, loudest carrier's frequency
        in Hz, inharmonic): amplitude 1 is one carrier at full level on
        both sides, the mono mix's, so a channel on one side has half."""
        r = self.reg
        sides = (r[0x20 + ch] >> 6 & 1) + (r[0x20 + ch] >> 7)
        if not sides:
            return 0.0, 0.0, 0.0, False
        chains = OPM_CHAINS[r[0x20 + ch] & 7]
        amps = {base: 2.0 ** (-self.attenuation(base + ch) / 64)
                for base in chains}
        loudest = max(amps, key=amps.get)
        if amps[loudest] < 1e-4:
            return 0.0, 0.0, 0.0, False
        # the fundamental: the base frequency times the greatest
        # common divisor of the multiples of the carriers heard (within
        # 12dB of the loudest) and of the modulators that count on
        # them; coarse detunes that differ make the sound inharmonic
        ops = set()
        for base, a in amps.items():
            if a * 4 >= amps[loudest]:
                ops.add(base)
                ops.update(m for m in chains[base]
                           if self.attenuation(m + ch) < OPM_MOD_ACTIVE)
        g = 0
        for s in ops:
            g = math.gcd(g, (r[0x40 + s + ch] & 15) * 2 or 1)
        dt2 = {r[0xC0 + s + ch] >> 6 for s in ops}
        kc = r[0x28 + ch]
        base = ((kc >> 4 & 7) * 12 + OPM_NOTE[kc & 15]
                + (r[0x30 + ch] >> 2) / 64.0
                + OPM_DT2[r[0xC0 + loudest + ch] >> 6] / 100.0
                + 12 * math.log2(self.clock / OPM_REF_CLOCK) + 13)
        carrier = (440.0 * 2 ** ((base - 69) / 12)
                   * ((r[0x40 + loudest + ch] & 15) or 0.5))
        noise = ch == 7 and loudest == 24 and r[0x0F] & 0x80
        amp = math.sqrt(sum(a * a for a in amps.values())) * sides / 2
        return (amp, base + 12 * math.log2(g / 2), carrier,
                len(dt2) > 1 or bool(noise))


def _opm_instrument(r, ch):
    """A channel's instrument: its connection, feedback and operator
    settings, but for the carriers' total levels (its volume)."""
    chains = OPM_CHAINS[r[0x20 + ch] & 7]
    return (r[0x20 + ch] & 0x3F, ch == 7 and r[0x0F] & 0x80) + tuple(
        (r[0x40 + s + ch], r[0x80 + s + ch], r[0xA0 + s + ch] & 31,
         r[0xC0 + s + ch], r[0xE0 + s + ch],
         None if s in chains else r[0x60 + s + ch] & 127)
        for s in (0, 8, 16, 24))


class _OpmPart:
    """A channel in one frame."""
    __slots__ = ("amp", "pitch", "hz", "inharmonic", "keyed", "start",
                 "inst")


def opm_analyse(clock, events, nframes):
    """Each frame's eight channels (_OpmPart, at the frame's loudest
    moment), and per instrument the notes it starts."""
    opm = _Opm(clock)
    inst_ids = {}
    notes = []                    # per instrument: (frame, channel, kc)
    inst = [None] * 8
    start = [-1] * 8              # frame the channel's note started
    out = []
    i, t = 0, 0.0
    step = 1.0 / (TICK_HZ * OPM_SUB)
    for f in range(nframes):
        row = []
        for ch in range(8):
            p = _OpmPart()
            p.amp = 0.0
            p.pitch = p.hz = 0.0
            p.inharmonic = False
            row.append(p)
        for s in range(OPM_SUB):
            end = (f * OPM_SUB + s + 1) * step
            while i < len(events) and events[i][0] < end:
                et, a, v = events[i]
                i += 1
                if et > t:
                    opm.advance(et - t)
                    t = et
                if opm.write(a, v):
                    ch = v & 7
                    sig = _opm_instrument(opm.reg, ch)
                    n = inst_ids.setdefault(sig, len(inst_ids))
                    if n == len(notes):
                        notes.append([])
                    notes[n].append((f, ch, opm.reg[0x28 + ch]))
                    inst[ch], start[ch] = n, f
            opm.advance(end - t)
            t = end
            for ch in range(8):
                amp, pitch, hz, inharmonic = opm.channel(ch)
                p = row[ch]
                if amp > p.amp:
                    p.amp, p.pitch, p.hz, p.inharmonic = (amp, pitch, hz,
                                                          inharmonic)
        for ch in range(8):
            p = row[ch]
            p.keyed = any(opm.ops[b + ch].key
                          for b in OPM_CHAINS[opm.reg[0x20 + ch] & 7])
            p.start, p.inst = start[ch], inst[ch]
        out.append(row)
    return out, notes


def opm_drums(frames, notes):
    """The drum kind of each instrument (None: melodic). A drum keeps
    to one or two pitches, or is inharmonic; then by its pitch,
    brightness and length: kick, snare, hi-hats or cymbal, else a
    (tuned) tom."""
    kinds = []
    for n, hits in enumerate(notes):
        pitches = len({kc for _f, _ch, kc in hits})
        firsts = [frames[f][ch] for f, ch, _kc in hits]
        inharmonic = sum(p.inharmonic for p in firsts) * 2 > len(firsts)
        if not ((pitches <= 2 and len(hits) >= 4)
                or (inharmonic and pitches <= 4)):
            kinds.append(None)
            continue
        # how long a hit lasts: frames until 18dB under its peak
        lengths = []
        for f, ch, _kc in hits:
            peak = frames[f][ch].amp
            g = f
            while (g + 1 < len(frames) and frames[g + 1][ch].start == f
                   and frames[g + 1][ch].amp * 8 > peak):
                g += 1
            lengths.append(g - f + 1)
        lengths.sort()
        length = lengths[len(lengths) // 2]
        pitch = sorted(p.pitch for p in firsts)[len(firsts) // 2]
        hz = sorted(p.hz for p in firsts)[len(firsts) // 2]
        if pitch < OPM_KICK_TOP:
            kind = KICK
        elif not inharmonic:
            kind = TOM
        elif hz < OPM_HAT_HZ:
            kind = SNARE
        else:
            kind = HIHAT if length <= 4 else (OPEN_HIHAT if length <= 15
                                              else CYMBAL)
        kinds.append(kind)
    return kinds


def opm_to_frames(clock, events, length):
    """Render YM2151 writes to 14-byte YM register frames."""
    nframes = max(1, int(length * TICK_HZ + 0.5))
    frames, notes = opm_analyse(clock, events, nframes)
    drums = opm_drums(frames, notes)

    # levels: 3dB a level, the song's loudest moment at 15
    peaks = sorted(max(p.amp for p in row) for row in frames)
    ref = peaks[min(len(peaks) - 1, len(peaks) * 999 // 1000)] or 1.0
    floor = ref * 10 ** (-OPM_FLOOR / 20)

    def level(amp):
        if amp <= floor:
            return 0
        return max(0, min(15, 15 + round(20 * math.log10(amp / ref) / 3)))

    voices = [None, None, None]       # the channel each voice plays
    periods = [0, 0, 0]
    noise = 0
    out = []
    for row in frames:
        # the melodic parts by rank: louder, keyed before a tail, a part
        # already on a voice keeping it; unisons and octave doublings
        # (started together) count once
        parts = []
        for ch, p in enumerate(row):
            if p.inst is None or drums[p.inst] is not None or p.amp <= floor:
                continue
            rank = (20 * math.log10(p.amp / ref) + OPM_KEYED * p.keyed
                    + OPM_HELD * (ch in voices))
            parts.append((rank, ch))
        parts.sort(reverse=True)
        chosen = []
        for rank, ch in parts:
            p = row[ch]
            for c in chosen:
                q = row[c]
                d = abs(p.pitch - q.pitch)
                if abs(p.start - q.start) <= 1 and min(
                        abs(d), abs(d - 12), abs(d - 24)) < 0.5:
                    break
            else:
                chosen.append(ch)
                if len(chosen) == 3:
                    break
        # the two most important parts on voices A and B, each keeping
        # its voice, the third on C
        top = chosen[:2]
        for v in (0, 1):
            if voices[v] not in top:
                voices[v] = None
        for ch in top:
            if ch not in voices[:2]:
                voices[voices.index(None)] = ch
        voices[2] = chosen[2] if len(chosen) == 3 else None

        levels = [0, 0, 0]
        mix = 0x3F
        for v in range(3):
            mix &= ~(1 << v)
            ch = voices[v]
            if ch is None:
                continue
            p = row[ch]
            pitch = p.pitch
            while pitch < NOTE_FLOOR:
                pitch += 12
            periods[v] = _period(pitch)
            levels[v] = level(p.amp)

        # the drum: the most important sounding, a new hit before a tail
        drum = None
        for ch, p in enumerate(row):
            if p.inst is None or drums[p.inst] is None:
                continue
            lv = level(p.amp) + DRUM_KINDS[drums[p.inst]][3]
            if lv <= 0:
                continue
            key = (drums[p.inst] <= TOM, p.start, lv)
            if drum is None or key > drum[0]:
                drum = (key, ch, lv)
        if drum is not None:
            _key, ch, lv = drum
            p = row[ch]
            kind = drums[p.inst]
            k = DRUM_KINDS[kind]
            age = (len(out) - p.start) * SYNTH_HZ // TICK_HZ
            if k[4] and age >= k[1]:
                lv = 0                    # a falling tone is short
            if lv > 0:
                # C, unless it plays a part and A or B is free
                v = 2
                if voices[2] is not None and None in voices:
                    v = voices.index(None)
                if k[4]:
                    if kind == TOM:
                        pitch = p.pitch
                        while pitch < NOTE_FLOOR:
                            pitch += 12
                        period = _period(pitch)
                        sweep = period >> 4
                    else:
                        period, sweep = k[4], k[5]
                    periods[v] = min(period + sweep * age, 0xFFF)
                    mix &= ~(1 << v)
                    mix |= 8 << v
                else:
                    mix |= 1 << v
                    mix &= ~(8 << v)
                    noise = k[0]
                levels[v] = min(15, lv)

        regs = [0] * 14
        for v in range(3):
            regs[2 * v] = periods[v] & 0xFF
            regs[2 * v + 1] = periods[v] >> 8
            regs[8 + v] = levels[v]
        regs[6] = noise
        regs[7] = mix
        out.append(regs)
    return out, drums, notes


def cmd_opm(args):
    clock, events, loop, length = read_vgm(args.input)
    frames, drums, notes = opm_to_frames(clock, events, length)
    looped = loop is not None
    loop_frame = min(int(loop * TICK_HZ + 0.5), len(frames) - 1) \\
        if looped else len(frames) - 1
    if not looped:
        frames.append([0] * 7 + [0x3F] + [0] * 6)   # then silence
        loop_frame = len(frames) - 1
    blob = delta_encode(frames, (loop_frame,))
    with open(args.output, "wb") as f:
        f.write(b"STM1")
        f.write(struct.pack(">HHHH", TICK_HZ, len(frames), loop_frame, 0))
        f.write(blob)
    kinds = ("kick", "snare", "clap", "tom", "hi-hat", "open hi-hat",
             "cymbal", "click")
    for n, hits in enumerate(notes):
        if drums[n] is not None and args.verbose:
            print("  drum: instrument %d on channel %s, %d hits: %s"
                  % (n, ",".join(str(c) for c in sorted({h[1] for h in hits})),
                     len(hits), kinds[drums[n]]))
    print("wrote %s (%d frames = %.1fs at %dHz, loop from %d, %d bytes)"
          % (args.output, len(frames), len(frames) / TICK_HZ, TICK_HZ,
             loop_frame, 12 + len(blob)))


def parse_spec(text):
    parts = text.split(":")
    if len(parts) < 3:
        die("bad chunk spec: " + text)
    spec = {"type": parts[0], "id": int(parts[1]), "file": parts[2]}
    for opt in parts[3:]:
        if "=" in opt:
            k, v = opt.split("=", 1)
            if k in ("key", "framew", "first", "last", "gap", "space",
                     "outline"):
                spec[k] = int(v)
            elif k in ("tile", "cell"):
                a, b = v.split("x")
                spec[k] = (int(a), int(b))
            elif k == "depth" and v in ("8", "hi"):
                spec[k] = v
            elif k == "map":
                spec[k] = v
            else:
                die("unknown option " + opt)
        elif opt == "low":
            spec["low"] = True
        elif opt == "prop":
            spec["prop"] = True
        else:
            die("unknown option " + opt)
    if spec["type"] != "font" and any(k in spec for k in
                                      ("prop", "gap", "space", "outline")):
        die("prop, gap=, space= and outline= are for fonts")
    # art of up to 256 colours: the 8-plane chunk, or the ST's made
    # from it
    spec["deep"] = bool(spec.get("depth") or spec.get("low")
                        or "map" in spec)
    key = spec.get("key")
    if spec.get("depth") and (spec.get("low") or "map" in spec):
        die("depth= is the 8-plane chunk; low and map= the ST's: "
            "give them on separate specs")
    if spec.get("depth") == "hi" and spec["type"] == "palette":
        die("a palette over the ST's is its depth=8 palette")
    if spec["deep"] and spec["type"] not in ("surface", "sprite",
                                             "tileset", "palette"):
        die("depth=, low and map= are for surfaces, sprites, tilesets "
            "and palettes")
    if spec.get("low") and key is not None and key > 15:
        die("with low, the key is an ST colour, 0-15")
    if spec.get("depth") == "8" and key == 16:
        die("an 8-plane key cannot be 16: it is STDL_TRANSPARENT there")
    if spec.get("depth") == "hi" and key is not None:
        die("with depth=hi the key is the ST chunk's (low:key=N)")
    return spec


# each builder returns (chunk type, payload): depth= picks the type
BUILDERS = {
    "surface": chunk_surface,
    "palette": chunk_palette,
    "sprite": chunk_sprite,
    "tileset": chunk_tileset,
    "font": chunk_font,
}


def cmd_bank(args):
    chunks = []
    for text in args.spec:
        spec = parse_spec(text)
        if spec["type"] not in BUILDERS:
            die("unknown chunk type " + spec["type"])
        ctype, payload = BUILDERS[spec["type"]](spec)
        chunks.append((ctype, spec["id"], payload))
    dirsize = 8 + 12 * len(chunks)
    off = dirsize
    with open(args.output, "wb") as f:
        f.write(b"STDL" + struct.pack(">HH", 1, len(chunks)))
        for ctype, cid, payload in chunks:
            f.write(struct.pack(">HHII", ctype, cid, off, len(payload)))
            off += len(payload)
        for _ctype, _cid, payload in chunks:
            f.write(payload)
    print("wrote %s (%d chunks, %d bytes)"
          % (args.output, len(chunks), off))


def main():
    ap = argparse.ArgumentParser(prog="stdlconv")
    sub = ap.add_subparsers(dest="cmd", required=True)

    p = sub.add_parser("bmp16", help="quantise image to 4bpp BMP")
    p.add_argument("input")
    p.add_argument("output")
    p.add_argument("--colors", type=int, default=16)
    p.add_argument("--st-palette", action="store_true")
    p.add_argument("--keycolor", metavar="RRGGBB",
                   help="preserve this exact colour as index 15")
    p.set_defaults(func=cmd_bmp16)

    p = sub.add_parser("bmp8", help="quantise images together to 8-bit "
                                    "BMPs sharing one palette (SDL2 "
                                    "add-on, SDL_LoadBMP)")
    p.add_argument("input", nargs="+")
    p.add_argument("-o", "--out-dir", default=".",
                   help="where IN's STEM.BMP goes (default .)")
    p.add_argument("--colors", type=int, default=256,
                   help="palette entries at most, 2-256 (default 256)")
    p.add_argument("--tt", action="store_true",
                   help="snap the palette to a TT's 4 bits a channel")
    p.add_argument("--key", metavar="RRGGBB[=N]",
                   help="this exact colour, and transparent pixels, as "
                        "index N alone (default the last)")
    p.add_argument("--zero", metavar="RRGGBB",
                   help="index 0, the border's register, this colour")
    p.add_argument("--border", metavar="X",
                   help="leave index X (0x10-0xF0) unused and black, for "
                        "STDL_SDL2_SetBorderIndex")
    p.add_argument("--dither", action="store_true",
                   help="Floyd-Steinberg (default none: flat areas stay "
                        "flat)")
    p.add_argument("--pal", metavar="FILE",
                   help="also write the palette alone, r g b 255 an entry")
    p.set_defaults(func=cmd_bmp8)

    p = sub.add_parser("bank", help="build an STDL asset bank")
    p.add_argument("output")
    p.add_argument("spec", nargs="+")
    p.set_defaults(func=cmd_bank)

    p = sub.add_parser("pi1", help="convert image to a Degas PI1 "
                                   "(320x200, 16 colours)")
    p.add_argument("input")
    p.add_argument("output")
    p.set_defaults(func=cmd_pi1)

    p = sub.add_parser("embed", help="embed any file as a C array")
    p.add_argument("input")
    p.add_argument("output")
    p.add_argument("--name", default="embedded_data")
    p.set_defaults(func=cmd_embed)

    p = sub.add_parser("midi",
                       help="render a MIDI file to a YM2149 register "
                            "stream (STM) for STDL_Music")
    p.add_argument("input")
    p.add_argument("output")
    p.add_argument("--loop", type=int, default=0,
                   help="frame to loop back to (default 0)")
    p.set_defaults(func=cmd_midi)

    p = sub.add_parser("opm",
                       help="reduce a YM2151 VGM log to a YM2149 "
                            "register stream (STM) for STDL_Music")
    p.add_argument("input")
    p.add_argument("output")
    p.add_argument("-v", "--verbose", action="store_true",
                   help="list the instruments taken for drums")
    p.set_defaults(func=cmd_opm)

    p = sub.add_parser("wav",
                       help="convert WAV (incl. MS ADPCM) to u8 mono "
                            "PCM at an exact STE DMA rate")
    p.add_argument("input")
    p.add_argument("output")
    p.add_argument("--rate", type=int, default=12517,
                   help="6258, 12517, 25033 or 50066 (default 12517)")
    p.set_defaults(func=cmd_wav)

    args = ap.parse_args()
    args.func(args)


if __name__ == "__main__":
    main()
`;const c=`https://cdn.jsdelivr.net/pyodide/v314.0.7/full/`,l=[`convert.py`,`amiga.py`,`gmf.py`,`mod2smf.py`,`voc.py`,`stdlconv.py`],u=`/work/src`,d=`/work/out`;function f(e){let t=e.split(/[\\/]+/).filter(e=>e!==``&&e!==`.`&&e!==`..`);return t.length?t.join(`/`):null}async function p(e,t,n,r,i){let a=e.FS;a.mkdirTree(`/tools`);for(let e of l)a.writeFile(`/tools/${e}`,t[e]);a.mkdirTree(u);for(let e of n){let t=f(e.path);if(t===null)continue;let n=`${u}/${t}`;a.mkdirTree(n.slice(0,n.lastIndexOf(`/`))),a.writeFile(n,e.bytes)}let o=``,s=e=>{o=e.replaceAll(u,`your files`).replaceAll(`${d}/`,`DATA/`).replaceAll(d,`DATA`),i(o)};e.setStdout({batched:s}),e.setStderr({batched:s});let c=[`/tools/convert.py`,...r.speech?[]:[`--no-speech`],u,d];if(e.globals.set(`argv`,e.toPy(c)),e.runPython(`
import runpy, sys
sys.argv = list(argv)
try:
    runpy.run_path(sys.argv[0], run_name='__main__')
    code = 0
except SystemExit as e:
    code = e.code if isinstance(e.code, int) else (0 if e.code is None else 1)
code
`)!==0)throw Error(o.replace(/^convert\.py: /,``)||`the converter stopped`);let p=[],m=(e,t)=>{for(let n of a.readdir(e).sort()){if(n===`.`||n===`..`)continue;let r=`${e}/${n}`;a.isDir(a.stat(r).mode)?m(r,`${t}${n}/`):p.push({name:`${t}${n}`,bytes:a.readFile(r)})}};return m(d,``),p}const m={.../* #__PURE__ */ Object.assign({"../../tools/amiga.py":e,"../../tools/convert.py":t,"../../tools/gmf.py":n,"../../tools/hatari_profile.py":r,"../../tools/lab.py":i,"../../tools/mod2smf.py":a,"../../tools/voc.py":o}),.../* #__PURE__ */ Object.assign({"../../extern/stdl/tools/stdlconv/stdlconv.py":s})},h=Object.fromEntries(Object.entries(m).map(([e,t])=>[e.slice(e.lastIndexOf(`/`)+1),t])),g=(e,t=[])=>self.postMessage(e,t);self.onmessage=async e=>{try{for(let e of l)if(!(e in h))throw Error(`${e} is missing from this page`);g({type:`stage`,stage:`loading`});let{loadPyodide:t}=await import(
/* @vite-ignore */
`${c}pyodide.mjs`),n=await t({indexURL:c});g({type:`stage`,stage:`converting`});let r=await p(n,h,e.data.files.map(e=>({path:e.path,bytes:new Uint8Array(e.bytes)})),{speech:e.data.speech},e=>g({type:`log`,line:e}));g({type:`done`,files:r},r.map(e=>e.bytes.buffer))}catch(e){g({type:`error`,message:e.message})}};