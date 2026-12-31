/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What fills the card: counted by going through it in small steps. */
#ifndef PLAYERINFO_USAGE_H
#define PLAYERINFO_USAGE_H

#include "plugin.h"

enum usage_kind {
    KIND_MUSIC, KIND_PICTURES, KIND_THEMES, KIND_FONTS, KIND_ROCKBOX,
    KIND_OTHER, KIND_COUNT
};
const char *usage_kind_name(enum usage_kind kind);

enum music_format {
    FORMAT_MP3, FORMAT_FLAC, FORMAT_VORBIS, FORMAT_OPUS, FORMAT_AAC,
    FORMAT_WMA, FORMAT_WAV, FORMAT_REST, FORMAT_COUNT
};
const char *music_format_name(enum music_format format);

struct usage_amount { uint32_t files; uint64_t bytes; };

#define LARGEST_COUNT      12
#define LARGEST_NAMES_SIZE 600

/* The largest folders in a folder, largest first. The names share one piece
 * of memory; when it is full the smallest folder goes. */
struct largest {
    int count, names_used;
    struct largest_folder {
        struct usage_amount amount;
        int name;               /* see largest_name() */
    } folders[LARGEST_COUNT];
    char names[LARGEST_NAMES_SIZE];
};
const char *largest_name(const struct largest *largest, int index);

struct folder_usage {
    struct usage_amount all;
    struct usage_amount here;   /* files in it, not in folders in it */
    struct largest largest;
};

struct usage {
    struct folder_usage root;
    struct usage_amount kinds[KIND_COUNT];
    struct usage_amount formats[FORMAT_COUNT];
    int folders, playlists, videos;
    int most_files;             /* in one folder */
    int not_counted;            /* folders that couldn't be read, or were
                                 * too deep */
};

/* Count a folder. `usage` may be NULL when only folder's numbers are
 * wanted. false: it can't be opened */
bool usage_start(const char *path, struct folder_usage *folder,
                 struct usage *usage);
/* false: finished */
bool usage_step(void);
void usage_stop(void);
/* The folder it is in */
const char *usage_place(void);

#endif
