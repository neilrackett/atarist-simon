#!/usr/bin/env python3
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
        "name": "Simon the Sorcerer, English DOS CD (ScummVM's \"Infocom CD\")",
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
        "name": "Simon the Sorcerer, English CD demo (ScummVM's DOS or Acorn \"CD Demo\")",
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
    "name": "Simon the Sorcerer, English Amiga OCS floppy (ScummVM's \"OCS Floppy\")",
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
    sys.stderr.write("convert.py: %s\n" % msg)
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
    if head != b"IBK\x1a" or os.path.getsize(p) != IBK_SIZE:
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
