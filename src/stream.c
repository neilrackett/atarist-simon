/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * stream.c: ScummVM's read and write streams over files, as far as AGOS
 * uses them. The game's files are in a folder of DATA for each version,
 * DOSCD or OCS (data_use); save games are in the program's own. On the
 * host DATA is dist/DATA and save_dir tmp/saves, and a name is found
 * whatever its case, as a case-sensitive filesystem would otherwise
 * miss it.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "agos.h"
#include "stream.h"
#include "sys.h"

struct Stream {
    FILE *f;
    uint32 size;
    bool eos;
};

struct WStream {
    FILE *f;
    bool failed;
};

#ifdef __m68k__
#define DATA "DATA\\"
#define SEP "\\"
const char *save_dir = "";
#else
#define DATA "dist/DATA/"
#define SEP "/"
const char *save_dir = "tmp/saves/";
#endif

static char data_path[32] = DATA;
const char *data_dir = data_path;

static FILE *open_in(const char *dir, const char *name, const char *mode)
{
    char path[256];
    FILE *f;

    snprintf(path, sizeof(path), "%s%s", dir, name);
    f = fopen(path, mode);
#ifndef __m68k__
    if (f == NULL) {
        /* the same name in upper case, then lower */
        size_t n = strlen(dir), i;

        for (i = n; path[i]; i++) {
            path[i] = (char)toupper((unsigned char)path[i]);
        }
        f = fopen(path, mode);
        if (f == NULL) {
            for (i = n; path[i]; i++) {
                path[i] = (char)tolower((unsigned char)path[i]);
            }
            f = fopen(path, mode);
        }
    }
#endif
    return f;
}

bool data_use(const char *folder, const char *name)
{
    char dir[sizeof(data_path)];
    FILE *f;

    snprintf(dir, sizeof(dir), "%s%s%s", DATA, folder, folder[0] ? SEP : "");
    f = open_in(dir, name, "rb");
    if (f == NULL) {
        return false;
    }
    fclose(f);
    memcpy(data_path, dir, sizeof(data_path));
    return true;
}

static Stream *stream_from(FILE *f)
{
    Stream *s;
    long size;

    if (f == NULL) {
        return NULL;
    }
    s = (Stream *)calloc(1, sizeof(Stream));
    if (s == NULL) {
        fclose(f);
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    s->f = f;
    s->size = size < 0 ? 0 : (uint32)size;
    return s;
}

Stream *stream_open(const char *name)
{
    return stream_from(open_in(data_dir, name, "rb"));
}

Stream *stream_open_save(const char *name)
{
    return stream_from(open_in(save_dir, name, "rb"));
}

void stream_close(Stream *s)
{
    if (s != NULL) {
        fclose(s->f);
        free(s);
    }
}

/* a read of 4K or more blocks the engine for long enough that the
 * sound tops its own buffers up first */
#define LONG_READ 4096

uint32 stream_read(Stream *s, void *dst, uint32 n)
{
    size_t got;

    if (n >= LONG_READ) {
        sys_sound_fill();
    }
    got = fread(dst, 1, n, s->f);

    if (got < n) {
        s->eos = true;
    }
    return (uint32)got;
}

bool stream_seek(Stream *s, int32 offs, int whence)
{
    s->eos = false;
    return fseek(s->f, offs, whence) == 0;
}

uint32 stream_pos(Stream *s)
{
    return (uint32)ftell(s->f);
}

uint32 stream_size(Stream *s)
{
    return s->size;
}

bool stream_eos(Stream *s)
{
    return s->eos;
}

byte stream_readByte(Stream *s)
{
    int c = getc(s->f);

    if (c == EOF) {
        s->eos = true;
        return 0;
    }
    return (byte)c;
}

uint16 stream_readUint16BE(Stream *s)
{
    byte b[2] = { 0, 0 };

    stream_read(s, b, 2);
    return read_be16(b);
}

uint32 stream_readUint32BE(Stream *s)
{
    byte b[4] = { 0, 0, 0, 0 };

    stream_read(s, b, 4);
    return read_be32(b);
}

uint16 stream_readUint16LE(Stream *s)
{
    byte b[2] = { 0, 0 };

    stream_read(s, b, 2);
    return read_le16(b);
}

uint32 stream_readUint32LE(Stream *s)
{
    byte b[4] = { 0, 0, 0, 0 };

    stream_read(s, b, 4);
    return read_le32(b);
}

WStream *wstream_create_save(const char *name)
{
    char path[256];
    WStream *s;
    FILE *f;

    snprintf(path, sizeof(path), "%s%s", save_dir, name);
    f = fopen(path, "wb");
    if (f == NULL) {
        return NULL;
    }
    s = (WStream *)calloc(1, sizeof(WStream));
    if (s == NULL) {
        fclose(f);
        return NULL;
    }
    s->f = f;
    return s;
}

bool wstream_close(WStream *s)
{
    bool ok;

    if (s == NULL) {
        return false;
    }
    ok = !s->failed;
    if (fclose(s->f) != 0) {
        ok = false;
    }
    free(s);
    return ok;
}

void wstream_write(WStream *s, const void *src, uint32 n)
{
    if (fwrite(src, 1, n, s->f) != n) {
        s->failed = true;
    }
}

void wstream_writeByte(WStream *s, byte v)
{
    wstream_write(s, &v, 1);
}

void wstream_writeUint16BE(WStream *s, uint16 v)
{
    byte b[2];

    write_be16(b, v);
    wstream_write(s, b, 2);
}

void wstream_writeUint32BE(WStream *s, uint32 v)
{
    byte b[4];

    write_be32(b, v);
    wstream_write(s, b, 4);
}

bool save_exists(const char *name)
{
    FILE *f = open_in(save_dir, name, "rb");

    if (f == NULL) {
        return false;
    }
    fclose(f);
    return true;
}
