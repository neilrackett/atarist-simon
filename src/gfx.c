/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-2.0-or-later
 */

/*
 * gfx.c: the pictures. The decoders, the clipping, drawImage and the
 * paths it takes for each kind of picture, and the calls that start an
 * animation or put a picture in a window. From ScummVM's gfx.cpp, with
 * drawImage_init, vc10_uncompressFlip and vc10_flip from vga.cpp.
 *
 * The screen is _screenSurface. Windows 3, 4 and 10 and up draw into
 * _window4BackScn and reach the screen in displayScreen (draw.c), which
 * marks what it copies; the others draw straight onto the screen, and
 * drawImage marks the box each draw writes.
 */

#include "agos.h"
#include "sys.h"

/* AGOSEngine's _videoBuf1: where a flipped picture is unpacked */
static byte _videoBuf1[32000];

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

byte *vc10_uncompressFlip(const byte *src, uint16 w, uint16 h)
{
    byte *dst, *dstPtr, *srcPtr;
    byte color;
    int8 cur = -0x80;
    uint i, w_cur;

    w *= 8;
    w_cur = w;

    dstPtr = _videoBuf1 + w;

    do {
        uint h_cur = h;

        dst = dstPtr;

        if (cur == -0x80)
            cur = *src++;

        for (;;) {
            if (cur >= 0) {
                /* rle_same */
                color = *src++;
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
                    *dst = *src++;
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
        dstPtr++;
    } while (--w_cur);

    srcPtr = dstPtr = _videoBuf1 + w;

    do {
        dst = dstPtr;
        for (i = 0; i != w; ++i) {
            byte b = srcPtr[i];
            b = (b >> 4) | (b << 4);
            *--dst = b;
        }

        srcPtr += w;
        dstPtr += w;
    } while (--h);

    return _videoBuf1;
}

byte *vc10_flip(const byte *src, uint16 w, uint16 h)
{
    byte *dstPtr;
    uint i;

    w *= 8;
    dstPtr = _videoBuf1 + w;

    do {
        byte *dst = dstPtr;
        for (i = 0; i != w; ++i) {
            byte b = src[i];
            b = (b >> 4) | (b << 4);
            *--dst = b;
        }

        src += w;
        dstPtr += w;
    } while (--h);

    return _videoBuf1;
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

    /* AGOS dumps the bitmap here for kDebugImageDump; STregone does not */

    state.width = state.draw_width = width;     /* cl */
    state.height = state.draw_height = height;  /* ch */

    state.depack_cont = -0x80;

    state.x_skip = 0;               /* colums to skip = bh */
    state.y_skip = 0;               /* rows to skip   = bl */

    if (flags & 0x80 && !(state.flags & kDFCompressedFlip)) {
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

    if (state->flags & kDFCompressed) {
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
                if (getBitFlag(88)) {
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
                dst += state->surf_pitch;
                src += state->surf2_pitch;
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
                if (getBitFlag(88)) {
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
            src += state->surf2_pitch;
            dst += state->surf_pitch;
            mask += state->width * 8;
        } while (--state->draw_height);
    }
}

/* AGOSEngine_Simon1::draw32ColorImage */
void draw32ColorImage(VC10_state *state)
{
    const byte *src;
    byte *dst;
    uint h, i;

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
                if ((state->flags & kDFNonTrans) || color)
                    dst[0] = color;
                color = (byte)((bits >> (32 - 10)) & 31);
                if ((state->flags & kDFNonTrans) || color)
                    dst[1] = color;
                color = (byte)((bits >> (32 - 15)) & 31);
                if ((state->flags & kDFNonTrans) || color)
                    dst[2] = color;
                color = (byte)((bits >> (32 - 20)) & 31);
                if ((state->flags & kDFNonTrans) || color)
                    dst[3] = color;
                color = (byte)((bits >> (32 - 25)) & 31);
                if ((state->flags & kDFNonTrans) || color)
                    dst[4] = color;
                color = (byte)((bits >> (32 - 30)) & 31);
                if ((state->flags & kDFNonTrans) || color)
                    dst[5] = color;

                bits = (bits << 8) | src[4];

                color = (byte)((bits >> (40 - 35)) & 31);
                if ((state->flags & kDFNonTrans) || color)
                    dst[6] = color;
                color = (byte)((bits) & 31);
                if ((state->flags & kDFNonTrans) || color)
                    dst[7] = color;

                dst += 8;
                src += 5;
            } while (--count);
            dstPtr += state->surf_pitch;
        } while (--state->draw_height);
    } else {
        src = state->srcPtr + (state->width * state->y_skip * 16) + (state->x_skip * 8);
        dst = state->surf_addr;

        state->draw_width *= 2;

        h = state->draw_height;
        do {
            for (i = 0; i != state->draw_width; i++)
                if ((state->flags & kDFNonTrans) || src[i])
                    dst[i] = src[i] + state->paletteMod;
            dst += state->surf_pitch;
            src += state->width * 16;
        } while (--h);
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

void drawVertImageUncompressed(VC10_state *state)
{
    const byte *src;
    byte *dst;
    uint count;

    src = state->srcPtr + (state->width * state->y_skip) * 8;
    dst = state->surf_addr;
    state->x_skip *= 4;

    do {
        for (count = 0; count != state->draw_width; count++) {
            byte color;
            color = (src[count + state->x_skip] / 16) + state->paletteMod;
            if ((state->flags & kDFNonTrans) || color)
                dst[count * 2] = color | state->palette;
            color = (src[count + state->x_skip] & 15) + state->paletteMod;
            if ((state->flags & kDFNonTrans) || color)
                dst[count * 2 + 1] = color | state->palette;
        }
        dst += state->surf_pitch;
        src += state->width * 8;
    } while (--state->draw_height);
}

/* The loops' counts, the palette and the pitch are taken into locals
 * first: the byte stores could alias the state, so gcc read them again
 * for every pixel. A transparent byte (two pixels) is passed over whole,
 * as most of a sprite's box is. */
void drawVertImageCompressed(VC10_state *state)
{
    uint w, h, dh, pitch;
    byte *dstPtr, pal;

    state->x_skip *= 4;             /* reached */

    state->dl = state->width;
    state->dh = state->height;

    vc10_skip_cols(state);

    dstPtr = state->surf_addr;
    if (!(state->flags & kDFNonTrans) && (state->flags & 0x40)) { /* reached */
        dstPtr += vcReadVar(252);
    }
    pal = state->palette;
    pitch = state->surf_pitch;
    dh = state->draw_height;
    w = state->draw_width;
    do {
        const byte *src = vc10_depackColumn(state);
        byte *dst = dstPtr;

        h = dh;
        if (state->flags & kDFNonTrans) {
            do {
                byte colors = *src++;

                dst[0] = (colors >> 4) | pal;
                dst[1] = (colors & 15) | pal;
                dst += pitch;
            } while (--h);
        } else {
            do {
                byte colors = *src++;

                if (colors != 0) {
                    if (colors >> 4)
                        dst[0] = (colors >> 4) | pal;
                    if (colors & 15)
                        dst[1] = (colors & 15) | pal;
                }
                dst += pitch;
            } while (--h);
        }
        dstPtr += 2;
    } while (--w);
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
