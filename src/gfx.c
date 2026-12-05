/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * gfx.c: the pictures. The decoders, the clipping, drawImage and the
 * paths it takes for each kind of picture, and the calls that start an
 * animation or put a picture in a window. From ScummVM's gfx.cpp, with
 * drawImage_init, vc10_uncompressFlip and vc10_flip from vga.cpp, and
 * convertAmigaImage, which makes the Amiga's planar pictures a byte a
 * pixel, from res_ami.cpp.
 *
 * The screen is _screenSurface. Windows 3, 4 and 10 and up draw into
 * _window4BackScn and reach the screen in displayScreen (draw.c), which
 * marks what it copies; the others draw straight onto the screen, and
 * drawImage marks the box each draw writes.
 */

#include <stdlib.h>

#include "agos.h"
#include "sys.h"

/* what a long's address must have clear: a 68000 reads one at any even
 * address, and the host's sanitizer wants four */
#ifdef __m68k__
#define LONG_ALIGN 1
#else
#define LONG_ALIGN 3
#endif

/* AGOSEngine's _videoBuf1: where a flipped picture is unpacked */
static byte _videoBuf1[32000] __attribute__((aligned(LONG_ALIGN + 1)));

/* --- the decoders ----------------------------------------------------- */

byte *vc10_depackColumn(VC10_state *vs)
{
    int8 a = vs->depack_cont;
    const byte *src = vs->srcPtr;
    byte *dst = vs->depack_dest;
    uint16 dh = vs->dh;
    byte color;

    if (a == -0x80)
        a = *src++;

    for (;;) {
        if (a >= 0) {
            color = *src++;
            do {
                *dst++ = color;
                if (!--dh) {
                    if (--a < 0)
                        a = -0x80;
                    else
                        src--;
                    goto get_out;
                }
            } while (--a >= 0);
        } else {
            do {
                *dst++ = *src++;
                if (!--dh) {
                    if (++a == 0)
                        a = -0x80;
                    goto get_out;
                }
            } while (++a != 0);
        }
        a = *src++;
    }

get_out:
    vs->srcPtr = src;
    vs->depack_cont = a;
    return vs->depack_dest + vs->y_skip;
}

void vc10_skip_cols(VC10_state *vs)
{
    while (vs->x_skip) {
        vc10_depackColumn(vs);
        vs->x_skip--;
    }
}

void decodeColumn(byte *dst, const byte *src, uint16 height, uint16 pitch)
{
    int8 reps = (int8)0x80;
    byte color;
    byte *dstPtr = dst;
    uint h = height, w = 8;

    for (;;) {
        reps = *src++;
        if (reps >= 0) {
            color = *src++;

            do {
                *dst = color;
                dst += pitch;

                /* reached bottom? */
                if (--h == 0) {
                    /* reached right edge? */
                    if (--w == 0)
                        return;
                    dst = ++dstPtr;
                    h = height;
                }
            } while (--reps >= 0);
        } else {

            do {
                *dst = *src++;
                dst += pitch;

                /* reached bottom? */
                if (--h == 0) {
                    /* reached right edge? */
                    if (--w == 0)
                        return;
                    dst = ++dstPtr;
                    h = height;
                }
            } while (++reps != 0);
        }
    }
}

void decodeRow(byte *dst, const byte *src, uint16 width, uint16 pitch)
{
    int8 reps = (int8)0x80;
    byte color;
    byte *dstPtr = dst;
    uint w = width, h = 8;

    for (;;) {
        reps = *src++;
        if (reps >= 0) {
            color = *src++;

            do {
                *dst++ = color;

                /* reached right edge? */
                if (--w == 0) {
                    /* reached bottom? */
                    if (--h == 0)
                        return;
                    dstPtr += pitch;
                    dst = dstPtr;
                    w = width;
                }
            } while (--reps >= 0);
        } else {

            do {
                *dst++ = *src++;

                /* reached right edge? */
                if (--w == 0) {
                    /* reached bottom? */
                    if (--h == 0)
                        return;
                    dstPtr += pitch;
                    dst = dstPtr;
                    w = width;
                }
            } while (++reps != 0);
        }
    }
}

/* a byte's two pixels the other way round */
#define SWAP_PIXELS(b) ((byte)(((b) >> 4) | ((b) << 4)))

/* AGOS unpacks the columns a row below the buffer's top, then flips
 * each row up into place. Here each column is unpacked straight to
 * where the flip puts it, its pixels swapped: the same rows, without a
 * second pass over every byte. */
byte *vc10_uncompressFlip(const byte *src, uint16 w, uint16 h)
{
    byte *dst, *dstPtr;
    byte color;
    int8 cur = -0x80;
    uint w_cur;

    w *= 8;
    w_cur = w;

    dstPtr = _videoBuf1 + w;

    do {
        uint h_cur = h;

        dst = --dstPtr;

        if (cur == -0x80)
            cur = *src++;

        for (;;) {
            if (cur >= 0) {
                /* rle_same */
                color = SWAP_PIXELS(*src);
                src++;
                do {
                    *dst = color;
                    dst += w;
                    if (!--h_cur) {
                        if (--cur < 0)
                            cur = -0x80;
                        else
                            src--;
                        goto next_line;
                    }
                } while (--cur >= 0);
            } else {
                /* rle_diff */
                do {
                    *dst = SWAP_PIXELS(*src);
                    src++;
                    dst += w;
                    if (!--h_cur) {
                        if (++cur == 0)
                            cur = -0x80;
                        goto next_line;
                    }
                } while (++cur != 0);
            }
            cur = *src++;
        }
    next_line:
        ;
    } while (--w_cur);

    return _videoBuf1;
}

byte *vc10_flip(const byte *src, uint16 w, uint16 h)
{
    byte *dstPtr;
    uint i;

    if (getFeatures() & GF_32COLOR) {
        /* a byte a pixel, as convertAmigaImage left it */
        w *= 16;
        assert_bounds(mulu16(w, h) <= sizeof(_videoBuf1), __FILE__, __LINE__);
        dstPtr = _videoBuf1 + w;

        do {
            byte *dst = dstPtr;
            for (i = 0; i != w; ++i) {
                *--dst = src[i];
            }

            src += w;
            dstPtr += w;
        } while (--h);

        return _videoBuf1;
    }

    w *= 8;
    dstPtr = _videoBuf1 + w;

    do {
        byte *dst = dstPtr;
        for (i = 0; i != w; ++i) {
            *--dst = SWAP_PIXELS(src[i]);
        }

        src += w;
        dstPtr += w;
    } while (--h);

    return _videoBuf1;
}

/* --- the Amiga's pictures (res_ami.cpp) ---------------------------------- */

/* AGOSEngine's _planarBuf: the picture convertAmigaImage made, a byte a
 * pixel; kept, and grown when a picture needs more */
static byte *_planarBuf;
static uint32 _planarSize;

/* a nibble's four pixels a byte each, the leftmost first: each byte
 * holds the nibble's bit for it in bit 0 */
static const uint32 nibbleBytes[16] = {
    0x00000000, 0x00000001, 0x00000100, 0x00000101,
    0x00010000, 0x00010001, 0x00010100, 0x00010101,
    0x01000000, 0x01000001, 0x01000100, 0x01000101,
    0x01010000, 0x01010001, 0x01010100, 0x01010101
};

/* nibbleBytes shifted to each of five planes' bit, made at the first
 * picture: a room's 32 colours a nibble of each plane at a time with no
 * shift or loop for the planes */
static uint32 planeBytes[5][16];

/* bitplaneToChunky and bitplaneToChunkyText: the 16 pixels of a word of
 * each of COLORDEPTH planes, the plane-0 bit the colour's lowest. Five
 * planes give a byte a pixel; four, two pixels a byte, or a byte a
 * pixel with 0xC0 added to all but colour 0 for TEXT. A nibble of the
 * planes at a time, through a table, rather than AGOS's bit at a time. */
static byte *bitplaneToChunky(const uint16 *w, uint8 colorDepth, byte *dst, bool text)
{
    int g, p, k;

    if (colorDepth > 4) {
        /* the rightmost four pixels first; DST is even, in _planarBuf */
        uint w0 = w[0], w1 = w[1], w2 = w[2], w3 = w[3], w4 = w[4];

        for (k = 12; k >= 0; k -= 4) {
            uint32 v = planeBytes[0][w0 & 15] | planeBytes[1][w1 & 15] | planeBytes[2][w2 & 15]
                       | planeBytes[3][w3 & 15] | planeBytes[4][w4 & 15];

#ifdef __m68k__
            *(uint32_a *)(dst + k) = v;
#else
            write_be32(dst + k, v);
#endif
            w0 >>= 4;
            w1 >>= 4;
            w2 >>= 4;
            w3 >>= 4;
            w4 >>= 4;
        }
        return dst + 16;
    }
    for (g = 12; g >= 0; g -= 4) {
        uint32 v = 0;

        for (p = 0; p < colorDepth; p++) {
            v |= nibbleBytes[(w[p] >> g) & 15] << p;
        }
        if (text) {
            for (k = 24; k >= 0; k -= 8) {
                byte color = (byte)(v >> k);
                *dst++ = color ? color | 0xC0 : 0;
            }
        } else {
            *dst++ = (byte)(((v >> 20) & 0xF0) | ((v >> 16) & 0x0F));
            *dst++ = (byte)(((v >> 4) & 0xF0) | (v & 0x0F));
        }
    }
    return dst;
}

/* uncompressPlane, a word at a time: a byte n, then n+1 copies of the
 * word after it (n >= 0), or -n words as they are */
typedef struct PlaneRun {
    const byte *p;
    int n;
    bool repeat;
    uint16 w;
} PlaneRun;

static uint16 planeWord(PlaneRun *r)
{
    uint16 w;

    if (r->n == 0) {
        int8 x = (int8)*r->p++;

        if (x >= 0) {
            r->n = x + 1;
            r->repeat = true;
            r->w = read_be16(r->p);
            r->p += 2;
        } else {
            r->n = -x;
            r->repeat = false;
        }
    }
    r->n--;
    if (r->repeat) {
        return r->w;
    }
    w = read_be16(r->p);
    r->p += 2;
    return w;
}

/* convertCompressedImage, Simon 1's (not horizontal): each plane packed
 * on its own, a column of words 16 pixels wide at a time, unpacked as
 * it is converted rather than into a buffer of its own first */
static void convertCompressedImage(const byte *src, byte *dst, uint8 colorDepth, int height, int width)
{
    PlaneRun plane[5];
    const int chunkSize = colorDepth > 4 ? 16 : 8;
    const uint pitch = colorDepth > 4 ? (uint)width : (uint)width >> 1;
    int i, j, p;

    for (p = 0; p < colorDepth; ++p) {
        plane[p].p = src + read_be16(src + p * 4) + read_be16(src + p * 4 + 2);
        plane[p].n = 0;
    }

    for (i = 0; i < width >> 4; ++i) {
        byte *col = dst + (chunkSize == 16 ? i << 4 : i << 3);

        for (j = 0; j < height; ++j) {
            uint16 w[5];

            for (p = 0; p < colorDepth; ++p) {
                w[p] = planeWord(&plane[p]);
            }
            bitplaneToChunky(w, colorDepth, col, false);
            col += pitch;
        }
    }
}

/* AGOSEngine::convertAmigaImage: the picture at state->srcPtr, in the
 * Amiga's planes, a byte a pixel in _planarBuf (or two pixels a byte,
 * for four planes but the text's). Simon 1's OCS pictures have five
 * planes, the room's 32 colours, but for the text's (palette 0xC0),
 * which has four. */
static byte *convertAmigaImage(VC10_state *state, bool compressed)
{
    int length, i, j;
    uint8 colorDepth = 4;
    const byte *src = state->srcPtr;
    int width = state->width * 16;
    int height = state->height;
    uint32 size = mulu16((uint16)width, (uint16)height);
    byte *dst;

    if (((_videoLockOut & 0x20) && !state->palette) ||
            ((getFeatures() & GF_32COLOR) && state->palette != 0xC0)) {
        colorDepth = 5;
    }
    if (planeBytes[0][1] == 0) {
        for (i = 0; i < 5; i++) {
            for (j = 0; j < 16; j++) {
                planeBytes[i][j] = nibbleBytes[j] << i;
            }
        }
    }

    if (size > _planarSize) {
        free(_planarBuf);
        _planarBuf = (byte *)malloc(size);
        if (_planarBuf == NULL) {
            error("convertAmigaImage: Out of memory for a %dx%d picture", width, height);
        }
        _planarSize = size;
    }
    dst = _planarBuf;

    if (compressed) {
        convertCompressedImage(src, dst, colorDepth, height, width);
    } else {
        length = mulu16((uint16)(width >> 4), (uint16)height);
        for (i = 0; i < length; i++) {
            uint16 w[5];
            if (colorDepth == 4) {
                /* each plane whole, one after another */
                const byte *plane = src;

                for (j = 0; j < colorDepth; ++j) {
                    w[j] = read_be16(plane);
                    plane += length * 2;
                }
                dst = bitplaneToChunky(w, colorDepth, dst, state->palette == 0xC0);
                src += 2;
            } else {
                for (j = 0; j < colorDepth; ++j) {
                    w[j] = read_be16(src);
                    src += 2;
                }
                dst = bitplaneToChunky(w, colorDepth, dst, false);
            }
        }
    }

    return _planarBuf;
}

/* --- the Amiga's pictures, kept converted ---------------------------------
 *
 * Simon's own: AGOS converts each picture every time it is drawn, and
 * a room redraws its sprites every frame, which on an ST took most of
 * one. Here a picture is converted (and flipped, where it is drawn so)
 * once, into a ring of pictures, and found there by where its planes
 * are the next time. The ring is first in, first out: a new picture
 * takes the oldest one's place. A picture whose planes change, as the
 * text's do when the game writes a line into them (renderStringAmiga),
 * or whose zone's memory is loaded over (allocBlock), is forgotten
 * first (amigaCacheForget). */

#define CACHE_ENTRIES 256               /* a power of two */
#define CACHE_BUCKETS 64                /* and this */

typedef struct Cached {
    const byte *src;                    /* the planes, or NULL: forgotten */
    byte *data;                         /* the pixels, in the ring */
    uint32 colours;                     /* a bit for each of the 32 its
                                         * pixels show; 0 until asked
                                         * (spriteColours) */
    byte key;                           /* how it was converted */
    int16 next;                         /* the next in its bucket, or -1 */
} Cached;

static Cached cache[CACHE_ENTRIES];
static int16 cacheBucket[CACHE_BUCKETS];
static uint16 cacheOldest, cacheCount;
static byte *cacheRing;
static uint32 cacheRingSize, cacheHead;     /* the size 0 where there is no ring */
static bool cacheTried;

/* the key: a picture drawn compressed, flipped, or as text differs */
enum { kCacheCompressed = 1, kCacheFlip = 2, kCacheText = 4 };

static uint cacheHash(const byte *src)
{
    uintptr_t a = (uintptr_t)src;
    return (uint)((a >> 3) ^ (a >> 9)) & (CACHE_BUCKETS - 1);
}

/* how a picture is drawn: its text's palette is 0xC0, bank 12 */
static byte cacheKey(bool compressed, bool flip, bool text)
{
    return (compressed ? kCacheCompressed : 0) | (flip ? kCacheFlip : 0) |
           (text ? kCacheText : 0);
}

/* the entry for SRC converted as KEY says, or -1 */
static int16 cacheFind(const byte *src, byte key)
{
    int16 n;

    for (n = cacheBucket[cacheHash(src)]; n != -1; n = cache[n].next) {
        if (cache[n].src == src && cache[n].key == key) {
            break;
        }
    }
    return n;
}

static void cacheUnlink(uint16 n)
{
    int16 *p = &cacheBucket[cacheHash(cache[n].src)];

    while (*p != -1) {
        if (*p == (int16)n) {
            *p = cache[n].next;
            break;
        }
        p = &cache[*p].next;
    }
    cache[n].src = NULL;
}

static void cacheEvictOldest(void)
{
    if (cache[cacheOldest].src != NULL) {
        cacheUnlink(cacheOldest);
    }
    cacheOldest = (cacheOldest + 1) & (CACHE_ENTRIES - 1);
    cacheCount--;
}

/* where a new picture of SIZE bytes goes in the ring, the pictures it
 * would overwrite forgotten; NULL if it is bigger than the ring */
static byte *cacheTake(uint32 size)
{
    byte *at;

    if (size > cacheRingSize) {
        return NULL;
    }
    if (cacheCount == CACHE_ENTRIES) {
        cacheEvictOldest();
    }
    if (cacheHead + size > cacheRingSize) {
        /* round to the start: what is left at the end is the oldest */
        while (cacheCount != 0 && cache[cacheOldest].data >= cacheRing + cacheHead) {
            cacheEvictOldest();
        }
        cacheHead = 0;
    }
    at = cacheRing + cacheHead;
    while (cacheCount != 0 && cache[cacheOldest].data >= at &&
            cache[cacheOldest].data < at + size) {
        cacheEvictOldest();
    }
    cacheHead += size;
    return at;
}

void amigaCacheForget(const byte *from, const byte *to)
{
    uint16 i, n;

    for (i = 0; i < cacheCount; i++) {
        n = (cacheOldest + i) & (CACHE_ENTRIES - 1);
        if (cache[n].src != NULL && cache[n].src >= from && cache[n].src < to) {
            cacheUnlink(n);
        }
    }
}

/* the picture at state->srcPtr, converted and FLIPped as drawImage_init
 * would have it */
static const byte *amigaImage(VC10_state *state, bool compressed, bool flip)
{
    const byte *src = state->srcPtr;
    const byte key = cacheKey(compressed, flip, state->palette == 0xC0);
    const byte *pixels;
    uint32 size;
    int16 n, *bucket;
    byte *at;

    if (!cacheTried) {
        uint32 want;

        cacheTried = true;
        for (want = 256 * 1024L; want >= 32 * 1024L && cacheRing == NULL; want >>= 1) {
            cacheRing = (byte *)malloc(want);
            if (cacheRing != NULL) {
                cacheRingSize = want;
            }
        }
        for (n = 0; n < CACHE_BUCKETS; n++) {
            cacheBucket[n] = -1;
        }
    }

    n = cacheFind(src, key);
    if (n != -1) {
        return cache[n].data;
    }

    pixels = convertAmigaImage(state, compressed);
    if (flip) {
        pixels = vc10_flip(pixels, state->width, state->height);
    }

    size = mulu16(state->width, state->height) << 4;
    at = cacheTake(size);
    if (at == NULL) {
        return pixels;
    }
    memcpy(at, pixels, size);
    n = (int16)((cacheOldest + cacheCount) & (CACHE_ENTRIES - 1));
    bucket = &cacheBucket[cacheHash(src)];
    cacheCount++;
    cache[n].src = src;
    cache[n].data = at;
    cache[n].colours = 0;
    cache[n].key = key;
    cache[n].next = *bucket;
    *bucket = n;
    return at;
}

/* the colours sprite VSP shows, a bit each from *BASE on, for an ST's
 * choice of its 16 (spriteBonus). The CD's sprites, and the Amiga's
 * text, draw in their bank's 16 (drawImage_init: palette * 16 and the
 * pixel). The Amiga's pictures draw in the room's 32
 * (draw32ColorImage), so their own are counted in the pixels the cache
 * holds: none where it holds none, as a sprite bigger than the ring.
 * Counted the first time a choice asks, and kept with the picture,
 * or taken from its flipped twin's: counted at every choice, a picture
 * of 100 by 100 pixels took 55ms of an ST each time */
uint32 spriteColours(const VgaSprite *vsp, uint *base)
{
    const byte *file2 = _vgaBufferPointers[vsp->zoneNum].vgaFile2;
    const byte *hdr, *src;
    int image = vsp->image;
    byte key;
    int16 n, twin;

    if (!(getFeatures() & GF_32COLOR) || vsp->palette == 12) {
        *base = (uint)(vsp->palette & 15) << 4;
        return 0xFFFF;
    }
    *base = 0;
    if (file2 == NULL || cacheRing == NULL) {
        return 0;
    }
    if (image < 0) {
        image = (int)vcReadVar((uint)-image);
    }
    /* as drawImage_init reads the picture and amigaImage keys it */
    hdr = file2 + image * 8;
    src = file2 + readUint32Wrapper(hdr);
    key = cacheKey((hdr[4] & 0x80) != 0,
                   (vsp->flags & (kDFFlip | kDFCompressedFlip)) != 0, false);
    n = cacheFind(src, key);
    if (n == -1) {
        return 0;
    }
    if (cache[n].colours == 0) {
        twin = cacheFind(src, key ^ kCacheFlip);
        if (twin != -1 && cache[twin].colours != 0) {
            cache[n].colours = cache[twin].colours;
        } else {
            uint32 size = mulu16((uint16)(read_be16(hdr + 6) >> 4), hdr[5]) << 4;
            const byte *p = cache[n].data;
            byte seen[32];
            uint32 m = 0;
            int c;

            if (size == 0) {
                return 0;
            }
            memset(seen, 0, sizeof(seen));
            size >>= 3;         /* whole groups of 16: 8 a pass */
            do {
                seen[*p++ & 31] = 1;
                seen[*p++ & 31] = 1;
                seen[*p++ & 31] = 1;
                seen[*p++ & 31] = 1;
                seen[*p++ & 31] = 1;
                seen[*p++ & 31] = 1;
                seen[*p++ & 31] = 1;
                seen[*p++ & 31] = 1;
            } while (--size);
            for (c = 31; c >= 0; c--) {
                m = (m << 1) | seen[c];
            }
            cache[n].colours = m;   /* never 0: a pixel at least */
        }
    }
    return cache[n].colours;
}

/* --- the drawing ------------------------------------------------------ */

bool drawImage_clip(VC10_state *state)
{
    const uint16 *vlut;
    uint maxWidth, maxHeight;
    int cur;

    vlut = &_videoWindows[_windowNum * 4];

    state->draw_width = state->width * 2;

    cur = state->x;
    if (cur < 0) {
        do {
            if (!--state->draw_width)
                return 0;
            state->x_skip++;
        } while (++cur);
    }
    state->x = cur;

    maxWidth = vlut[2] * 2;
    cur += state->draw_width - maxWidth;
    if (cur > 0) {
        do {
            if (!--state->draw_width)
                return 0;
        } while (--cur);
    }

    cur = state->y;
    if (cur < 0) {
        do {
            if (!--state->draw_height)
                return 0;
            state->y_skip++;
        } while (++cur);
    }
    state->y = cur;

    maxHeight = vlut[3];
    cur += state->draw_height - maxHeight;
    if (cur > 0) {
        do {
            if (!--state->draw_height)
                return 0;
        } while (--cur);
    }

    state->draw_width *= 4;

    return (state->draw_width != 0 && state->draw_height != 0);
}

void drawImage_init(int16 image, uint16 palette, int16 x, int16 y, uint16 flags)
{
    byte *src;
    uint width, height;
    VC10_state state;

    if (image == 0)
        return;

    VC10_state_clear(&state);

    state.image = image;
    if (state.image < 0)
        state.image = vcReadVar(-state.image);

    state.palette = palette * 16;
    state.paletteMod = 0;

    state.x = x - _scrollX;
    state.y = y - _scrollY;

    state.flags = flags;

    src = _curVgaFile2 + state.image * 8;
    state.srcPtr = _curVgaFile2 + readUint32Wrapper(src);
    width = read_be16(src + 6) / 16;
    height = src[5];
    flags = src[4];

    if (height == 0 || width == 0)
        return;

    /* AGOS dumps the bitmap here for kDebugImageDump; Simon does not */

    state.width = state.draw_width = width;     /* cl */
    state.height = state.draw_height = height;  /* ch */

    state.depack_cont = -0x80;

    state.x_skip = 0;               /* colums to skip = bh */
    state.y_skip = 0;               /* rows to skip   = bl */

    if (getFeatures() & GF_PLANAR) {
        /* converted planar clip is already uncompressed: convertAmigaImage,
         * and vc10_flip below, through the cache, the picture coming back
         * flipped already */
        bool flip = (state.flags & (kDFFlip | kDFCompressedFlip)) != 0;

        state.flags &= ~(kDFCompressed | kDFCompressedFlip | kDFFlip);
        state.srcPtr = amigaImage(&state, (flags & 0x80) != 0, flip);
    } else if (flags & 0x80 && !(state.flags & kDFCompressedFlip)) {
        if (state.flags & kDFFlip) {
            state.flags &= ~kDFFlip;
            state.flags |= kDFCompressedFlip;
        } else {
            state.flags |= kDFCompressed;
        }
    }

    /* the scrolling pictures are Simon 2's and the Feeble Files' */

    if (state.flags & kDFCompressedFlip) {
        state.srcPtr = vc10_uncompressFlip(state.srcPtr, width, height);
    } else if (state.flags & kDFFlip) {
        state.srcPtr = vc10_flip(state.srcPtr, width, height);
    }

    drawImage(&state);
}

/* AGOSEngine_Simon1::drawImage */
void drawImage(VC10_state *state)
{
    const uint16 *vlut = &_videoWindows[_windowNum * 4];
    Surface *screen;
    uint16 xoffs, yoffs;
    bool toScreen = false, wholeScreen = false;
    Rect dirtyRect = { 0, 0, 0, 0 };

    if (!drawImage_clip(state))
        return;

    screen = getBackendSurface();

    if (getFeatures() & GF_32COLOR)
        state->palette = 0xC0;

    if (_windowNum == 3 || _windowNum == 4 || _windowNum >= 10) {
        uint xmax, ymax;

        if (_window3Flag == 1) {
            state->surf2_addr = getBackGround();
            state->surf2_pitch = _backGroundBuf->pitch;

            state->surf_addr = getBackGround();
            state->surf_pitch = _backGroundBuf->pitch;
        } else {
            state->surf2_addr = getBackGround();
            state->surf2_pitch = _backGroundBuf->pitch;

            state->surf_addr = _window4BackScn->pixels;
            state->surf_pitch = _window4BackScn->pitch;
        }

        xoffs = ((vlut[0] - _videoWindows[16]) * 2 + state->x) * 8;
        yoffs = (vlut[1] - _videoWindows[17] + state->y);

        xmax = (xoffs + state->draw_width * 2);
        ymax = (yoffs + state->draw_height);
        setMoveRect(xoffs, yoffs, xmax, ymax);

        _window4Flag = 1;
    } else {
        state->surf2_addr = getBackGround();
        state->surf2_pitch = _backGroundBuf->pitch;

        state->surf_addr = screen->pixels;
        state->surf_pitch = screen->pitch;

        xoffs = (vlut[0] * 2 + state->x) * 8;
        yoffs = vlut[1] + state->y;

        /* the box this draw writes on the screen, before the paths
         * below change draw_width and draw_height */
        toScreen = true;
        dirtyRect = makeRect(xoffs, yoffs, xoffs + state->draw_width * 2,
                             yoffs + state->draw_height);
    }

    state->surf_addr += xoffs + mulu16(yoffs, state->surf_pitch);
    state->surf2_addr += xoffs + mulu16(yoffs, state->surf2_pitch);

    /* the Amiga's panel, below the room, has colours of its own: the
     * 32 at 208 (vc22_setPalette) */
    if ((getFeatures() & GF_32COLOR) && !_window3Flag && yoffs > 133) {
        state->paletteMod = 208;
    }

    if (_backFlag) {
        drawBackGroundImage(state);
    } else if (state->flags & kDFMasked) {
        drawMaskedImage(state);
    } else if (((_videoLockOut & 0x20) && state->palette == 0) || state->palette == 0xC0) {
        draw32ColorImage(state);
    } else {
        if (toScreen && (state->flags & kDFCompressed) &&
                !(state->flags & kDFNonTrans) && (state->flags & 0x40)) {
            /* drawVertImageCompressed moves this one right by var 252 */
            int shift = (int)vcReadVar(252);

            if (dirtyRect.right + shift > (int)screen->pitch) {
                wholeScreen = true;     /* on into the rows below */
            } else {
                dirtyRect.left += shift;
                dirtyRect.right += shift;
            }
        }
        drawVertImage(state);
    }

    if (wholeScreen)
        updateBackendSurface(NULL);
    else if (toScreen)
        updateBackendSurface(&dirtyRect);
}

/* AGOSEngine_Simon1::drawMaskedImage */
void drawMaskedImage(VC10_state *state)
{
    if (_windowNum == 3 || _windowNum == 4 || _windowNum >= 10) {
        state->surf2_addr += _videoWindows[17] * 320;
    }

    /* bit 88 and the state's fields read once, not for every pixel:
     * getBitFlag is a call, and the byte stores could alias the state */
    const bool trans = getBitFlag(88);
    const uint pitch = state->surf_pitch, pitch2 = state->surf2_pitch;

    if (getFeatures() & GF_32COLOR) {
        const byte *mask = state->srcPtr + mulu16(state->width, state->y_skip) * 16 + (state->x_skip * 8);
        const uint maskPitch = mulu16(state->width, 16);
        byte *src = state->surf2_addr;
        byte *dst = state->surf_addr;
        uint h, i, w;

        state->draw_width *= 2;

        w = state->draw_width;
        h = state->draw_height;
        do {
            if (trans) {
                /* transparency: the Amiga's colours 16 to 31 */
                for (i = 0; i != w; i++) {
                    if (mask[i] && (dst[i] & 16))
                        dst[i] = src[i];
                }
            } else {
                /* no transparency */
                for (i = 0; i != w; i++) {
                    if (mask[i])
                        dst[i] = src[i];
                }
            }
            dst += pitch;
            src += pitch2;
            mask += maskPitch;
        } while (--h);
    } else if (state->flags & kDFCompressed) {
        byte *mask, *src, *dst;
        byte h;
        uint w;

        state->x_skip *= 4;
        state->dl = state->width;
        state->dh = state->height;

        vc10_skip_cols(state);

        w = 0;
        do {
            mask = vc10_depackColumn(state);    /* esi */
            src = state->surf2_addr + w * 2;    /* ebx */
            dst = state->surf_addr + w * 2;     /* edi */

            h = state->draw_height;
            do {
                if (trans) {
                    /* transparency */
                    if ((mask[0] & 0xF0) && (dst[0] & 0x0F0) == 0x20)
                        dst[0] = src[0];
                    if ((mask[0] & 0x0F) && (dst[1] & 0x0F0) == 0x20)
                        dst[1] = src[1];
                } else {
                    /* no transparency */
                    if (mask[0] & 0xF0)
                        dst[0] = src[0];
                    if (mask[0] & 0x0F)
                        dst[1] = src[1];
                }
                mask++;
                dst += pitch;
                src += pitch2;
            } while (--h);
        } while (++w != state->draw_width);
    } else {
        const byte *src, *mask;
        byte *dst;
        uint count;

        mask = state->srcPtr + (state->width * state->y_skip) * 8;
        src = state->surf2_addr;
        dst = state->surf_addr;

        state->x_skip *= 4;

        do {
            for (count = 0; count != state->draw_width; count++) {
                if (trans) {
                    /* transparency */
                    if (mask[count + state->x_skip] & 0xF0)
                        if ((dst[count * 2] & 0xF0) == 0x20)
                            dst[count * 2] = src[count * 2];
                    if (mask[count + state->x_skip] & 0x0F)
                        if ((dst[count * 2 + 1] & 0xF0) == 0x20)
                            dst[count * 2 + 1] = src[count * 2 + 1];
                } else {
                    /* no transparency */
                    if (mask[count + state->x_skip] & 0xF0)
                        dst[count * 2] = src[count * 2];
                    if (mask[count + state->x_skip] & 0x0F)
                        dst[count * 2 + 1] = src[count * 2 + 1];
                }
            }
            src += pitch2;
            dst += pitch;
            mask += state->width * 8;
        } while (--state->draw_height);
    }
}

/* AGOSEngine_Simon1::draw32ColorImage */
void draw32ColorImage(VC10_state *state)
{
    const byte *src;
    byte *dst;
    uint h, i, w, pitch;
    const bool opaque = (state->flags & kDFNonTrans) != 0;

    if (state->flags & kDFCompressed) {
        byte *dstPtr = state->surf_addr;
        src = state->srcPtr;
        /* AAAAAAAA BBBBBBBB CCCCCCCC DDDDDDDD EEEEEEEE
         * aaaaabbb bbcccccd ddddeeee efffffgg ggghhhhh
         */

        do {
            uint count = state->draw_width / 4;

            dst = dstPtr;
            do {
                uint32 bits = ((uint32)src[0] << 24) | ((uint32)src[1] << 16) | (src[2] << 8) | (src[3]);
                byte color;

                color = (byte)((bits >> (32 - 5)) & 31);
                if (opaque || color)
                    dst[0] = color;
                color = (byte)((bits >> (32 - 10)) & 31);
                if (opaque || color)
                    dst[1] = color;
                color = (byte)((bits >> (32 - 15)) & 31);
                if (opaque || color)
                    dst[2] = color;
                color = (byte)((bits >> (32 - 20)) & 31);
                if (opaque || color)
                    dst[3] = color;
                color = (byte)((bits >> (32 - 25)) & 31);
                if (opaque || color)
                    dst[4] = color;
                color = (byte)((bits >> (32 - 30)) & 31);
                if (opaque || color)
                    dst[5] = color;

                bits = (bits << 8) | src[4];

                color = (byte)((bits >> (40 - 35)) & 31);
                if (opaque || color)
                    dst[6] = color;
                color = (byte)((bits) & 31);
                if (opaque || color)
                    dst[7] = color;

                dst += 8;
                src += 5;
            } while (--count);
            dstPtr += state->surf_pitch;
        } while (--state->draw_height);
    } else {
        const uint16 srcPitch = state->width * 16;
        const byte paletteMod = state->paletteMod;

        src = state->srcPtr + mulu16(srcPitch, state->y_skip) + (state->x_skip * 8);
        dst = state->surf_addr;

        state->draw_width *= 2;

        h = state->draw_height;
        w = state->draw_width;
        pitch = state->surf_pitch;
        if (opaque && paletteMod == 0) {
            /* a room's picture: a row at a time */
            do {
                memcpy(dst, src, w);
                dst += pitch;
                src += srcPitch;
            } while (--h);
        } else if (opaque || (((uintptr_t)src | (uintptr_t)dst | pitch) & LONG_ALIGN)) {
            do {
                for (i = 0; i != w; i++)
                    if (opaque || src[i])
                        dst[i] = src[i] + paletteMod;
                dst += pitch;
                src += srcPitch;
            } while (--h);
        } else {
            /* the Amiga's sprites, every frame: AGOS's loop, four pixels
             * at a time where it can. Where each row starts on an even
             * address, as the Amiga's converted pictures' do (the CD's
             * text, in its zone, may not), and as each is a multiple of 8
             * pixels (drawImage_clip), a long reads and writes four: none
             * drawn where all four are 0,
             * all four where none is, a byte at a time where some are.
             * A long has no 0 byte where (v - 0x01010101) & ~v has none
             * of the bytes' top bits. The panel's own colours, 208 on
             * (paletteMod), are added to all four at once: a pixel is
             * under 32, so no byte carries into the next. */
            const uint n = w >> 2;
            uint32 mod4 = paletteMod | ((uint32)paletteMod << 8);

            mod4 |= mod4 << 16;

            do {
                const uint32_a *s4 = (const uint32_a *)src;
                uint32_a *d4 = (uint32_a *)dst;

                for (i = 0; i != n; i++, s4++, d4++) {
                    uint32 v = *s4;

                    if (v == 0) {
                        continue;
                    }
                    if (((v - 0x01010101) & ~v & 0x80808080) == 0) {
                        *d4 = v + mod4;
                    } else {
                        const byte *sb = (const byte *)s4;
                        byte *db = (byte *)d4;

                        if (sb[0]) db[0] = sb[0] + paletteMod;
                        if (sb[1]) db[1] = sb[1] + paletteMod;
                        if (sb[2]) db[2] = sb[2] + paletteMod;
                        if (sb[3]) db[3] = sb[3] + paletteMod;
                    }
                }
                dst += pitch;
                src += srcPitch;
            } while (--h);
        }
    }
}

void drawBackGroundImage(VC10_state *state)
{
    const byte *src;
    byte *dst;
    uint h, w, i;
    byte paletteMod;

    state->width = _screenWidth;
    if (_window3Flag == 1) {
        state->width = 0;
        state->x_skip = 0;
        state->y_skip = 0;
    }

    src = state->srcPtr + (state->width * state->y_skip) + (state->x_skip * 8);
    dst = state->surf_addr;

    state->draw_width *= 2;

    h = state->draw_height;
    w = state->draw_width;
    paletteMod = state->paletteMod;
    if (paletteMod == 0) {
        /* restoreBackGround's, every frame for each sprite redrawn: a
         * copy, which memcpy does a long at a time */
        do {
            memcpy(dst, src, w);
            dst += state->surf_pitch;
            src += state->width;
        } while (--h);
        return;
    }
    do {
        for (i = 0; i != w; i += 2) {
            dst[i] = src[i] + paletteMod;
            dst[i + 1] = src[i + 1] + paletteMod;
        }
        dst += state->surf_pitch;
        src += state->width;
    } while (--h);
}

void drawVertImage(VC10_state *state)
{
    if (state->flags & kDFCompressed) {
        drawVertImageCompressed(state);
    } else {
        drawVertImageUncompressed(state);
    }
}

/* A flipped picture, unpacked by vc10_uncompressFlip, or one never
 * packed: a byte two pixels, a row width * 8 bytes. The state's fields
 * are taken into locals, as the byte stores could alias them, and with
 * no palette offset a transparent byte is passed over whole. */
void drawVertImageUncompressed(VC10_state *state)
{
    const byte *src;
    byte *dst;
    uint w = state->draw_width, h = state->draw_height, pitch = state->surf_pitch;
    uint stride = mulu16(state->width, 8);
    byte pal = state->palette, mod = state->paletteMod;
    bool opaque = (state->flags & kDFNonTrans) != 0;

    state->x_skip *= 4;
    src = state->srcPtr + mulu16(state->width, state->y_skip) * 8 + state->x_skip;
    dst = state->surf_addr;
    state->draw_height = 0;

    do {
        uint count;

        if (mod == 0 && !opaque) {
            for (count = 0; count != w; count++) {
                byte b = src[count];

                if (b != 0) {
                    if (b >> 4)
                        dst[count * 2] = (b >> 4) | pal;
                    if (b & 15)
                        dst[count * 2 + 1] = (b & 15) | pal;
                }
            }
        } else {
            for (count = 0; count != w; count++) {
                byte color = (src[count] >> 4) + mod;

                if (opaque || color)
                    dst[count * 2] = color | pal;
                color = (src[count] & 15) + mod;
                if (opaque || color)
                    dst[count * 2 + 1] = color | pal;
            }
        }
        dst += pitch;
        src += stride;
    } while (--h);
}

/* --- the packed columns, drawn as they are unpacked ------------------- */

/* A picture's columns are packed as vc10_depackColumn unpacks them: a
 * byte n, then n + 1 of the byte after it where n >= 0, or -n bytes as
 * they are where n < 0, a run going on into the next column where it
 * is longer. Rle is where that has got to: SRC, and A as the state's
 * depack_cont has it, -0x80 when a run is done, or what is left of the
 * run read last, n - k after k bytes of a repeated byte (SRC at that
 * byte) and n + k after k bytes as they are. Unpacked straight to the
 * screen, a run of the transparent byte costs an add, not a byte each
 * unpacked into depack_dest and read back: in Simon's room on an ST
 * the sprites' columns and their unpacking were a fifth of the
 * profile. */
typedef struct Rle {
    const byte *src;
    int a;
} Rle;

/* gcc would carry DST out of each loop below as DST + K * PITCH, a
 * call to libgcc's 32-bit multiply for every run */
#if defined(__m68k__) && !defined(__clang__)
#define NO_FINAL_VALUES __attribute__((optimize("no-tree-scev-cprop")))
#else
#define NO_FINAL_VALUES
#endif

/* the next N bytes passed over */
static void rle_skip(Rle *r, int n)
{
    const byte *src = r->src;
    int a = r->a;

    while (n != 0) {
        int k;

        if (a == -0x80)
            a = (int8)*src++;
        if (a >= 0) {
            k = a + 1;
            if (k > n) {
                a -= n;
                break;
            }
            src++;
        } else {
            k = -a;
            if (k > n) {
                src += n;
                a += n;
                break;
            }
            src += k;
        }
        n -= k;
        a = -0x80;
    }
    r->src = src;
    r->a = a;
}

/* K bytes the same, B, down from DST: each nibble ORed with PAL, and
 * one of 0 left as it is unless OPAQUE */
static byte *fill_column(byte *dst, byte b, int k, uint pitch, byte pal, bool opaque)
{
    byte hi = (byte)((b >> 4) | pal), lo = (byte)((b & 15) | pal);

    if (opaque || ((b >> 4) && (b & 15))) {
        do {
            dst[0] = hi;
            dst[1] = lo;
            dst += pitch;
        } while (--k);
    } else if (b == 0) {
        dst += mulu16((uint16)k, (uint16)pitch);
    } else if (b >> 4) {
        do {
            dst[0] = hi;
            dst += pitch;
        } while (--k);
    } else {
        do {
            dst[1] = lo;
            dst += pitch;
        } while (--k);
    }
    return dst;
}

/* K bytes as they are, from SRC down from DST, as fill_column */
static byte *copy_column(byte *dst, const byte *src, int k, uint pitch, byte pal, bool opaque)
{
    if (opaque) {
        do {
            byte b = *src++;

            dst[0] = (b >> 4) | pal;
            dst[1] = (b & 15) | pal;
            dst += pitch;
        } while (--k);
    } else {
        do {
            byte b = *src++;

            if (b != 0) {
                if (b >> 4)
                    dst[0] = (b >> 4) | pal;
                if (b & 15)
                    dst[1] = (b & 15) | pal;
            }
            dst += pitch;
        } while (--k);
    }
    return dst;
}

/* the next N bytes drawn down from DST */
static void rle_draw(Rle *r, byte *dst, int n, uint pitch, byte pal, bool opaque)
{
    const byte *src = r->src;
    int a = r->a;

    while (n != 0) {
        int k;

        if (a == -0x80)
            a = (int8)*src++;
        if (a >= 0) {
            byte b = *src;

            k = a + 1;
            if (k > n) {
                a -= n;
                k = n;
            } else {
                src++;
                a = -0x80;
            }
            dst = fill_column(dst, b, k, pitch, pal, opaque);
        } else {
            k = -a;
            if (k > n) {
                a += n;
                k = n;
            } else {
                a = -0x80;
            }
            dst = copy_column(dst, src, k, pitch, pal, opaque);
            src += k;
        }
        n -= k;
    }
    r->src = src;
    r->a = a;
}

/* Each column's rows above the box (y_skip) and below it passed over,
 * the box's drawn: what vc10_depackColumn, column by column, and the
 * loop over depack_dest drew. */
NO_FINAL_VALUES void drawVertImageCompressed(VC10_state *state)
{
    Rle r;
    uint w, pitch;
    int above, rows, below;
    byte *dstPtr, pal;
    bool opaque = (state->flags & kDFNonTrans) != 0;

    state->x_skip *= 4;             /* reached */

    state->dl = state->width;
    state->dh = state->height;

    /* vc10_skip_cols */
    r.src = state->srcPtr;
    r.a = state->depack_cont;
    rle_skip(&r, (int)mulu16(state->x_skip, state->dh));
    state->x_skip = 0;

    dstPtr = state->surf_addr;
    if (!opaque && (state->flags & 0x40)) { /* reached */
        dstPtr += vcReadVar(252);
    }
    pal = state->palette;
    pitch = state->surf_pitch;
    above = state->y_skip;
    rows = state->draw_height;
    below = state->dh - above - rows;
    w = state->draw_width;
    do {
        rle_skip(&r, above);
        rle_draw(&r, dstPtr, rows, pitch, pal, opaque);
        rle_skip(&r, below);
        dstPtr += 2;
    } while (--w);
    state->srcPtr = r.src;
    state->depack_cont = (int8)r.a;
}

/* --- the screen ------------------------------------------------------- */

Surface *getBackendSurface(void)
{
    return &_screenSurface;
}

void updateBackendSurface(const Rect *area)
{
    int x1, y1, x2, y2;

    /* the screen written there may now differ from window 4 (draw.c) */
    if (area == NULL) {
        noteWindow4(0, 0, 320, 200);
        sys_mark_all();
        return;
    }

    x1 = MAX(area->left, 0);
    y1 = MAX(area->top, 0);
    x2 = MIN(area->right, (int)_screenSurface.w);
    y2 = MIN(area->bottom, (int)_screenSurface.h);
    if (x1 < x2 && y1 < y2) {
        int wx = _videoWindows[16] * 16, wy = _videoWindows[17];

        noteWindow4(x1 - wx, y1 - wy, x2 - wx, y2 - wy);
        sys_mark(x1, y1, x2 - x1, y2 - y1);
    }
}

void paletteFadeOut(byte *palPtr, uint num, uint size)
{
    byte *p = palPtr;

    do {
        if (p[0] >= size)
            p[0] -= size;
        else
            p[0] = 0;
        if (p[1] >= size)
            p[1] -= size;
        else
            p[1] = 0;
        if (p[2] >= size)
            p[2] -= size;
        else
            p[2] = 0;
        p += 3;
    } while (--num);
}

/* --- animations and window pictures ----------------------------------- */

void animate(uint16 windowNum, uint16 zoneNum, uint16 vgaSpriteId, int16 x, int16 y, uint16 palette, bool vgaScript)
{
    VgaSprite *vsp;
    VgaPointersEntry *vpe;
    byte *p, *pp;
    uint count;

    if (isSpriteLoaded(vgaSpriteId, zoneNum))
        return;

    vsp = _vgaSprites;
    while (vsp->id != 0)
        vsp++;

    vsp->windowNum = windowNum;
    vsp->priority = 0;
    vsp->flags = 0;

    vsp->y = y;
    vsp->x = x;
    vsp->image = 0;
    vsp->palette = palette;
    vsp->id = vgaSpriteId;
    vsp->zoneNum = zoneNum;

    for (;;) {
        vpe = &_vgaBufferPointers[zoneNum];
        _curVgaFile1 = vpe->vgaFile1;
        if (vgaScript) {
            if (vpe->vgaFile1 != NULL)
                break;
            if (_zoneNumber != zoneNum)
                _noOverWrite = _zoneNumber;

            loadZone(zoneNum, true);
            _noOverWrite = 0xFFFF;
        } else {
            _zoneNumber = zoneNum;
            if (vpe->vgaFile1 != NULL)
                break;
            loadZone(zoneNum, true);
        }
    }

    pp = _curVgaFile1;
    p = pp + read_be16(pp + 4);
    count = read_be16(p + VGA1_ANIMATION_COUNT);
    p = pp + read_be16(p + VGA1_ANIMATION_TABLE);

    while (count--) {
        if (read_be16(p + ANIMATION_HEADER_ID) == vgaSpriteId)
            break;
        p += ANIMATION_HEADER_SIZE;
    }

    if (read_be16(p + ANIMATION_HEADER_ID) != vgaSpriteId)
        error("animate: no animation %d in zone %d", vgaSpriteId, zoneNum);

    if (debugChannelSet(kDebugVGAScript)) {
        dumpVgaScript(_curVgaFile1 + read_be16(p + ANIMATION_HEADER_SCRIPT), zoneNum, vgaSpriteId);
    }

    addVgaEvent(_vgaBaseDelay, ANIMATE_EVENT, _curVgaFile1 + read_be16(p + ANIMATION_HEADER_SCRIPT), vgaSpriteId, zoneNum);
}

void setImage(uint16 vgaSpriteId, bool vgaScript)
{
    uint zoneNum;
    VgaPointersEntry *vpe;
    byte *bb, *b;
    uint16 count;
    const byte *vc_ptr_org;

    zoneNum = vgaSpriteId / 100;

    for (;;) {
        vpe = &_vgaBufferPointers[zoneNum];
        _curVgaFile1 = vpe->vgaFile1;
        _curVgaFile2 = vpe->vgaFile2;

        if (vgaScript) {
            if (vpe->vgaFile1 != NULL)
                break;
            if (_zoneNumber != zoneNum)
                _noOverWrite = _zoneNumber;

            loadZone(zoneNum, true);
            _noOverWrite = 0xFFFF;
        } else {
            _curSfxFile = vpe->sfxFile;
            _curSfxFileSize = vpe->sfxFileEnd - vpe->sfxFile;
            _zoneNumber = zoneNum;

            if (vpe->vgaFile1 != NULL)
                break;

            loadZone(zoneNum, true);
        }
    }

    bb = _curVgaFile1;
    b = bb + read_be16(bb + 4);
    count = read_be16(b + VGA1_IMAGE_COUNT);
    b = bb + read_be16(b + VGA1_IMAGE_TABLE);

    while (count--) {
        if (read_be16(b + IMAGE_HEADER_ID) == vgaSpriteId)
            break;
        b += IMAGE_HEADER_SIZE;
    }

    if (read_be16(b + IMAGE_HEADER_ID) != vgaSpriteId)
        error("setImage: no image %d in zone %d", vgaSpriteId, zoneNum);

    if (!vgaScript)
        clearVideoWindow(_windowNum, read_be16(b + IMAGE_HEADER_COLOR));

    if (debugChannelSet(kDebugVGAScript)) {
        dumpVgaScript(_curVgaFile1 + read_be16(b + IMAGE_HEADER_SCRIPT), zoneNum, vgaSpriteId);
    }

    vc_ptr_org = _vcPtr;

    _vcPtr = _curVgaFile1 + read_be16(b + IMAGE_HEADER_SCRIPT);

    runVgaScript();
    _vcPtr = vc_ptr_org;
}

void setWindowImageEx(uint16 mode, uint16 vgaSpriteId)
{
    _window3Flag = 0;

    if (mode == 4) {
        vc29_stopAllSounds();
    }

    if (_videoLockOut & 0x10)
        error("setWindowImageEx: _videoLockOut & 0x10");

    while (_copyScnFlag && !shouldQuit())
        delay(1);

    setWindowImage(mode, vgaSpriteId, false);

    /* Amiga versions wait for verb area to be displayed. */
    if (getPlatform() == kPlatformAmiga && vgaSpriteId == 1) {
        _copyScnFlag = 5;
        while (_copyScnFlag && !shouldQuit())
            delay(1);
    }
}

void setWindowImage(uint16 mode, uint16 vgaSpriteId, bool specialCase)
{
    uint16 updateWindow;
    uint xoffs, yoffs, width, height;
    byte *dst, *src;
    uint srcWidth;

    _windowNum = updateWindow = mode;
    _videoLockOut |= 0x20;

    if (!specialCase) {
        VgaTimerEntry *vte = _vgaTimerList;
        while (vte->type != ANIMATE_INT)
            vte++;

        vte->delay = 2;
    }

    setImage(vgaSpriteId, specialCase);

    _copyScnFlag = 2;
    _vgaSpriteChanged++;

    if (_window3Flag == 1) {
        clearVideoBackGround(3, 0);
        _videoLockOut &= ~0x20;
        return;
    }

    xoffs = _videoWindows[updateWindow * 4 + 0] * 16;
    yoffs = _videoWindows[updateWindow * 4 + 1];
    width = _videoWindows[updateWindow * 4 + 2] * 16;
    height = _videoWindows[updateWindow * 4 + 3];

    /* AGOS unlocks the screen below, marking it dirty; nothing here
     * writes to it (it is only read, for window 0), and what setImage
     * drew there, drawImage has marked */
    dst = surfaceBasePtr(_backGroundBuf, xoffs, yoffs);

    if (updateWindow == 4) {
        src = _window4BackScn->pixels;
        srcWidth = _videoWindows[18] * 16;
    } else if (updateWindow >= 10) {
        src = surfaceBasePtr(_window4BackScn, xoffs, yoffs);
        srcWidth = _videoWindows[18] * 16;
    } else if (updateWindow == 0) {
        Surface *screen = getBackendSurface();

        src = surfaceBasePtr(screen, xoffs, yoffs);
        srcWidth = screen->pitch;
    } else {
        /* AGOS's whole screen: drawImage marked what it drew, and the
         * presenter converts only groups that changed, so this costs a
         * compare and keeps AGOS's behaviour */
        updateBackendSurface(NULL);
        _videoLockOut &= ~0x20;
        return;
    }

    _boxStarHeight = height;

    for (; height > 0; height--) {
        memcpy(dst, src, width);
        dst += _backGroundBuf->pitch;
        src += srcWidth;
    }

    _videoLockOut &= ~0x20;
}

void drawEdging(void)
{
    byte *dst;
    uint8 color = 7;        /* DOS */
    uint8 len;
    Surface *screen = getBackendSurface();
    Rect dirtyRect;

    dst = surfaceBasePtr(screen, 0, 136);
    len = 52;

    while (len--) {
        dst[0] = color;
        dst[319] = color;
        dst += screen->pitch;
    }

    dst = surfaceBasePtr(screen, 0, 187);
    memset(dst, color, _screenWidth);

    dirtyRect = makeRect(0, 136, 1, 136 + 52);
    updateBackendSurface(&dirtyRect);
    dirtyRect = makeRect(319, 136, 320, 136 + 52);
    updateBackendSurface(&dirtyRect);
    dirtyRect = makeRect(0, 187, _screenWidth, 188);
    updateBackendSurface(&dirtyRect);
}
