/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* stream.h: where stream.c finds the files (agos.h has its calls) */

#ifndef STREGONE_STREAM_H
#define STREGONE_STREAM_H

#include <stdbool.h>

/* each ends in its separator, or is empty for the current folder:
 * data_dir is the version's folder in DATA once data_use() has found
 * it, and DATA itself till then */
extern const char *data_dir;
extern const char *save_dir;

/* whether DATA's folder FOLDER ("" for DATA itself) has the file NAME;
 * if it has, that folder is data_dir from then on */
bool data_use(const char *folder, const char *name);

#endif /* STREGONE_STREAM_H */
