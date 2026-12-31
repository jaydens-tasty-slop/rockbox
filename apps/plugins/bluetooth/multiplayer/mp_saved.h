/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The file of a local match to go on with: one for each game. mp_lobby.c */
#ifndef MP_SAVED_H
#define MP_SAVED_H

#include <stdbool.h>
#include <stdint.h>
#include "mp_session.h"

struct mp_saved_match
{
    int32_t version;                    /* the game's */
    uint32_t seed;
    uint8_t against_computer;
    uint8_t options[MP_OPTIONS_MAX];
};

/* A match that couldn't be read may be whole: it stays, and until it is read
 * none is written or forgotten. */
bool mp_saved_is_unread(void);
bool mp_saved_exists(const char *game);
/* `data` is the game's own part. False: it may not be saved, or there is
 * none of this size. */
bool mp_saved_write(const char *game, const struct mp_saved_match *match,
                    const void *data, int size);
bool mp_saved_read(const char *game, struct mp_saved_match *match, void *data,
                   int size);
void mp_saved_forget(const char *game);

#endif /* MP_SAVED_H */
