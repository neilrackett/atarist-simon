/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * sound.c: music, effects and speech, for Simon 1's DOS CD, and the
 * Amiga's music. From res_snd.cpp, with sound.cpp's Sound class and
 * midi.cpp's MidiPlayer as the snd_* calls, over the machine's (sys.h).
 *
 * The music is the GME's 35 GMF tracks, or the Amiga's tunes, each
 * converted to a file of its own and played by number on the YM2149.
 * The Amiga's floppy has no effects or speech. The effects are EFFECTS.VOC's
 * clips, converted, and played by number where the machine has DMA
 * sound. The speech is SIMON.VOC's, converted, and found through
 * SPEECH.IDX; it is played on every machine, heard where it can be and
 * otherwise timed, as ScummVM's mixer plays a muted voice: the English
 * CD's scripts wait for the speech to end.
 */

#include <stdio.h>
#include <stdlib.h>

#include "agos.h"
#include "sys.h"

/* MidiPlayer's _paused: the music held while the engine is paused */
static bool musicPaused;

/* --- AGOS's Sound class (sound.cpp) ---------------------------------- */

/* SPEECH.IDX (docs/data-format.md): a count, then ten bytes a clip,
 * its file, offset and length; opened at the first line and kept */
static Stream *speechIdx;
static uint16 speechCount;
static bool speechIdxTried;

/* a line's length where there is no SPEECH.IDX: two seconds */
#define SPEECH_UNKNOWN (2 * 12517)

void snd_playVoice(uint sound)
{
    byte rec[10];
    uint file = 0;
    uint32 offset = 0, length = SPEECH_UNKNOWN;

    sys_speech_stop();
    if (!speechIdxTried) {
        speechIdxTried = true;
        speechIdx = stream_open("SPEECH.IDX");
        if (speechIdx != NULL) {
            speechCount = stream_readUint16BE(speechIdx);
        } else {
            warning("No SPEECH.IDX: each line of speech is timed at two seconds");
        }
    }
    if (speechIdx != NULL) {
        if (sound >= speechCount
            || !stream_seek(speechIdx, (int32)(2 + sound * 10), SEEK_SET)
            || stream_read(speechIdx, rec, 10) != 10) {
            return;
        }
        file = rec[0];
        offset = read_be32(rec + 2);
        length = read_be32(rec + 6);
        if (length == 0) {
            return;
        }
    }
    /* speech off: ScummVM's mixer plays it at no volume; here it is
     * timed */
    sys_speech_play(file, offset, length, sys_has_speech() && _speechHeard);
}

void snd_playEffects(uint sound)
{
    /* the Amiga's floppy has no effects file: AGOS's _effects is NULL
     * there, and its zones have no sound files of their own either */
    if (!sys_has_samples() || !(getFeatures() & GF_TALKIE)) {
        return;
    }

    /* Simon 1 plays one effect at a time: a new one stops the last */
    sys_effect_stop();
    /* muted: ScummVM's mixer plays it at no volume; here it is not
     * played at all */
    if (_effectsMuted) {
        return;
    }
    sys_effect_play(sound);
}

/* Simon 2's background sounds: Simon 1 has none */
void snd_playAmbient(uint16 sound)
{
}

void snd_stopVoice(void)
{
    sys_speech_stop();
}

/* the mixer's channels, speech and effects; the music is not one */
void snd_stopAll(void)
{
    sys_speech_stop();
    if (sys_has_samples()) {
        sys_effect_stop();
    }
}

bool snd_isVoiceActive(void)
{
    return sys_speech_active();
}

bool snd_isSfxActive(void)
{
    return sys_has_samples() && sys_effect_active();
}

/* AGOS sets the playing effect's volume to 0; with no volume to set, a
 * muted effect is stopped */
void snd_effectsMute(bool mute)
{
    if (mute && sys_has_samples()) {
        sys_effect_stop();
    }
}

/* Simon 2's background sounds: Simon 1 has none */
void snd_ambientMute(bool mute)
{
}

void snd_ambientPause(bool b)
{
}

/* MidiPlayer::pause; music that is muted stays paused */
void snd_musicPause(bool b)
{
    if (musicPaused == b) {
        return;
    }
    musicPaused = b;
    sys_music_pause(musicPaused || _musicMuted);
}

/* MidiPlayer::syncSoundSettings, the music's volume (0-256) with it */
void snd_syncSoundSettings(void)
{
    sys_music_volume(_musicVolume);
    sys_music_pause(musicPaused || _musicMuted);
    snd_effectsMute(_effectsMuted);
}

/* Sound::stopSfx */
static void snd_stopSfx(void)
{
    if (sys_has_samples()) {
        sys_effect_stop();
    }
}

/* Sound::stopAllSfx: the effects (Simon 1 has no ambient ones) */
static void snd_stopAllSfx(void)
{
    if (sys_has_samples()) {
        sys_effect_stop();
    }
}

/* --- res_snd.cpp ----------------------------------------------------- */

/* AGOSEngine::loadVoice: SIMON.VOC's clips, not compressed */
static void loadVoice(uint speechId)
{
    snd_playVoice(speechId);
}

/* AGOSEngine_Simon1::playSpeech */
void playSpeech(uint16 speech_id, uint16 vgaSpriteId)
{
    if (speech_id == 9999) {
        if (_subtitles) {
            return;
        }
        if (!getBitFlag(14) && !getBitFlag(28)) {
            setBitFlag(14, true);
            _variableArray[100] = 15;
            animate(4, 1, 130, 0, 0, 0, false);
            waitForSync(130);
        }
        _skipVgaWait = true;
    } else {
        if (_subtitles && _scriptVar2) {
            animate(4, 2, 204, 0, 0, 0, false);
            waitForSync(204);
            stopAnimate(204);
        }
        if (vgaSpriteId < 100) {
            stopAnimate(201 + vgaSpriteId);
        }

        loadVoice(speech_id);

        if (vgaSpriteId < 100) {
            animate(4, 2, 201 + vgaSpriteId, 0, 0, 0, false);
        }
    }
}

void skipSpeech(void)
{
    snd_stopVoice();
    if (!getBitFlag(28)) {
        setBitFlag(14, true);
        _variableArray[100] = 15;
        animate(4, 1, 130, 0, 0, 0, false);
        waitForSync(130);
        stopAnimate(1);
    }
}

/* res_snd.cpp: the GMF tracks' sizes, from the original program */
static const uint16 simon1_gmf_size[35] = {
    8900, 12166, 2848, 3442, 4034, 4508, 7064, 9730, 6014, 4742,
    3138, 6570, 5384, 8909, 6457, 16321, 2742, 8968, 4804, 8442,
    7717, 9444, 5800, 1381, 5660, 6684, 2456, 4744, 2455, 1177,
    1232, 17256, 5103, 8794, 4884,
};
#define GMF_MAX 17256

/* the GMF track, where the machine plays the music as MIDI */
static uint8 *gmfData;

/* AGOSEngine_Simon1::playMusic, for the DOS CD and the Amiga */
void playMusic(uint16 music, uint16 track)
{
    stopMusic();

    if (getPlatform() != kPlatformAmiga && music == 35) {
        /* WORKAROUND: For a script bug in the CD versions
         * We skip this music resource, as it was replaced by
         * a sound effect, and the script was never updated. */
        return;
    }

    /* The Amiga's is its own tune (playModule): "%dtune", a ProTracker
     * module, which AGOS's player loops for ever. The DOS CD's is the
     * GMF track at _musicIndexBase + music in the GME, which AGOS loads
     * with its size from a list in the original program
     * (SIMON1_GMF_SIZE), after asking for a CD audio track from
     * ScummVM's Music Enhancement Project (there is none here), and
     * loops when the loop byte in its GMF header is 1
     * (MidiParser_GMF::loadMusic): it is 1 in all 35 of this game's.
     * Here each is converted for the YM2149 to a file of its own,
     * played by the same number, and looped; or, where the machine plays
     * it as MIDI (the OPL or the MIDI port), it is the track itself. */
    if (getPlatform() != kPlatformAmiga && music < 35 && sys_music_midi()) {
        if (gmfData == NULL) {
            gmfData = (uint8 *)malloc(GMF_MAX);
        }
        if (gmfData != NULL) {
            readGameFile(gmfData, _gameOffsetsPtr[_musicIndexBase + music],
                         simon1_gmf_size[music]);
            sys_music_play_gmf(music, gmfData, simon1_gmf_size[music]);
        }
    } else {
        sys_music_play(music, true);
    }
    if (musicPaused || _musicMuted) {
        sys_music_pause(true);
    }
}

void stopMusic(void)
{
    sys_music_stop();
}

/* res_snd.cpp's loadVGASoundFile is in res.c, where agos.h has it */

/* AGOSEngine::loadSound(sound, freq, flags): a raw sample from the
 * zone's own sound file. With none on the DOS CD, _curSfxFile is always
 * NULL here, so this returns at once; the machine could not play a raw
 * sample from memory if it were not. */
static void loadSound(uint16 sound, uint16 freq, uint16 flags)
{
    byte *dst;
    uint32 offs, size = 0;

    if (_curSfxFile == NULL) {
        return;
    }

    dst = _curSfxFile;
    while (read_be16(dst + 6) != sound) {
        size += 12;
        dst += 12;

        if (size > _curSfxFileSize) {
            error("loadSound: Reading beyond EOF (%u, %u)", (uint)size, (uint)_curSfxFileSize);
        }
    }

    size = read_be16(dst + 2);
    offs = read_be32(dst + 8);

    /* AGOS plays size bytes from dst + offs, unsigned at 8,000Hz
     * (Sound::playRawData), or queues them behind the playing effect
     * when flags is 2 */
    if (flags == 0) {
        snd_stopSfx();
    }
    warning("loadSound: raw sample %u (%u bytes at %u) not played", sound, (uint)size, (uint)offs);
}

/* AGOSEngine_Simon1::playMidiSfx: the floppy's AdLib effects. The CD
 * has no MIDI effects (MidiPlayer::hasMidiSfx), so it returns at once. */
static void playMidiSfx(uint16 sound)
{
}

void playSfx(uint16 sound, uint16 freq, uint16 flags, bool digitalOnly, bool midiOnly)
{
    if (_useDigitalSfx && !midiOnly) {
        loadSound(sound, freq, flags);
    } else if (!_useDigitalSfx && !digitalOnly) {
        playMidiSfx(sound);
    }
}

void stopAllSfx(void)
{
    snd_stopAllSfx();
    /* and the MIDI effects, which the CD does not have */
}
