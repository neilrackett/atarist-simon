/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * string.c: the game's strings and the text made from them. The string
 * tables of GAMEPC and of the TEXT resources (in SIMON.GME on the CD,
 * files of their own on the floppy), the names of
 * things on the action line, the text window's word wrap and the speech
 * text drawn into zone 2's pictures. From ScummVM's string.cpp, with
 * showMessageFormat, justifyStart and justifyOutPut from charset.cpp,
 * renderString and renderStringAmiga from charset-fontdata.cpp and
 * showActionString from verb.cpp.
 *
 * English only, so the other languages' tables and workarounds are not
 * here. Waxworks's box text (boxTextMessage and the rest) is not either:
 * Simon 1's opcodes never reach it.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "agos.h"

/* Common::strlcpy */
static void copyString(byte *dst, const byte *src, size_t size)
{
    size_t i;

    for (i = 0; i + 1 < size && src[i] != 0; i++) {
        dst[i] = src[i];
    }
    dst[i] = 0;
}

void uncompressText(byte *ptr)
{
    byte a;
    for (;;) {
        if (_awaitTwoByteToken != 0) {
            a = _awaitTwoByteToken;
        } else {
            a = *ptr++;
        }
        if (a == 0) {
            return;
        }
        ptr = uncompressToken(a, ptr);
        if (ptr == NULL) {
            return;
        }
    }
}

byte *uncompressToken(byte a, byte *ptr)
{
    byte *ptr1 = NULL;
    byte *ptr2 = NULL;
    byte b;
    int count1 = 0;

    if (a == 0xFF || a == 0xFE || a == 0xFD) {
        if (a == 0xFF) {
            ptr2 = _twoByteTokenStrings;
        }
        if (a == 0xFE) {
            ptr2 = _secondTwoByteTokenStrings;
        }
        if (a == 0xFD) {
            ptr2 = _thirdTwoByteTokenStrings;
        }
        _awaitTwoByteToken = a;
        b = a;
        a = *ptr++;
        if (a == 0) {           /* Need to return such that next byte   */
            return NULL;        /* is used as two byte token            */
        }

        _awaitTwoByteToken = 0;
        ptr1 = _twoByteTokens;
        while (*ptr1 != a) {
            ptr1++;
            count1++;
            if (*ptr1 == 0) {   /* If was not a two byte token  */
                count1 = 0;     /* then was a byte token.       */
                ptr1 = _byteTokens;
                while (*ptr1 != a) {
                    ptr1++;
                    count1++;
                }
                ptr1 = _byteTokenStrings;           /* Find it */
                while (count1--) {
                    while (*ptr1++) {
                    }
                }
                ptr1 = uncompressToken(b, ptr1);    /* Try this one as a two byte token */
                uncompressText(ptr1);               /* Uncompress rest of this token    */
                return ptr;
            }
        }
        while (count1--) {
            while (*ptr2++) {
            }
        }
        uncompressText(ptr2);
    } else {
        ptr1 = _byteTokens;
        while (*ptr1 != a) {
            ptr1++;
            count1++;
            if (*ptr1 == 0) {
                _textBuffer[_textCount++] = a;  /* Not a byte token */
                return ptr;                     /* must be real character */
            }
        }
        ptr1 = _byteTokenStrings;
        while (count1--) {          /* Is a byte token so count */
            while (*ptr1++) {       /* to start of token */
            }
        }
        uncompressText(ptr1);       /* and do it */
    }
    return ptr;
}

const byte *getStringPtrByID(uint16 stringId, bool upperCase)
{
    const byte *stringPtr;
    byte *dst;

    _freeStringSlot ^= 1;
    dst = _stringReturnBuffer[_freeStringSlot];

    if (stringId < 0x8000) {
        stringPtr = _stringTabPtr[stringId];
    } else {
        stringPtr = getLocalStringByID(stringId);
    }
    copyString(dst, stringPtr, 180);

    /* Common::isLower and toupper, as far as ASCII */
    if (upperCase && *dst) {
        if (*dst >= 'a' && *dst <= 'z') {
            *dst = (byte)(*dst - 'a' + 'A');
        }
    }

    return dst;
}

const byte *getLocalStringByID(uint16 stringId)
{
    if (stringId < _stringIdLocalMin || stringId >= _stringIdLocalMax) {
        loadTextIntoMem(stringId);
    }
    /* AGOS's WORKAROUND here, for subtitles missing from the CD at the
     * dungeon's map, gives strings only in Hebrew, Spanish, Italian and
     * French */
    return _localStringtable[stringId - _stringIdLocalMin];
}

TextLocation *getTextLocation(uint a)
{
    switch (a) {
    case 1:
        return &_textLocation1;
    case 2:
        return &_textLocation2;
    case 101:
        return &_textLocation3;
    case 102:
        return &_textLocation4;
    default:
        error("getTextLocation: Invalid text location %d", a);
    }
    return NULL;
}

void allocateStringTable(int num)
{
    _stringTabPtr = (byte **)calloc(num, sizeof(byte *));
    _stringTabPos = 0;
    _stringTabSize = num;
}

void setupStringTable(byte *mem, int num)
{
    int i = 0;

    for (;;) {
        _stringTabPtr[i++] = mem;
        if (--num == 0) {
            break;
        }
        for (; *mem; mem++) {
        }
        mem++;
    }

    _stringTabPos = i;
}

void setupLocalStringTable(byte *mem, int num)
{
    int i = 0;
    for (;;) {
        _localStringtable[i++] = mem;
        if (--num == 0) {
            break;
        }
        for (; *mem; mem++) {
        }
        mem++;
    }
}

/* loadTextFile_simon1: the floppy's TEXT files are files of their own */
static uint loadTextFile_simon1(const char *filename, byte *dst)
{
    Stream *fo = stream_open(filename);
    uint32 size;

    if (fo == NULL)
        error("loadTextFile: Can't open '%s'", filename);

    size = stream_size(fo);

    if (stream_read(fo, dst, size) != size)
        error("loadTextFile: fread failed");
    stream_close(fo);

    return size;
}

uint loadTextFile(const char *filename, byte *dst)
{
    if (getFeatures() & GF_OLD_BUNDLE)
        return loadTextFile_simon1(filename, dst);
    else
        return loadTextFile_gme(filename, dst);
}

/* A TEXT resource, by the number in its name ("TEXT01"), from SIMON.GME */
uint loadTextFile_gme(const char *filename, byte *dst)
{
    uint res;
    uint32 offs;
    uint32 size;

    res = atoi(filename + 4) + _textIndexBase - 1;
    offs = _gameOffsetsPtr[res];
    size = _gameOffsetsPtr[res + 1] - offs;

    readGameFile(dst, offs, size);

    return size;
}

void loadTextIntoMem(uint16 stringId)
{
    byte *p;
    uint16 baseMin = 0x8000, baseMax, size;
    char filename[30];
    uint n;

    _tablesHeapPtr = _tablesheapPtrNew;
    _tablesHeapCurPos = _tablesHeapCurPosNew;

    p = _strippedTxtMem;

    /* get filename */
    while (*p) {
        for (n = 0; *p; p++) {
            if (n < sizeof(filename) - 1) {
                filename[n++] = *p;
            }
        }
        filename[n] = 0;
        p++;

        baseMax = (p[0] * 256) | p[1];
        p += 2;

        if (stringId < baseMax) {
            _stringIdLocalMin = baseMin;
            _stringIdLocalMax = baseMax;

            _localStringtable = (byte **)_tablesHeapPtr;

            size = (baseMax - baseMin + 1) * sizeof(byte *);
            _tablesHeapPtr += size;
            _tablesHeapCurPos += size;

            size = loadTextFile(filename, _tablesHeapPtr);

            setupLocalStringTable(_tablesHeapPtr, baseMax - baseMin + 1);

            _tablesHeapPtr += size;
            _tablesHeapCurPos += size;
            alignTableMem();

            if (_tablesHeapCurPos > _tablesHeapSize) {
                error("loadTextIntoMem: Out of table memory");
            }
            return;
        }

        baseMin = baseMax;
    }

    error("loadTextIntoMem: didn't find %d", stringId);
}

static const byte charWidth[226] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 6, 2, 4, 8, 6,10, 9, 2,
    4, 4, 6, 6, 3, 4, 2, 3, 6, 4,
    6, 6, 7, 6, 6, 6, 6, 6, 2, 3,
    7, 7, 7, 6,11, 8, 7, 8, 8, 7,
    6, 9, 8, 2, 6, 7, 6,10, 8, 9,
    7, 9, 7, 7, 8, 8, 8,12, 8, 8,
    7, 3, 3, 3, 6, 8, 3, 7, 7, 6,
    7, 7, 4, 7, 6, 2, 3, 6, 2,10,
    6, 7, 7, 7, 5, 6, 4, 7, 7,10,
    6, 6, 6, 0, 0, 0, 0, 0, 8, 6,
    7, 7, 7, 7, 7, 6, 7, 7, 7, 4,
    4, 3, 8, 8, 7, 0, 0, 7, 7, 7,
    6, 6, 6, 9, 8, 0, 0, 0, 0, 0,
    7, 3, 7, 6, 6, 8, 0, 6, 0, 0,
    0, 0, 0, 2, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 7
};

const char *getPixelLength(const char *string, uint16 maxWidth, uint16 *pixels)
{
    *pixels = 0;

    while (*string != 0) {
        byte chr = *string;
        uint8 len = charWidth[chr];
        if ((*pixels + len) > maxWidth) {
            break;
        }
        *pixels += len;
        string++;
    }

    return string;
}

bool printTextOf(uint a, uint x, uint y)
{
    const byte *stringPtr;

    if (a >= _numTextBoxes) {
        return false;
    }

    stringPtr = getStringPtrByID(_shortText[a], false);
    showActionString(stringPtr);

    return true;
}

bool printNameOf(Item *item, uint x, uint y)
{
    SubObject *subObject;
    const byte *stringPtr;

    if (item == NULL || item == _dummyItem2 || item == _dummyItem3) {
        return false;
    }

    subObject = (SubObject *)findChildOfType(item, kObjectType);
    if (subObject == NULL) {
        return false;
    }

    stringPtr = getStringPtrByID(subObject->objectName, false);
    showActionString(stringPtr);

    return true;
}

/* verb.cpp's: the action line, centred in window 1 */
void showActionString(const byte *string)
{
    WindowBlock *window;
    uint x;
    const uint len = 53;

    window = _windowArray[1];
    if (window == NULL || window->textColor == 0) {
        return;
    }

    /* Arisme : hack for long strings in the French version */
    if ((strlen((const char *)string) - 1) <= len) {
        x = (len - (strlen((const char *)string) - 1)) * 3;
    } else {
        x = 0;
    }

    window->textColumn = x / 8;
    window->textColumnOffset = x & 7;

    for (; *string; string++) {
        windowPutChar(window, *string, 0);
    }
}

void printScreenText(uint vgaSpriteId, uint color, const char *string, int16 x, int16 y, int16 width)
{
    char convertedString[320];
    char *convertedString2 = convertedString;
    int16 height, talkDelay;
    int stringLength = strlen(string);
    int padding, lettersPerRow, lettersPerRowJustified;
    const int textHeight = 10;
    uint16 windowNum, id;

    /* Simon's: a box too narrow for a letter prints nothing. AGOS
     * divides by zero there, but never meets one: the demo's intro has
     * a line for sprite 1, whose box no script sets, with "fred" for its
     * text, which AGOS shows only with subtitles, and the demo has none.
     * Simon shows a line's text where it is not heard. */
    if (width < 6) {
        return;
    }

    height = textHeight;
    lettersPerRow = width / 6;
    lettersPerRowJustified = stringLength / (stringLength / lettersPerRow + 1) + 1;

    talkDelay = (stringLength + 3) / 3;
    if (getFeatures() & GF_TALKIE) {
        if (_variableArray[141] == 0) {
            _variableArray[141] = 9;
        }
        _variableArray[85] = _variableArray[141] * talkDelay;
    } else {
        if (_variableArray[86] == 0) {
            talkDelay /= 2;
        }
        if (_variableArray[86] == 2) {
            talkDelay *= 2;
        }
        _variableArray[85] = talkDelay * 5;
    }

    assert_bounds(stringLength > 0, __FILE__, __LINE__);

    while (stringLength > 0) {
        int pos = 0;
        if (stringLength > lettersPerRow) {
            int removeLastWord = 0;
            if (lettersPerRow > lettersPerRowJustified) {
                pos = lettersPerRowJustified;
                while (string[pos] != ' ') {
                    pos++;
                }
                if (pos > lettersPerRow) {
                    removeLastWord = 1;
                }
            }
            if (lettersPerRow <= lettersPerRowJustified || removeLastWord) {
                pos = lettersPerRow;
                while (string[pos] != ' ' && pos > 0) {
                    pos--;
                }
            }
            height += textHeight;
            y -= textHeight;
        } else {
            pos = stringLength;
        }
        padding = ((lettersPerRow - pos) % 2) ? (lettersPerRow - pos) / 2 + 1 : (lettersPerRow - pos) / 2;
        while (padding--) {
            *convertedString2++ = ' ';
        }
        stringLength -= pos;
        while (pos--) {
            *convertedString2++ = *string++;
        }
        *convertedString2++ = '\n';
        string++;           /* skip space */
        stringLength--;     /* skip space */
    }
    *(convertedString2 - 1) = '\0';

    stopAnimate(vgaSpriteId + 199);
    if (getPlatform() == kPlatformAmiga) {
        color = color * 3 + 1;
        renderStringAmiga(vgaSpriteId, color, width, height, convertedString);
    } else {
        color = color * 3 + 192;
        renderString(vgaSpriteId, color, width, height, convertedString);
    }

    windowNum = (!getBitFlag(133)) ? 3 : 4;

    x /= 8;
    if (y < 2) {
        y = 2;
    }

    id = 199 + vgaSpriteId;
    animate(windowNum, id / 100, id, x, y, 12, false);
}

/* charset-fontdata.cpp's, for the Amiga: the text as a picture in four
 * planes, which convertAmigaImage (gfx.c) makes a byte a pixel again,
 * in zone 2's (or 3's) own picture slot. COLOR's three planes are
 * COLOR, COLOR+1 and COLOR+2, and the outline 15. */
void renderStringAmiga(uint vgaSpriteId, uint color, uint width, uint height, const char *txt)
{
    VgaPointersEntry *vpe = &_vgaBufferPointers[2];
    byte *p, *dst, *dst_org, chr;
    uint count;
    const byte *imgSrc = english_simon1AGAFontData;
    uint charsize;
    int delta = 0;

    if (vgaSpriteId >= 100) {
        vgaSpriteId -= 100;
        vpe++;
    }

    dst = vpe->vgaFile2;

    /* its pictures change: none is kept converted */
    amigaCacheForget(vpe->vgaFile2, vpe->vgaFile2End);

    count = 2000;
    if (vgaSpriteId == 1)
        count *= 2;

    p = dst + vgaSpriteId * 8;
    write_be16(p + 4, height);
    write_be16(p + 6, width);
    dst += read_be32(p);

    width /= 8;     /* convert width from pixels to bytes */

    charsize = mulu16(width, height);
    memset(dst, 0, count);
    dst_org = dst;
    while ((chr = *txt++) != 0) {
        int img_width = 1;
        if (chr == 10) {
            dst += width * 10;
            dst_org = dst;
            delta = 0;
        } else if ((signed char)(chr -= '!') < 0) {
            img_width = 7;
        } else {
            const byte *img = imgSrc + chr * 41;
            byte *cur_dst = dst_org;
            int row, plane;

            img_width = img[40];
            for (row = 0; row < 10; row++) {
                int col = color;
                for (plane = 0; plane < 3; plane++) {
                    chr = img[plane] >> delta;
                    if (chr) {
                        if (col & 1) cur_dst[charsize * 0] |= chr;
                        if (col & 2) cur_dst[charsize * 1] |= chr;
                        if (col & 4) cur_dst[charsize * 2] |= chr;
                        if (col & 8) cur_dst[charsize * 3] |= chr;
                    }
                    chr = img[plane] << (8 - delta);
                    if (((8 - delta) < img_width) && (chr)) {
                        if (col & 1) cur_dst[charsize * 0 + 1] |= chr;
                        if (col & 2) cur_dst[charsize * 1 + 1] |= chr;
                        if (col & 4) cur_dst[charsize * 2 + 1] |= chr;
                        if (col & 8) cur_dst[charsize * 3 + 1] |= chr;
                    }
                    col++;
                }
                chr = img[3] >> delta;
                if (chr) {
                    cur_dst[charsize * 0] |= chr;
                    cur_dst[charsize * 1] |= chr;
                    cur_dst[charsize * 2] |= chr;
                    cur_dst[charsize * 3] |= chr;
                }
                chr = img[3] << (8 - delta);
                if (((8 - delta) < img_width) && (chr)) {
                    cur_dst[charsize * 0 + 1] |= chr;
                    cur_dst[charsize * 1 + 1] |= chr;
                    cur_dst[charsize * 2 + 1] |= chr;
                    cur_dst[charsize * 3 + 1] |= chr;
                }
                cur_dst += width;
                img += 4;
            }
        }
        delta += img_width - 1;
        if (delta >= 8) {
            delta -= 8;
            dst_org++;
        }
    }
}

/* charset-fontdata.cpp's: the text as a picture, in zone 2's (or 3's)
 * own picture slot, drawn with the font pictures zone 2 holds */
void renderString(uint vgaSpriteId, uint color, uint width, uint height, const char *txt)
{
    VgaPointersEntry *vpe = &_vgaBufferPointers[2];
    byte *src, *dst, *p, *dst_org, chr;
    const int textHeight = 10;
    uint count = 0;

    if (vgaSpriteId >= 100) {
        vgaSpriteId -= 100;
        vpe++;
    }

    src = dst = vpe->vgaFile2;

    count = 4000;
    if (vgaSpriteId == 1) {
        count *= 2;
    }

    p = dst + vgaSpriteId * 8;

    write_be16(p + 4, height);
    write_be16(p + 6, width);
    dst += readUint32Wrapper(p);

    if (count != 0) {
        memset(dst, 0, count);
    }

    dst_org = dst;
    while ((chr = *txt++) != 0) {
        if (chr == 10) {
            dst_org += width * textHeight;
            dst = dst_org;
        } else if ((chr -= ' ') == 0) {
            dst += 6;
        } else {
            byte *img_hdr, *img;
            uint i, img_width, img_height;
            byte *cur_dst;

            img_hdr = src + 48 + chr * 4;
            img_height = img_hdr[2];
            img_width = img_hdr[3];
            img = src + read_le16(img_hdr);

            cur_dst = dst;

            /* Occurs in Amiga and Macintosh ports of The Feeble Files, when
             * special characters are used by French/German/Spanish versions.
             * Due to the English image data, been used by all languages. */
            if (img_width == 0 || img_height == 0) {
                continue;
            }

            assert_bounds(img_width < 50 && img_height < 50, __FILE__, __LINE__);

            do {
                for (i = 0; i != img_width; i++) {
                    chr = *img++;
                    if (chr) {
                        if (chr == 0xF) {
                            chr = 207;
                        } else {
                            chr += color;
                        }
                        cur_dst[i] = chr;
                    }
                }
                cur_dst += width;
            } while (--img_height);

            dst += img_width - 1;
        }
    }
}

/* charset.cpp's: text into the text window, word-wrapped */
void showMessageFormat(const char *s, ...)
{
    /* STRINGBUFLEN as ScummVM sets it for its smallest machines */
    char buf[256];
    char *str;
    va_list va;

    va_start(va, s);
    vsnprintf(buf, sizeof(buf), s, va);
    va_end(va);

    if (!_fcsData1[_curWindow]) {
        openTextWindow();
        if (!_showMessageFlag) {
            _windowArray[0] = _textWindow;
            justifyStart();
        }
        _showMessageFlag = true;
        _fcsData1[_curWindow] = 1;
    }

    for (str = buf; *str; str++) {
        justifyOutPut(*str);
    }
}

void justifyStart(void)
{
    _printCharCurPos = _textWindow->textLength;
    _printCharMaxPos = _textWindow->textMaxLength;
    _printCharPixelCount = 0;
    _numLettersToPrint = 0;
    _newLines = 0;
}

void justifyOutPut(byte chr)
{
    if (chr == 12) {
        _numLettersToPrint = 0;
        _printCharCurPos = 0;
        _printCharPixelCount = 0;
        doOutput(&chr, 1);
        clsCheck(_textWindow);
    } else if (chr == 0 || chr == ' ' || chr == 10) {
        bool fit;
        int16 separatorWidth = 1;

        fit = _printCharMaxPos - _printCharCurPos >= _printCharPixelCount;

        if (fit) {
            _printCharCurPos += _printCharPixelCount;
            doOutput(_lettersToPrintBuf, _numLettersToPrint);

            if (_printCharCurPos == _printCharMaxPos) {
                _printCharCurPos = 0;
            } else {
                if (chr) {
                    doOutput(&chr, 1);
                }
                if (chr == 10) {
                    _printCharCurPos = 0;
                } else if (chr != 0) {
                    _printCharCurPos += separatorWidth;
                }
            }
        } else {
            const byte newline_character = 10;
            _printCharCurPos = _printCharPixelCount;
            doOutput(&newline_character, 1);
            doOutput(_lettersToPrintBuf, _numLettersToPrint);
            if (chr == ' ') {
                doOutput(&chr, 1);
                _printCharCurPos += separatorWidth;
            } else {
                doOutput(&chr, 1);
                _printCharCurPos = 0;
            }
        }
        _numLettersToPrint = 0;
        _printCharPixelCount = 0;
    } else {
        int16 letterWidth = 1;     /* AGOS's charWidth */

        _lettersToPrintBuf[_numLettersToPrint++] = chr;

        _printCharPixelCount += letterWidth;
    }
}
