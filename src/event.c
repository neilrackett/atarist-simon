/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * event.c: time and events, from event.cpp, with pause() from
 * agos.cpp and waitForMark() from script_s2.cpp. Time events run a
 * subroutine when the game's clock (in seconds) reaches them; VGA
 * events run the animations' scripts and the sprites, a tick at a
 * time; delay() runs the ticks, takes the machine's events and shows
 * the screen. Simon 1's keys become AGOS's actions here, as ScummVM's
 * keymapper maps them for it (metaengine.cpp).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "agos.h"
#include "sys.h"

/* timerProc's runs from delay (sys.h), for the profile */
uint32 sys_timer_runs;

/* Common::KEYCODE_EQUALS, which agos.h does not name */
enum {
    KEYCODE_EQUALS = 61
};

/* --- time events ------------------------------------------------------- */

void addTimeEvent(int32 timeout, uint16 subroutine_id)
{
    TimeEvent *te = (TimeEvent *)malloc(sizeof(TimeEvent)), *first, *last = NULL;
    uint32 cur_time = getTime();

    if (te == NULL) {
        error("addTimeEvent: out of memory");
    }

    if ((int32)(cur_time + timeout - _gameStoppedClock) < 0) {
        /* This basically fixes a signed/unsigned bug. See comment in
         * AGOSEngine_Elvira2::loadGame(). */
        warning("addTimeEvent(): Invalid timer encountered (probably from an older savegame) - applying workaround");
        timeout = 0;
    }

    te->time = cur_time + timeout - _gameStoppedClock;
    te->subroutine_id = subroutine_id;

    first = _firstTimeStruct;
    while (first) {
        if (te->time <= first->time) {
            if (last) {
                last->next = te;
                te->next = first;
                return;
            }
            te->next = _firstTimeStruct;
            _firstTimeStruct = te;
            return;
        }

        last = first;
        first = first->next;
    }

    if (last) {
        last->next = te;
        te->next = NULL;
    } else {
        _firstTimeStruct = te;
        te->next = NULL;
    }
}

void delTimeEvent(TimeEvent *te)
{
    TimeEvent *cur;

    if (te == _pendingDeleteTimeEvent) {
        _pendingDeleteTimeEvent = NULL;
    }

    if (te == _firstTimeStruct) {
        _firstTimeStruct = te->next;
        free(te);
        return;
    }

    cur = _firstTimeStruct;
    if (cur == NULL) {
        error("delTimeEvent: none available");
    }

    for (;;) {
        if (cur->next == NULL) {
            error("delTimeEvent: no such te");
        }
        if (te == cur->next) {
            cur->next = te->next;
            free(te);
            return;
        }
        cur = cur->next;
    }
}

void invokeTimeEvent(TimeEvent *te)
{
    Subroutine *sub;

    _scriptVerb = 0;

    if (_runScriptReturn1) {
        return;
    }

    sub = getSubroutineByID(te->subroutine_id);
    if (sub != NULL) {
        startSubroutineEx(sub);
    }

    _runScriptReturn1 = false;
}

void killAllTimers(void)
{
    TimeEvent *cur, *next;

    for (cur = _firstTimeStruct; cur; cur = next) {
        next = cur->next;
        delTimeEvent(cur);
    }
    _clickOnly = false;
}

bool kickoffTimeEvents(void)
{
    uint32 cur_time;
    TimeEvent *te;
    bool result = false;

    cur_time = getTime() - _gameStoppedClock;

    while ((te = _firstTimeStruct) != NULL && te->time <= cur_time && !shouldQuit()) {
        result = true;
        _pendingDeleteTimeEvent = te;
        invokeTimeEvent(te);
        if (_pendingDeleteTimeEvent) {
            _pendingDeleteTimeEvent = NULL;
            delTimeEvent(te);
        }
    }

    return result;
}

/* --- animation ----------------------------------------------------------- */

bool isVgaQueueEmpty(void)
{
    VgaTimerEntry *vte = _vgaTimerList;
    bool result = false;

    while (vte->delay) {
        if (vte->zoneNum == _variableArray[999] && vte->id >= 100) {
            result = true;
            break;
        }
        vte++;
    }
    return result;
}

void haltAnimation(void)
{
    if (_videoLockOut & 0x10) {
        return;
    }

    _videoLockOut |= 0x10;

    if (_displayFlag) {
        displayScreen();
        _displayFlag = 0;
    }
}

void restartAnimation(void)
{
    if (!(_videoLockOut & 0x10)) {
        return;
    }

    _window4Flag = 2;
    setMoveRect(0, 0, 224, 127);
    displayScreen();

    _videoLockOut &= ~0x10;
}

/* --- VGA events ---------------------------------------------------------- */

void addVgaEvent(uint16 num, uint8 type, const byte *codePtr, uint16 curSprite, uint16 curZoneNum)
{
    VgaTimerEntry *vte;

    _videoLockOut |= 1;

    for (vte = _vgaTimerList; vte->delay; vte++) {
    }

    vte->delay = num;
    vte->codePtr = codePtr;
    vte->id = curSprite;
    vte->zoneNum = curZoneNum;
    vte->type = type;

    _videoLockOut &= ~1;
}

void deleteVgaEvent(VgaTimerEntry *vte)
{
    _videoLockOut |= 1;

    if (vte + 1 <= _nextVgaTimerToProcess) {
        _nextVgaTimerToProcess--;
    }

    do {
        memcpy(vte, vte + 1, sizeof(VgaTimerEntry));
        vte++;
    } while (vte->delay);

    _videoLockOut &= ~1;
}

/* Simon 1 has the animation, script and scroll events; the damage
 * gauges are Elvira's and Waxworks', and the fade Personal
 * Nightmare's */
void processVgaEvents(void)
{
    VgaTimerEntry *vte = _vgaTimerList;

    _vgaTickCounter++;

    while (vte->delay) {
        vte->delay -= _vgaBaseDelay;
        if (vte->delay <= 0) {
            uint16 curZoneNum = vte->zoneNum;
            uint16 curSprite = vte->id;
            const byte *script_ptr = vte->codePtr;

            switch (vte->type) {
            case ANIMATE_INT:
                vte->delay = _frameCount;
                animateSprites();
                vte++;
                break;
            case ANIMATE_EVENT:
                _nextVgaTimerToProcess = vte + 1;
                deleteVgaEvent(vte);
                animateEvent(script_ptr, curZoneNum, curSprite);
                vte = _nextVgaTimerToProcess;
                break;
            case SCROLL_EVENT:
                _nextVgaTimerToProcess = vte + 1;
                deleteVgaEvent(vte);
                scrollEvent();
                vte = _nextVgaTimerToProcess;
                break;
            default:
                error("processVgaEvents: Unknown event type %d", vte->type);
            }
        } else {
            vte++;
        }
    }
}

void animateEvent(const byte *codePtr, uint16 curZoneNum, uint16 curSprite)
{
    VgaPointersEntry *vpe;

    _vgaCurSpriteId = curSprite;

    _vgaCurZoneNum = curZoneNum;
    _zoneNumber = curZoneNum;
    vpe = &_vgaBufferPointers[curZoneNum];

    _curVgaFile1 = vpe->vgaFile1;
    _curVgaFile2 = vpe->vgaFile2;
    _curSfxFile = vpe->sfxFile;
    _curSfxFileSize = vpe->sfxFileEnd - vpe->sfxFile;

    _vcPtr = codePtr;

    runVgaScript();
}

void scrollEvent(void)
{
    if (_scrollCount == 0) {
        return;
    }

    if (_scrollCount < 0) {
        if (_scrollFlag != -1) {
            _scrollFlag = -1;
            if (++_scrollCount == 0) {
                return;
            }
        }
    } else {
        if (_scrollFlag != 1) {
            _scrollFlag = 1;
            if (--_scrollCount == 0) {
                return;
            }
        }
    }

    addVgaEvent(6, SCROLL_EVENT, NULL, 0, 0);
}

/* --- the keymapper ------------------------------------------------------- */

/* the "game-shortcuts" keymap is on, but for the save and load screen,
 * where its letters are a name's */
static bool gameKeymapEnabled = true;

void setGameKeymapEnabled(bool enabled)
{
    gameKeymapEnabled = enabled;
}

/* Simon 1's keys, as metaengine.cpp maps them to actions. The engine's
 * keymap: Esc ends a cutscene. The game's: P pauses, - and + (or shift
 * and =) the music's volume, M the music and S the effects on and off,
 * Ctrl+F fast mode, F1 to F3 the text's speed and F10 the objects. An
 * Atari's keypad - and + are the music's volume too. A key held with
 * other modifiers still matches, as the keymapper's partial matches do;
 * any other key is a key. */
static AGOSAction keymapAction(const KeyState *kbd)
{
    uint16 mods = kbd->flags & (KBD_CTRL | KBD_ALT | KBD_SHIFT);

    if (kbd->keycode == KEYCODE_ESCAPE) {
        return kActionExitCutscene;
    }
    if (!gameKeymapEnabled) {
        return kActionNone;
    }

    switch (kbd->keycode) {
    case 'p':
        return kActionPause;
    case KEYCODE_MINUS:
    case KEYCODE_KP_MINUS:
        return kActionMusicDown;
    case KEYCODE_PLUS:
    case KEYCODE_KP_PLUS:
        return kActionMusicUp;
    case KEYCODE_EQUALS:
        return (mods & KBD_SHIFT) ? kActionMusicUp : kActionNone;
    case 'm':
        return kActionToggleMusic;
    case 's':
        return kActionToggleSoundEffects;
    case 'f':
        return (mods & KBD_CTRL) ? kActionToggleFastMode : kActionNone;
    case KEYCODE_F1:
        return kActionTextSpeedFast;
    case KEYCODE_F1 + 1:
        return kActionTextSpeedMedium;
    case KEYCODE_F1 + 2:
        return kActionTextSpeedSlow;
    case KEYCODE_F10:
        return kActionShowObjects;
    default:
        return kActionNone;
    }
}

/* --- delay --------------------------------------------------------------- */

/* the event manager's mouse: where the last mouse event put it */
static Point eventMouse;

Point getMousePos(void)
{
    return eventMouse;
}

void delay(uint amount)
{
    SysEvent event;
    AGOSAction action;

    uint32 start = sys_millis();
    uint32 cur = start;
    uint this_delay, vgaPeriod;

    vgaPeriod = (_fastMode) ? 10 : _vgaPeriod;

    getRandomNumber(2);

    do {
        while (!_inCallBack && cur >= _lastVgaTick + vgaPeriod && !_pause) {
            _lastVgaTick += vgaPeriod;

            /* don't get too many frames behind; AGOS's own puts the next
             * tick a period on, and a machine that is behind then sleeps
             * till it, so here it is due at once, one more and no more */
            if (cur >= _lastVgaTick + vgaPeriod * 2) {
                _lastVgaTick = cur - vgaPeriod;
            }

            _inCallBack = true;
            timerProc();
            _inCallBack = false;
            sys_timer_runs++;
        }

        while (sys_poll_event(&event)) {
            switch (event.type) {
            case SYS_EV_MOUSEMOVE:
            case SYS_EV_LBUTTONDOWN:
            case SYS_EV_LBUTTONUP:
            case SYS_EV_RBUTTONDOWN:
            case SYS_EV_RBUTTONUP:
            case SYS_EV_WHEELUP:
            case SYS_EV_WHEELDOWN:
                eventMouse.x = event.x;
                eventMouse.y = event.y;
                break;
            default:
                break;
            }

            switch (event.type) {
            case SYS_EV_KEYDOWN:
                action = keymapAction(&event.kbd);
                if (action != kActionNone) {
                    /* EVENT_CUSTOM_ENGINE_ACTION_START */
                    _action = action;
                    if (action == kActionToggleFastMode) {
                        _fastMode = !_fastMode;
                    }
                    break;
                }

                if (event.kbd.keycode >= KEYCODE_0 && event.kbd.keycode <= KEYCODE_9
                    && ((event.kbd.flags & KBD_ALT) ||
                        (event.kbd.flags & KBD_CTRL))) {
                    _saveLoadSlot = event.kbd.keycode - KEYCODE_0;

                    /* There is no save slot 0 */
                    if (_saveLoadSlot == 0) {
                        _saveLoadSlot = 10;
                    }

                    memset(_saveLoadName, 0, sizeof(_saveLoadName));
                    snprintf(_saveLoadName, sizeof(_saveLoadName), "Quick %d", _saveLoadSlot);
                    _saveLoadType = (event.kbd.flags & KBD_ALT) ? 1 : 2;
                    quickLoadOrSave();
                } else if (event.kbd.flags & KBD_ALT) {
                    if (event.kbd.keycode == 'u') {
                        dumpAllSubroutines();
                    } else if (event.kbd.keycode == 'v') {
                        dumpAllVgaScriptFiles();
                    }
                    /* Alt+I dumped every zone's images to BMP files:
                     * not here */
                }
                /* Ctrl+A was ScummVM's About dialog */

                _keyPressed = event.kbd;
                break;
            case SYS_EV_KEYUP:
                if (keymapAction(&event.kbd) != kActionNone) {
                    /* EVENT_CUSTOM_ENGINE_ACTION_END */
                    _action = kActionNone;
                }
                break;
            case SYS_EV_MOUSEMOVE:
                break;
            case SYS_EV_LBUTTONDOWN:
                _leftButtonDown = true;
                _leftButton = 1;
                break;
            case SYS_EV_LBUTTONUP:
                _leftButton = 0;
                _leftButtonCount = 0;
                _leftClick = true;
                break;
            case SYS_EV_RBUTTONDOWN:
                _rightButtonDown = true;
                break;
            case SYS_EV_RBUTTONUP:
                _rightClick = true;
                break;
            case SYS_EV_QUIT:
                _quitRequested = true;
                return;
            case SYS_EV_WHEELUP:
                handleMouseWheelUp();
                break;
            case SYS_EV_WHEELDOWN:
                handleMouseWheelDown();
                break;
            default:
                break;
            }
        }

        if (_leftButton == 1) {
            _leftButtonCount++;
        }

        sys_present();

        if (amount == 0) {
            break;
        }

        this_delay = _fastMode ? 1 : 20;
        if (this_delay > amount) {
            this_delay = amount;
        }
        /* ScummVM sleeps each pass; not when the VGA's next tick is due
         * already, as on a machine slower than the game it is: that
         * time is timerProc's */
        cur = sys_millis();
        if (_inCallBack || _pause) {
            sys_delay(this_delay);
        } else if (cur < _lastVgaTick + vgaPeriod) {
            sys_delay_tick(this_delay, _lastVgaTick + vgaPeriod - cur);
        }

        cur = sys_millis();
    } while (cur < start + amount && !shouldQuit());
}

/* AGOSEngine's, which Simon 1 keeps */
void timerProc(void)
{
    if (_videoLockOut & 0x80E9 || _videoLockOut & 2) {
        return;
    }

    _syncCount++;

    _videoLockOut |= 2;

    handleMouseMoved();

    if (!(_videoLockOut & 0x10)) {
        processVgaEvents();
        processVgaEvents();
        _cepeFlag = !_cepeFlag;
        if (!_cepeFlag) {
            processVgaEvents();
        }
    }

    if (_displayFlag) {
        displayScreen();
        _displayFlag = 0;
    }

    _videoLockOut &= ~2;
}

/* --- pause and marks ----------------------------------------------------- */

/* agos.cpp. Engine::pauseEngine() pauses the engine until its token is
 * cleared, by P again, or let go, when the game quits. */
void pause(void)
{
    bool held = true;

    pauseEngineIntern(true);

    while (_pause && !shouldQuit()) {
        delay(1);
        if (_action == kActionPause) {
            pauseEngineIntern(false);
            held = false;
            memset(&_keyPressed, 0, sizeof(_keyPressed));
            _action = kActionNone;
        }
    }

    if (held) {
        pauseEngineIntern(false);
    }
}

/* script_s2.cpp */
void waitForMark(uint i)
{
    _exitCutscene = false;
    while (!(_marks & (1 << i))) {
        if (_exitCutscene) {
            if (getBitFlag(9)) {
                endCutscene();
                break;
            }
        } else {
            processSpecialKeys();
        }

        delay(10);
    }
}
