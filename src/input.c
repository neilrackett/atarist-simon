/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * input.c: waiting for the player, from input.cpp. waitForInput() is
 * the main loop's wait for a verb and its objects, clicked or dragged;
 * setup_cond_c_helper() waits for the second object of a verb such as
 * Give; between clicks they run the subroutine a script asked for and
 * the time events that are due. processSpecialKeys() does what the
 * keys' actions ask. The mouse wheel's handlers are in cursor.c, and
 * input.cpp's setVerbText() in verb.c, where agos.h has it.
 */

#include <string.h>

#include "agos.h"

void setup_cond_c_helper(void)
{
    HitArea *last;

    _noRightClick = true;

    _lastHitArea = NULL;
    _hitAreaObjectItem = NULL;
    _nameLocked = false;

    last = _lastNameOn;
    clearName();
    _lastNameOn = last;

    while (!shouldQuit()) {
        _lastHitArea = NULL;
        _lastHitArea3 = NULL;
        _leftButtonDown = false;

        do {
            if (_exitCutscene && getBitFlag(9)) {
                endCutscene();
                goto out_of_here;
            }

            delay(100);
        } while ((_lastHitArea3 == HITAREA_NONE || _lastHitArea3 == NULL) && !shouldQuit());

        if (_lastHitArea == NULL) {
        } else if (_lastHitArea->id == 0x7FFB) {
            inventoryUp(_lastHitArea->window);
        } else if (_lastHitArea->id == 0x7FFC) {
            inventoryDown(_lastHitArea->window);
        } else if (_lastHitArea->itemPtr != NULL) {
            _hitAreaObjectItem = _lastHitArea->itemPtr;
            setVerbText(_lastHitArea);
            break;
        }
    }

out_of_here:
    _lastHitArea3 = NULL;
    _lastHitArea = NULL;
    _lastNameOn = NULL;

    _mouseCursor = 0;
    _noRightClick = 0;
}

void waitForInput(void)
{
    HitArea *ha;

    _leftButtonDown = false;
    _lastHitArea = NULL;
    /* _lastClickRem = 0; */
    _verbHitArea = 0;
    _hitAreaSubjectItem = NULL;
    _hitAreaObjectItem = NULL;
    _clickOnly = false;
    _nameLocked = false;

    resetVerbs();

    while (!shouldQuit()) {
        _lastHitArea = NULL;
        _lastHitArea3 = NULL;
        _dragAccept = true;

        while (!shouldQuit()) {
            if (_action == kActionShowObjects) {
                displayBoxStars();
            }
            if (processSpecialKeys()) {
                goto out_of_here;
            }
            if (_lastHitArea3 == HITAREA_NONE) {
                _lastHitArea = NULL;
                _lastHitArea3 = NULL;
                _dragAccept = true;
            } else {
                if (_lastHitArea3 || _dragMode) {
                    break;
                }
                hitarea_stuff_helper();
                delay(100);
            }
        }

        if (!_lastHitArea3 && _dragMode) {
            ha = _lastClickRem;

            if (ha == NULL || ha->itemPtr == NULL || !(ha->flags & kBFDragBox)) {
                _dragFlag = false;
                _dragMode = false;
                _dragCount = 0;
                _dragEnd = false;
                continue;
            }

            _hitAreaSubjectItem = ha->itemPtr;
            _verbHitArea = 500;

            do {
                processSpecialKeys();
                hitarea_stuff_helper();
                delay(100);

                if (!_dragFlag) {
                    _dragFlag = false;
                    _dragMode = false;
                    _dragCount = 0;
                    _dragEnd = false;
                }
            } while (!_dragEnd);

            _dragFlag = false;
            _dragMode = false;
            _dragCount = 0;
            _dragEnd = false;

            boxController(_mouse.x, _mouse.y, 1);

            if (_currentBox != NULL) {
                _hitAreaObjectItem = _currentBox->itemPtr;
                setVerbText(_currentBox);
            }

            break;
        }

        ha = _lastHitArea;
        if (ha == NULL) {
        } else if (ha->id == 0x7FFB) {
            inventoryUp(ha->window);
        } else if (ha->id == 0x7FFC) {
            inventoryDown(ha->window);
        } else if (ha->id >= 101 && ha->id < 113) {
            _verbHitArea = ha->verb;
            setVerb(ha);
            _defaultVerb = 0;
        } else {
            if (ha->itemPtr && (!ha->verb || _verbHitArea ||
                    (_hitAreaSubjectItem != ha->itemPtr && (ha->flags & kBFBoxItem)))
                ) {
                _hitAreaSubjectItem = ha->itemPtr;
                setVerbText(ha);
                _nameLocked = false;
                displayName(ha);
                _nameLocked = true;

                if (_verbHitArea) {
                    break;
                }
            } else {
                if (ha->verb) {
                    _verbHitArea = ha->verb & 0xBFFF;
                    if (ha->verb & 0x4000) {
                        _hitAreaSubjectItem = ha->itemPtr;
                        break;
                    }
                    if (_hitAreaSubjectItem != NULL) {
                        break;
                    }
                }
            }
        }
    }

out_of_here:
    _nameLocked = false;
    _needHitAreaRecalc++;
    _dragAccept = false;
}

/* Simon 1's: the subroutine a script left in variable 254, then the
 * time events once a second */
void hitarea_stuff_helper(void)
{
    uint subr_id = (uint16)_variableArray[254];
    uint32 cur_time;

    if (subr_id) {
        Subroutine *sub = getSubroutineByID(subr_id);
        if (sub != NULL) {
            startSubroutineEx(sub);
            permitInput();
        }
        _variableArray[254] = 0;
        _runScriptReturn1 = false;
    }

    cur_time = getTime();
    if (cur_time != _lastTime) {
        _lastTime = cur_time;
        if (kickoffTimeEvents()) {
            permitInput();
        }
    }
}

/* Simon 2's and the Feeble Files', which Simon 1 does not call */
void hitarea_stuff_helper_2(void)
{
    uint subr_id;
    Subroutine *sub;

    subr_id = (uint16)_variableArray[249];
    if (subr_id) {
        sub = getSubroutineByID(subr_id);
        if (sub != NULL) {
            _variableArray[249] = 0;
            startSubroutineEx(sub);
            permitInput();
        }
        _variableArray[249] = 0;
    }

    subr_id = (uint16)_variableArray[254];
    if (subr_id) {
        sub = getSubroutineByID(subr_id);
        if (sub != NULL) {
            _variableArray[254] = 0;
            startSubroutineEx(sub);
            permitInput();
        }
        _variableArray[254] = 0;
    }

    _runScriptReturn1 = false;
}

void permitInput(void)
{
    if (_mortalFlag) {
        return;
    }

    _mortalFlag = true;
    justifyOutPut(0);

    _curWindow = 0;
    if (_windowArray[0]) {
        _textWindow = _windowArray[0];
        justifyStart();
    }
    _mortalFlag = false;
}

/* Common's CLIP */
static int clip(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* The actions Simon 1's keys give (event.c). Those for subtitles,
 * speech and the background sound do nothing in Simon 1's English
 * version, and the rest are other games'. */
bool processSpecialKeys(void)
{
    bool verbCode = false;

    if (shouldQuit()) {
        _exitCutscene = true;
    }

    switch (_action) {
    case kActionWalkForward:
    case kActionTurnBack:
    case kActionTurnRight:
    case kActionTurnLeft:
        /* Elvira's and Waxworks' moves: no verb in Simon 1 */
        verbCode = true;
        break;
    case kActionExitCutscene:
        _exitCutscene = true;
        break;
    case kActionTextSpeedFast:
        vcWriteVar(5, 40);
        vcWriteVar(86, 0);
        break;
    case kActionTextSpeedMedium:
        vcWriteVar(5, 60);
        vcWriteVar(86, 1);
        break;
    case kActionTextSpeedSlow:
        vcWriteVar(5, 100);
        vcWriteVar(86, 2);
        break;
    case kActionPause:
        pause();
        break;
    case kActionMusicUp:
        if (_musicMuted) {
            _musicMuted = false;
            _musicVolume = 16;
        } else {
            _musicVolume = clip(_musicVolume + 16, 0, 256);
        }
        syncSoundSettingsIntern();
        break;
    case kActionMusicDown:
        if (!_musicMuted) {
            _musicVolume = clip(_musicVolume - 16, 0, 256);
            if (_musicVolume == 0) {
                _musicMuted = true;
            }
            syncSoundSettingsIntern();
        }
        break;
    case kActionToggleMusic:
        _musicMuted = !_musicMuted;
        if (!_musicMuted && _musicVolume == 0) {
            /* If last used music volume is 0 when unmuting, use
             * ScummVM default volume. */
            _musicVolume = 192;
        }
        syncSoundSettingsIntern();
        break;
    case kActionToggleSoundEffects:
        _effectsMuted = !_effectsMuted;
        if (!_effectsMuted && _effectsVolume == 0) {
            /* If last used SFX volume is 0 when unmuting, use ScummVM
             * default volume. */
            _effectsVolume = 192;
        }
        syncSoundSettingsIntern();
        break;
    default:
        break;
    }

    memset(&_keyPressed, 0, sizeof(_keyPressed));
    return verbCode;
}
