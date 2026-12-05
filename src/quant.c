/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * quant.c: an ST's 16 colours chosen from the game's 256 (quant.h).
 *
 * The 16 are found as the ST port of REminiscence finds its own
 * (neilrackett/atarist-reminiscence, src/st_palette.cpp): the colours
 * compared as the eye sees them, in CIELAB (lab.h), merged closest pair
 * first with the distance times the smaller weight, so that a rare
 * colour gives way to a common one, and each group shown in its
 * heaviest colour, not an average, which would smear the colours that
 * matter most into the rest. The distance is squared, so that a colour
 * unlike the others (a fire, a face) costs more to lose. To be quick on
 * a 68000, a weighted median cut makes CUT groups first, each its
 * heaviest colour, and the merge takes those to 15; slot 0 is kept for
 * colour 0, and shows every colour an ST shows as colour 0 does (a
 * room's own black). The sprites' colours weigh more than their
 * pixels, Simon's most (Quant.bonus): they are small, and what the
 * player watches. The slots are rounded to the machine's levels, which
 * STDL's registers take exactly: an STE's 16 a channel, or a plain ST's
 * 8 (quant_levels), and chosen on those, as two colours an STE tells
 * apart a plain ST may not. Measured on the host's pictures of the
 * first rooms (tests/host/rooms.txt), against the median cut and
 * k-means this replaced, the error a pixel is a fifth less on the mean
 * and a third less on the worst twentieth of the pixels (CIELAB's delta
 * E, 9.0 to 7.2 and 32 to 22); a new room's choice takes about a tenth
 * longer.
 *
 * Weights are counts of pixels, at most 65535 a colour, so every
 * product is a 16 by 16 multiply: no 32-bit arithmetic calls on a
 * 68000. It runs when the picture changes, not every frame, and a
 * 68000 still feels it: an RGB distance is three squares from a table,
 * shifted and added, as a muls.w is 70 cycles.
 */

#include <string.h>
#include <stdl/stdl_math.h>

#include "quant.h"
#include "lab.h"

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

/* the levels a channel can take, as the 8 bits STDL's registers take
 * for each: an STE's 16, and a plain ST's 8, which reads only the top
 * three of an STE's four bits */
static const byte ste_levels[16] = {
    0, 17, 34, 51, 68, 85, 102, 119, 136, 153, 170, 187, 204, 221, 238, 255
};
static const byte st_levels[8] = { 0, 36, 73, 109, 146, 182, 219, 255 };

/* a channel to its nearest level, an STE's and a plain ST's, made at
 * the first choice */
static byte step16[256], step8[256];

static void make_steps(byte *step, const byte *lev, int n)
{
    int v, k = 0;

    for (v = 0; v < 256; v++) {
        if (k < n - 1 && v > ((lev[k] + lev[k + 1]) >> 1)) {
            k++;
        }
        step[v] = (byte)k;
    }
}

/* the slots at a plain ST's 8 levels a channel (quant_levels) */
static bool plain;

void quant_levels(int n)
{
    plain = n == 8;
}

/* a colour's CIELAB, at the STE's steps */
static inline const byte *lab_of(const byte *c)
{
    return lab4096[(step16[c[0]] << 8) | (step16[c[1]] << 4) | step16[c[2]]];
}

/* the CIELAB of a colour as a slot shows it: at the STE's steps, or a
 * plain ST's */
static inline const byte *lab_shown(const byte *c)
{
    if (plain) {
        return lab512[(step8[c[0]] << 6) | (step8[c[1]] << 3) | step8[c[2]]];
    }
    return lab_of(c);
}

/* the distance of two CIELAB colours: the channels' differences added
 * (L* counts twice as it is stored doubled), at most 765 */
static inline unsigned labdist(const byte *a, const byte *b)
{
    return (unsigned)(absdiff(a[0], b[0]) + absdiff(a[1], b[1]) + absdiff(a[2], b[2]));
}

/* a slot's colour rounded to the levels the machine shows */
static inline void round_slot(byte *s)
{
    if (plain) {
        s[0] = st_levels[step8[s[0]]];
        s[1] = st_levels[step8[s[1]]];
        s[2] = st_levels[step8[s[2]]];
    } else {
        s[0] = ste_levels[step16[s[0]]];
        s[1] = ste_levels[step16[s[1]]];
        s[2] = ste_levels[step16[s[2]]];
    }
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

/* the slot nearest a colour, in CIELAB: the distance squared, L*
 * counted twice (it is stored doubled, so its square is halved), L*
 * first, as it differs most, and a slot left as soon as its partial sum
 * is no better than the best. slab holds the slots' CIELAB. Squared,
 * not the channels' differences added, the host's pictures of the first
 * rooms came nearer: on an STE the mean delta E from 5.8 to 5.6, the
 * worst twentieth of the room's pixels from 28 to 25. L* counted once,
 * as CIELAB's delta E has it, measured the same, but lost the
 * pentagram on the floor of Simon's room into the floor, and on a plain
 * ST made its stone walls mauve; counted four times, the sky in its
 * doorway went grey. */
static int nearest(const Quant *q, const byte *const *slab, const byte *c)
{
    const byte *l = lab_of(c);
    uint32 best = 0xFFFFFFFFu;
    int i, n = 0;

    for (i = 0; i < q->used; i++) {
        const byte *s = slab[i];
        uint32 d = sq[absdiff(l[0], s[0])] >> 1;

        if (d >= best) {
            continue;
        }
        d += sq[absdiff(l[1], s[1])];
        if (d >= best) {
            continue;
        }
        d += sq[absdiff(l[2], s[2])];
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

/* the groups the median cut makes for the merge: 32 lost the
 * shopkeeper's green faces to the browns around them, and 64 looked no
 * better and took half as long again on an ST */
#define CUT 48

/* a box of colours, for the median cut */
typedef struct Box {
    byte c[256];            /* the colours in it */
    int n;
    uint32 w;               /* their weight */
    byte lo[3], hi[3];      /* their range, measured when the box is made */
} Box;

static Box boxes[CUT];

static void box_range(Box *b, const byte *rgb)
{
    byte *lo = b->lo, *hi = b->hi;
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

/* a box's heaviest colour */
static byte box_heaviest(const Box *b, const uint32 *w)
{
    uint32 best = 0;
    byte c = b->c[0];
    int i;

    for (i = 0; i < b->n; i++) {
        if (w[b->c[i]] > best) {
            best = w[b->c[i]];
            c = b->c[i];
        }
    }
    return c;
}

/* the merge's distances: the CIELAB distance squared, over 16, so
 * that a colour unlike the rest costs more to lose than its weight
 * alone says (the fire, a face), and its partners */
static uint16 dsq[CUT][CUT];
static uint32 nnd[CUT];
static byte nnj[CUT];
static const byte *glab[CUT];     /* each group's colour's CIELAB */

static uint16 sqdist(int a, int b)
{
    unsigned m = labdist(glab[a], glab[b]);

    return (uint16)(STDL_MulU16(m, m) >> 4);
}

/* the cost of merging i and j: their distance times the smaller weight */
static inline uint32 cost(const uint32 *gw, int i, int j)
{
    return STDL_MulU16(dsq[i][j], (unsigned)(gw[i] < gw[j] ? gw[i] : gw[j]));
}

/* group k's cheapest partner among the live ones */
static void partner(const byte *live, int m, const uint32 *gw, int k)
{
    uint32 best = 0xFFFFFFFFu;
    int a, bj = k;

    for (a = 0; a < m; a++) {
        int j = live[a];

        if (j != k) {
            uint32 e = cost(gw, k, j);

            if (e < best) {
                best = e;
                bj = j;
            }
        }
    }
    nnd[k] = best;
    nnj[k] = (byte)bj;
}

/* N groups, each the logical colour REP shows and its weight GW (at
 * most 65535), merged to TO: the cheapest pair first, the group that
 * is left the heavier's colour and both weights. Each group keeps its
 * cheapest partner, so that a merge looks again only at the groups it
 * changed, as REminiscence's does. Returns how many are left, packed
 * to the front of REP and GW. */
static int merge(byte *rep, uint32 *gw, int n, int to, const byte *rgb)
{
    byte live[CUT];
    int i, j, a, m = n;

    for (i = 0; i < n; i++) {
        glab[i] = lab_shown(&rgb[rep[i] * 3]);
    }
    for (i = 0; i < n; i++) {
        live[i] = (byte)i;
        dsq[i][i] = 0;
        for (j = i + 1; j < n; j++) {
            dsq[i][j] = dsq[j][i] = sqdist(i, j);
        }
    }
    for (i = 0; i < n; i++) {
        partner(live, m, gw, i);
    }
    while (m > to) {
        uint32 best = 0xFFFFFFFFu, oldw;
        int bi = live[0], bj;
        bool moved;

        for (a = 0; a < m; a++) {
            if (nnd[live[a]] < best) {
                best = nnd[live[a]];
                bi = live[a];
            }
        }
        bj = nnj[bi];
        /* bj into bi */
        oldw = gw[bi];
        moved = gw[bj] > gw[bi];
        if (moved) {
            rep[bi] = rep[bj];
            glab[bi] = glab[bj];
        }
        gw[bi] += gw[bj];
        if (gw[bi] > MAXW) {
            gw[bi] = MAXW;
        }
        for (a = 0; live[a] != bj; a++) {
        }
        m--;
        memmove(&live[a], &live[a + 1], (size_t)(m - a));
        if (moved) {
            for (a = 0; a < m; a++) {
                j = live[a];
                dsq[bi][j] = dsq[j][bi] = j == bi ? 0 : sqdist(bi, j);
            }
        }
        partner(live, m, gw, bi);
        /* the others: those that pointed at bj, or at bi where its cost
         * to them may have changed, look again; the rest see whether bi
         * is now cheaper */
        for (a = 0; a < m; a++) {
            int k = live[a];

            if (k == bi) {
                continue;
            }
            if (nnj[k] == bj || (nnj[k] == bi && (moved || gw[k] > oldw))) {
                partner(live, m, gw, k);
            } else if (nnj[k] != bi) {
                uint32 e = cost(gw, k, bi);

                if (e < nnd[k] || (e == nnd[k] && bi < nnj[k])) {
                    nnd[k] = e;
                    nnj[k] = (byte)bi;
                }
            }
        }
    }
    for (a = 0; a < m; a++) {
        rep[a] = rep[live[a]];
        gw[a] = gw[live[a]];
    }
    return m;
}

void quant_choose(Quant *q, const byte *rgb, const uint32 *weight)
{
    uint32 w[256], gw[CUT];
    byte rep[CUT];
    const byte *slab[16];
    const byte *black;
    int i, k, nb;

    if (sq[2] == 0) {
        make_squares();
        make_steps(step16, ste_levels, 16);
        make_steps(step8, st_levels, 8);
    }
    for (i = 0; i < 256; i++) {
        w[i] = weight[i] > MAXW ? MAXW : weight[i];
    }
    memcpy(q->ref, rgb, sizeof(q->ref));
    memcpy(q->weight, w, sizeof(q->weight));

    /* the sprites' colours, where they are shown, weigh their bonus
     * more each (quant.h): a few hundred pixels of a room, and what the
     * player watches. Asked for here, at a choice, not every frame: the
     * Amiga's are found in the sprites' pictures */
    if (q->bonus != NULL) {
        byte bonus[256];

        q->bonus(bonus);
        for (i = 1; i < 256; i++) {
            uint b = bonus[i];

            if (b != 0 && w[i] != 0) {
                w[i] = w[i] > MAXW - b ? MAXW : w[i] + b;
            }
        }
    }

    /* slot 0 is colour 0's; the others come from the colours shown,
     * but for those an ST shows as it shows colour 0 (a room's own
     * black, often its heaviest colour): slot 0 shows them, and
     * weighed here they took a second slot for the same black */
    boxes[0].n = 0;
    boxes[0].w = 0;
    black = lab_shown(rgb);
    for (i = 1; i < 256; i++) {
        if (w[i] != 0 && lab_shown(&rgb[i * 3]) != black) {
            boxes[0].c[boxes[0].n++] = (byte)i;
            boxes[0].w += w[i];
        }
    }
    nb = boxes[0].n ? 1 : 0;
    if (nb) {
        box_range(&boxes[0], rgb);
    }

    /* cut the box with the most weight spread widest, at its weighted
     * median along its widest channel, until there are CUT */
    while (nb > 0 && nb < CUT) {
        uint32 best = 0, half, acc;
        int bi = -1, axis = 0, cut;
        Box *b, *nbx;

        for (i = 0; i < nb; i++) {
            const byte *lo = boxes[i].lo, *hi = boxes[i].hi;
            int ext = 0;

            if (boxes[i].n < 2) {
                continue;
            }
            for (k = 0; k < 3; k++) {
                if (hi[k] - lo[k] > ext) {
                    ext = hi[k] - lo[k];
                }
            }
            if (ext == 0) {
                continue;
            }
            {
                /* the weight, to 16 bits, times the spread squared: by
                 * the spread alone, the cut stopped at boxes of a few
                 * pixels' colours far apart (a fire's yellow with a
                 * wall's beige), and the merge never saw the lighter */
                uint32 bw = boxes[i].w;
                uint32 score;

                while (bw > MAXW) {
                    bw >>= 1;
                }
                score = STDL_MulU16(bw, sq[ext]);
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
        axis = 0;
        for (k = 1; k < 3; k++) {
            if (b->hi[k] - b->lo[k] > b->hi[axis] - b->lo[axis]) {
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
        if (cut >= b->n) {
            /* the last colour outweighs the rest: it goes alone, as a
             * box with nothing in it would come out of the merge as a
             * slot */
            cut = b->n - 1;
        }
        nbx = &boxes[nb++];
        nbx->n = 0;
        nbx->w = 0;
        for (i = cut; i < b->n; i++) {
            nbx->c[nbx->n++] = b->c[i];
            nbx->w += w[b->c[i]];
        }
        b->n = cut;
        b->w -= nbx->w;
        box_range(b, rgb);
        box_range(nbx, rgb);
    }

    /* each box its heaviest colour, merged to 15 */
    for (i = 0; i < nb; i++) {
        rep[i] = box_heaviest(&boxes[i], w);
        gw[i] = boxes[i].w > MAXW ? MAXW : boxes[i].w;
    }
    nb = merge(rep, gw, nb, 15, rgb);

    q->rep[0] = 0;
    q->used = 1 + nb;
    for (i = 0; i < nb; i++) {
        q->rep[i + 1] = rep[i];
    }
    for (i = 0; i < q->used; i++) {
        memcpy(&q->slot[i * 3], &rgb[q->rep[i] * 3], 3);
        round_slot(&q->slot[i * 3]);
        slab[i] = lab_shown(&q->slot[i * 3]);
    }

    q->map[0] = 0;
    for (i = 1; i < 256; i++) {
        q->map[i] = (byte)nearest(q, slab, &rgb[i * 3]);
    }
    for (i = q->used; i < 16; i++) {
        q->slot[i * 3] = q->slot[i * 3 + 1] = q->slot[i * 3 + 2] = 0;
        q->rep[i] = 0;
    }
}

/* the last refusal's weights, for a trace */
uint32 follow_all, follow_bad;

/* far: a colour about two of an STE's 16 levels a channel from its
 * slot's own (3 + 4 + 2 times 32 squared) */
#define FAR (9u * 32u * 32u)

/* the weight of the colours far from their slots' own (rep), as rgb
 * has them, with all the weight in *ALL. The slots' own, not the slots
 * rounded: on a plain ST's 8 levels the rounding alone put enough
 * weight far for most of a fade's steps to be refused, each a new
 * choice. */
static uint32 far_weight(const Quant *q, const byte *rgb, uint32 *all)
{
    uint32 bad = 0;
    int i;

    *all = 0;
    for (i = 1; i < 256; i++) {
        if (q->weight[i] == 0) {
            continue;
        }
        *all += q->weight[i];
        if (dist(&rgb[i * 3], &rgb[q->rep[q->map[i]] * 3]) > FAR) {
            bad += q->weight[i];
        }
    }
    return bad;
}

/* each slot to the colour it is, as that is now, the map kept; unless
 * FORCE, refused (and nothing changed) where a 32nd more of the weight
 * would then be far from its slot than was at the choice (a picture of
 * many colours has some far from any of 16), or nothing is weighed (a
 * choice made on a blank picture) */
static bool follow(Quant *q, const byte *rgb, bool force)
{
    uint32 all = 0, bad = 0;
    int i;

    if (!force) {
        bad = far_weight(q, rgb, &all);
        follow_all = all;
        follow_bad = bad;
        if (all == 0 || bad > q->far0 + (all >> 5)) {
            return false;
        }
    }
    for (i = 0; i < q->used; i++) {
        memcpy(&q->slot[i * 3], &rgb[q->rep[i] * 3], 3);
        round_slot(&q->slot[i * 3]);
    }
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

void quant_rows(Quant *q, int y0, int rows)
{
    q->y0 = y0;
    q->rows = rows;
    q->groups = (uint32)STDL_MulU16((unsigned)rows, 20);
    q->used = 0;
}

bool quant_gap(const byte *pixels)
{
    /* a long at a time: the picture is the engine's own, long aligned */
    const uint32 *p = (const uint32 *)(pixels + STDL_MulU16(QUANT_SPLIT - 1, 320));
    int i;

    for (i = 0; i < 160; i++) {
        if (p[i] != 0) {
            return false;
        }
    }
    return true;
}

/* q's rows of the picture, counted: all 200 for a Quant never given
 * any */
static void count_rows(const Quant *q, const byte *pixels, uint32 *weight)
{
    if (q->rows == 0) {
        quant_count(pixels, 320, 200, 320, weight);
    } else {
        quant_count(pixels + STDL_MulU16((unsigned)q->y0, 320), 320, q->rows, 320,
                    weight);
    }
}

/* q's rows' groups */
static uint32 groups_of(const Quant *q)
{
    return q->rows == 0 ? 20u * 200u : q->groups;
}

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
    byte place[16], slot[48], rep[16];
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
    memcpy(rep, q->rep, sizeof(rep));
    for (j = 1; j < 16; j++) {
        q->slot[j * 3] = slot[0];
        q->slot[j * 3 + 1] = slot[1];
        q->slot[j * 3 + 2] = slot[2];
        q->rep[j] = rep[0];
    }
    for (i = 1; i < n; i++) {
        q->slot[place[i] * 3] = slot[i * 3];
        q->slot[place[i] * 3 + 1] = slot[i * 3 + 1];
        q->slot[place[i] * 3 + 2] = slot[i * 3 + 2];
        q->rep[place[i]] = rep[i];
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
    count_rows(q, pixels, weight);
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
    q->far0 = far_weight(q, rgb, &all);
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
    count_rows(q, pixels, weight);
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
        if (!fresh && (q->since < (groups_of(q) >> 4) || still_fits(q, pixels))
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
    if (fresh || (q->since >= (groups_of(q) >> 1) && !dark(q, rgb))) {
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
    int r;

    /* nothing drawn, no colour changed and no fade: everything as the
     * last update left it, fresh empty (only a group converted notes
     * its colours), since the same and so the colours dark or not as
     * they were. A half where nothing moved, the panel most frames,
     * then costs nothing, where an update with nothing to do took
     * 1.7ms of an ST's in Hatari. */
    if (groups == 0 && !changed && target == NULL && q->used != 0) {
        return QUANT_SAME;
    }
    r = update(q, rgb, target, changed, groups, pixels);
    memset(q->fresh, 0, sizeof(q->fresh));
    return r;
}
