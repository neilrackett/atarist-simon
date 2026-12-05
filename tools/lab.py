#!/usr/bin/env python3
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
