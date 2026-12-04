/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * window.c: the text windows, from ScummVM's window.cpp. Opening and
 * closing them, filling them with their colour or putting the
 * background back under them, and the "[ OK ]" a window waits on.
 * Each fill or copy onto the screen marks the box it wrote.
 */

#include "agos.h"
#include "sys.h"

uint getWindowNum(WindowBlock *window)
{
    uint i;

    for (i = 0; i != ARRAYSIZE(_windowArray); i++)
        if (_windowArray[i] == window)
            return i;

    error("getWindowNum: not found");
}

WindowBlock *openWindow(uint x, uint y, uint w, uint h, uint flags, uint fillColor, uint textColor)
{
    WindowBlock *window;

    window = _windowList;
    while (window->mode != 0)
        window++;

    window->mode = 2;
    window->x = x;
    window->y = y;
    window->width = w;
    window->height = h;
    window->flags = flags;
    window->fillColor = fillColor;
    window->textColor = textColor;
    window->textColumn = 0;
    window->textColumnOffset = 0;
    window->textRow = 0;
    window->scrollY = 0;

    /* Characters are 6 pixels */
    window->textMaxLength = window->width * 8 / 6;

    if (getPlatform() == kPlatformAmiga && window->fillColor == 225)
        window->fillColor = (getFeatures() & GF_32COLOR) ? 17 : 241;

    return window;
}

void changeWindow(uint a)
{
    a &= 7;

    if (_windowArray[a] == NULL || _curWindow == a)
        return;

    _curWindow = a;
    justifyOutPut(0);
    _textWindow = _windowArray[a];
    justifyStart();
}

void closeWindow(uint a)
{
    if (_windowArray[a] == NULL)
        return;
    removeIconArray(a);
    resetWindow(_windowArray[a]);
    _windowArray[a] = NULL;
    if (_curWindow == a) {
        _textWindow = NULL;
        changeWindow(0);
    }
}

void clearWindow(WindowBlock *window)
{
    if (window->flags & 0x10)
        restoreWindow(window);
    else
        colorWindow(window);

    window->textColumn = 0;
    window->textRow = 0;
    window->textColumnOffset = 0;
    window->textLength = 0;
    window->scrollY = 0;
}

void colorWindow(WindowBlock *window)
{
    uint16 y, h;

    y = window->y;
    h = window->height * 8;

    colorBlock(window, window->x * 8, y, window->width * 8, h);
}

void colorBlock(WindowBlock *window, uint16 x, uint16 y, uint16 w, uint16 h)
{
    Surface *screen;
    byte *dst;
    uint8 color;
    uint16 h2;
    Rect dirtyRect;

    _videoLockOut |= 0x8000;

    screen = getBackendSurface();
    dst = surfaceBasePtr(screen, x, y);

    color = window->fillColor;
    h2 = h;

    do {
        memset(dst, color, w);
        dst += screen->pitch;
    } while (--h);

    dirtyRect = makeRect(x, y, x + w, y + h2);
    updateBackendSurface(&dirtyRect);

    _videoLockOut &= ~0x8000;
}

void resetWindow(WindowBlock *window)
{
    if (window->flags & 8)
        restoreWindow(window);
    window->mode = 0;
}

void restoreWindow(WindowBlock *window)
{
    _videoLockOut |= 0x8000;

    restoreBlock(window->x * 8, window->y, (window->x + window->width) * 8,
                 window->y + window->height * 8 + ((window == _windowArray[2]) ? 1 : 0));

    _videoLockOut &= ~0x8000;
}

void restoreBlock(uint16 left, uint16 top, uint16 right, uint16 bottom)
{
    byte *dst, *src;
    uint i;
    Surface *screen;
    Rect dirtyRect;

    screen = getBackendSurface();
    dst = screen->pixels;
    src = getBackGround();

    dst += top * screen->pitch;
    src += top * _backGroundBuf->pitch;

    dirtyRect = makeRect(left, top, right, bottom);

    while (top < bottom) {
        for (i = left; i < right; i++)
            dst[i] = src[i];
        top++;
        dst += screen->pitch;
        src += _backGroundBuf->pitch;
    }

    updateBackendSurface(&dirtyRect);
}

void setTextColor(uint color)
{
    WindowBlock *window = _windowArray[_curWindow];

    if ((getFeatures() & GF_32COLOR) && color != 0) {
        if (window->fillColor == 17)
            color = 25;
        else
            color = 220;
    }

    window->textColor = color;
}

void sendWindow(uint a)
{
    if (_textWindow != _windowArray[0]) {
        windowPutChar(_textWindow, a, 0);
    }
}

void waitWindow(WindowBlock *window)
{
    HitArea *ha;
    const char *message;

    window->textColumn = (window->width / 2) - 3;
    window->textRow = window->height - 1;
    window->textLength = 0;

    message = "[ OK ]";
    for (; *message; message++)
        windowPutChar(window, *message, 0);

    ha = findEmptyHitArea();
    ha->x = (window->width / 2 + window->x - 3) * 8;
    ha->y = window->height * 8 + window->y - 8;
    ha->width = 48;
    ha->height = 8;
    ha->flags = kBFBoxInUse;
    ha->id = 0x7FFF;
    ha->priority = 999;

    while (!shouldQuit()) {
        _lastHitArea = NULL;
        _lastHitArea3 = NULL;

        while (!shouldQuit()) {
            if (_lastHitArea3 != NULL)
                break;
            delay(1);
        }

        ha = _lastHitArea;
        if (ha == NULL) {
        } else if (ha->id == 0x7FFF) {
            break;
        }
    }

    undefineBox(0x7FFF);
}

void writeChar(WindowBlock *window, int x, int y, int offs, int val)
{
    int chr;

    /* Clear background of first digit */
    window->textColumnOffset = offs;
    window->textColor = 0;
    windowDrawChar(window, x * 8, y, 129);

    if (val != -1) {
        /* Print first digit */
        chr = val / 10 + 48;
        window->textColor = 15;
        windowDrawChar(window, x * 8, y, chr);
    }

    offs += 6;
    if (offs >= 7) {
        offs -= 8;
        x++;
    }

    /* Clear background of second digit */
    window->textColumnOffset = offs;
    window->textColor = 0;
    windowDrawChar(window, x * 8, y, 129);

    if (val != -1) {
        /* Print second digit */
        chr = val % 10 + 48;
        window->textColor = 15;
        windowDrawChar(window, x * 8, y, chr);
    }
}
