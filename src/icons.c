/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * icons.c: the inventory's icons, their boxes and the arrows that
 * scroll them, for Simon 1 on DOS and on the Amiga, whose icons are in
 * planes. From icons.cpp, and tidyIconArray from charset.cpp.
 *
 * An icon is drawn straight onto the screen, as AGOS draws it, and the
 * box it was drawn in is marked for the machine to show.
 */

#include <stdlib.h>
#include <string.h>

#include "agos.h"

void loadIconFile(void)
{
    Stream *in;
    uint32 srcSize;

    in = stream_open("ICON.DAT");
    if (in == NULL) {
        error("Can't open icons file '%s'", "ICON.DAT");
    }

    srcSize = stream_size(in);

    _iconFilePtr = (byte *)malloc(srcSize);
    if (_iconFilePtr == NULL) {
        error("Out of icon memory");
    }

    stream_read(in, _iconFilePtr, srcSize);
    stream_close(in);
}

/* The Feeble Files' icons, from zone 8; Simon 1 reads ICON.DAT */
void loadIconData(void)
{
    VgaPointersEntry *vpe;
    byte *src;

    loadZone(8, true);
    vpe = &_vgaBufferPointers[8];

    src = vpe->vgaFile2 + read_le32(vpe->vgaFile2 + 8);

    _iconFilePtr = (byte *)malloc(43 * 336);
    if (_iconFilePtr == NULL) {
        error("Out of icon memory");
    }

    memcpy(_iconFilePtr, src, 43 * 336);
    unfreezeBottom();
}

/* An Amiga icon: run-length triples of bytes (a byte n, then n+1
 * triples, or 257-n copies of the one after it), which unpack to four
 * planes of HEIGHT*2 rows, each row 3 bytes (24 pixels, the leftmost
 * the top bit); 0 is transparent and the rest go in the bank base.
 * AGOS's own unpacks to a buffer it allocates each time; here it is a
 * static one, as Simon 1's icons are all 24 by 12. */
static void decompressIconPlanar(byte *dst, const byte *src, uint width, uint height, byte base, uint pitch)
{
    static byte icon_pln[24 * 12];
    const byte *i;
    byte *o, *srcPtr;
    byte x, y;

    assert_bounds(width * height <= sizeof(icon_pln), __FILE__, __LINE__);

    /* Decode RLE planar icon data */
    i = src;
    o = icon_pln;
    while (o < &icon_pln[width * height]) {
        x = *i++;
        if (x < 128) {
            do {
                *o++ = *i++;
                *o++ = *i++;
                *o++ = *i++;
            } while (x-- > 0);
        } else {
            x = 256 - x;
            do {
                *o++ = i[0];
                *o++ = i[1];
                *o++ = i[2];
            } while (x-- > 0);
            i += 3;
        }
    }
    srcPtr = icon_pln;

    /* Translate planar data to chunky (very slow method) */
    for (y = 0; y < height * 2; y++) {
        for (x = 0; x < width; x++) {
            byte bit = 1 << (7 - (x & 7));
            uint col = x >> 3;
            byte pixel =
                  (srcPtr[((height * 0 + y) * 3) + col] & bit ? 1 : 0)
                | (srcPtr[((height * 2 + y) * 3) + col] & bit ? 2 : 0)
                | (srcPtr[((height * 4 + y) * 3) + col] & bit ? 4 : 0)
                | (srcPtr[((height * 6 + y) * 3) + col] & bit ? 8 : 0);
            if (pixel)
                dst[x] = pixel | base;
        }
        dst += pitch;
    }
}

/* A run-length icon, two pixels a byte, drawn down each column in turn;
 * 0 is transparent and the rest go in the bank base */
static void decompressIcon(byte *dst, const byte *src, uint width, uint height, byte base, uint pitch)
{
    int8 reps;
    byte color_1, color_2;
    byte *dst_org = dst;
    uint h = height;

    for (;;) {
        reps = (int8)*src++;
        if (reps < 0) {
            reps--;
            color_1 = *src >> 4;
            if (color_1 != 0) {
                color_1 |= base;
            }
            color_2 = *src++ & 0xF;
            if (color_2 != 0) {
                color_2 |= base;
            }

            do {
                if (color_1 != 0) {
                    *dst = color_1;
                }
                dst += pitch;
                if (color_2 != 0) {
                    *dst = color_2;
                }
                dst += pitch;

                /* reached bottom? */
                if (--h == 0) {
                    /* reached right edge? */
                    if (--width == 0) {
                        return;
                    }
                    dst = ++dst_org;
                    h = height;
                }
            } while (++reps != 0);
        } else {
            do {
                color_1 = *src >> 4;
                if (color_1 != 0) {
                    *dst = color_1 | base;
                }
                dst += pitch;

                color_2 = *src++ & 0xF;
                if (color_2 != 0) {
                    *dst = color_2 | base;
                }
                dst += pitch;

                /* reached bottom? */
                if (--h == 0) {
                    /* reached right edge? */
                    if (--width == 0) {
                        return;
                    }
                    dst = ++dst_org;
                    h = height;
                }
            } while (--reps >= 0);
        }
    }
}

/* AGOSEngine_Simon1::drawIcon, on DOS: 24 by 24 in bank 14 */
void drawIcon(WindowBlock *window, uint icon, uint x, uint y)
{
    byte *dst;
    const byte *src;
    Surface *screen;
    Rect dirtyRect;

    _videoLockOut |= 0x8000;

    screen = getBackendSurface();
    dst = screen->pixels;

    dst += (x + window->x) * 8;
    dst += (uint16)(y * 25 + window->y) * (uint16)screen->pitch;

    if (getPlatform() == kPlatformAmiga) {
        uint8 color = (getFeatures() & GF_32COLOR) ? 224 : 240;

        src = _iconFilePtr;
        src += read_be32(src + icon * 4);
        decompressIconPlanar(dst, src, 24, 12, color, screen->pitch);
    } else {
        src = _iconFilePtr;
        src += read_le16(src + icon * 2);
        decompressIcon(dst, src, 24, 12, 224, screen->pitch);
    }

    dirtyRect.left = (int16)((x + window->x) * 8);
    dirtyRect.top = (int16)(y * 25 + window->y);
    dirtyRect.right = dirtyRect.left + 24;
    dirtyRect.bottom = dirtyRect.top + 24;
    updateBackendSurface(&dirtyRect);

    _videoLockOut &= ~0x8000;
}

void drawIconArray(uint num, Item *itemRef, int line, int classMask)
{
    Item *item_ptr_org = itemRef;
    WindowBlock *window;
    uint width, height;
    uint k, curWidth;
    bool item_again, showArrows;
    uint x_pos, y_pos;
    const int iconSize = 1;

    window = _windowArray[num & 7];

    /* AGOS works out the width and height before it checks the window;
     * here the check comes first */
    if (window == NULL) {
        return;
    }

    width = window->width / 3;
    height = window->height / 3;

    if (window->iconPtr) {
        removeIconArray(num);
    }

    window->iconPtr = (IconBlock *)malloc(sizeof(IconBlock));
    window->iconPtr->itemRef = itemRef;
    window->iconPtr->upArrow = -1;
    window->iconPtr->downArrow = -1;
    window->iconPtr->line = line;
    window->iconPtr->classMask = classMask;

    itemRef = derefItem(itemRef->child);

    while (itemRef && line-- != 0) {
        curWidth = 0;
        while (itemRef && width > curWidth) {
            if ((classMask == 0 || (itemRef->classFlags & classMask)) && hasIcon(itemRef)) {
                curWidth += iconSize;
            }
            itemRef = derefItem(itemRef->next);
        }
    }

    if (itemRef == NULL) {
        window->iconPtr->line = 0;
        itemRef = derefItem(item_ptr_org->child);
    }

    x_pos = 0;
    y_pos = 0;
    k = 0;
    item_again = false;
    showArrows = false;

    while (itemRef) {
        if ((classMask == 0 || (itemRef->classFlags & classMask)) && hasIcon(itemRef)) {
            if (item_again == false) {
                window->iconPtr->iconArray[k].item = itemRef;
                drawIcon(window, itemGetIconNumber(itemRef), x_pos * 3, y_pos);
                window->iconPtr->iconArray[k].boxCode =
                    setupIconHitArea(window, 0, x_pos * 3, y_pos, itemRef);
                k++;
            } else {
                window->iconPtr->iconArray[k].item = NULL;
                showArrows = 1;
            }

            x_pos += iconSize;
            if (x_pos >= width) {
                x_pos = 0;
                y_pos += iconSize;
                if (y_pos >= height) {
                    item_again = true;
                }
            }
        }
        itemRef = derefItem(itemRef->next);
    }

    window->iconPtr->iconArray[k].item = NULL;

    if (showArrows != 0 || window->iconPtr->line != 0) {
        /* Plot arrows and add their boxes */
        addArrows(window, num);
        window->iconPtr->upArrow = _scrollUpHitArea;
        window->iconPtr->downArrow = _scrollDownHitArea;
    }
}

/* AGOSEngine_Simon1::setupIconHitArea */
uint setupIconHitArea(WindowBlock *window, uint num, uint x, uint y, Item *itemPtr)
{
    HitArea *ha = findEmptyHitArea();

    ha->x = (x + window->x) * 8;
    ha->y = y * 25 + window->y;
    ha->itemPtr = itemPtr;
    ha->width = 24;
    ha->height = 24;
    ha->flags = kBFDragBox | kBFBoxInUse | kBFBoxItem;
    ha->id = 0x7FFD;
    ha->priority = 100;
    ha->verb = 208;

    return ha - _hitAreas;
}

/* AGOSEngine_Simon1::addArrows: the two boxes, and the arrows drawn
 * from zone 1's image 1 in bank 14 (15 on the Amiga) */
void addArrows(WindowBlock *window, uint8 num)
{
    HitArea *ha;
    VgaPointersEntry *vpe;
    byte *curVgaFile2Orig;
    uint16 windowNumOrig;
    uint8 palette;

    ha = findEmptyHitArea();
    _scrollUpHitArea = ha - _hitAreas;

    ha->x = 308;
    ha->y = 149;
    ha->width = 12;
    ha->height = 17;
    ha->flags = kBFBoxInUse | kBFNoTouchName;
    ha->id = 0x7FFB;
    ha->priority = 100;
    ha->window = window;
    ha->verb = 1;

    ha = findEmptyHitArea();
    _scrollDownHitArea = ha - _hitAreas;

    ha->x = 308;
    ha->y = 176;
    ha->width = 12;
    ha->height = 17;
    ha->flags = kBFBoxInUse | kBFNoTouchName;
    ha->id = 0x7FFC;
    ha->priority = 100;
    ha->window = window;
    ha->verb = 1;

    _videoLockOut |= 0x8;

    vpe = &_vgaBufferPointers[1];
    curVgaFile2Orig = _curVgaFile2;
    windowNumOrig = _windowNum;
    palette = (getPlatform() == kPlatformAmiga) ? 15 : 14;

    _windowNum = 0;
    _curVgaFile2 = vpe->vgaFile2;
    drawImage_init(1, palette, 38, 150, 4);

    _curVgaFile2 = curVgaFile2Orig;
    _windowNum = windowNumOrig;

    _videoLockOut &= ~0x8;
}

static const byte _arrowImage[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0a,
    0x0b, 0x0a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0a, 0x0b,
    0x0a, 0x0b, 0x0a, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x0a, 0x0b, 0x0a,
    0x0d, 0x0a, 0x0b, 0x0a, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x0a, 0x0b, 0x0a, 0x0d,
    0x03, 0x0d, 0x0a, 0x0b, 0x0a, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x0a, 0x0b, 0x0a, 0x0d, 0x03,
    0x04, 0x03, 0x0d, 0x0a, 0x0b, 0x0a, 0x00, 0x00,
    0x00, 0x00, 0x0a, 0x0b, 0x0a, 0x0d, 0x03, 0x04,
    0x0f, 0x04, 0x03, 0x0d, 0x0a, 0x0b, 0x0a, 0x00,
    0x00, 0x0a, 0x0b, 0x0a, 0x0d, 0x0d, 0x0d, 0x03,
    0x04, 0x03, 0x0d, 0x0d, 0x0d, 0x0a, 0x0b, 0x0a,
    0x00, 0x0b, 0x0a, 0x0a, 0x0a, 0x0a, 0x09, 0x0d,
    0x03, 0x0d, 0x09, 0x0a, 0x0a, 0x0a, 0x0a, 0x0b,
    0x00, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0a, 0x0d,
    0x0d, 0x0d, 0x0a, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b,
    0x00, 0x0a, 0x0a, 0x0a, 0x0e, 0x0b, 0x0b, 0x0c,
    0x0e, 0x0c, 0x0b, 0x0b, 0x0e, 0x0a, 0x0a, 0x0a,
    0x00, 0x00, 0x02, 0x02, 0x0a, 0x0b, 0x0a, 0x0d,
    0x0d, 0x0d, 0x0a, 0x0b, 0x0a, 0x02, 0x02, 0x00,
    0x00, 0x00, 0x00, 0x02, 0x0a, 0x0b, 0x0b, 0x0c,
    0x0e, 0x0c, 0x0b, 0x0b, 0x0a, 0x02, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x0a, 0x0b, 0x0a, 0x0d,
    0x0d, 0x0d, 0x0a, 0x0b, 0x0a, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x0a, 0x0b, 0x0b, 0x0c,
    0x0e, 0x0c, 0x0b, 0x0b, 0x0a, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x0a, 0x0b, 0x0b, 0x0b,
    0x0b, 0x0b, 0x0b, 0x0b, 0x0a, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x02, 0x0e, 0x0a, 0x0a,
    0x0e, 0x0a, 0x0a, 0x0e, 0x02, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x0a, 0x00, 0x00,
    0x0a, 0x00, 0x00, 0x0a, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00,
    0x02, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00,
};

/* AGOSEngine::drawArrow: the other games' arrows. Simon 1's addArrows
 * draws its own from zone 1, so it never comes here. */
void drawArrow(uint16 x, uint16 y, int8 dir)
{
    const byte *src;
    uint8 w, h;
    Surface *screen;
    byte *dst;
    Rect dirtyRect;

    if (dir < 0) {
        src = _arrowImage + 288;
    } else {
        src = _arrowImage;
    }

    screen = getBackendSurface();
    dst = screen->pixels + (uint16)y * (uint16)screen->pitch + x * 8;

    for (h = 0; h < 19; h++) {
        for (w = 0; w < 16; w++) {
            if (src[w]) {
                dst[w] = src[w] + 16;
            }
        }

        src += dir;
        dst += screen->pitch;
    }

    dirtyRect.left = x * 8;
    dirtyRect.top = y;
    dirtyRect.right = x * 8 + 16;
    dirtyRect.bottom = y + 19;
    updateBackendSurface(&dirtyRect);
}

/* AGOSEngine_Simon1::removeArrows: the panel's corner put back */
void removeArrows(WindowBlock *window, uint num)
{
    restoreBlock(304, 146, 320, 200);
}

void removeIconArray(uint num)
{
    WindowBlock *window;
    uint16 curWindow;
    uint16 i;

    window = _windowArray[num & 7];
    curWindow = _curWindow;

    if (window == NULL || window->iconPtr == NULL) {
        return;
    }

    changeWindow(num);
    sendWindow(12);
    changeWindow(curWindow);

    for (i = 0; window->iconPtr->iconArray[i].item != NULL; i++) {
        freeBox(window->iconPtr->iconArray[i].boxCode);
    }

    if (window->iconPtr->upArrow != -1) {
        freeBox(window->iconPtr->upArrow);
    }

    if (window->iconPtr->downArrow != -1) {
        freeBox(window->iconPtr->downArrow);
        removeArrows(window, num);
    }

    free(window->iconPtr);
    window->iconPtr = NULL;

    _fcsData1[num] = 0;
    _fcsData2[num] = 0;
}

/* From charset.cpp: a window's icons drawn again, if text was written
 * over them or they changed while it showed (clsCheck, on a clear) */
void tidyIconArray(uint i)
{
    WindowBlock *window;

    if (_fcsData2[i]) {
        mouseOff();
        window = _windowArray[i];
        drawIconArray(i, window->iconPtr->itemRef, window->iconPtr->line, window->iconPtr->classMask);
        _fcsData2[i] = 0;
        mouseOn();
    }
}
