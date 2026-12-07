/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * agos.c: the engine's start, its settings and its main loop, from
 * agos.cpp (the constructor, init(), setupGame(), go() and the
 * destructor), metaengine.cpp (getFileName) and ScummVM's
 * common/random.cpp (getRandomNumber). What ScummVM's ConfMan would
 * hold stays at its defaults here: there is no launcher to change it.
 */

#include <stdlib.h>
#include <string.h>
#include <limits.h>

#include "agos.h"
#include "config.h"
#include "stream.h"
#include "sys.h"

#ifdef __m68k__
#include <stdl/stdl_math.h>
#endif

/* ConfMan's settings, at ScummVM's defaults until agos_init takes
 * SIMON.CFG's (config.h) */
static int cfg_music_volume = 192;
static int cfg_sfx_volume = 192;
static bool cfg_speech_mute;
static bool cfg_subtitles;
static bool cfg_copy_protection;

/* --- 32-bit arithmetic without libgcc -------------------------------- */

/* The 68000 multiplies 16 bits by 16 and divides 32 by 16; a long's *,
 * / and % are calls into libgcc, too slow for what delay() does each
 * time it runs. These give exactly what C's would. */

#ifdef __m68k__
#define MULU16(a, b) STDL_MulU16((a), (b))
#else
#define MULU16(a, b) ((uint32)(uint16)(a) * (uint16)(b))
#endif

/* x / d for d of 16 bits, not 0, with its remainder in *rem: the high
 * word divided, then its remainder and the low word, each quotient
 * fitting 16 bits */
static uint32 divU16(uint32 x, uint16 d, uint16 *rem)
{
#ifdef __m68k__
    uint16 hi = (uint16)(x >> 16);
    uint16 qh = STDL_DivU16(hi, d);
    uint32 t = ((uint32)(uint16)(hi - (uint16)MULU16(qh, d)) << 16) | (uint16)x;
    uint16 ql = STDL_DivU16(t, d);

    if (rem != NULL) {
        *rem = (uint16)(t - MULU16(ql, d));
    }
    return ((uint32)qh << 16) | ql;
#else
    if (rem != NULL) {
        *rem = (uint16)(x % d);
    }
    return x / d;
#endif
}

/* x % m, m not 0 */
static uint32 modU32(uint32 x, uint32 m)
{
#ifdef __m68k__
    int i;

    if (m <= 0xFFFF) {
        uint16 r;

        divU16(x, (uint16)m, &r);
        return r;
    }
    /* m is wider than 16 bits, so the quotient is not: a long
     * division of sixteen steps */
    for (i = 15; i >= 0; i--) {
        if ((x >> i) >= m) {
            x -= m << i;
        }
    }
    return x;
#else
    return x % m;
#endif
}

/* x * 0xDEADBF03, modulo 2^32: the low words' product, and the cross
 * products' low word above it */
static uint32 mulDEADBF03(uint32 x)
{
    uint16 lo = (uint16)x;
    uint16 hi = (uint16)(x >> 16);
    uint16 mid = (uint16)(MULU16(lo, 0xDEAD) + MULU16(hi, 0xBF03));

    return MULU16(lo, 0xBF03) + ((uint32)mid << 16);
}

/* --- Common::RandomSource -------------------------------------------- */

/* ScummVM seeds it from the time of day, or from its random_seed
 * setting; here it starts fixed, and setRandomSeed() is that setting */
static uint32 _randSeed = 1;

void setRandomSeed(uint32 seed)
{
    if (seed == 0) {
        seed++;
    }
    _randSeed = seed;
}

static void scrambleSeed(void)
{
    /* marsaglia's paper says that any of 81 triplets are feasible
     * (11,21,13) was chosen, with (cba) and (>>,<<,>>) */
    _randSeed ^= _randSeed >> 13;
    _randSeed ^= _randSeed << 21;
    _randSeed ^= _randSeed >> 11;
}

uint getRandomNumber(uint max)
{
    scrambleSeed();
    if (max == UINT_MAX) {
        return mulDEADBF03(_randSeed);
    }
    return modU32(mulDEADBF03(_randSeed), max + 1);
}

/* --- the constructor ------------------------------------------------- */

/* What AGOSEngine's constructor and its subclasses' set for Simon 1
 * that is not zero, which every global starts as */
void initState(void)
{
    /* AGOSEngine_Waxworks */
    _boxBufferPtr = _boxBuffer;

    /* AGOSEngine */
    _dummyItem1 = (Item *)calloc(1, sizeof(Item));
    _dummyItem2 = (Item *)calloc(1, sizeof(Item));
    _dummyItem3 = (Item *)calloc(1, sizeof(Item));

    _opcode177Var1 = 1;
    _opcode178Var1 = 1;

    _dummyWindow = (WindowBlock *)calloc(1, sizeof(WindowBlock));
    _windowList = (WindowBlock *)calloc(16, sizeof(WindowBlock));

    /* Initialize at default ScummVM volumes; these will be overwritten
     * by syncSoundSettings. */
    _musicVolume = 192;
    _effectsVolume = 192;
    _useDigitalSfx = true;

    if (_dummyItem1 == NULL || _dummyItem2 == NULL || _dummyItem3 == NULL ||
        _dummyWindow == NULL || _windowList == NULL) {
        error("initState: out of memory");
    }
}

/* --- init ------------------------------------------------------------ */

/* Graphics::Surface::create: w by h, a byte a pixel, cleared */
static Surface *createSurface(uint16 w, uint16 h)
{
    Surface *s = (Surface *)malloc(sizeof(Surface));

    if (s == NULL) {
        return NULL;
    }
    s->pixels = (byte *)calloc(MULU16(w, h), 1);
    if (s->pixels == NULL) {
        free(s);
        return NULL;
    }
    s->w = w;
    s->h = h;
    s->pitch = w;
    return s;
}

static void freeSurface(Surface *s)
{
    if (s != NULL) {
        free(s->pixels);
        free(s);
    }
}

static const uint16 initialVideoWindows_Simon[20] = {
    0,  0, 20, 200,
    0,  0,  3, 136,
    17, 0,  3, 136,
    0,  0, 20, 200,
    0,  0, 20, 134
};

/* AGOSEngine_Simon1::setupGame, then AGOSEngine::setupGame */
void setupGame(void)
{
    int i;

    _tableIndexBase = 1576 / 4;
    _textIndexBase = 1460 / 4;
    _numVideoOpcodes = 64;
    _vgaMemSize = 1000000;
    _itemMemSize = 20000;
    _tableMemSize = 50000;
    _musicIndexBase = 1316 / 4;
    _soundIndexBase = 0;
    _frameCount = 1;
    _vgaBaseDelay = 1;
    _vgaPeriod = 50;
    _numBitArray1 = 16;
    _numBitArray2 = 16;
    _numItemStore = 10;
    _numTextBoxes = 20;
    _numVars = 255;

    _numMusic = 34;
    _numSFX = 127;
    _numSpeech = 3623;
    _numZone = 164;

    allocItemHeap();
    allocTablesHeap();

    initMouse();

    _variableArray = (int16 *)calloc(_numVars, sizeof(int16));
    if (_variableArray == NULL) {
        error("setupGame: out of memory");
    }
    _variableArrayPtr = _variableArray;

    setupOpcodes();
    /* setupVgaOpcodes() */
    memset(_vga_opcode_table, 0, sizeof(_vga_opcode_table));
    setupVideoOpcodes(_vga_opcode_table);

    setZoneBuffers();

    _currentMouseCursor = 255;
    _currentMouseAnim = 255;

    _lastMusicPlayed = -1;
    _nextMusicToPlay = -1;

    _noOverWrite = 0xFFFF;

    _stringIdLocalMin = 1;

    _agosMenu = 1;
    _superRoomNumber = 1;

    for (i = 0; i < 20; i++) {
        _videoWindows[i] = initialVideoWindows_Simon[i];
    }
}

static int clampVolume(long v)
{
    return v < 0 ? 0 : v > 256 ? 256 : (int)v;
}

int agos_init(void)
{
    cfg_music_volume = clampVolume(config.music_volume);
    cfg_sfx_volume = clampVolume(config.sfx_volume);
    cfg_speech_mute = config.speech == 0;
    cfg_subtitles = config.subtitles != 0;

    _screenWidth = 320;
    _screenHeight = 200;

    _internalWidth = _screenWidth;
    _internalHeight = _screenHeight;

    /* ConfMan's disable_fade_effects is not set: _neverFade stays
     * false */

    /* initGraphics(): the screen getBackendSurface() gives */
    _screenSurface.pixels = (byte *)calloc(MULU16(_internalWidth, _internalHeight), 1);
    if (_screenSurface.pixels == NULL) {
        warning("Not enough memory for the screen");
        return -1;
    }
    _screenSurface.w = _internalWidth;
    _screenSurface.h = _internalHeight;
    _screenSurface.pitch = _internalWidth;

    /* AGOS opens its MIDI player here, for every DOS game, so its
     * _midiEnabled is always true: here the music is the machine's,
     * ready once sys_init() is */

    /* Digital SFX are used if MIDI SFX are not available or if the
     * "prefer digital SFX" setting is set to true or is not present at
     * all: Simon 1's CD has no setting, so digital */
    _useDigitalSfx = true;

    /* allocate buffers */
    _backGroundBuf = createSurface(_screenWidth, _screenHeight);
    _window4BackScn = createSurface(_screenWidth, 134);
    if (_backGroundBuf == NULL || _window4BackScn == NULL) {
        warning("Not enough memory for the screen's buffers");
        return -1;
    }

    setupGame();

    /* AGOS's Sound opens the effects and speech files here; the
     * machine has them (sys_effect_play, sys_speech_play) */

    _copyProtection = cfg_copy_protection;

    if (getFeatures() & GF_TALKIE) {
        /* The English CD's scripts wait for its speech to end, so the
         * game always speaks; where it is not heard (no DMA sound, or
         * turned off) the machine times it, as ScummVM's mixer plays a
         * muted voice */
        _speech = true;
        _speechHeard = !cfg_speech_mute;

        /* English and German versions don't have full subtitles: AGOS's
         * logic runs as for the speech alone, and Simon prints the
         * text the game has for a line where the line is not heard */
        _subtitles = false;
        _speechText = cfg_subtitles || !sys_has_speech() || !_speechHeard;
    } else {
        _speech = false;
        _subtitles = true;
    }

    /* Setup mixer */
    syncSoundSettings();

    return 0;
}

/* --- go ---------------------------------------------------------------- */

int agos_go(void)
{
    loadGamePcFile();

    addTimeEvent(0, 1);

    if (getFileName(GAME_GMEFILE) != NULL) {
        openGameFile();
    }

    if (getFileName(GAME_ICONFILE) != NULL) {
        loadIconFile();
    }

    /* Simon 1 has no menu file */

    vc34_setMouseOff();

    addVgaEvent(_frameCount, ANIMATE_INT, NULL, 0, 0);

    runSubroutine101();
    permitInput();

    while (!shouldQuit()) {
        waitForInput();
        handleVerbClicked(_verbHitArea);
        delay(100);
    }

    return 0;
}

/* --- the destructor -------------------------------------------------- */

static void freeWindow(WindowBlock *w)
{
    free(w->iconPtr);
    w->iconPtr = NULL;
}

void agos_quit(void)
{
    uint i;
    TimeEvent *te, *next;

    stopMusic();

    for (i = 0; i < _itemHeapCount; i++) {
        free(_itemHeap[i]);
    }
    free(_itemHeap);
    _itemHeap = NULL;
    _itemHeapCount = 0;
    _itemHeapCap = 0;

    if (_tablesHeapPtr != NULL) {
        free(_tablesHeapPtr - _tablesHeapCurPos);
        _tablesHeapPtr = NULL;
    }

    free(_mouseData);
    _mouseData = NULL;

    free(_gameOffsetsPtr);
    _gameOffsetsPtr = NULL;
    free(_iconFilePtr);
    _iconFilePtr = NULL;
    free(_itemArrayPtr);
    _itemArrayPtr = NULL;
    free(_menuBase);
    _menuBase = NULL;
    free(_roomsList);
    _roomsList = NULL;
    free(_roomStates);
    _roomStates = NULL;
    free(_stringTabPtr);
    _stringTabPtr = NULL;
    free(_strippedTxtMem);
    _strippedTxtMem = NULL;
    free(_tblList);
    _tblList = NULL;
    free(_textMem);
    _textMem = NULL;
    free(_xtblList);
    _xtblList = NULL;

    freeSurface(_backGroundBuf);
    _backGroundBuf = NULL;
    freeSurface(_backBuf);
    _backBuf = NULL;
    free(_zoneBuffers);
    _zoneBuffers = NULL;

    freeSurface(_window4BackScn);
    _window4BackScn = NULL;
    freeSurface(_window6BackScn);
    _window6BackScn = NULL;

    /* AGOS frees the first time event alone; here the list */
    for (te = _firstTimeStruct; te != NULL; te = next) {
        next = te->next;
        free(te);
    }
    _firstTimeStruct = NULL;
    _pendingDeleteTimeEvent = NULL;

    free(_variableArray);
    _variableArray = NULL;
    free(_variableArray2);
    _variableArray2 = NULL;
    _variableArrayPtr = NULL;

    free(_dummyItem1);
    _dummyItem1 = NULL;
    free(_dummyItem2);
    _dummyItem2 = NULL;
    free(_dummyItem3);
    _dummyItem3 = NULL;

    if (_dummyWindow != NULL) {
        freeWindow(_dummyWindow);
        free(_dummyWindow);
        _dummyWindow = NULL;
    }
    if (_windowList != NULL) {
        for (i = 0; i < 16; i++) {
            freeWindow(&_windowList[i]);
        }
        free(_windowList);
        _windowList = NULL;
    }

    if (_gameFile != NULL) {
        stream_close(_gameFile);
        _gameFile = NULL;
    }

    free(_screenSurface.pixels);
    _screenSurface.pixels = NULL;
}

/* --- the rest ---------------------------------------------------------- */

void pauseEngineIntern(bool pauseIt)
{
    if (pauseIt) {
        memset(&_keyPressed, 0, sizeof(_keyPressed));
        _action = kActionNone;
        _pause = true;

        snd_musicPause(true);
        sys_sound_pause(true);
    } else {
        _pause = false;

        snd_musicPause(false);
        sys_sound_pause(false);
    }
}

bool shouldQuit(void)
{
    return _quitRequested;
}

uint32 getTime(void)
{
    return divU16(sys_millis(), 1000, NULL);
}

/* The settings into the engine. AGOS first has Engine::syncSoundSettings
 * set the mixer's volumes from them, and ends with the MIDI player's;
 * snd_syncSoundSettings() does both from _musicMuted and _effectsMuted,
 * so it comes once they are set. Speech is off already where
 * speech_mute is set. */
void syncSoundSettings(void)
{
    int newMusicVolume = cfg_music_volume;
    int newEffectsVolume = cfg_sfx_volume;

    _musicMuted = newMusicVolume == 0;
    if (newMusicVolume != 0) {
        _musicVolume = newMusicVolume;
    }
    /* Other games only have one SFX setting. */
    _effectsMuted = newEffectsVolume == 0;
    if (newEffectsVolume != 0) {
        _effectsVolume = newEffectsVolume;
    }
    _speechHeard = !cfg_speech_mute;
    _speechText = cfg_subtitles || !sys_has_speech() || !_speechHeard;

    snd_syncSoundSettings();
}

/* The engine into the settings, then to the sound playing */
void syncSoundSettingsIntern(void)
{
    cfg_speech_mute = !_speechHeard;
    cfg_music_volume = _musicMuted ? 0 : _musicVolume;
    cfg_sfx_volume = _effectsMuted ? 0 : _effectsVolume;

    snd_syncSoundSettings();
}

/* The version: the DOS CD's files in DATA\DOSCD, the Amiga's in
 * DATA\OCS, the CD demo's in DATA\DEMO (tools/convert.py puts each
 * there), or the CD's in DATA itself, where an earlier convert.py put
 * them. AMIGA (SIMON.CFG's amiga) takes the Amiga's where DATA has the
 * CD's too, and DEMO (its demo) the demo where DATA has either; the demo
 * is played where DATA has nothing else. The flags are those of
 * ScummVM's detection table, for its "Infocom CD" entry, its English
 * "OCS Floppy" one and its DOS "CD Demo" (which AGOS plays as the CD,
 * but for its saves' names); the Amiga's GF_CRUNCHED is not among them,
 * as convert.py unpacks the files, and names them as the DOS floppy's
 * are named. */
static bool useCD(void)
{
    if (!data_use("DOSCD", "SIMON.GME") && !data_use("", "SIMON.GME")) {
        return false;
    }
    _gameFeatures = GF_TALKIE;
    _gamePlatform = kPlatformDOS;
    _gameDemo = false;
    return true;
}

static bool useDemo(void)
{
    if (!data_use("DEMO", "SIMON.GME")) {
        return false;
    }
    _gameFeatures = GF_TALKIE;
    _gamePlatform = kPlatformDOS;
    _gameDemo = true;
    return true;
}

static bool useOCS(void)
{
    if (!data_use("OCS", "GAMEPC")) {
        return false;
    }
    _gameFeatures = GF_OLD_BUNDLE | GF_32COLOR | GF_PLANAR;
    _gamePlatform = kPlatformAmiga;
    _gameDemo = false;
    return true;
}

bool chooseVersion(bool amiga, bool demo)
{
    if (demo && useDemo()) {
        return true;
    }
    return (amiga ? useOCS() || useCD() : useCD() || useOCS()) || useDemo();
}

/* The game's files, as the detection table's entries name them (in
 * lower case there; tools/convert.py copies them in upper, and names
 * the Amiga's as the DOS floppy names its own), and the effects and
 * speech files Simon 1's settings name */
const char *getFileName(int type)
{
    switch (type) {
    case GAME_BASEFILE:
        return "GAMEPC";
    case GAME_ICONFILE:
        return "ICON.DAT";
    case GAME_GMEFILE:
        return (getFeatures() & GF_OLD_BUNDLE) ? NULL : "SIMON.GME";
    case GAME_STRFILE:
        return "STRIPPED.TXT";
    case GAME_TBLFILE:
        return "TBLLIST";
    case GAME_EFFECTSFILE:
        return "EFFECTS";
    case GAME_SPEECHFILE:
        return "SIMON";
    default:
        return NULL;
    }
}
