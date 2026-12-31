/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What is remembered between two uses, a file for each of the plugins. */
#ifndef TUNES_OPTIONS_H
#define TUNES_OPTIONS_H

#include "format.h"

#define MAX_FORMAT_OPTIONS 8

enum { REPEATS_NOTHING, REPEATS_SONG, REPEATS_FOLDER, REPEATS_COUNT };

struct options {
    uint32_t magic;
    uint8_t version;
    uint8_t repeat;             /* REPEATS_* */
    uint8_t shuffle;
    uint8_t values[MAX_FORMAT_OPTIONS];     /* the format's own */
    char last_path[MAX_PATH];
};

extern struct options options;

void options_load(const struct format *format);
/* Writes only what has changed */
void options_save(void);

#endif
