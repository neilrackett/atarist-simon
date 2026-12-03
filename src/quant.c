/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * quant.c: an ST's 16 colours chosen from the game's 256 (quant.h).
 *
 * The 16 are found by a weighted median cut of the colours on the
 * screen, then a few rounds of k-means, slot 0 kept for colour 0.
 * Weights are counts of pixels, at most 65535 a colour, so every sum
 * of a weight times a channel is a 16 by 16 multiply and every mean a
 * 32 by 16 divide: no 32-bit arithmetic calls on a 68000. It runs when
 * the picture changes, not every frame.
 */

#include <string.h>
#include <stdl/stdl_math.h>

#include "quant.h"

#define MAXW 65535u

/* distance between two colours, the green weighted most, as the eye
 * does; at most 9 * 255^2, which fits a long */
static uint32 dist(const byte *a, const byte *b)
{
    int dr = (int)a[0] - (int)b[0];
    int dg = (int)a[1] - (int)b[1];
    int db = (int)a[2] - (int)b[2];

    return (uint32)STDL_MulS16(dr, dr) * 3 + (uint32)STDL_MulS16(dg, dg) * 4
         + (uint32)STDL_MulS16(db, db) * 2;
}

static int nearest(const Quant *q, const byte *c)
{
    uint32 best = 0xFFFFFFFFu;
    int i, n = 0;

    for (i = 0; i < q->used; i++) {
        uint32 d = dist(c, &q->slot[i * 3]);

        if (d < best) {
            best = d;
            n = i;
        }
    }
    return n;
}

/* a box of colours, for the median cut */
typedef struct Box {
    byte c[256];            /* the colours in it */
    int n;
    uint32 w;               /* their weight */
} Box;

static Box boxes[16];

static void box_range(const Box *b, const byte *rgb, byte *lo, byte *hi)
{
    int i, k;

    lo[0] = lo[1] = lo[2] = 255;
    hi[0] = hi[1] = hi[2] = 0;
    for (i = 0; i < b->n; i++) {
        const byte *c = &rgb[b->c[i] * 3];

        for (k = 0; k < 3; k++) {
            if (c[k] < lo[k]) {
                lo[k] = c[k];
            }
            if (c[k] > hi[k]) {
                hi[k] = c[k];
            }
        }
    }
}

/* the weighted mean of a box's colours */
static void box_mean(const Box *b, const byte *rgb, const uint32 *weight, byte *out)
{
    uint32 s[3] = { 0, 0, 0 }, w = 0;
    int i, k;

    for (i = 0; i < b->n; i++) {
        uint32 cw = weight[b->c[i]] >> 1;   /* sums of 256 below 2^32 */

        if (cw == 0) {
            cw = 1;
        }
        for (k = 0; k < 3; k++) {
            s[k] += STDL_MulU16(cw, rgb[b->c[i] * 3 + k]);
        }
        w += cw;
    }
    /* a mean of at most 255 from sums below 2^32: divide by w scaled
     * to 16 bits, and the sum alike */
    while (w > MAXW) {
        w >>= 1;
        s[0] >>= 1;
        s[1] >>= 1;
        s[2] >>= 1;
    }
    for (k = 0; k < 3; k++) {
        out[k] = w ? (byte)STDL_DivU16(s[k], w) : 0;
    }
}

/* sort a box's colours along a channel (insertion: at most 256) */
static void box_sort(Box *b, const byte *rgb, int k)
{
    int i, j;

    for (i = 1; i < b->n; i++) {
        byte v = b->c[i];
        byte key = rgb[v * 3 + k];

        for (j = i - 1; j >= 0 && rgb[b->c[j] * 3 + k] > key; j--) {
            b->c[j + 1] = b->c[j];
        }
        b->c[j + 1] = v;
    }
}

void quant_choose(Quant *q, const byte *rgb, const uint32 *weight)
{
    uint32 w[256];
    int i, k, nb, pass;

    for (i = 0; i < 256; i++) {
        w[i] = weight[i] > MAXW ? MAXW : weight[i];
    }
    memcpy(q->ref, rgb, sizeof(q->ref));
    memcpy(q->weight, w, sizeof(q->weight));

    /* slot 0 is colour 0's; the others come from the colours shown */
    boxes[0].n = 0;
    boxes[0].w = 0;
    for (i = 1; i < 256; i++) {
        if (w[i] != 0) {
            boxes[0].c[boxes[0].n++] = (byte)i;
            boxes[0].w += w[i];
        }
    }
    nb = boxes[0].n ? 1 : 0;

    /* cut the box with the most weight spread widest, at its weighted
     * median along its widest channel, until there are 15 */
    while (nb > 0 && nb < 15) {
        uint32 best = 0, half, acc;
        int bi = -1, axis = 0, cut;
        byte lo[3], hi[3];
        Box *b, *nbx;

        for (i = 0; i < nb; i++) {
            int ext = 0;

            if (boxes[i].n < 2) {
                continue;
            }
            box_range(&boxes[i], rgb, lo, hi);
            for (k = 0; k < 3; k++) {
                if (hi[k] - lo[k] > ext) {
                    ext = hi[k] - lo[k];
                }
            }
            if (ext == 0) {
                continue;
            }
            {
                /* the weight, to 16 bits, times the spread */
                uint32 bw = boxes[i].w;
                uint32 score;

                while (bw > MAXW) {
                    bw >>= 1;
                }
                score = STDL_MulU16(bw, (unsigned)ext);
                if (score > best) {
                    best = score;
                    bi = i;
                }
            }
        }
        if (bi < 0) {
            break;
        }
        b = &boxes[bi];
        box_range(b, rgb, lo, hi);
        axis = 0;
        for (k = 1; k < 3; k++) {
            if (hi[k] - lo[k] > hi[axis] - lo[axis]) {
                axis = k;
            }
        }
        box_sort(b, rgb, axis);
        half = b->w >> 1;
        acc = 0;
        for (cut = 0; cut < b->n - 1; cut++) {
            acc += w[b->c[cut]];
            if (acc >= half) {
                break;
            }
        }
        cut++;                      /* colours [0, cut) stay */
        nbx = &boxes[nb++];
        nbx->n = 0;
        nbx->w = 0;
        for (i = cut; i < b->n; i++) {
            nbx->c[nbx->n++] = b->c[i];
            nbx->w += w[b->c[i]];
        }
        b->n = cut;
        b->w -= nbx->w;
    }

    q->slot[0] = rgb[0];
    q->slot[1] = rgb[1];
    q->slot[2] = rgb[2];
    q->used = 1 + nb;
    for (i = 0; i < nb; i++) {
        box_mean(&boxes[i], rgb, w, &q->slot[(i + 1) * 3]);
    }

    /* a few rounds of k-means: each colour to its nearest slot, each
     * slot to the mean of its colours */
    for (pass = 0; pass < 3; pass++) {
        for (i = 0; i < q->used; i++) {
            boxes[i].n = 0;
            boxes[i].w = 0;
        }
        for (i = 1; i < 256; i++) {
            if (w[i] != 0) {
                int s = nearest(q, &rgb[i * 3]);

                boxes[s].c[boxes[s].n++] = (byte)i;
                boxes[s].w += w[i];
            }
        }
        for (i = 1; i < q->used; i++) {
            if (boxes[i].n != 0) {
                box_mean(&boxes[i], rgb, w, &q->slot[i * 3]);
            }
        }
    }

    q->map[0] = 0;
    for (i = 1; i < 256; i++) {
        q->map[i] = (byte)nearest(q, &rgb[i * 3]);
    }
    for (i = q->used; i < 16; i++) {
        q->slot[i * 3] = q->slot[i * 3 + 1] = q->slot[i * 3 + 2] = 0;
    }
}

bool quant_follow(Quant *q, const byte *rgb)
{
    int i, k, d = -1, checked = 0;
    uint32 s[16][3], sw[16];

    /* every weighted colour the same amount darker on every channel
     * that has it to give, within a step of 4 either way */
    for (i = 0; i < 256; i++) {
        if (q->weight[i] == 0 && i != 0) {
            continue;
        }
        if (i != 0) {
            checked++;
        }
        for (k = 0; k < 3; k++) {
            int r = q->ref[i * 3 + k], n = rgb[i * 3 + k];

            if (n > r + 4) {
                return false;               /* brighter than it was made */
            }
            if (n == 0) {
                continue;                   /* gone to black: any amount */
            }
            if (d < 0) {
                d = r - n;
            } else if (r - n > d + 4 || r - n < d - 4) {
                return false;
            }
        }
    }
    if (checked == 0) {
        return false;               /* chosen for a blank picture */
    }

    /* each slot the weighted mean of its colours as they are now */
    memset(s, 0, sizeof(s));
    memset(sw, 0, sizeof(sw));
    for (i = 0; i < 256; i++) {
        uint32 cw = q->weight[i] >> 1;
        int t = q->map[i];

        if (cw == 0) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            s[t][k] += STDL_MulU16(cw, rgb[i * 3 + k]);
        }
        sw[t] += cw;
    }
    q->slot[0] = rgb[0];
    q->slot[1] = rgb[1];
    q->slot[2] = rgb[2];
    for (i = 1; i < q->used; i++) {
        uint32 w = sw[i];

        if (w == 0) {
            continue;
        }
        while (w > MAXW) {
            w >>= 1;
            s[i][0] >>= 1;
            s[i][1] >>= 1;
            s[i][2] >>= 1;
        }
        for (k = 0; k < 3; k++) {
            q->slot[i * 3 + k] = (byte)STDL_DivU16(s[i][k], w);
        }
    }
    return true;
}

void quant_count(const byte *pixels, int w, int h, int pitch, uint32 *weight)
{
    int x, y;

    for (y = 0; y < h; y += 4) {
        const byte *p = pixels + STDL_MulU16((unsigned)y, (unsigned)pitch);

        for (x = 0; x < w; x++) {
            weight[p[x]]++;
        }
    }
}

/* the picture's groups: 20 a row */
#define GROUPS (20u * 200u)

/* whether the colours shown are faded nearly to black: the brightest
 * channel of any weighted colour below a quarter */
static bool dark(const Quant *q, const byte *rgb)
{
    int i;

    for (i = 1; i < 256; i++) {
        if (q->weight[i] != 0 && (rgb[i * 3] >= 64 || rgb[i * 3 + 1] >= 64
                                  || rgb[i * 3 + 2] >= 64)) {
            return false;
        }
    }
    return true;
}

static void choose_for(Quant *q, const byte *rgb, const byte *pixels)
{
    uint32 weight[256];

    memset(weight, 0, sizeof(weight));
    quant_count(pixels, 320, 200, 320, weight);
    quant_choose(q, rgb, weight);
    q->since = 0;
}

/* whether the picture, much drawn since the choice, still shows the
 * colours it was chosen for: no more than a sixteenth of what it shows
 * (colour 0 aside) in colours it did not weigh. If so, its weights are
 * taken as they are now. */
static bool still_fits(Quant *q, const byte *pixels)
{
    uint32 weight[256], all = 0, new_ = 0;
    int i;

    memset(weight, 0, sizeof(weight));
    quant_count(pixels, 320, 200, 320, weight);
    for (i = 1; i < 256; i++) {
        all += weight[i];
        if (q->weight[i] == 0) {
            new_ += weight[i];
        }
    }
    if (all == 0 || new_ > (all >> 4)) {
        return false;
    }
    for (i = 0; i < 256; i++) {
        if (q->weight[i] != 0 || weight[i] != 0) {
            q->weight[i] = weight[i] > 65535u ? 65535u : weight[i];
            if (q->weight[i] == 0 && q->map[i] != 0) {
                q->weight[i] = 1;       /* gone for now; keep it followed */
            }
        }
    }
    q->since = 0;
    return true;
}

/* whether a colour drawn since the last update was not weighed by the
 * choice and shows now (any channel above an eighth); the record of
 * what was drawn is cleared */
static bool fresh_shows(Quant *q, const byte *rgb)
{
    bool shows = false;
    int i;

    for (i = 1; i < 256; i++) {
        if (q->fresh[i] && q->weight[i] == 0
            && (rgb[i * 3] > 32 || rgb[i * 3 + 1] > 32 || rgb[i * 3 + 2] > 32)) {
            shows = true;
        }
    }
    memset(q->fresh, 0, sizeof(q->fresh));
    return shows;
}

int quant_update(Quant *q, const byte *rgb, const byte *target, bool changed,
                 uint32 groups, const byte *pixels)
{
    bool fresh = fresh_shows(q, rgb);

    q->since += groups;
    if (target != NULL) {
        /* a fade towards target: the map for target, the slots for
         * where the fade has got to */
        choose_for(q, target, pixels);
        quant_follow(q, rgb);
        return QUANT_REMAP;
    }
    if (q->used == 0) {
        choose_for(q, rgb, pixels);
        return QUANT_REMAP;
    }
    if (changed) {
        if (!fresh && (q->since < GROUPS / 16 || still_fits(q, pixels))
            && quant_follow(q, rgb)) {
            return QUANT_REGS;
        }
        choose_for(q, rgb, pixels);
        return QUANT_REMAP;
    }
    /* the same colours over a picture drawn since the choice: a colour
     * the choice did not weigh, or most of the picture (a room drawn
     * after its colours were set) */
    if (fresh || (q->since >= GROUPS / 2 && !dark(q, rgb))) {
        choose_for(q, rgb, pixels);
        return QUANT_REMAP;
    }
    return QUANT_SAME;
}
