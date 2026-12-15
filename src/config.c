/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * config.c: SIMON.CFG, beside the program. A setting a line, as
 * `name = value`, with # for comments; a missing file or setting
 * leaves the default. What it says is in config.h, and the template,
 * SIMON.CFG.template, has each setting and its default.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"

/* the defaults, ScummVM's */
Config config = {
    .music_volume = 192,
    .sfx_volume = 192,
    .speech = 1,
    .modules = 1,
};

static char *trim(char *s)
{
    char *e;

    while (isspace((unsigned char)*s)) {
        s++;
    }
    e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) {
        e--;
    }
    *e = '\0';
    return s;
}

/* music's values, by name */
static const char *const music_names[] = { "auto", "ym", "midi", "mt32", NULL };

/* the settings: a name and where its number goes; a setting with names
 * takes one of them, and its number is the name's place */
static const struct {
    const char *name;
    long *value;
    const char *const *names;
} settings[] = {
    { "profile",      &config.profile,       NULL },
    { "trace",        &config.trace,         NULL },
    { "seed",         &config.seed,          NULL },
    { "music_volume", &config.music_volume,  NULL },
    { "sfx_volume",   &config.sfx_volume,    NULL },
    { "speech",       &config.speech,        NULL },
    { "subtitles",    &config.subtitles,     NULL },
    { "amiga",        &config.amiga,         NULL },
    { "demo",         &config.demo,          NULL },
    { "modules",      &config.modules,       NULL },
    { "music",        &config.music,         music_names },
};

int config_read(const char *path, char *bad, int badlen)
{
    char line[128];
    FILE *f = fopen(path, "r");
    int n = 0;
    size_t i;

    bad[0] = '\0';
    if (f == NULL) {
        return 0;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        char *hash = strchr(line, '#');
        char *eq, *name, *value;

        if (hash != NULL) {
            *hash = '\0';
        }
        eq = strchr(line, '=');
        if (eq == NULL) {
            if (trim(line)[0] != '\0' && bad[0] == '\0') {
                snprintf(bad, (size_t)badlen, "%s", trim(line));
            }
            continue;
        }
        *eq = '\0';
        name = trim(line);
        value = trim(eq + 1);
        for (i = 0; i < sizeof(settings) / sizeof(settings[0]); i++) {
            if (strcmp(name, settings[i].name) == 0) {
                const char *const *v = settings[i].names;

                if (v == NULL) {
                    *settings[i].value = strtol(value, NULL, 0);
                    n++;
                    break;
                }
                for (; *v != NULL && strcmp(*v, value) != 0; v++) {
                }
                if (*v != NULL) {
                    *settings[i].value = v - settings[i].names;
                    n++;
                } else if (bad[0] == '\0') {
                    snprintf(bad, (size_t)badlen, "%s = %s", name, value);
                }
                break;
            }
        }
        if (i == sizeof(settings) / sizeof(settings[0]) && bad[0] == '\0') {
            snprintf(bad, (size_t)badlen, "%s", name);
        }
    }
    fclose(f);
    return n;
}
