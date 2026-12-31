/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What is kept between visits: the last counts, so that the app opens with
 * something to see. */
#ifndef PLAYERINFO_SAVED_H
#define PLAYERINFO_SAVED_H

#include "format.h"
#include "listening.h"
#include "usage.h"

struct saved {
    int version;
    bool has_usage, has_listening, has_tidied;
    struct moment usage_when, listening_when, tidied_when;
    struct usage usage;
    struct listening listening;
    int tidied_files;                   /* deleted, the last time */
    uint64_t tidied_bytes;
};
extern struct saved saved;

/* From a file that is missing, damaged or another version's: nothing yet */
void saved_load(void);
/* Only if something has changed */
void saved_store(void);

#endif
