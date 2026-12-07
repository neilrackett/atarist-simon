/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * agos.h: the engine's types, state and functions, for Simon the
 * Sorcerer's DOS CD talkie (ScummVM's GType_SIMON1 with GF_TALKIE) and
 * its Amiga floppy for the OCS (GF_OLD_BUNDLE, GF_32COLOR, GF_PLANAR
 * and GF_CRUNCHED, which tools/convert.py undoes).
 *
 * AGOS is one C++ class with a member for every piece of state and a
 * method for everything it does. Here each member is a global of the
 * same name and each method a function of the same name, taken from the
 * class Simon 1 uses for it (AGOSEngine_Simon1, then Waxworks, Elvira2,
 * Elvira1 and AGOSEngine), so that the C reads line for line against
 * ScummVM's. Default arguments are passed explicitly; references are
 * pointers. Nothing here is a structure of the game's own data: that is
 * read a byte at a time (read_be16 and its kind), never through a cast.
 *
 * The state is defined once, in state.c, which includes this file with
 * AGOS_DEFINE_STATE; everything else sees it as extern, zero until
 * initState() (agos.c) sets AGOS's starting values.
 */

#ifndef SIMON_AGOS_H
#define SIMON_AGOS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

/* --- basic types, as ScummVM names them ---------------------------- */

typedef uint8_t byte;
typedef uint8_t uint8;
typedef uint16_t uint16;
typedef uint32_t uint32;
typedef int8_t int8;
typedef int16_t int16;
typedef int32_t int32;
typedef unsigned int uint;

/* a long read or written where bytes are too: a pixel buffer four
 * pixels at a time (gfx.c) */
typedef uint32_t __attribute__((may_alias)) uint32_a;

#define ARRAYSIZE(x) ((int)(sizeof(x) / sizeof((x)[0])))
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
#define CHECK_BOUNDS(x, y) assert_bounds((uint)(x) < (uint)ARRAYSIZE(y), __FILE__, __LINE__)

typedef struct Point {
    int16 x, y;
} Point;

/* Common::Rect: right and bottom are exclusive */
typedef struct Rect {
    int16 top, left, bottom, right;
} Rect;

/* Graphics::Surface, byte a pixel */
typedef struct Surface {
    byte *pixels;
    uint16 w, h, pitch;
} Surface;

/* --- the game's data, a byte at a time ----------------------------- */

static inline uint16 read_be16(const void *p)
{
    const byte *b = (const byte *)p;
    return (uint16)((b[0] << 8) | b[1]);
}

static inline uint32 read_be32(const void *p)
{
    const byte *b = (const byte *)p;
    return ((uint32)b[0] << 24) | ((uint32)b[1] << 16) | ((uint32)b[2] << 8) | b[3];
}

static inline uint16 read_le16(const void *p)
{
    const byte *b = (const byte *)p;
    return (uint16)(b[0] | (b[1] << 8));
}

static inline uint32 read_le32(const void *p)
{
    const byte *b = (const byte *)p;
    return b[0] | ((uint32)b[1] << 8) | ((uint32)b[2] << 16) | ((uint32)b[3] << 24);
}

static inline void write_be16(void *p, uint16 v)
{
    byte *b = (byte *)p;
    b[0] = (byte)(v >> 8);
    b[1] = (byte)v;
}

static inline void write_be32(void *p, uint32 v)
{
    byte *b = (byte *)p;
    b[0] = (byte)(v >> 24);
    b[1] = (byte)(v >> 16);
    b[2] = (byte)(v >> 8);
    b[3] = (byte)v;
}

/* --- files (stream.c) ------------------------------------------------ */

/* Common::SeekableReadStream over a file in the DATA folder (the name
 * as the game gives it, found whatever its case on the host), and
 * Common::WriteStream over a save file in the program's folder. */
typedef struct Stream Stream;
typedef struct WStream WStream;

Stream *stream_open(const char *name);          /* NULL if there is none */
Stream *stream_open_save(const char *name);     /* a save game, or NULL */
void stream_close(Stream *s);
uint32 stream_read(Stream *s, void *dst, uint32 n);
bool stream_seek(Stream *s, int32 offs, int whence);   /* SEEK_SET, SEEK_CUR */
uint32 stream_pos(Stream *s);
uint32 stream_size(Stream *s);
bool stream_eos(Stream *s);
byte stream_readByte(Stream *s);
uint16 stream_readUint16BE(Stream *s);
uint32 stream_readUint32BE(Stream *s);
uint16 stream_readUint16LE(Stream *s);
uint32 stream_readUint32LE(Stream *s);

WStream *wstream_create_save(const char *name);
bool wstream_close(WStream *s);                /* false if a write failed */
void wstream_write(WStream *s, const void *src, uint32 n);
void wstream_writeByte(WStream *s, byte v);
void wstream_writeUint16BE(WStream *s, uint16 v);
void wstream_writeUint32BE(WStream *s, uint32 v);
bool save_exists(const char *name);

/* --- messages (sys_*.c) ---------------------------------------------- */

void error(const char *fmt, ...) __attribute__((noreturn, format(printf, 1, 2)));
void warning(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void assert_bounds(bool ok, const char *file, int line);

/* debug(level, ...) and debugC(channel, ...) are ScummVM's; only the
 * trace channels print, when SIMON.CFG or the host's -t asks */
enum {
    kDebugOpcode = 1,
    kDebugVGAOpcode,
    kDebugSubroutine,
    kDebugVGAScript,
    kDebugImageDump
};
extern uint trace_channels;                     /* a bit per channel */
#define debugChannelSet(c) (trace_channels & (1u << (c)))
void debugN(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#define debug(level, ...) ((void)0)
#define debugC(chan, ...) do { if (debugChannelSet(chan)) { debugN(__VA_ARGS__); debugN("\n"); } } while (0)

/* Common::RandomSource::getRandomNumber: 0 to max inclusive */
uint getRandomNumber(uint max);

/* --- the game's own structures (intern.h, vga.h) ------------------- */

enum ChildType {
    kRoomType = 1,
    kObjectType = 2,
    kPlayerType = 3,
    kSuperRoomType = 4,
    kContainerType = 7,
    kChainType = 8,
    kUserFlagType = 9,
    kInheritType = 255
};

/* Each child starts with Child's two fields, so a Child * casts to any
 * of them and back, as AGOS's C++ subclasses do */
#define CHILD_FIELDS struct Child *next; uint16 type

typedef struct Child {
    CHILD_FIELDS;
} Child;

typedef struct SubRoom {
    CHILD_FIELDS;
    uint16 subroutine_id;
    uint16 roomExitStates;
    uint16 roomExit[1];
    uint16 roomShort;
    uint16 roomLong;
    uint16 flags;
} SubRoom;

typedef struct SubSuperRoom {
    CHILD_FIELDS;
    uint16 subroutine_id;
    uint16 roomX;
    uint16 roomY;
    uint16 roomZ;
    uint16 roomExitStates[1];
} SubSuperRoom;

typedef struct SubObject {
    CHILD_FIELDS;
    uint16 objectName;
    uint16 objectSize;
    uint16 objectWeight;
    uint32 objectFlags;
    int16 objectFlagValue[1];
} SubObject;

typedef struct SubPlayer {
    CHILD_FIELDS;
    int16 userKey;
    int16 size;
    int16 weight;
    int16 strength;
    int16 flags;
    int16 level;
    int32 score;
} SubPlayer;

typedef struct SubContainer {
    CHILD_FIELDS;
    uint16 subroutine_id;
    uint16 volume;
    uint16 flags;
} SubContainer;

typedef struct SubChain {
    CHILD_FIELDS;
    uint16 subroutine_id;
    uint16 chChained;
} SubChain;

typedef struct SubUserFlag {
    CHILD_FIELDS;
    uint16 subroutine_id;
    uint16 userFlags[8];
    uint16 userItems[1];
} SubUserFlag;

typedef struct SubInherit {
    CHILD_FIELDS;
    uint16 subroutine_id;
    uint16 inMaster;
} SubInherit;

#define SubRoom_SIZE (sizeof(SubRoom) - sizeof(uint16))
#define SubSuperRoom_SIZE (sizeof(SubSuperRoom) - sizeof(uint16))
#define SubObject_SIZE (sizeof(SubObject) - sizeof(int16))

typedef struct RoomState {
    uint16 state;
    uint16 classFlags;
    uint16 roomExitStates;
} RoomState;

typedef struct Item {
    uint16 parent;
    uint16 child;
    uint16 next;
    int16 noun;
    int16 adjective;
    int16 state;
    uint16 classFlags;
    uint16 itemName;
    Child *children;
} Item;

typedef struct IconEntry {
    Item *item;
    uint16 boxCode;
} IconEntry;

typedef struct IconBlock {
    int16 line;
    Item *itemRef;
    IconEntry iconArray[64];
    int16 upArrow, downArrow;
    uint16 classMask;
} IconBlock;

/* the actual x of text is textColumn * 8 + textColumnOffset, its y
 * textRow * 8 */
typedef struct WindowBlock {
    byte mode;
    byte flags;
    int16 x, y;
    int16 width, height;
    int16 textColumn, textRow;
    int16 scrollY;
    uint16 textColumnOffset, textLength, textMaxLength;
    uint8 fillColor, textColor;
    IconBlock *iconPtr;
} WindowBlock;

enum {
    SUBROUTINE_LINE_SMALL_SIZE = 2,
    SUBROUTINE_LINE_BIG_SIZE = 8
};

/* Built by the engine in the tables heap (word-aligned there), not
 * read from the files as they are */
typedef struct Subroutine {
    uint16 id;                      /* subroutine ID */
    uint16 first;                   /* offset from the start to the first line */
    struct Subroutine *next;        /* next in the list */
} Subroutine;

typedef struct SubroutineLine {
    uint16 next;
    int16 verb;
    int16 noun1;
    int16 noun2;
} SubroutineLine;

typedef struct TimeEvent {
    uint32 time;
    uint16 subroutine_id;
    struct TimeEvent *next;
} TimeEvent;

enum BoxFlags {
    kBFTextBox        = 0x1,
    kBFBoxSelected    = 0x2,
    kBFNoTouchName    = 0x4,
    kBFInvertTouch    = 0x8,
    kBFDragBox        = 0x10,
    kBFBoxInUse       = 0x20,
    kBFBoxDead        = 0x40,
    kBFBoxItem        = 0x80
};

enum SubObjectFlags {
    kOFText           = 0x1,
    kOFSize           = 0x2,
    kOFWeight         = 0x4,
    kOFVolume         = 0x8,
    kOFIcon           = 0x10,
    kOFKeyColor1      = 0x20,
    kOFKeyColor2      = 0x40,
    kOFMenu           = 0x80,
    kOFNumber         = 0x100,
    kOFVoice          = 0x200
};

typedef struct TextLocation {
    int16 x, y, width;
} TextLocation;

typedef struct HitArea {
    uint16 x, y;
    uint16 width, height;
    uint16 flags;
    uint16 id;
    uint16 data;
    WindowBlock *window;
    Item *itemPtr;
    uint16 verb;
    uint16 priority;
} HitArea;

typedef struct VgaPointersEntry {
    byte *vgaFile1;
    byte *vgaFile1End;
    byte *vgaFile2;
    byte *vgaFile2End;
    byte *sfxFile;
    byte *sfxFileEnd;
} VgaPointersEntry;

typedef struct VgaSprite {
    uint16 id;
    int16 image;
    uint16 palette;
    int16 x, y;
    uint16 flags;
    uint16 priority;
    uint16 windowNum;
    uint16 zoneNum;
} VgaSprite;

typedef struct VgaSleepStruct {
    uint16 ident;
    const byte *codePtr;
    uint16 id;
    uint16 zoneNum;
} VgaSleepStruct;

typedef struct VgaTimerEntry {
    int16 delay;
    const byte *codePtr;
    uint16 id;
    uint16 zoneNum;
    uint8 type;
} VgaTimerEntry;

typedef struct AnimTable {
    const byte *srcPtr;
    int16 x;
    int16 y;
    uint16 width;
    uint16 height;
    uint16 windowNum;
    uint16 id;
    uint16 zoneNum;
} AnimTable;

enum EventType {
    ANIMATE_INT   = 1 << 1,
    ANIMATE_EVENT = 1 << 2,
    SCROLL_EVENT  = 1 << 3,
    PLAYER_DAMAGE_EVENT = 1 << 4,
    MONSTER_DAMAGE_EVENT = 1 << 5
};

enum DrawFlags {
    kDFFlip           = 0x1,
    kDFNonTrans       = 0x2,
    kDFSkipStoreBG    = 0x4,
    kDFCompressed     = 0x8,
    kDFCompressedFlip = 0x10,
    kDFMasked         = 0x20
};

typedef struct VC10_state {
    int16 image;
    uint16 flags;
    byte palette;
    byte paletteMod;
    int16 x, y;
    uint16 width, height;
    uint16 draw_width, draw_height;
    uint16 x_skip, y_skip;
    byte *surf2_addr;
    uint surf2_pitch;
    byte *surf_addr;
    uint surf_pitch;
    uint16 dl, dh;
    const byte *srcPtr;
    int8 depack_cont;
    byte depack_dest[480];
} VC10_state;

/* the actions AGOS's keymapper gives (agos.h's AGOSAction) */
typedef enum AGOSAction {
    kActionNone,
    kActionWalkForward,
    kActionTurnBack,
    kActionTurnLeft,
    kActionTurnRight,
    kActionMusicDown,
    kActionMusicUp,
    kActionExitCutscene,
    kActionToggleMusic,
    kActionToggleFastMode,
    kActionToggleSwitchCharacter,
    kActionToggleSubtitle,
    kActionToggleSpeech,
    kActionToggleHitboxName,
    kActionToggleSoundEffects,
    kActionToggleBackgroundSound,
    kActionToggleFightMode,
    kActionShowObjects,
    kActionTextSpeedFast,
    kActionTextSpeedMedium,
    kActionTextSpeedSlow,
    kActionSpeed_GTYPEPP,
    kActionKeyYes,
    kActionKeyNo,
    kActionPause
} AGOSAction;

/* Common::KeyState, as far as AGOS reads it */
typedef struct KeyState {
    uint16 keycode;         /* KEYCODE_* below, or the ASCII of a printable key */
    uint16 ascii;
    uint16 flags;           /* KBD_* */
} KeyState;

enum {
    KEYCODE_INVALID = 0,
    KEYCODE_BACKSPACE = 8,
    KEYCODE_TAB = 9,
    KEYCODE_RETURN = 13,
    KEYCODE_ESCAPE = 27,
    KEYCODE_SPACE = 32,
    KEYCODE_PLUS = 43,
    KEYCODE_MINUS = 45,
    KEYCODE_PERIOD = 46,
    KEYCODE_0 = 48,
    KEYCODE_9 = 57,
    KEYCODE_a = 97,
    KEYCODE_z = 122,
    KEYCODE_DELETE = 127,
    KEYCODE_KP_PLUS = 270,
    KEYCODE_KP_MINUS = 269,
    KEYCODE_UP = 273,
    KEYCODE_DOWN = 274,
    KEYCODE_RIGHT = 275,
    KEYCODE_LEFT = 276,
    KEYCODE_F1 = 282,
    KEYCODE_F10 = 291,
    KEYCODE_PAUSE = 19
};

enum {
    KBD_CTRL = 1,
    KBD_ALT = 2,
    KBD_SHIFT = 4
};

typedef void (*VgaOpcodeProc)(void);
typedef void (*OpcodeProc)(void);

/* --- the state ------------------------------------------------------- */

#ifdef AGOS_DEFINE_STATE
#define G
#else
#define G extern
#endif

/* the version (agos.c's chooseVersion, by the files in DATA): ScummVM's
 * features and platform, as AGOS tests them */
enum {
    GF_TALKIE = 1 << 0,
    GF_OLD_BUNDLE = 1 << 1,
    GF_32COLOR = 1 << 5,
    GF_PLANAR = 1 << 7
};
enum { kPlatformDOS, kPlatformAmiga };
G uint _gameFeatures;
G byte _gamePlatform;
G bool _gameDemo;                       /* ADGF_DEMO: the CD's demo */
#define getFeatures() _gameFeatures
#define getPlatform() _gamePlatform

/* opcodes */
G uint16 _numOpcodes, _opcode;
G VgaOpcodeProc _vga_opcode_table[100];
G uint8 _numVideoOpcodes;

G const byte *_vcPtr;               /* video code ptr */
G uint16 _vcGetOutOfCode;
G uint32 *_gameOffsetsPtr;

G uint8 _numMusic, _numSFX;
G uint16 _numSpeech;
G uint16 _numZone;
G uint8 _numBitArray1, _numBitArray2, _numBitArray3, _numItemStore;
G uint16 _numVars;
G uint8 _vgaBaseDelay, _vgaPeriod;
G uint16 _musicIndexBase;
G uint16 _soundIndexBase;
G uint16 _tableIndexBase;
G uint16 _textIndexBase;
G uint32 _itemMemSize;
G uint32 _tableMemSize;
G uint32 _vgaMemSize;

G AGOSAction _action;
G KeyState _keyPressed;

G Stream *_gameFile;
G byte *_strippedTxtMem;
G byte *_textMem;
G uint32 _textSize;
G uint32 _stringTabNum, _stringTabPos, _stringTabSize;
G byte **_stringTabPtr;

G Item **_itemArrayPtr;
G uint32 _itemArraySize;
G uint32 _itemArrayInited;
/* Common::Array<byte *> _itemHeap: the blocks allocateItem took */
G byte **_itemHeap;
G uint _itemHeapCount, _itemHeapCap;

G byte *_iconFilePtr;
G const byte *_codePtr;
G byte **_localStringtable;
G uint16 _stringIdLocalMin, _stringIdLocalMax;

G RoomState *_roomStates;
G uint16 _numRoomStates;

G byte *_menuBase;
G byte *_roomsList;
G byte *_roomsListPtr;

G byte *_xtblList;
G byte *_xtablesHeapPtrOrg;
G uint32 _xtablesHeapCurPosOrg;
G Subroutine *_xsubroutineListOrg;

G byte *_tblList;
G byte *_tablesHeapPtr, *_tablesHeapPtrOrg, *_tablesheapPtrNew;
G uint32 _tablesHeapSize, _tablesHeapCurPos, _tablesHeapCurPosOrg;
G uint32 _tablesHeapCurPosNew;
G Subroutine *_subroutineListOrg;
G Subroutine *_subroutineList;

G uint8 _recursionDepth;
G uint32 _lastVgaTick;
G uint16 _marks;

G bool _scanFlag;
G bool _scriptVar2;
G bool _runScriptReturn1;
G bool _runScriptCondition[40];
G int16 _runScriptReturn[40];
G bool _skipVgaWait;
G bool _noParentNotify;
G bool _beardLoaded;
G bool _litBoxFlag;
G bool _mortalFlag;
G uint16 _displayFlag;
G bool _syncFlag2;
G bool _inCallBack;
G bool _cepeFlag;
G bool _fastMode;
G bool _backFlag;

G bool _copyProtection;
G bool _pause;
G bool _speech;
G bool _subtitles;
/* Simon's: whether speech is heard where the machine has DMA sound
 * (_speech stays on, as the English CD's scripts wait for the speech),
 * and whether the text the game has for a line is printed with it,
 * which AGOS's _subtitles, off for the English CD, never does */
G bool _speechHeard;
G bool _speechText;
G bool _vgaVar9;
G int16 _chanceModifier;
G bool _restoreWindow6;
G int16 _scrollX, _scrollXMax;
G int16 _scrollY, _scrollYMax;
G int16 _scrollCount, _scrollFlag;
G uint16 _scrollWidth, _scrollHeight;
G const byte *_scrollImage;
G byte _boxStarHeight;

G SubroutineLine *_classLine;
G int16 _classMask, _classMode1, _classMode2;
G Item *_findNextPtr;
G Subroutine *_currentTable;
G SubroutineLine *_currentLine;

G uint8 _agosMenu;
G byte _textMenu[10];
G uint16 _currentRoom, _superRoomNumber;
G uint8 _wallOn;
G uint16 _hyperLink, _newLines;
G uint16 _interactY;

G int16 _scriptVerb, _scriptNoun1, _scriptNoun2;
G int16 _scriptAdj1, _scriptAdj2;

G uint16 _curWindow;
G WindowBlock *_inputWindow, *_textWindow;

G Item *_subjectItem, *_objectItem;
G Item *_currentPlayer;

G Item *_hitAreaObjectItem;
G HitArea *_lastHitArea;
G HitArea *_lastNameOn;
G HitArea *_lastHitArea3;
G Item *_hitAreaSubjectItem;
G HitArea *_currentBox, *_currentVerbBox, *_lastVerbOn;
G uint16 _currentBoxNum;
G uint16 _needHitAreaRecalc;
G uint16 _verbHitArea;
G uint16 _defaultVerb;
G bool _iOverflow;
G bool _nameLocked;

G bool _dragAccept;
G bool _dragEnd;
G bool _dragFlag;
G bool _dragMode;
G uint8 _dragCount;
G HitArea *_lastClickRem;

G uint16 _windowNum;

G int16 _printCharCurPos, _printCharMaxPos, _printCharPixelCount;
G uint16 _numLettersToPrint;

G uint8 _numTextBoxes;

G uint32 _lastMinute;
G uint32 _lastTime;
G uint32 _clockStopped, _gameStoppedClock;
G uint32 _timeStore;

G TimeEvent *_firstTimeStruct, *_pendingDeleteTimeEvent;

G bool _initMouse;
G Point _mouse;
G Point _mouseOld;

G byte *_mouseData;
G bool _animatePointer;
G byte _maxCursorWidth, _maxCursorHeight;
G byte _mouseAnim, _mouseAnimMax, _mouseCursor;
G byte _currentMouseAnim, _currentMouseCursor;
G byte _oldMouseAnimMax, _oldMouseCursor;
G uint16 _mouseHideCount;
G bool _mouseToggle;

G bool _leftButtonDown, _rightButtonDown;
G byte _leftButton, _leftButtonCount, _leftButtonOld;
G byte _oneClick;
G bool _clickOnly;
G bool _leftClick, _rightClick;
G bool _noRightClick;

G Item *_dummyItem1;
G Item *_dummyItem2;
G Item *_dummyItem3;

G volatile uint16 _videoLockOut;
G uint16 _scrollUpHitArea;
G uint16 _scrollDownHitArea;

G bool _fastFadeOutFlag;
G byte _paletteFlag;
G bool _bottomPalette;
G uint16 _fastFadeCount;
G volatile uint16 _fastFadeInFlag;

G bool _neverFade;

G uint16 _screenWidth, _screenHeight;
G uint16 _internalWidth, _internalHeight;

G uint16 _noOverWrite;
G bool _rejectBlock;

G bool _exitCutscene, _picture8600;

G uint16 _soundFileId;
G int16 _lastMusicPlayed;
G int16 _nextMusicToPlay;

G bool _showPreposition;
G bool _showMessageFlag;

G bool _newDirtyClip;
G bool _wiped;
G uint16 _copyScnFlag, _vgaSpriteChanged;

G byte *_block, *_blockEnd;
G byte *_vgaMemPtr, *_vgaMemEnd, *_vgaMemBase;
G byte *_vgaFrozenBase, *_vgaRealBase;
G byte *_zoneBuffers;

G byte *_curVgaFile1;
G byte *_curVgaFile2;

G uint16 _syncCount;

G uint16 _frameCount;

G uint16 _zoneNumber;
G uint16 _vgaWaitFor, _lastVgaWaitFor;
G uint16 _vgaCurSpriteId, _vgaCurZoneNum;

G int16 _baseY;

G VgaTimerEntry *_nextVgaTimerToProcess;

G uint8 _opcode177Var1, _opcode177Var2;
G uint8 _opcode178Var1, _opcode178Var2;

G Item *_objectArray[50];
G Item *_itemStore[50];

G uint16 _shortText[40];
G uint16 _shortTextX[40];
G uint16 _shortTextY[40];
G uint16 _longText[40];
G uint16 _longSound[40];

G uint16 _bitArray[128];
G uint16 _bitArrayTwo[16];
G uint16 _bitArrayThree[16];
G int16 *_variableArray;
G int16 *_variableArray2;
G int16 *_variableArrayPtr;

G WindowBlock *_dummyWindow;
G WindowBlock *_windowArray[80];

G byte _fcsData1[8];
G bool _fcsData2[8];

G TextLocation _textLocation1, _textLocation2, _textLocation3, _textLocation4;

G byte _awaitTwoByteToken;
G byte *_byteTokens;
G byte *_byteTokenStrings;
G byte *_twoByteTokens;
G byte *_twoByteTokenStrings;
G byte *_secondTwoByteTokenStrings;
G byte *_thirdTwoByteTokenStrings;
G byte _textBuffer[180];
G int _textCount;

G int _freeStringSlot;

G byte _stringReturnBuffer[2][180];

G HitArea _hitAreas[250];
G HitArea *_hitAreaList;

G AnimTable _screenAnim1[90];
G VgaPointersEntry _vgaBufferPointers[450];
G VgaSprite _vgaSprites[200];
G VgaSleepStruct _onStopTable[60];
G VgaSleepStruct _waitEndTable[60];
G VgaSleepStruct _waitSyncTable[60];

G const uint16 *_pathFindArray[100];

G uint8 _pathValues[400];
G uint16 _PVCount;
G uint16 _GPVCount;

G uint8 _pathValues1[400];
G uint16 _PVCount1;
G uint16 _GPVCount1;

G uint8 _currentPalette[768];
G uint8 _displayPalette[768];

G uint16 _videoWindows[128];

G uint8 _window3Flag;
G uint8 _window4Flag;
G uint8 _window6Flag;

G uint16 _moveXMin, _moveYMin;
G uint16 _moveXMax, _moveYMax;

G VgaTimerEntry _vgaTimerList[205];

G WindowBlock *_windowList;

G byte _lettersToPrintBuf[80];

G int _vgaTickCounter;

G bool _effectsMuted;
G bool _ambientMuted;
G bool _musicMuted;
G uint16 _musicVolume;
G uint16 _effectsVolume;
G bool _useDigitalSfx;

G bool _pendingWaitCommandDelay;

G uint8 _saveGameNameLen;
G uint16 _saveLoadRowCurPos;
G uint16 _numSaveGameRows;
G bool _saveDialogFlag;
G bool _saveOrLoad;
G bool _saveLoadEdit;

G byte _saveLoadType, _saveLoadSlot;
G char _saveLoadName[108];
G char _saveBuf[200];

G Surface *_backGroundBuf;
G Surface *_backBuf;
G Surface *_window4BackScn;
G Surface *_window6BackScn;

G const byte *_vc10BasePtrOld;

G byte *_curSfxFile;
G uint32 _curSfxFileSize;
G uint16 _sampleEnd, _sampleWait;

/* AGOSEngine_Waxworks's own */
G bool _boxCR;
G char _boxBuffer[310];
G char *_boxBufferPtr;
G int _boxLineCount;
G int _lineCounts[6];
G char *_linePtrs[6];

/* the opcode table (opcodes.c) */
G OpcodeProc _opcodesSimon1[256];

/* What _system was: the screen AGOS's getBackendSurface() locks (320 by
 * 200, a byte a pixel), and whether the engine has been asked to quit
 * (Engine::shouldQuit) */
G Surface _screenSurface;
G bool _quitRequested;

#undef G

/* --- functions ---------------------------------------------------- */

/* agos.c: the engine's start, settings and main loop */
void initState(void);                   /* AGOSEngine's constructor's values */
int agos_init(void);                    /* AGOSEngine::init: 0, or -1 having said why */
int agos_go(void);                      /* AGOSEngine::go */
bool chooseVersion(bool amiga, bool demo);         /* the CD's or the Amiga's, by
                                         * what DATA has; AMIGA prefers
                                         * the Amiga's where it has both */
void agos_quit(void);                   /* frees what init took */
void setupGame(void);
bool shouldQuit(void);
void syncSoundSettings(void);
uint32 getTime(void);
const char *getFileName(int type);      /* GAME_*FILE below */
enum { GAME_BASEFILE = 1, GAME_RESTFILE, GAME_TBLFILE, GAME_EFFECTSFILE,
       GAME_SPEECHFILE, GAME_GMEFILE, GAME_TEXTFILE, GAME_STATSFILE };
void pauseEngineIntern(bool pause);

/* res.c: GAMEPC, the GME, zones from it */
uint fileReadItemID(Stream *in);
int allocGamePcVars(Stream *in);
void createPlayer(void);
void allocateStringTable(int num);
void setupStringTable(byte *mem, int num);
void setupLocalStringTable(byte *mem, int num);
void readGamePcText(Stream *in);
void readItemChildren(Stream *in, Item *item, uint tmp);
void readItemFromGamePc(Stream *in, Item *item);
void loadGamePcFile(void);
void readGamePcFile(Stream *in);
void openGameFile(void);
void readGameFile(void *dst, uint32 offs, uint32 size);
bool decrunchFile(byte *src, byte *dst, uint32 size);
void loadVGABeardFile(uint16 id);
void loadVGAVideoFile(uint16 id, uint8 type, bool useError);
bool loadVGASoundFile(uint16 id, uint8 type);
void loadSimonVGAFile(uint16 id);
uint16 to16Wrapper(uint value);
uint16 readUint16Wrapper(const void *src);
uint32 readUint32Wrapper(const void *src);

/* subroutine.c: the tables and the subroutines in them */
Subroutine *getSubroutineByID(uint subroutineId);
void alignTableMem(void);
void *allocateTable(uint size);
void allocTablesHeap(void);
void endCutscene(void);
Stream *openTablesFile(const char *filename);
void closeTablesFile(Stream *in);
bool loadTablesIntoMem(uint16 subrId);
bool loadXTablesIntoMem(uint16 subrId);
Subroutine *createSubroutine(uint16 id);
SubroutineLine *createSubroutineLine(Subroutine *sub, int where);
void runSubroutine101(void);
int startSubroutine(Subroutine *sub);
int startSubroutineEx(Subroutine *sub);
bool checkIfToRunSubroutineLine(SubroutineLine *sl, Subroutine *sub);
void readSubroutineBlock(Stream *in);
void readSubroutine(Stream *in, Subroutine *sub);
void readSubroutineLine(Stream *in, SubroutineLine *sl, Subroutine *sub);
byte *readSingleOpcode(Stream *in, byte *ptr);

/* script.c: the interpreter (script.cpp) */
void setupOpcodes(void);
void executeOpcode(int opcode);
int runScript(void);
byte getByte(void);
int getNextWord(void);
uint getNextStringID(void);
uint getVarOrByte(void);
uint getVarOrWord(void);
uint getVarWrapper(void);
uint getNextVarContents(void);
uint readVariable(uint16 variable);
void writeNextVarContents(uint16 contents);
void writeVariable(uint16 variable, uint16 contents);
Item *getNextItemPtr(void);
Item *getNextItemPtrStrange(void);
uint getNextItemID(void);
void setScriptCondition(bool cond);
bool getScriptCondition(void);
void setScriptReturn(int ret);
int getScriptReturn(void);
bool getBitFlag(uint bit);
void setBitFlag(uint bit, bool value);
void addTimeEvent(int32 timeout, uint16 subroutineId);
void delTimeEvent(TimeEvent *te);
void invokeTimeEvent(TimeEvent *te);
bool kickoffTimeEvents(void);
void killAllTimers(void);
void stopAnimate(uint16 a);
void sendSync(uint a);
void waitForSync(uint a);
void scriptMouseOff(void);
void freezeBottom(void);
void unfreezeBottom(void);
void waitForMark(uint i);
void synchChain(Item *i);
void lobjFunc(Item *i, const char *f);
void waitForInput(void);

/* opcodes.c: Simon 1's opcodes, from script.cpp, script_e1.cpp,
 * script_e2.cpp, script_ww.cpp and script_s1.cpp */
void o_invalid(void); void o_at(void); void o_notAt(void); void o_carried(void);
void o_notCarried(void); void o_isAt(void); void o_zero(void); void o_notZero(void);
void o_eq(void); void o_notEq(void); void o_gt(void); void o_lt(void); void o_eqf(void);
void o_notEqf(void); void o_ltf(void); void o_gtf(void); void o_chance(void);
void o_isRoom(void); void o_isObject(void); void o_state(void); void o_oflag(void);
void o_destroy(void); void o_place(void); void o_copyff(void); void o_clear(void);
void o_let(void); void o_add(void); void o_sub(void); void o_addf(void); void o_subf(void);
void o_mul(void); void o_div(void); void o_mulf(void); void o_divf(void); void o_mod(void);
void o_modf(void); void o_random(void); void o_goto(void); void o_oset(void);
void o_oclear(void); void o_putBy(void); void o_inc(void); void o_dec(void);
void o_setState(void); void o_print(void); void o_message(void); void o_msg(void);
void o_end(void); void o_done(void); void o_process(void); void o_when(void);
void o_if1(void); void o_if2(void); void o_isCalled(void); void o_is(void);
void o_debug(void); void o_comment(void); void o_haltAnimation(void);
void o_restartAnimation(void); void o_getParent(void); void o_getNext(void);
void o_getChildren(void); void o_picture(void); void o_loadZone(void);
void o_killAnimate(void); void o_defWindow(void); void o_window(void); void o_cls(void);
void o_closeWindow(void); void o_addBox(void); void o_delBox(void);
void o_enableBox(void); void o_disableBox(void); void o_moveBox(void);
void o_doIcons(void); void o_isClass(void); void o_setClass(void);
void o_unsetClass(void); void o_waitSync(void); void o_sync(void); void o_defObj(void);
void o_here(void); void o_doClassIcons(void); void o_playTune(void);
void o_setAdjNoun(void); void o_saveUserGame(void); void o_loadUserGame(void);
void o_copysf(void); void o_restoreIcons(void); void o_freezeZones(void);
void o_placeNoIcons(void); void o_clearTimers(void); void o_setDollar(void);
void o_isBox(void);
void oe1_rescan(void); void oe1_stopAnimate(void);
void oe2_doTable(void); void oe2_storeItem(void); void oe2_getItem(void);
void oe2_bSet(void); void oe2_bClear(void); void oe2_bZero(void); void oe2_bNotZero(void);
void oe2_getOValue(void); void oe2_setOValue(void); void oe2_ink(void);
void oe2_getDollar2(void); void oe2_isAdjNoun(void); void oe2_b2Set(void);
void oe2_b2Clear(void); void oe2_b2Zero(void); void oe2_b2NotZero(void);
void oww_addTextBox(void); void oww_setShortText(void); void oww_setLongText(void);
void oww_printLongText(void); void oww_lockZones(void); void oww_unlockZones(void);
void os1_animate(void); void os1_pauseGame(void); void os1_screenTextBox(void);
void os1_screenTextMsg(void); void os1_playEffect(void); void os1_screenTextPObj(void);
void os1_getPathPosn(void); void os1_scnTxtLongText(void); void os1_mouseOn(void);
void os1_mouseOff(void); void os1_loadBeard(void); void os1_unloadBeard(void);
void os1_unloadZone(void); void os1_loadStrings(void); void os1_unfreezeZones(void);
void os1_specialFade(void);

/* items.c: items, rooms, containers (items.cpp, rooms.cpp, contain.cpp) */
void *allocateItem(uint size);
void allocItemHeap(void);
Child *findChildOfType(Item *i, uint child);
Child *allocateChildBlock(Item *i, uint type, uint size);
int getUserFlag(Item *item, int a);
int getUserFlag1(Item *item, int a);
int getUserItem(Item *item, int n);
void setUserFlag(Item *item, int a, int b);
void setUserItem(Item *item, int n, int m);
Item *derefItem(uint item);
uint itemPtrToID(Item *id);
Item *me(void);
Item *actor(void);
Item *findInByClass(Item *i, int16 m);
Item *nextInByClass(Item *i, int16 m);
Item *findMaster(int16 a, int16 n);
Item *nextMaster(Item *item, int16 a, int16 n);
int wordMatch(Item *item, int16 a, int16 n);
bool isRoom(Item *item);
bool isObject(Item *item);
bool isPlayer(Item *item);
void itemChildrenChanged(Item *item);
void unlinkItem(Item *item);
void linkItem(Item *item, Item *parent);
void setItemParent(Item *item, Item *parent);
void setItemState(Item *item, int value);
uint getOffsetOfChild2Param(SubObject *child, uint prop);
uint16 getBackExit(int n);
uint16 getDoorState(Item *item, uint16 d);
uint16 getExitOf(Item *item, uint16 d);
void changeDoorState(SubRoom *r, uint16 d, uint16 n);
void setDoorState(Item *i, uint16 d, uint16 n);
Item *getDoorOf(Item *item, uint16 d);
void moveDirn(Item *i, uint x);
int canPlace(Item *x, Item *y);
int contains(Item *a, Item *b);
int sizeContents(Item *x);
int sizeOfRec(Item *o, int d);
int sizeRec(Item *x, int d);
int weighUp(Item *x);
int weightRec(Item *x, int d);
int weightOf(Item *x);
void xPlace(Item *x, Item *y);
bool loadRoomItems(uint16 item);
int changeExitStates(SubSuperRoom *sr, int n, int d, uint16 s);
uint16 getExitState(Item *item, uint16 x, uint16 d);
void setExitState(Item *i, uint16 n, uint16 d, uint16 s);
void setSRExit(Item *i, int n, int d, uint16 s);
bool ifObjectHere(uint16 val);
bool ifObjectAt(uint16 a, uint16 b);
bool ifObjectState(uint16 a, int16 b);
bool hasIcon(Item *item);
uint itemGetIconNumber(Item *item);

/* string.c: text, strings and speech text (string.cpp) */
void uncompressText(byte *ptr);
byte *uncompressToken(byte a, byte *ptr);
void showMessageFormat(const char *s, ...) __attribute__((format(printf, 1, 2)));
const byte *getStringPtrByID(uint16 stringId, bool upperCase);
const byte *getLocalStringByID(uint16 stringId);
void loadTextIntoMem(uint16 stringId);
uint loadTextFile(const char *filename, byte *dst);
uint loadTextFile_gme(const char *filename, byte *dst);
TextLocation *getTextLocation(uint a);
const char *getPixelLength(const char *string, uint16 maxWidth, uint16 *pixels);
bool printNameOf(Item *item, uint x, uint y);
bool printTextOf(uint a, uint x, uint y);
void printVerbOf(uint hitarea_id);
void showActionString(const byte *string);
void printScreenText(uint vgaSpriteId, uint color, const char *stringPtr, int16 x, int16 y, int16 width);
void renderString(uint vgaSpriteId, uint color, uint width, uint height, const char *txt);
void renderStringAmiga(uint vgaSpriteId, uint color, uint width, uint height, const char *txt);
void justifyStart(void);
void justifyOutPut(byte chr);
void boxTextMessage(const char *x);
void boxTextMsg(const char *x);
void printBox(void);
uint16 getBoxSize(void);
uint16 checkFit(char *Ptr, int width, int lines);

/* zones.c: the zone pool (zones.cpp) */
void loadZone(uint16 zoneNum, bool useError);
byte *allocBlock(uint32 size);
void checkNoOverWrite(void);
void checkRunningAnims(void);
void checkAnims(uint a);
void checkZonePtrs(void);
void setZoneBuffers(void);

/* vga.c: the VGA interpreter (vga.cpp, vga_s1.cpp, vga_ww.cpp,
 * vga_e2.cpp) and the timer events */
void setupVideoOpcodes(VgaOpcodeProc *op);
void runVgaScript(void);
bool ifObjectHere(uint16 val);
int vcReadVarOrWord(void);
uint vcReadNextWord(bool forceLERead);
uint vcReadNextByte(void);
uint vcReadVar(uint var);
void vcWriteVar(uint var, int16 value);
void vcSkipNextInstruction(void);
void vcStopAnimation(uint16 zone, uint16 sprite);
VgaSprite *findCurSprite(void);
bool isSpriteLoaded(uint16 id, uint16 zoneNum);
void checkOnStopTable(void);
void checkWaitEndTable(void);
bool isVgaQueueEmpty(void);
void haltAnimation(void);
void restartAnimation(void);
void addVgaEvent(uint16 num, uint8 type, const byte *codePtr, uint16 curSprite, uint16 curZoneNum);
void deleteVgaEvent(VgaTimerEntry *vte);
void processVgaEvents(void);
void animateEvent(const byte *codePtr, uint16 curZoneNum, uint16 curSprite);
void scrollEvent(void);
void clearVideoWindow(uint16 windowNum, uint16 color);
void clearVideoBackGround(uint16 windowNum, uint16 color);
void setPaletteSlot(uint16 srcOffs, uint8 dstOffs);
void fullFade(void);
void vc1_fadeOut(void); void vc2_call(void); void vc3_loadSprite(void); void vc4_fadeIn(void);
void vc5_ifEqual(void); void vc6_ifObjectHere(void); void vc7_ifObjectNotHere(void);
void vc8_ifObjectIsAt(void); void vc9_ifObjectStateIs(void); void vc10_draw(void);
void vc11_clearPathFinder(void); void vc12_delay(void); void vc13_addToSpriteX(void);
void vc14_addToSpriteY(void); void vc15_sync(void); void vc16_waitSync(void);
void vc17_setPathfinderItem(void); void vc18_jump(void); void vc19_loop(void);
void vc20_setRepeat(void); void vc21_endRepeat(void); void vc22_setPalette(void);
void vc23_setPriority(void); void vc24_setSpriteXY(void); void vc25_halt_sprite(void);
void vc26_setSubWindow(void); void vc27_resetSprite(void); void vc28_playSFX(void);
void vc29_stopAllSounds(void); void vc30_setFrameRate(void); void vc31_setWindow(void);
void vc32_copyVar(void); void vc33_setMouseOn(void); void vc34_setMouseOff(void);
void vc35_clearWindow(void); void vc36_setWindowImage(void); void vc37_addToSpriteY(void);
void vc38_ifVarNotZero(void); void vc39_setVar(void); void vc40_scrollRight(void);
void vc41_scrollLeft(void); void vc42_delayIfNotEQ(void); void vc43_ifBitSet(void);
void vc44_ifBitClear(void); void vc45_setWindowPalette(void); void vc46_setPaletteSlot1(void);
void vc47_setPaletteSlot2(void); void vc48_setPathFinder(void); void vc49_setBit(void);
void vc50_clearBit(void); void vc51_enableBox(void); void vc52_playSound(void);
void vc53_dissolveIn(void); void vc54_dissolveOut(void); void vc55_moveBox(void);
void vc56_fullScreen(void); void vc57_blackPalette(void); void vc58_checkCodeWheel(void);
void vc59_ifSpeech(void); void vc60_stopAnimation(void); void vc61_setMaskImage(void);
void vc62_fastFadeOut(void); void vc63_fastFadeIn(void);
void vc36_pause(void); void vc39_volume(void); void vc44_enableBox(void);
void vc45_disableBox(void); void vc46_maxBox(void); void vc48_specialEffect(void);
void vc50_setBox(void); void vc55_scanFlag(void); void vc17_waitEnd(void);
void vc32_saveScreen(void); void vc37_pokePalette(void); void vc48_setPaletteSlot3(void);
void vc58_changePriority(void); void vc59_ifEGA(void); void vc61(void);
void vc45_setSpriteX(void); void vc46_setSpriteY(void); void vc47_addToVar(void);

/* gfx.c, draw.c: drawing (gfx.cpp, draw.cpp) */
byte *vc10_depackColumn(VC10_state *vs);
void vc10_skip_cols(VC10_state *vs);
byte *vc10_uncompressFlip(const byte *src, uint16 w, uint16 h);
byte *vc10_flip(const byte *src, uint16 w, uint16 h);
void decodeColumn(byte *dst, const byte *src, uint16 height, uint16 pitch);
void decodeRow(byte *dst, const byte *src, uint16 width, uint16 pitch);
bool drawImage_clip(VC10_state *state);
void drawImage_init(int16 image, uint16 palette, int16 x, int16 y, uint16 flags);
/* the Amiga's converted pictures whose planes are from FROM up to TO,
 * forgotten: they are changing, or their memory is taken (gfx.c) */
void amigaCacheForget(const byte *from, const byte *to);
/* the colours sprite VSP shows, a bit each from *BASE (gfx.c) */
uint32 spriteColours(const VgaSprite *vsp, uint *base);
void drawImage(VC10_state *state);
void drawMaskedImage(VC10_state *state);
void draw32ColorImage(VC10_state *state);
void drawBackGroundImage(VC10_state *state);
void drawVertImage(VC10_state *state);
void drawVertImageCompressed(VC10_state *state);
void drawVertImageUncompressed(VC10_state *state);
void setMoveRect(uint16 x, uint16 y, uint16 width, uint16 height);
void horizontalScroll(VC10_state *state);
void verticalScroll(VC10_state *state);
Surface *getBackendSurface(void);
void updateBackendSurface(const Rect *area);    /* the area written; NULL is all */
void noteWindow4(int x1, int y1, int x2, int y2);  /* draw.c: may differ from the screen */
void paletteFadeOut(byte *palPtr, uint num, uint size);
void animate(uint16 windowNum, uint16 zoneNum, uint16 vgaSpriteId, int16 x, int16 y, uint16 palette, bool vgaScript);
void setImage(uint16 vgaSpriteId, bool vgaScript);
void setWindowImageEx(uint16 mode, uint16 vgaSpriteId);
void setWindowImage(uint16 mode, uint16 vgaSpriteId, bool specialCase);
void drawEdging(void);
byte *getBackBuf(void);
byte *getBackGround(void);
void animateSprites(void);
void spriteBonus(byte *bonus);      /* draw.c: the sprites' 256, for an ST's 16 */
void dirtyClips(void);
void dirtyClipCheck(int16 x, int16 y, int16 w, int16 h);
void dirtyBackGround(void);
void restoreBackGround(void);
void saveBackGround(VgaSprite *vsp);
void displayBoxStars(void);
void scrollScreen(void);
void clearSurfaces(void);
void fillBackFromBackGround(uint16 height, uint16 width);
void fillBackFromFront(void);
void fillBackGroundFromBack(void);
void fillBackGroundFromFront(void);
void displayScreen(void);
void fastFadeIn(void);
void slowFadeIn(void);
void palLoad(byte *pal, const byte *vga1, int a, int b);

/* window.c, charset.c: windows and their text (window.cpp, charset.cpp) */
WindowBlock *openWindow(uint x, uint y, uint w, uint h, uint flags, uint fillColor, uint textColor);
void changeWindow(uint a);
void closeWindow(uint a);
void clearWindow(WindowBlock *window);
void colorWindow(WindowBlock *window);
void colorBlock(WindowBlock *window, uint16 x, uint16 y, uint16 w, uint16 h);
void resetWindow(WindowBlock *window);
uint getWindowNum(WindowBlock *window);
void restoreWindow(WindowBlock *window);
void restoreBlock(uint16 left, uint16 top, uint16 right, uint16 bottom);
void setTextColor(uint color);
void sendWindow(uint a);
void waitWindow(WindowBlock *window);
void writeChar(WindowBlock *window, int x, int y, int offs, int val);
void openTextWindow(void);
void windowPutChar(WindowBlock *window, byte c, byte b);
void windowNewLine(WindowBlock *window);
void windowScroll(WindowBlock *window);
void windowDrawChar(WindowBlock *window, uint x, uint y, byte chr);
void doOutput(const byte *src, uint len);
void clsCheck(WindowBlock *window);

/* icons.c, verb.c: the interface (icons.cpp, verb.cpp) */
void loadIconFile(void);
void loadIconData(void);
void drawIcon(WindowBlock *window, uint icon, uint x, uint y);
void drawIconArray(uint i, Item *itemPtr, int line, int classMask);
uint setupIconHitArea(WindowBlock *window, uint num, uint x, uint y, Item *itemPtr);
void addArrows(WindowBlock *window, uint8 num);
void removeArrows(WindowBlock *window, uint num);
void removeIconArray(uint num);
void tidyIconArray(uint i);
void drawArrow(uint16 x, uint16 y, int8 dir);
void clearName(void);
void printVerbOf(uint hitarea_id);
HitArea *findBox(uint hitarea_id);
HitArea *findEmptyHitArea(void);
void freeBox(uint index);
void enableBox(uint hitarea);
void disableBox(uint hitarea);
void moveBox(uint hitarea, int x, int y);
bool isBoxDead(uint hitarea);
void undefineBox(uint hitarea);
void defineBox(int id, int x, int y, int width, int height, int flags, int verb, Item *itemPtr);
void resetVerbs(void);
void setVerb(HitArea *ha);
void hitarea_leave(HitArea *ha, bool state);
void leaveHitAreaById(uint hitarea_id);
uint setVerbText(HitArea *ha);
void handleVerbClicked(uint verb);
void displayName(HitArea *ha);
void resetNameWindow(void);
void invertBox(HitArea *ha, byte a, byte b, byte c, byte d);
void boxController(uint x, uint y, uint mode);
void inventoryUp(WindowBlock *window);
void inventoryDown(WindowBlock *window);
void hitarea_stuff_helper(void);
void hitarea_stuff_helper_2(void);
void permitInput(void);

/* cursor.c, input.c, event.c: the mouse, keys and time (cursor.cpp,
 * input.cpp, event.cpp) */
void initMouse(void);
void handleMouseMoved(void);
void drawMousePointer(void);
void mouseOff(void);
void mouseOn(void);
void handleMouseWheelUp(void);
void handleMouseWheelDown(void);
bool processSpecialKeys(void);
void delay(uint delay);
void pause(void);
void timerProc(void);
uint confirmYesOrNo(uint16 x, uint16 y);
uint continueOrQuit(void);

/* saveload.c */
int countSaveGames(void);
const char *genSaveName(int slot);              /* a static buffer */
void quickLoadOrSave(void);
void listSaveGames(void);
bool confirmOverWrite(WindowBlock *window);
int16 matchSaveGame(const char *name, uint16 max);
void userGame(bool load);
int userGameGetKey(bool *b, uint maxChar);
void disableFileBoxes(void);
void userGameBackSpace(WindowBlock *window, int x, byte b);
void fileError(WindowBlock *window, bool saveError);
bool loadGame(const char *filename, bool restartMode);
bool saveGame(uint slot, const char *caption);

/* sound.c: music, effects and speech (res_snd.cpp, sound.cpp) */
void playSpeech(uint16 speechId, uint16 vgaSpriteId);
void skipSpeech(void);
void playMusic(uint16 music, uint16 track);
void stopMusic(void);
void playSfx(uint16 sound, uint16 freq, uint16 flags, bool digitalOnly, bool midiOnly);
void stopAllSfx(void);
/* AGOS's Sound class */
void snd_playVoice(uint sound);
void snd_playEffects(uint sound);
void snd_playAmbient(uint16 sound);
void snd_stopVoice(void);
void snd_stopAll(void);
bool snd_isVoiceActive(void);
bool snd_isSfxActive(void);
void snd_effectsMute(bool mute);
void snd_ambientMute(bool mute);
void snd_ambientPause(bool b);
void snd_musicPause(bool b);

/* debug.c: the trace, in ScummVM's own format */
void dumpSubroutine(Subroutine *sub);
void dumpSubroutineLine(SubroutineLine *sl, Subroutine *sub);
const byte *dumpOpcode(const byte *p);
void dumpVideoScript(const byte *src, bool singeOpcode);

/* --- shared beyond their own files ------------------------------- */

/* the file types after GAME_STATSFILE that getFileName() answers.
 * Simon 1's CD has an icon file and STRIPPED.TXT, and no menu, xtable
 * or room list files. */
enum {
    GAME_ICONFILE = GAME_STATSFILE + 1,
    GAME_STRFILE,
    GAME_MENUFILE,
    GAME_XTBLFILE,
    GAME_RMSLFILE
};

/* AGOS's (HitArea *) -1 in _lastHitArea3: a click where there is no
 * box */
#define HITAREA_NONE ((HitArea *)(intptr_t)-1)

/* agos.c */
void setRandomSeed(uint32 seed);        /* RandomSource::setSeed */
void syncSoundSettingsIntern(void);

/* event.c: where the last mouse event put the mouse
 * (EventManager::getMousePos), which handleMouseMoved() takes */
Point getMousePos(void);
/* the keymapper's Simon 1 keys on or off (off while a name is typed) */
void setGameKeymapEnabled(bool enabled);

/* input.c: the object of a verb, for oe2_getDollar2 */
void setup_cond_c_helper(void);

/* vga.c: AGOSEngine::setupVgaOpcodes, which clears _vga_opcode_table
 * and fills it with Simon 1's table (init calls it) */
void setupVgaOpcodes(void);

/* debug.c */
void dumpAllSubroutines(void);
void dumpAllVgaScriptFiles(void);
void dumpVgaFile(const byte *vga);
void dumpVgaScript(const byte *ptr, uint16 res, uint16 id);
void dumpVgaScriptAlways(const byte *ptr, uint16 res, uint16 id);

/* sound.c: what ScummVM's volumes do to the sound already playing
 * (Engine::syncSoundSettings and MidiPlayer::syncSoundSettings), to be
 * called once _musicMuted or _effectsMuted has changed. The YM2149 has
 * no volume to turn down, so muted music is paused until it is unmuted;
 * a muted effect is stopped. */
void snd_syncSoundSettings(void);

/* fontdata.c: Simon 1's English window font (charset-fontdata.cpp's
 * english_simonFont), 8 bytes a character from ' ' */
extern const byte english_simonFont[];
/* and the Amiga's speech font, 41 bytes a character from '!' */
extern const byte english_simon1AGAFontData[];

/* vga.h's VgaFile1Header_Common, ImageHeader_Simon and
 * AnimationHeader_Simon: the offsets of their big-endian words */
enum {
    VGA1_IMAGE_COUNT = 2,
    VGA1_ANIMATION_COUNT = 6,
    VGA1_IMAGE_TABLE = 10,
    VGA1_ANIMATION_TABLE = 14,

    IMAGE_HEADER_ID = 0,
    IMAGE_HEADER_COLOR = 2,
    IMAGE_HEADER_SCRIPT = 6,
    IMAGE_HEADER_SIZE = 8,

    ANIMATION_HEADER_ID = 0,
    ANIMATION_HEADER_SCRIPT = 4,
    ANIMATION_HEADER_SIZE = 6
};

/* Common::Rect(x1, y1, x2, y2): right and bottom exclusive */
static inline Rect makeRect(int left, int top, int right, int bottom)
{
    Rect r;

    r.top = (int16)top;
    r.left = (int16)left;
    r.bottom = (int16)bottom;
    r.right = (int16)right;
    return r;
}

/* a * b, both 16-bit, as one mulu.w. gcc 4.6 finds the instruction
 * for (uint16)a * (uint16)b only where it can still see both operands
 * are 16-bit; past a join of two branches it calls __mulsi3, about 350
 * cycles against 40 (STDL's stdl_math.h has the measurements). */
static inline uint32 mulu16(uint16 a, uint16 b)
{
#ifdef __m68k__
    uint32 r = a;

    __asm__("mulu.w %1,%0" : "+d"(r) : "dmi"(b));
    return r;
#else
    return (uint32)a * b;
#endif
}

/* Graphics::Surface::getBasePtr, a byte a pixel */
static inline byte *surfaceBasePtr(const Surface *s, uint x, uint y)
{
    return s->pixels + mulu16((uint16)y, (uint16)s->pitch) + x;
}

/* VC10_state's constructor zeroes it all. depack_dest is left out:
 * vc10_depackColumn always fills a column of it before it is read. */
static inline void VC10_state_clear(VC10_state *s)
{
    memset(s, 0, offsetof(VC10_state, depack_dest));
}

#endif /* SIMON_AGOS_H */
