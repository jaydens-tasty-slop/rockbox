/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What Notes keeps when it is closed, apart from the notes. */
#ifndef NOTES_STATE_H
#define NOTES_STATE_H

#include "rows.h"

struct notes_state {
    uint32_t magic;
    uint16_t version, size;
    uint8_t ticked;             /* enum ticked_place */
    uint8_t knows_adding;       /* the user was told how adding ends */
    char open_note[MAX_PATH];   /* was on the screen; or "" */
};
extern struct notes_state state;

void state_load(void);
void state_save(void);

#endif
