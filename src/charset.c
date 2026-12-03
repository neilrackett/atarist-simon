/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * charset.c: text in the windows, from ScummVM's charset.cpp, with
 * windowDrawChar from charset-fontdata.cpp. Text is sent a character
 * at a time to the text window (doOutput, windowPutChar) and drawn
 * there in the 6 by 8 font (windowDrawChar), which marks each
 * character's box. charset.cpp's justifyStart, justifyOutPut and
 * showMessageFormat are in string.c, and its tidyIconArray in icons.c.
 */

#include "agos.h"
#include "sys.h"

void doOutput(const byte *src, uint len)
{
    uint idx;

    if (_textWindow == NULL)
        return;

    while (len-- != 0) {
        if (*src != 12 && _textWindow->iconPtr != NULL &&
                _fcsData1[idx = getWindowNum(_textWindow)] != 2) {

            _fcsData1[idx] = 2;
            _fcsData2[idx] = 1;
        }

        sendWindow(*src++);
    }
}

void clsCheck(WindowBlock *window)
{
    uint index = getWindowNum(window);
    tidyIconArray(index);
    _fcsData1[index] = 0;
}

void openTextWindow(void)
{
    if (_textWindow) {
        return;
    }

    _textWindow = openWindow(8, 144, 24, 6, 1, 0, 15);
}

void windowPutChar(WindowBlock *window, byte c, byte b)
{
    byte width = 6;
    byte textColumnWidth = 8;

    if (c == 12) {
        clearWindow(window);
    } else if (c == 13 || c == 10) {
        windowNewLine(window);
    } else if (c == 1 || c == 8) {
        int8 val = (c == 8) ? 6 : 4;

        if (window->textLength != 0) {
            window->textLength--;
            window->textColumnOffset -= val;
            if ((int8)window->textColumnOffset < val) {
                window->textColumnOffset += 8;
                window->textColumn--;
            }
        }
    } else if (c >= 32) {
        if (c - 32 > 98) /* Ignore invalid characters */
            return;

        if (window->textLength == window->textMaxLength) {
            windowNewLine(window);
        } else if (window->textRow == window->height) {
            windowNewLine(window);
            window->textRow--;
        }

        windowDrawChar(window, window->x * 8 + window->textColumn * textColumnWidth, window->textRow * 8 + window->y, c);
        window->textLength++;
        window->textColumnOffset += width;
        if (c == 'i' || c == 'l')
            window->textColumnOffset -= 2;
        if (window->textColumnOffset >= textColumnWidth) {
            window->textColumnOffset -= textColumnWidth;
            window->textColumn++;
        }
    }
}

void windowNewLine(WindowBlock *window)
{
    window->textColumn = 0;
    window->textColumnOffset = 0;
    window->textLength = 0;

    /* at the last row, Elvira 1 and 2 and Waxworks scroll the window;
     * Simon 1 stays on it */
    if (window->textRow != window->height) {
        window->textRow++;
    }
}

void windowScroll(WindowBlock *window)
{
    _videoLockOut |= 0x8000;

    if (window->height != 1) {
        Surface *screen = getBackendSurface();
        byte *src, *dst;
        uint16 w1, h1, w2, h2;
        Rect dirtyRect;

        w1 = w2 = window->width * 8;
        h1 = h2 = (window->height - 1) * 8;

        dst = surfaceBasePtr(screen, window->x * 8, window->y);
        src = dst + 8 * screen->pitch;

        do {
            memcpy(dst, src, w1);
            src += screen->pitch;
            dst += screen->pitch;
        } while (--h1);

        dirtyRect = makeRect(window->x * 8, window->y, window->x * 8 + w2, window->y + h2);
        updateBackendSurface(&dirtyRect);
    }

    colorBlock(window, window->x * 8, (window->height - 1) * 8 + window->y, window->width * 8, 8);

    _videoLockOut &= ~0x8000;
}

/* AGOSEngine::windowDrawChar, which AGOSEngine_Elvira1's passes an
 * English game on to: Simon 1's font */
void windowDrawChar(WindowBlock *window, uint x, uint y, byte chr)
{
    const byte *src;
    byte color, *dst;
    uint dstPitch, h, w, i;
    Surface *screen;
    Rect dirtyRect;

    _videoLockOut |= 0x8000;

    screen = getBackendSurface();

    dst = screen->pixels;
    dstPitch = screen->pitch;
    h = 8;
    w = 6;

    src = english_simonFont + (chr - 32) * 8;

    dst += mulu16(y, dstPitch) + x + window->textColumnOffset;

    color = window->textColor;

    do {
        /* AGOS's int8, its sign the top bit: a shift of a negative
         * value is undefined in C */
        byte b = *src++;
        i = 0;
        do {
            if (b & 0x80) {
                dst[i] = color;
            }

            b <<= 1;
        } while (++i != w);
        dst += dstPitch;
    } while (--h);

    dirtyRect = makeRect(x + window->textColumnOffset, y, x + window->textColumnOffset + 6, y + 8);
    updateBackendSurface(&dirtyRect);

    _videoLockOut &= ~0x8000;
}
