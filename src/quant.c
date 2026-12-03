/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * quant.c: an ST's 16 colours chosen from the game's 256 (quant.h).
 *
 * The 16 are found by a weighted median cut of the colours on the
 * screen, then two rounds of k-means, slot 0 kept for colour 0.
 * Weights are counts of pixels, at most 65535 a colour, so every sum
 * of a weight times a channel is a 16 by 16 multiply and every mean a
 * 32 by 16 divide: no 32-bit arithmetic calls on a 68000. It runs when
 * the picture changes, not every frame, and a 68000 still feels it: a
 * distance is three squares from a table, shifted and added, as a
 * muls.w is 70 cycles and a choice measures some 12,000 distances.
 */

#include <string.h>
#include <stdl/stdl_math.h>

#include "quant.h"

#define MAXW 65535u

/* the squares of 0 to 255, made at the first choice */
static uint16 sq[256];

static void make_squares(void)
{
    uint32 v = 0;
    int i;

    /* (i + 1)^2 = i^2 + 2i + 1 */
    for (i = 0; i < 256; i++) {
        sq[i] = (uint16)v;
        v += (uint32)(i << 1) + 1;
    }
}

static inline int absdiff(int a, int b)
{
    return a > b ? a - b : b - a;
}

/* distance between two colours, the green weighted most, as the eye
 * does: 3r^2 + 4g^2 + 2b^2, at most 9 * 255^2, which fits a long */
static inline __attribute__((always_inline)) uint32 dist(const byte *a, const byte *b)
{
    uint32 r = sq[absdiff(a[0], b[0])];
    uint32 g = sq[absdiff(a[1], b[1])];
    uint32 bl = sq[absdiff(a[2], b[2])];

    return (r << 1) + r + (g << 2) + (bl << 1);
}

/* the slot nearest a colour: green first, as it weighs most, and a slot
 * left as soon as its partial sum is no better than the best */
static int nearest(const Quant *q, const byte *c)
{
    uint32 best = 0xFFFFFFFFu;
    const byte *s = q->slot;
    int i, n = 0, r = c[0], g = c[1], b = c[2];

    for (i = 0; i < q->used; i++, s += 3) {
        uint32 d = (uint32)sq[absdiff(g, s[1])] << 2;

        if (d >= best) {
            continue;
        }
        {
            uint32 t = sq[absdiff(r, s[0])];

            d += (t << 1) + t;
        }
        if (d >= best) {
            continue;
        }
        d += (uint32)sq[absdiff(b, s[2])] << 1;
        if (d < best) {
            best = d;
            n = i;
            if (d == 0) {
                break;
            }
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

/* sort a box's colours along a channel: counted, as the keys are bytes
 * (insertion took most of a choice on a 68000) */
static void box_sort(Box *b, const byte *rgb, int k)
{
    uint16 at[256];
    byte out[256];
    int i, sum = 0;

    memset(at, 0, sizeof(at));
    for (i = 0; i < b->n; i++) {
        at[rgb[b->c[i] * 3 + k]]++;
    }
    for (i = 0; i < 256; i++) {
        int c = at[i];

        at[i] = (uint16)sum;
        sum += c;
    }
    for (i = 0; i < b->n; i++) {
        out[at[rgb[b->c[i] * 3 + k]]++] = b->c[i];
    }
    memcpy(b->c, out, (size_t)b->n);
}

void quant_choose(Quant *q, const byte *rgb, const uint32 *weight)
{
    uint32 w[256];
    int i, k, nb, pass;

    if (sq[2] == 0) {
        make_squares();
    }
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

    /* two rounds of k-means: each colour to its nearest slot, each slot
     * to the mean of its colours */
    for (pass = 0; pass < 2; pass++) {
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

/* the last refusal's weights, for a trace */
uint32 follow_all, follow_bad;

/* far: a colour about two of an ST's 16 levels a channel from its slot
 * (3 + 4 + 2 times 32 squared) */
#define FAR (9u * 32u * 32u)

/* the weight of the colours far from their slots, with all the weight
 * in *ALL */
static uint32 far_weight(const Quant *q, const byte *rgb, const byte *slot, uint32 *all)
{
    uint32 bad = 0;
    int i;

    *all = 0;
    for (i = 1; i < 256; i++) {
        if (q->weight[i] == 0) {
            continue;
        }
        *all += q->weight[i];
        if (dist(&rgb[i * 3], &slot[q->map[i] * 3]) > FAR) {
            bad += q->weight[i];
        }
    }
    return bad;
}

/* each slot to the weighted mean of its colours as they are now, the
 * map kept; unless FORCE, refused (and nothing changed) where a 32nd
 * more of the weight would then be far from its slot than was at the
 * choice (a picture of many colours has some far from any of 16), or
 * nothing is weighed (a choice made on a blank picture) */
static bool follow(Quant *q, const byte *rgb, bool force)
{
    int i, k;
    uint32 s[16][3], sw[16], all = 0, bad = 0;
    byte slot[48];

    memset(s, 0, sizeof(s));
    memset(sw, 0, sizeof(sw));
    for (i = 1; i < 256; i++) {
        uint32 cw = q->weight[i] >> 1;
        int t = q->map[i];

        if (q->weight[i] == 0) {
            continue;
        }
        if (cw == 0) {
            cw = 1;
        }
        for (k = 0; k < 3; k++) {
            s[t][k] += STDL_MulU16(cw, rgb[i * 3 + k]);
        }
        sw[t] += cw;
    }
    memcpy(slot, q->slot, sizeof(slot));
    slot[0] = rgb[0];
    slot[1] = rgb[1];
    slot[2] = rgb[2];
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
            slot[i * 3 + k] = (byte)STDL_DivU16(s[i][k], w);
        }
    }
    if (!force) {
        bad = far_weight(q, rgb, slot, &all);
        follow_all = all;
        follow_bad = bad;
        if (all == 0 || bad > q->far0 + (all >> 5)) {
            return false;
        }
    }
    memcpy(q->slot, slot, sizeof(slot));
    return true;
}

bool quant_follow(Quant *q, const byte *rgb)
{
    return follow(q, rgb, false);
}

void quant_count(const byte *pixels, int w, int h, int pitch, uint32 *weight)
{
    int y;

    for (y = 0; y < h; y += 4) {
        const byte *p = pixels + STDL_MulU16((unsigned)y, (unsigned)pitch);
#if defined(__mc68000__)
        /* gcc's loop was some 78 cycles a pixel on a 68000, this 62 */
        int n = (w >> 1) - 1;

        if (n < 0) {
            continue;
        }
        __asm__ volatile(
            "1:\n\t"
            "moveq #0,%%d0\n\t"
            "move.b (%0),%%d0\n\t"
            "addq.l #2,%0\n\t"
            "add.w %%d0,%%d0\n\t"
            "add.w %%d0,%%d0\n\t"
            "addq.l #1,(%2,%%d0.w)\n\t"
            "dbra %1,1b"
            : "+a"(p), "+d"(n)
            : "a"(weight)
            : "d0", "cc", "memory");
#else
        int x;

        for (x = 0; x < w; x += 2) {
            weight[p[x]]++;
        }
#endif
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

/* The new slots put in the places of the old slots nearest them, the
 * nearest pair first, so that a colour keeps its slot where it can and
 * what shows it need not be converted again. A place left empty between
 * them gets slot 0's colour, which never wins a tie with slot 0. */
static void keep_order(Quant *q, const byte *old, int old_used)
{
    uint32 d[16][16];
    byte place[16], slot[48];
    bool placed[16], taken[16];
    int i, j, k, n = q->used, places = n > old_used ? n : old_used, top = 1;

    for (i = 1; i < n; i++) {
        for (j = 1; j < places; j++) {
            /* a place the old choice did not use is as good as any */
            d[i][j] = j < old_used ? dist(&q->slot[i * 3], &old[j * 3]) : 9u * 255u * 255u;
        }
    }
    memset(placed, 0, sizeof(placed));
    memset(taken, 0, sizeof(taken));
    place[0] = 0;
    for (k = 1; k < n; k++) {
        uint32 best = 0xFFFFFFFFu;
        int bi = 1, bj = 1;

        for (i = 1; i < n; i++) {
            if (placed[i]) {
                continue;
            }
            for (j = 1; j < places; j++) {
                if (!taken[j] && d[i][j] < best) {
                    best = d[i][j];
                    bi = i;
                    bj = j;
                }
            }
        }
        placed[bi] = true;
        taken[bj] = true;
        place[bi] = (byte)bj;
        if (bj + 1 > top) {
            top = bj + 1;
        }
    }
    memcpy(slot, q->slot, sizeof(slot));
    for (j = 1; j < 16; j++) {
        q->slot[j * 3] = slot[0];
        q->slot[j * 3 + 1] = slot[1];
        q->slot[j * 3 + 2] = slot[2];
    }
    for (i = 1; i < n; i++) {
        q->slot[place[i] * 3] = slot[i * 3];
        q->slot[place[i] * 3 + 1] = slot[i * 3 + 1];
        q->slot[place[i] * 3 + 2] = slot[i * 3 + 2];
    }
    for (i = 0; i < 256; i++) {
        q->map[i] = place[q->map[i]];
    }
    q->used = top;
}

/* the choice for the picture: its colours counted (quant_count),
 * and those drawn since the last update but not counted weighed as a
 * few pixels, so that the choice has them. With KEEP (the
 * colours as they were at the last choice), what that choice weighed is
 * weighed still, as a pixel: a sprite off the screen for now, drawn
 * again, would otherwise be new and choose again. */
static void choose_for(Quant *q, const byte *rgb, const byte *pixels, bool keep)
{
    uint32 weight[256], all;
    byte old[48];
    int i, old_used = q->used;

    memset(weight, 0, sizeof(weight));
    quant_count(pixels, 320, 200, 320, weight);
    for (i = 1; i < 256; i++) {
        if (weight[i] != 0) {
            continue;
        }
        if (q->fresh[i]) {
            weight[i] = 16;
        } else if (keep && q->weight[i] != 0) {
            weight[i] = 1;
        }
    }
    memcpy(old, q->slot, sizeof(old));
    quant_choose(q, rgb, weight);
    if (old_used > 1) {
        keep_order(q, old, old_used);
    }
    q->far0 = far_weight(q, rgb, q->slot, &all);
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
 * choice, shows now (any channel above an eighth), and is far from the
 * slot it is shown in. One that is near is weighed from now on, as a
 * pixel, and followed with the rest. */
static bool fresh_shows(Quant *q, const byte *rgb)
{
    bool shows = false;
    int i;

    for (i = 1; i < 256; i++) {
        const byte *c = &rgb[i * 3];

        if (!q->fresh[i] || q->weight[i] != 0 || (c[0] <= 32 && c[1] <= 32 && c[2] <= 32)) {
            continue;
        }
        if (dist(c, &q->slot[q->map[i] * 3]) > FAR) {
            shows = true;
        } else {
            q->weight[i] = 1;
        }
    }
    return shows;
}

const char *quant_why = "";

static int update(Quant *q, const byte *rgb, const byte *target, bool changed,
                  uint32 groups, const byte *pixels)
{
    bool fresh = fresh_shows(q, rgb);

    q->since += groups;
    if (target != NULL) {
        /* a fade towards target: the map for target, the slots for
         * where the fade has got to */
        choose_for(q, target, pixels, false);
        follow(q, rgb, true);
        quant_why = "a fade's target";
        return QUANT_REMAP;
    }
    if (q->used == 0) {
        choose_for(q, rgb, pixels, false);
        quant_why = "the first";
        return QUANT_REMAP;
    }
    if (changed) {
        if (!fresh && (q->since < GROUPS / 16 || still_fits(q, pixels))
            && quant_follow(q, rgb)) {
            quant_why = "followed";
            return QUANT_REGS;
        }
        quant_why = fresh ? "new colours, new drawing" : "new colours";
        choose_for(q, rgb, pixels, false);
        return QUANT_REMAP;
    }
    /* the same colours over a picture drawn since the choice: a colour
     * the choice did not weigh, or most of the picture (a room drawn
     * after its colours were set). Much drawing in the colours the
     * choice weighed (a scene's animation, over and over) is followed. */
    if (fresh || (q->since >= GROUPS / 2 && !dark(q, rgb))) {
        if (!fresh && still_fits(q, pixels) && quant_follow(q, rgb)) {
            quant_why = "followed the drawing";
            return QUANT_REGS;
        }
        quant_why = fresh ? "new drawing" : "much drawn";
        choose_for(q, rgb, pixels, true);
        return QUANT_REMAP;
    }
    return QUANT_SAME;
}

int quant_update(Quant *q, const byte *rgb, const byte *target, bool changed,
                 uint32 groups, const byte *pixels)
{
    int r = update(q, rgb, target, changed, groups, pixels);

    memset(q->fresh, 0, sizeof(q->fresh));
    return r;
}
