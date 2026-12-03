#!/usr/bin/env python3
# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later
"""
hatari_profile.py PROFILE [N]

The N functions (30 if not given) that took the most cycles in a profile
Hatari's debugger saved (`profile save PATH`): each one's own cycles and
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
    call = re.compile(r"= (\d+) s (\d+)/(\d+)/(\d+) (\d+)/(\d+)/(\d+)")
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
        sys.stderr.write("hatari_profile.py: no calls in %s\n" % argv[1])
        return 1
    print("%d cycles, %.1fs at %dHz" % (cycles, cycles / hz, hz))
    for name, c in sorted(own.items(), key=lambda kv: -kv[1])[:top]:
        print("%-28s %6.2f%% %12d own %12d with calls"
              % (name, 100.0 * c / cycles, c, total[name]))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
