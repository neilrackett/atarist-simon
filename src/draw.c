/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * draw.c: a frame of the sprites, from ScummVM's draw.cpp. Which sprites
 * changed (dirtyClips), the background put back under them and saved
 * again, the sprites drawn, and the changed part of window 4 copied to
 * the screen (displayScreen), with the palette and its fades. Also the
 * stars that show where the boxes are, and the copies between the
 * buffers.
 *
 * displayScreen copies AGOS's move rect, the box round everything drawn
 * into window 4 since the last copy: in a room with a fire at one side
 * and Simon at the other, most of the window, every frame. Here only the
 * 16-pixel groups in it that can differ from the screen are copied (and
 * so marked, and compared by the presenter): those drawn into window 4
 * (setMoveRect), those of the screen written over it (updateBackendSurface)
 * and those vc45 recoloured. What is copied is what AGOS's copy changes.
 *
 * Multiplies in what a frame does keep 16-bit operands, for the
 * 68000's mulu.w and muls.w.
 */

#include "agos.h"
#include "sys.h"
#include "quant.h"

byte *getBackBuf(void)
{
    return _backBuf->pixels;
}

byte *getBackGround(void)
{
    return _backGroundBuf->pixels;
}

/* window 4's groups, a bit each and 20 a row, that may differ from what
 * the screen has there; all of them to begin with */
static uint32 w4Changed[200] = { [0 ... 199] = 0xFFFFF };

/* the box X1-X2, Y1-Y2 (ends excluded) in window 4's own coordinates */
void noteWindow4(int x1, int y1, int x2, int y2)
{
    uint32 bits;

    if (x1 < 0)
        x1 = 0;
    if (y1 < 0)
        y1 = 0;
    if (x2 > 320)
        x2 = 320;
    if (y2 > 200)
        y2 = 200;
    if (x1 >= x2 || y1 >= y2)
        return;
    bits = (((x2 - 1) >> 4) >= 31 ? 0xFFFFFFFFu : ((1u << (((x2 - 1) >> 4) + 1)) - 1))
           & ~((1u << (x1 >> 4)) - 1);
    for (; y1 < y2; y1++)
        w4Changed[y1] |= bits;
}

/* the groups of the box that changed, copied from window 4 to the
 * screen and marked: a group wholly in the box is the screen's again.
 * Most of what AGOS restores and redraws comes out as it was (the
 * background round a sprite that moved a little, or not at all): a
 * whole group is compared first, a long at a time, and copied and
 * marked only if it differs, so the presenter sees only real change. */
static void copyWindow4(byte *dst0, const byte *src0, uint pitch, int sx, int sy,
                        int xmin, int ymin, int xmax, int ymax)
{
    uint32 touch, inner;
    int y, gin0 = (xmin + 15) >> 4, gin1 = xmax >> 4;
    uint off = mulu16(ymin, pitch);

    touch = ((1u << (((xmax - 1) >> 4) + 1)) - 1) & ~((1u << (xmin >> 4)) - 1);
    inner = gin1 > gin0 ? ((1u << gin1) - 1) & ~((1u << gin0) - 1) : 0;
    for (y = ymin; y < ymax; y++, off += pitch) {
        uint32 bits = w4Changed[y] & touch, bit = 1, marks = 0;
        const byte *s = src0 + off;
        byte *d = dst0 + off;
        int g = 0;

        if (bits == 0)
            continue;
        w4Changed[y] &= ~(bits & inner);
        for (; bits != 0; bits >>= 1, bit <<= 1, g++, s += 16, d += 16) {
            if (!(bits & 1))
                continue;
            if (bit & inner) {
                const uint32 *sl = (const uint32 *)s;
                uint32 *dl = (uint32 *)d;

                if (sl[0] == dl[0] && sl[1] == dl[1] && sl[2] == dl[2] && sl[3] == dl[3])
                    continue;
                dl[0] = sl[0];
                dl[1] = sl[1];
                dl[2] = sl[2];
                dl[3] = sl[3];
            } else {
                /* a group the box's edge cuts: its part in the box */
                int x0 = MAX(g << 4, xmin) - (g << 4);
                int x1 = MIN((g << 4) + 16, xmax) - (g << 4);

                memcpy(d + x0, s + x0, x1 - x0);
            }
            marks |= bit;
        }
        if (marks != 0)
            sys_mark_groups(sy + y, marks << (sx >> 4));
    }
}

/* STregone's own, for an ST's choice of its 16 colours (quant.h): what
 * each bank's colours weigh more, for the sprites shown. A sprite's
 * colours are its bank's (palette * 16 and the pixel, drawImage_init).
 * Simon's pictures are zone 11's, in bank 2 in every room; bank 0's
 * sprites are scenery in the room's own colours, and get nothing. The
 * Amiga's sprites have no bank: all are in the room's 32 colours
 * (drawImage), so nothing weighs more there. */
void spriteBonus(byte *bonus)
{
    const VgaSprite *vsp;

    memset(bonus, 0, 16);
    if (getFeatures() & GF_32COLOR) {
        return;
    }
    for (vsp = _vgaSprites; vsp->id != 0; vsp++) {
        uint bank = vsp->palette & 15;
        uint b = vsp->zoneNum == 11 ? QUANT_HERO : bank != 0 ? QUANT_SPRITE : 0;

        if (vsp->image != 0 && b > bonus[bank]) {
            bonus[bank] = (byte)b;
        }
    }
}

/* AGOSEngine::animateSprites, with Simon 1's branches */
void animateSprites(void)
{
    VgaSprite *vsp;
    VgaPointersEntry *vpe;

    if (_copyScnFlag) {
        _copyScnFlag--;
        _vgaSpriteChanged++;
    }

    if (!_scrollFlag && !_vgaSpriteChanged) {
        return;
    }

    _vgaSpriteChanged = 0;

    if (_paletteFlag == 2)
        _paletteFlag = 1;

    dirtyClips();

    restoreBackGround();

    vsp = _vgaSprites;
    for (; vsp->id != 0; vsp++) {
        if (!(vsp->windowNum & 0x8000)) {
            continue;
        }

        vsp->windowNum &= ~0x8000;

        vpe = &_vgaBufferPointers[vsp->zoneNum];
        _curVgaFile1 = vpe->vgaFile1;
        _curVgaFile2 = vpe->vgaFile2;
        _curSfxFile = vpe->sfxFile;
        _windowNum = vsp->windowNum;
        _vgaCurSpriteId = vsp->id;

        saveBackGround(vsp);

        drawImage_init(vsp->image, vsp->palette, vsp->x, vsp->y, vsp->flags);
    }

    if (_window6Flag == 1)
        _window6Flag++;

    if (_window4Flag == 1)
        _window4Flag++;

    _displayFlag++;
}

void dirtyClips(void)
{
    int16 x, y, w, h;
    VgaSprite *vsp;
    AnimTable *animTable;

restart:
    _newDirtyClip = 0;

    vsp = _vgaSprites;
    while (vsp->id != 0) {
        if (vsp->windowNum & 0x8000) {
            x = vsp->x;
            y = vsp->y;
            w = 1;
            h = 1;

            if (vsp->image != 0) {
                VgaPointersEntry *vpe = &_vgaBufferPointers[vsp->zoneNum];
                const byte *ptr = vpe->vgaFile2 + vsp->image * 8;
                w = read_be16(ptr + 6) / 8;
                h = ptr[5];
            }

            dirtyClipCheck(x, y, w, h);
        }
        vsp++;
    }

    animTable = _screenAnim1;
    while (animTable->srcPtr != NULL) {
        if (animTable->windowNum & 0x8000) {
            x = animTable->x + _scrollX;
            y = animTable->y;
            w = animTable->width * 2;
            h = animTable->height;

            dirtyClipCheck(x, y, w, h);
        }
        animTable++;
    }

    if (_newDirtyClip != 0)
        goto restart;
}

void dirtyClipCheck(int16 x, int16 y, int16 w, int16 h)
{
    int16 width, height, tmp;
    VgaSprite *vsp;
    AnimTable *animTable;

    vsp = _vgaSprites;
    for (; vsp->id != 0; vsp++) {
        VgaPointersEntry *vpe;
        const byte *ptr;

        if (vsp->windowNum & 0x8000)
            continue;

        if (vsp->image == 0)
            continue;

        vpe = &_vgaBufferPointers[vsp->zoneNum];
        ptr = vpe->vgaFile2 + vsp->image * 8;
        width = read_be16(ptr + 6) / 8;
        height = ptr[5];

        tmp = vsp->x;
        if (tmp >= x) {
            tmp -= w;
            if (tmp >= x)
                continue;
        } else {
            tmp += width;
            if (tmp < x)
                continue;
        }

        tmp = vsp->y;
        if (tmp >= y) {
            tmp -= h;
            if (tmp >= y)
                continue;
        } else {
            tmp += height;
            if (tmp < y)
                continue;
        }

        vsp->windowNum |= 0x8000;
        _newDirtyClip = 1;
    }

    animTable = _screenAnim1;
    for (; animTable->srcPtr != NULL; animTable++) {
        if (animTable->windowNum & 0x8000)
            continue;

        width = animTable->width * 2;
        height = animTable->height;

        tmp = animTable->x + _scrollX;
        if (tmp >= x) {
            tmp -= w;
            if (tmp >= x)
                continue;
        } else {
            tmp += width;
            if (tmp < x)
                continue;
        }

        tmp = animTable->y;
        if (tmp >= y) {
            tmp -= h;
            if (tmp >= y)
                continue;
        } else {
            tmp += height;
            if (tmp < y)
                continue;
        }

        animTable->windowNum |= 0x8000;
        _newDirtyClip = 1;
    }
}

void restoreBackGround(void)
{
    AnimTable *animTable, *animTableTmp;
    uint images = 0;
    VC10_state state;

    animTable = _screenAnim1;
    while (animTable->srcPtr) {
        animTable++;
        images++;
    }

    while (images--) {
        animTable--;

        if (!(animTable->windowNum & 0x8000)) {
            continue;
        }

        _windowNum = animTable->windowNum & ~0x8000;

        VC10_state_clear(&state);
        state.srcPtr = animTable->srcPtr;
        state.height = state.draw_height = animTable->height;
        state.width = state.draw_width = animTable->width;
        state.y = animTable->y;
        state.x = animTable->x;
        state.palette = 0;
        state.paletteMod = 0;
        state.flags = kDFNonTrans;

        _backFlag = true;
        drawImage(&state);
    }
    _backFlag = false;

    animTable = animTableTmp = _screenAnim1;
    while (animTable->srcPtr) {
        if (!(animTable->windowNum & 0x8000)) {
            memmove(animTableTmp, animTable, sizeof(AnimTable));
            animTableTmp++;
        }
        animTable++;
    }
    animTableTmp->srcPtr = NULL;
}

void saveBackGround(VgaSprite *vsp)
{
    AnimTable *animTable;
    const byte *ptr;
    int16 x, y;

    if ((vsp->flags & kDFSkipStoreBG) || !vsp->image)
        return;

    animTable = _screenAnim1;

    while (animTable->srcPtr)
        animTable++;

    ptr = _curVgaFile2 + vsp->image * 8;
    x = vsp->x - _scrollX;
    y = vsp->y - _scrollY;

    if (_window3Flag == 1) {
        animTable->srcPtr = _window4BackScn->pixels;
    } else {
        int xoffs = (_videoWindows[vsp->windowNum * 4 + 0] * 2 + x) * 8;
        int yoffs = (_videoWindows[vsp->windowNum * 4 + 1] + y);
        animTable->srcPtr = getBackGround() + (int16)yoffs * (int16)_backGroundBuf->pitch + xoffs;
    }

    animTable->x = x;
    animTable->y = y;

    animTable->width = read_be16(ptr + 6) / 16;
    if (vsp->flags & 0x40) {
        animTable->width++;
    }

    animTable->height = ptr[5];
    animTable->windowNum = vsp->windowNum;
    animTable->id = vsp->id;
    animTable->zoneNum = vsp->zoneNum;

    animTable++;
    animTable->srcPtr = NULL;
}

void displayBoxStars(void)
{
    HitArea *ha, *dha;
    uint count;
    uint y_, x_;
    byte *dst;
    uint color;
    uint curHeight;
    int i;

    o_haltAnimation();

    color = 225;

    curHeight = 134;

    for (i = 0; i < 5; i++) {
        Surface *screen;

        ha = _hitAreas;
        count = ARRAYSIZE(_hitAreas);

        screen = getBackendSurface();

        do {
            if (ha->id != 0 && (ha->flags & kBFBoxInUse) && !(ha->flags & kBFBoxDead)) {
                Rect dirtyRect;

                dha = _hitAreas;
                if (ha->flags & kBFTextBox) {
                    while (dha != ha && dha->flags != ha->flags)
                        ++dha;
                    if (dha != ha && dha->flags == ha->flags)
                        continue;
                } else {
                    dha = _hitAreas;
                    while (dha != ha && dha->itemPtr != ha->itemPtr)
                        ++dha;
                    if (dha != ha && dha->itemPtr == ha->itemPtr)
                        continue;
                }

                if (ha->y >= curHeight)
                    continue;

                y_ = (ha->height / 2) - 4 + ha->y;

                x_ = (ha->width / 2) - 4 + ha->x - (_scrollX * 8);

                if (x_ >= 311)
                    continue;

                dst = screen->pixels;

                dst += (((screen->pitch / 4) * y_) * 4) + x_;

                dst[4] = color;
                dst += screen->pitch;
                dst[1] = color;
                dst[4] = color;
                dst[7] = color;
                dst += screen->pitch;
                dst[2] = color;
                dst[4] = color;
                dst[6] = color;
                dst += screen->pitch;
                dst[3] = color;
                dst[5] = color;
                dst += screen->pitch;
                dst[0] = color;
                dst[1] = color;
                dst[2] = color;
                dst[6] = color;
                dst[7] = color;
                dst[8] = color;
                dst += screen->pitch;
                dst[3] = color;
                dst[5] = color;
                dst += screen->pitch;
                dst[2] = color;
                dst[4] = color;
                dst[6] = color;
                dst += screen->pitch;
                dst[1] = color;
                dst[4] = color;
                dst[7] = color;
                dst += screen->pitch;
                dst[4] = color;

                /* the star: 9 pixels by 9 */
                dirtyRect = makeRect(x_, y_, x_ + 9, y_ + 9);
                updateBackendSurface(&dirtyRect);
            }
        } while (ha++, --count);

        delay(100);

        setMoveRect(0, 0, 320, curHeight);
        _window4Flag = 2;

        displayScreen();
        delay(100);
    }

    o_restartAnimation();
}

void clearSurfaces(void)
{
    /* OSystem::fillScreen(0) */
    memset(_screenSurface.pixels, 0, (uint32)_screenSurface.pitch * _screenSurface.h);
    updateBackendSurface(NULL);

    if (_backBuf) {
        memset(getBackBuf(), 0, (uint32)_backBuf->h * _backBuf->pitch);
    }
}

void fillBackFromBackGround(uint16 height, uint16 width)
{
    byte *src = getBackGround();
    byte *dst = getBackBuf();
    int i;

    for (i = 0; i < height; i++) {
        memcpy(dst, src, width);
        src += _backGroundBuf->pitch;
        dst += _backBuf->pitch;
    }
}

/* The screen is only read here and in fillBackGroundFromFront, so
 * neither marks it, though AGOS unlocks it after */
void fillBackFromFront(void)
{
    Surface *screen = getBackendSurface();
    byte *src = screen->pixels;
    byte *dst = getBackBuf();
    int i;

    for (i = 0; i < _screenHeight; i++) {
        memcpy(dst, src, _screenWidth);
        src += screen->pitch;
        dst += _backBuf->pitch;
    }
}

void fillBackGroundFromBack(void)
{
    byte *src = getBackBuf();
    byte *dst = getBackGround();
    int i;

    for (i = 0; i < _screenHeight; i++) {
        memcpy(dst, src, _screenWidth);
        src += _backBuf->pitch;
        dst += _backGroundBuf->pitch;
    }
}

void fillBackGroundFromFront(void)
{
    Surface *screen = getBackendSurface();
    byte *src = screen->pixels;
    byte *dst = getBackGround();
    int i;

    for (i = 0; i < _screenHeight; i++) {
        memcpy(dst, src, _screenWidth);
        src += screen->pitch;
        dst += _backGroundBuf->pitch;
    }
}

void setMoveRect(uint16 x, uint16 y, uint16 width, uint16 height)
{
    noteWindow4(x, y, width, height);

    if (x < _moveXMin)
        _moveXMin = x;

    if (y < _moveYMin)
        _moveYMin = y;

    if (width > _moveXMax)
        _moveXMax = width;

    if (height > _moveYMax)
        _moveYMax = height;
}

void displayScreen(void)
{
    Surface *screen;

    if (_fastFadeInFlag == 0 && _paletteFlag == 1) {
        _paletteFlag = 0;
        if (memcmp(_displayPalette, _currentPalette, sizeof(_currentPalette)) != 0) {
            memcpy(_currentPalette, _displayPalette, sizeof(_displayPalette));
            sys_set_palette(_displayPalette, 0, 256);
        }
    }

    screen = getBackendSurface();

    if (_window4Flag == 2) {
        uint16 srcWidth, width, height;
        byte *dst;
        const byte *src;
        Rect dirtyRect;

        _window4Flag = 0;

        dst = screen->pixels;

        src = _window4BackScn->pixels;
        if (_window3Flag == 1) {
            src = getBackGround();
        }

        /* the changed groups only, where the box is window 4's own and
         * on the screen, and the screen's rows are window 4's */
        if (src == _window4BackScn->pixels && _moveXMin < _moveXMax
            && _moveYMin < _moveYMax && _moveXMax <= 320
            && _moveYMax <= _window4BackScn->h
            && _videoWindows[18] * 16 == _window4BackScn->pitch
            && _window4BackScn->pitch == screen->pitch
            && _videoWindows[16] * 16 + _moveXMax <= screen->w
            && _videoWindows[17] + _moveYMax <= screen->h) {
            copyWindow4(dst + mulu16(_videoWindows[17], screen->pitch) + _videoWindows[16] * 16,
                        src, screen->pitch, _videoWindows[16] * 16, _videoWindows[17],
                        _moveXMin, _moveYMin, _moveXMax, _moveYMax);
            _moveXMin = 0xFFFF;
            _moveYMin = 0xFFFF;
            _moveXMax = 0;
            _moveYMax = 0;
            goto window6;
        }

        dst += mulu16(_moveYMin + _videoWindows[17], screen->pitch);
        dst += (_videoWindows[16] * 16) + _moveXMin;

        src += mulu16(_videoWindows[18] * 16, _moveYMin);
        src += _moveXMin;

        srcWidth = _videoWindows[18] * 16;

        width = _moveXMax - _moveXMin;
        height = _moveYMax - _moveYMin;

        /* the move rect, in window 4's place on the screen */
        dirtyRect = makeRect(_videoWindows[16] * 16 + _moveXMin,
                             _moveYMin + _videoWindows[17],
                             _videoWindows[16] * 16 + _moveXMin + width,
                             _moveYMin + _videoWindows[17] + height);

        for (; height > 0; height--) {
            memcpy(dst, src, width);
            dst += screen->pitch;
            src += srcWidth;
        }

        _moveXMin = 0xFFFF;
        _moveYMin = 0xFFFF;
        _moveXMax = 0;
        _moveYMax = 0;

        /* AGOS's copy as it is; the screen there may now differ from
         * window 4, which updateBackendSurface notes */
        updateBackendSurface(&dirtyRect);
    }

window6:
    if (_window6Flag == 2) {
        byte *src, *dst;
        Rect dirtyRect;
        int i;

        _window6Flag = 0;

        src = _window6BackScn->pixels;
        dst = surfaceBasePtr(screen, 0, 51);
        for (i = 0; i < 80; i++) {
            memcpy(dst, src, _window6BackScn->w);
            dst += screen->pitch;
            src += _window6BackScn->pitch;
        }

        dirtyRect = makeRect(0, 51, _window6BackScn->w, 51 + 80);
        updateBackendSurface(&dirtyRect);
    }

    if (_fastFadeInFlag) {
        fastFadeIn();
    }
}

void fastFadeIn(void)
{
    if (_fastFadeInFlag & 0x8000) {
        slowFadeIn();
    } else {
        _paletteFlag = false;
        memcpy(_currentPalette, _displayPalette, sizeof(_displayPalette));
        sys_set_palette(_displayPalette, 0, _fastFadeInFlag);
        _fastFadeInFlag = 0;
    }
}

void slowFadeIn(void)
{
    uint8 *src, *dst;
    int c, p;

    _fastFadeInFlag &= ~0x8000;
    _paletteFlag = false;

    memset(_currentPalette, 0, sizeof(_currentPalette));

    /* STregone: the fade's end, for an ST's colours */
    sys_fade_target(_displayPalette, _fastFadeCount);

    for (c = 255; c >= 0; c -= 4) {
        src = _displayPalette;
        dst = _currentPalette;

        for (p = _fastFadeInFlag; p != 0; p -= 3) {
            if (src[0] >= c)
                dst[0] += 4;
            if (src[1] >= c)
                dst[1] += 4;
            if (src[2] >= c)
                dst[2] += 4;
            src += 3;
            dst += 3;
        }
        sys_set_palette(_currentPalette, 0, _fastFadeCount);
        delay(5);
    }
    _fastFadeInFlag = 0;
}
