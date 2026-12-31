/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the Scoreboard keeps in its file: the two games, whoever plays them,
 * and what was on the screen. */
#ifndef SCORE_STATE_H
#define SCORE_STATE_H

#include "plugin.h"
#include "score_darts.h"
#include "score_game.h"

#define NAME_SIZE 24                    /* bytes */

struct names { char of[MAX_PLAYERS][NAME_SIZE]; };

enum last_screen { LAST_HOME, LAST_DARTS, LAST_GAME };

/* The layout is the file's: a change needs a new STATE_VERSION */
struct score_state {
    uint8_t last_screen;
    uint8_t darts_is_on, game_is_on;    /* there is one to go on with */
    uint8_t quick_amount;               /* an index of quick_amounts[] */
    struct names darts_names, game_names;
    struct darts_match darts;
    struct game game;
};

extern struct score_state state;

/* The points that one tap or key adds or takes away */
#define QUICK_AMOUNTS 4
extern const int quick_amounts[QUICK_AMOUNTS];

void state_load(void);
bool state_save(void);                  /* false: that failed */
/* Something has changed: it is saved once nothing more has for a while.
 * state_poll() does that; call it once a second. */
void state_changed(void);
void state_poll(void);

/* "Player 3" */
void name_default(char name[NAME_SIZE], int player);

#endif
