/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * verb.c: the hit areas (AGOS calls them boxes), the verbs and the name
 * line under the room, for Simon 1 in English. From verb.cpp, and
 * setVerbText from input.cpp.
 *
 * A hit area is a box on the screen that the mouse can touch: a verb,
 * an icon, an exit or something in the room. boxController finds the
 * one under the mouse each frame; invertBox lights it, straight onto
 * the screen, and marks the box it changed.
 */

#include "agos.h"

static const char *const english_verb_names[] = {
    "Walk to",
    "Look at",
    "Open",
    "Move",
    "Consume",
    "Pick up",
    "Close",
    "Use",
    "Talk to",
    "Remove",
    "Wear",
    "Give"
};

static const char *const english_verb_prep_names[] = {
    "", "", "", "",
    "", "", "", "with what ?",
    "", "", "", "to whom ?"
};

/* AGOSEngine_Simon1::clearName */
void clearName(void)
{
    HitArea *ha;

    if (_currentVerbBox == _lastVerbOn) {
        return;
    }

    resetNameWindow();
    _lastVerbOn = _currentVerbBox;

    if (_currentVerbBox != NULL && (ha = findBox(200)) && (ha->flags & kBFBoxDead) && !(_currentVerbBox->flags & kBFBoxDead)) {
        printVerbOf(_currentVerbBox->id);
    }
}

void printVerbOf(uint hitarea_id)
{
    const char *txt;

    hitarea_id -= 101;

    if (_showPreposition) {
        CHECK_BOUNDS(hitarea_id, english_verb_prep_names);
        txt = english_verb_prep_names[hitarea_id];
    } else {
        CHECK_BOUNDS(hitarea_id, english_verb_names);
        txt = english_verb_names[hitarea_id];
    }
    /* verb.cpp's showActionString is in string.c, where agos.h has it */
    showActionString((const byte *)txt);
}

void handleVerbClicked(uint verb)
{
    Subroutine *sub;
    int result;

    if (shouldQuit()) {
        return;
    }

    _objectItem = _hitAreaObjectItem;
    if (_objectItem == _dummyItem2) {
        _objectItem = me();
    }
    if (_objectItem == _dummyItem3) {
        _objectItem = derefItem(me()->parent);
    }

    _subjectItem = _hitAreaSubjectItem;
    if (_subjectItem == _dummyItem2) {
        _subjectItem = me();
    }
    if (_subjectItem == _dummyItem3) {
        _subjectItem = derefItem(me()->parent);
    }

    if (_subjectItem) {
        _scriptNoun1 = _subjectItem->noun;
        _scriptAdj1 = _subjectItem->adjective;
    } else {
        _scriptNoun1 = -1;
        _scriptAdj1 = -1;
    }

    if (_objectItem) {
        _scriptNoun2 = _objectItem->noun;
        _scriptAdj2 = _objectItem->adjective;
    } else {
        _scriptNoun2 = -1;
        _scriptAdj2 = -1;
    }

    _scriptVerb = _verbHitArea;

    sub = getSubroutineByID(0);
    if (sub == NULL) {
        return;
    }

    result = startSubroutine(sub);
    if (result == -1) {
        showMessageFormat("I don't understand");
    }

    _runScriptReturn1 = false;

    sub = getSubroutineByID(100);
    if (sub) {
        startSubroutine(sub);
    }

    permitInput();
}

void resetNameWindow(void)
{
    WindowBlock *window;

    window = _windowArray[1];
    if (window != NULL && window->textColor != 0) {
        clearWindow(window);
    }

    _lastNameOn = NULL;
    _lastVerbOn = NULL;
}

HitArea *findBox(uint hitarea_id)
{
    HitArea *ha = _hitAreas;
    uint count = ARRAYSIZE(_hitAreas);

    do {
        if (ha->id == hitarea_id) {
            return ha;
        }
    } while (ha++, --count);
    return NULL;
}

HitArea *findEmptyHitArea(void)
{
    HitArea *ha = _hitAreas;
    uint count = ARRAYSIZE(_hitAreas) - 1;

    do {
        if (ha->flags == 0) {
            return ha;
        }
    } while (ha++, --count);

    /* The last box is overwritten, if too many boxes are allocated. */
    return ha;
}

void freeBox(uint index)
{
    CHECK_BOUNDS(index, _hitAreas);
    _hitAreas[index].flags = 0;
}

void enableBox(uint hitarea)
{
    HitArea *ha = findBox(hitarea);

    if (ha != NULL) {
        ha->flags &= ~kBFBoxDead;
    }
}

void disableBox(uint hitarea)
{
    HitArea *ha = findBox(hitarea);

    if (ha != NULL) {
        ha->flags |= kBFBoxDead;
        ha->flags &= ~kBFBoxSelected;
        if (hitarea == 102) {
            resetVerbs();
        }
    }
}

void moveBox(uint hitarea, int x, int y)
{
    HitArea *ha = findBox(hitarea);

    if (ha != NULL) {
        ha->x = x;
        ha->y = y;
    }
}

void undefineBox(uint hitarea)
{
    HitArea *ha = findBox(hitarea);

    if (ha != NULL) {
        ha->flags = 0;
        if (ha == _lastNameOn) {
            clearName();
        }
        _needHitAreaRecalc++;
    }
}

/* true while the box is alive, despite its name */
bool isBoxDead(uint hitarea)
{
    HitArea *ha = findBox(hitarea);

    if (ha == NULL) {
        return false;
    }
    return (ha->flags & kBFBoxDead) == 0;
}

void defineBox(int id, int x, int y, int width, int height, int flags, int verb, Item *itemPtr)
{
    HitArea *ha;

    undefineBox(id);

    ha = findEmptyHitArea();
    ha->x = x;
    ha->y = y;
    ha->width = width;
    ha->height = height;
    ha->flags = flags | kBFBoxInUse;
    ha->id = ha->priority = id;
    ha->verb = verb;
    ha->itemPtr = itemPtr;

    _needHitAreaRecalc++;
}

void resetVerbs(void)
{
    uint id;
    HitArea *ha;

    id = (_mouse.y >= 136) ? 102 : 101;

    _defaultVerb = id;

    ha = findBox(id);
    if (ha == NULL) {
        return;
    }

    if (ha->flags & kBFBoxDead) {
        _defaultVerb = 999;
        _currentVerbBox = NULL;
    } else {
        _verbHitArea = ha->verb;
        setVerb(ha);
    }
}

void setVerb(HitArea *ha)
{
    HitArea *tmp = _currentVerbBox;

    if (ha == tmp) {
        return;
    }

    if (tmp != NULL) {
        tmp->flags |= kBFInvertTouch;
        if (getFeatures() & GF_32COLOR)
            invertBox(tmp, 212, 208, 212, 8);
        else
            invertBox(tmp, 213, 208, 213, 10);
    }

    if (ha->flags & kBFBoxSelected) {
        if (getFeatures() & GF_32COLOR)
            invertBox(ha, 216, 212, 212, 4);
        else
            invertBox(ha, 218, 213, 213, 5);
    } else {
        if (getFeatures() & GF_32COLOR)
            invertBox(ha, 220, 216, 216, 8);
        else
            invertBox(ha, 223, 218, 218, 10);
    }

    ha->flags &= ~(kBFBoxSelected + kBFInvertTouch);

    _currentVerbBox = ha;
}

void hitarea_leave(HitArea *ha, bool state)
{
    if (getFeatures() & GF_32COLOR)
        invertBox(ha, 220, 212, 216, 4);
    else
        invertBox(ha, 223, 213, 218, 5);
}

void leaveHitAreaById(uint hitarea_id)
{
    HitArea *ha = findBox(hitarea_id);

    if (ha) {
        hitarea_leave(ha, false);
    }
}

/* From input.cpp: the text box's number, for the scripts, in variable
 * 60 */
uint setVerbText(HitArea *ha)
{
    uint id = 0xFFFF;

    if (ha->flags & kBFTextBox) {
        id = ha->flags / 256;
    }
    _variableArray[60] = id;

    return id;
}

void inventoryUp(WindowBlock *window)
{
    uint index;

    if (window->iconPtr->line == 0) {
        return;
    }

    mouseOff();
    index = getWindowNum(window);
    drawIconArray(index, window->iconPtr->itemRef, window->iconPtr->line - 1, window->iconPtr->classMask);
    mouseOn();
}

void inventoryDown(WindowBlock *window)
{
    uint index;

    mouseOff();
    index = getWindowNum(window);
    drawIconArray(index, window->iconPtr->itemRef, window->iconPtr->line + 1, window->iconPtr->classMask);
    mouseOn();
}

/* AGOSEngine_Waxworks::boxController, which Simon 1 uses: the box under
 * the mouse, the highest priority winning, and its name shown */
void boxController(uint x, uint y, uint mode)
{
    HitArea *best_ha;
    HitArea *ha = _hitAreas;
    uint count = ARRAYSIZE(_hitAreas);
    uint16 priority = 0;
    uint16 x_ = x;
    uint16 y_ = y;

    best_ha = NULL;

    do {
        if (ha->flags & kBFBoxInUse) {
            if (!(ha->flags & kBFBoxDead)) {
                if (x_ >= ha->x && y_ >= ha->y &&
                        x_ - ha->x < ha->width && y_ - ha->y < ha->height && priority <= ha->priority) {
                    priority = ha->priority;
                    best_ha = ha;
                } else {
                    if (ha->flags & kBFBoxSelected) {
                        hitarea_leave(ha, true);
                        ha->flags &= ~kBFBoxSelected;
                    }
                }
            } else {
                ha->flags &= ~kBFBoxSelected;
            }
        }
    } while (ha++, --count);

    _currentBoxNum = 0;
    _currentBox = best_ha;

    if (best_ha == NULL) {
        clearName();
        return;
    }

    _currentBoxNum = best_ha->id;

    if (mode != 0) {
        if (mode == 3) {
            if (best_ha->flags & kBFDragBox) {
                _lastClickRem = best_ha;
            }
        } else {
            _lastHitArea = best_ha;
            _variableArray[1] = x;
            _variableArray[2] = y;
        }
    }

    if (best_ha->flags & kBFNoTouchName) {
        clearName();
    } else if (best_ha != _lastNameOn) {
        displayName(best_ha);
    }

    if ((best_ha->flags & kBFInvertTouch) && !(best_ha->flags & kBFBoxSelected)) {
        hitarea_leave(best_ha, false);
        best_ha->flags |= kBFBoxSelected;
    }
}

void displayName(HitArea *ha)
{
    bool result;
    int x = 0, y = 0;

    resetNameWindow();

    if (ha->flags & kBFTextBox) {
        result = printTextOf(ha->flags / 256, x, y);
    } else {
        result = printNameOf(ha->itemPtr, x, y);
    }

    if (result) {
        _lastNameOn = ha;
    }
}

/* Lights a box or puts it back: each pixel from b+1 to a moves by d, up
 * if it is no more than c and down if it is more */
void invertBox(HitArea *ha, byte a, byte b, byte c, byte d)
{
    byte *src, color;
    int w, h, i;
    Surface *screen;
    Rect dirtyRect;

    _videoLockOut |= 0x8000;

    screen = getBackendSurface();
    src = screen->pixels + (uint16)ha->y * (uint16)screen->pitch + ha->x;

    _litBoxFlag = true;

    w = ha->width;
    h = ha->height;

    do {
        for (i = 0; i != w; ++i) {
            color = src[i];
            if (a >= color && b < color) {
                if (c >= color) {
                    color += d;
                } else {
                    color -= d;
                }
                src[i] = color;
            }
        }
        src += screen->pitch;
    } while (--h);

    dirtyRect.left = ha->x;
    dirtyRect.top = ha->y;
    dirtyRect.right = ha->x + w;
    dirtyRect.bottom = ha->y + ha->height;
    updateBackendSurface(&dirtyRect);

    _videoLockOut &= ~0x8000;
}
