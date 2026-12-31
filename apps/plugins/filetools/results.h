/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What a search found. A card can have more matches than the player has
 * memory, so they go to a file as they are found, all of one size, and the
 * list on the screen reads the ones it shows. They are also there when the
 * app is opened again. */
#ifndef FILETOOLS_RESULTS_H
#define FILETOOLS_RESULTS_H

#include "file_kind.h"
#include "text_match.h"

enum search_filter {
    FILTER_ALL, FILTER_MUSIC, FILTER_PLAYLISTS, FILTER_PICTURES, FILTER_TEXT,
    FILTER_COUNT
};

struct search {
    char typed[TYPED_SIZE];
    char place[MAX_PATH];       /* a folder, or the playlist to look in */
    uint8_t filter;             /* enum search_filter */
    uint8_t in_playlist;
};

struct result {
    char path[MAX_PATH];
    uint8_t kind;               /* enum file_kind */
};

/* Start a new list. false: the card can't be written */
bool results_new(const struct search *search);
/* false: the card is full */
bool results_add(const char *path, enum file_kind kind);
/* No more will be added. `complete`: the search was not stopped */
void results_end(bool complete);

/* Open the list of the last search. false: there is none */
bool results_open_last(struct search *search);
void results_close(void);

int results_count(void);
bool results_are_complete(void);
/* NULL: it can't be read. Good until 16 others have been asked for. */
const struct result *results_get(int index);

#endif
