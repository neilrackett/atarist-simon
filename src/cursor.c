/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-2.0-or-later
 */

/*
 * cursor.c: the mouse, from cursor.cpp, and its wheel, from
 * input.cpp. Simon 1's pointer is one arrow, made once by initMouse();
 * handleMouseMoved(), each tick, takes the mouse's position and its
 * clicks to the boxes under it.
 */

#include <stdlib.h>
#include <string.h>

#include "agos.h"
#include "sys.h"

/* the arrow: for each row, the mask's sixteen bits, then the colour's */
static const uint16 _common_mouseInfo[32] = {
    0xC000, 0x8000, 0xE000, 0xC000, 0xF000, 0xE000, 0xF800, 0xF000,
    0xFC00, 0xF800, 0xFE00, 0xFC00, 0xFC00, 0xF000, 0x9800, 0x9000,
    0x0C00, 0x0800, 0x0C00, 0x0800, 0x0600, 0x0400, 0x0000, 0x0000,
    0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000
};

static const byte mouseCursorPalette[] = {
    0x00, 0x00, 0x00, /* Black */
    0xFF, 0xFF, 0xFF  /* White */
};

/* AGOSEngine_Simon1's */
void handleMouseMoved(void)
{
    uint x;

    if (_mouseHideCount) {
        sys_show_cursor(false);
        return;
    }

    sys_show_cursor(true);
    _mouse = getMousePos();

    if (_defaultVerb) {
        uint id = 101;
        if (_mouse.y >= 136) {
            id = 102;
        }
        if (_defaultVerb != id) {
            resetVerbs();
        }
    }

    if (_mouse.x != _mouseOld.x || _mouse.y != _mouseOld.y) {
        _needHitAreaRecalc++;
    }

    if (_leftButtonOld == 0 && _leftButtonCount != 0) {
        boxController(_mouse.x, _mouse.y, 3);
    }
    _leftButtonOld = _leftButton;

    x = 0;
    if (_lastHitArea3 == NULL && _leftButtonDown) {
        _leftButtonDown = false;
        x = 1;
    } else {
        if (!_litBoxFlag && _needHitAreaRecalc == 0) {
            goto get_out;
        }
    }

    boxController(_mouse.x, _mouse.y, x);
    _lastHitArea3 = _lastHitArea;
    if (x == 1 && _lastHitArea == NULL) {
        _lastHitArea3 = HITAREA_NONE;
    }

get_out:
    _mouseOld = _mouse;
    drawMousePointer();

    _needHitAreaRecalc = 0;
    _litBoxFlag = false;
}

void mouseOff(void)
{
    _mouseHideCount++;
}

void mouseOn(void)
{
    _videoLockOut |= 1;

    if (_mouseHideCount != 0) {
        _mouseHideCount--;
    }

    _videoLockOut &= ~1;
}

/* AGOSEngine::initMouse, then AGOSEngine_Simon1's */
void initMouse(void)
{
    const uint16 *src;
    uint size;
    int i, j;

    _maxCursorWidth = 16;
    _maxCursorHeight = 16;

    size = (uint16)_maxCursorWidth * (uint16)_maxCursorHeight;
    _mouseData = (byte *)calloc(size, 1);
    if (_mouseData == NULL) {
        error("initMouse: out of memory");
    }

    memset(_mouseData, 0xFF, size);

    sys_set_cursor_palette(mouseCursorPalette, 0, ARRAYSIZE(mouseCursorPalette) / 3);

    src = _common_mouseInfo;
    for (i = 0; i < 16; i++) {
        for (j = 0; j < 16; j++) {
            if (src[0] & (1 << (15 - (j % 16)))) {
                if (src[1] & (1 << (15 - (j % 16)))) {
                    _mouseData[16 * i + j] = 1;
                } else {
                    _mouseData[16 * i + j] = 0;
                }
            }
        }
        src += 2;
    }

    sys_set_cursor(_mouseData, 16, 16, 0, 0, 0xFF);
}

/* AGOSEngine's, which draws Simon 2's pointers and the older games':
 * Simon 1 keeps the arrow initMouse() set */
void drawMousePointer(void)
{
}

/* input.cpp: AGOSEngine_Simon1's, over the save and load list's arrows,
 * else AGOSEngine's, over the inventory's */
void handleMouseWheelUp(void)
{
    HitArea *ha = findBox(206);
    if (ha != NULL && (ha->flags & kBFBoxInUse) && !(ha->flags & kBFBoxDead)) {
        if (_saveLoadRowCurPos != 1) {
            if (_saveLoadRowCurPos < 7) {
                _saveLoadRowCurPos = 1;
            } else {
                _saveLoadRowCurPos -= 1;
            }

            _saveLoadEdit = false;
            listSaveGames();
        }
    } else {
        ha = findBox(0x7FFB);
        if (ha != NULL && (ha->flags & kBFBoxInUse)) {
            inventoryUp(ha->window);
        }
    }
}

void handleMouseWheelDown(void)
{
    HitArea *ha = findBox(207);
    if (ha != NULL && (ha->flags & kBFBoxInUse) && !(ha->flags & kBFBoxDead)) {
        if (_saveDialogFlag) {
            _saveLoadRowCurPos += 1;
            if (_saveLoadRowCurPos >= _numSaveGameRows) {
                _saveLoadRowCurPos = _numSaveGameRows;
            }

            _saveLoadEdit = false;
            listSaveGames();
        }
    } else {
        ha = findBox(0x7FFC);
        if (ha != NULL && (ha->flags & kBFBoxInUse)) {
            inventoryDown(ha->window);
        }
    }
}
