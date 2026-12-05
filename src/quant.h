/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * quant.h: an ST's 16 colours chosen from the game's 256.
 *
 * The game sets 256 logical colours; an ST shows 16. quant_choose picks
 * the 16 for what is on the screen, weighted by how many pixels show
 * each colour, and maps every logical colour onto one of them. Each of
 * the 16 is one of the logical colours, the heaviest of those it
 * stands for, rounded to the machine's levels (an STE's 16 a channel,
 * a plain ST's 8). While the game only fades those colours (AGOS
 * darkens by taking the same amount off every channel, and brightens by
 * putting it back), quant_follow keeps the map and moves the 16 with
 * the colours they are, so nothing on the screen has to be converted
 * again: only the registers change.
 *
 * An ST's picture can be split (STDL_OpenSplit): the room above line
 * QUANT_SPLIT and the panel below it get 16 colours each, a Quant for
 * each, each choosing for its own rows (quant_rows). The presenter
 * splits it only while the two lines between them are black
 * (quant_gap), which hides where the registers change, and the pointer
 * is shown; a picture over the whole screen gets one Quant's 16.
 *
 * No STDL here: the host tests it as it is.
 */

#ifndef SIMON_QUANT_H
#define SIMON_QUANT_H

#include "agos.h"

typedef struct Quant {
    byte map[256];          /* logical colour -> slot 0-15 */
    byte slot[16 * 3];      /* the slots' colours, 8 bits a channel,
                             * each one of the machine's levels
                             * (quant_levels), which STDL's registers
                             * take exactly */
    byte rep[16];           /* the logical colour each slot is */
    byte ref[256 * 3];      /* the logical colours the map was made for */
    uint32 weight[256];     /* the weights it was made with */
    int used;               /* slots in use: 0 until the first choice */
    uint32 since;           /* groups of the picture changed since */
    uint32 far0;            /* the weight far from its slot at the choice */
    byte fresh[256];        /* colours drawn since the last update: the
                             * presenter sets one for each pixel it
                             * converts */
    void (*bonus)(byte *b); /* fills b[256] at a choice with what each
                             * colour shown weighs more, in counts
                             * (quant_count counts one pixel in eight):
                             * the sprites' (spriteBonus); NULL for none */
    int y0, rows;           /* the picture's rows it chooses for */
    uint32 groups;          /* their 16-pixel groups, 20 a row */
} Quant;

/* the panel's first line: the room (window 4) ends at line 133, and
 * lines 134 and 135 are black between it and the verbs */
#define QUANT_SPLIT 135

/* what each colour shown of Simon's bank, and of another sprite's,
 * weighs more at a choice (Quant.bonus), in counts: 24 is as 192
 * pixels would be counted. Simon's is more than the others', or the
 * shopkeeper's blue took his robe. At 12 for the others the portrait in
 * Simon's room lost its face. */
#define QUANT_HERO 24
#define QUANT_SPRITE 6

/* The levels a channel of the 16 can take: 16 (an STE's, a TT's or a
 * Falcon's, and the default) or 8 (a plain ST's). Set before the first
 * choice. */
void quant_levels(int n);

/* The rows of the picture q chooses for, y0 to y0 + rows - 1; it
 * chooses afresh at its next update. */
void quant_rows(Quant *q, int y0, int rows);

/* Whether a 320 by 200 picture can be split: lines QUANT_SPLIT - 1 and
 * QUANT_SPLIT all colour 0. */
bool quant_gap(const byte *pixels);

/* what quant_update did */
enum {
    QUANT_SAME,             /* nothing */
    QUANT_REGS,             /* the slots' colours: set the registers */
    QUANT_REMAP             /* a new map: the registers, and the whole
                             * picture converted again through map */
};

/* Choose the 16 for the logical colours rgb (256 triples) weighted by
 * weight (a count a colour; colours of weight 0 still get the nearest
 * slot). Slot 0 is kept for colour 0, the border's. */
void quant_choose(Quant *q, const byte *rgb, const uint32 *weight);

/* Whether rgb is q's reference colours faded (every weighted colour the
 * same amount darker on every channel, or brightened back towards it,
 * within a step). If so, the slots follow the fade and it returns true;
 * if not, nothing changes and it returns false, and the caller chooses
 * again. */
bool quant_follow(Quant *q, const byte *rgb);

/* The pixels' counts, a colour each: every other pixel of every fourth
 * row of a w by h byte-a-pixel picture, added to weight. */
void quant_count(const byte *pixels, int w, int h, int pitch, uint32 *weight);

/* An ST's screen, once a frame, after the picture is converted: rgb
 * the logical colours, target the colours a fade that starts now is
 * heading for (NULL if none), changed whether rgb changed since the
 * last call, groups how many 16-pixel groups of q's rows changed, and
 * pixels the picture (320 by 200, a byte a pixel); q->fresh says which
 * colours those groups had. A fade follows on the registers.
 * The 16 are chosen again for what is shown for other new colours, for
 * a colour drawn that the choice did not weigh and that is not black
 * now, and for a picture mostly new under colours not faded to dark. */
/* why the last update chose or followed, for a trace */
extern const char *quant_why;

int quant_update(Quant *q, const byte *rgb, const byte *target, bool changed,
                 uint32 groups, const byte *pixels);

#endif /* SIMON_QUANT_H */
