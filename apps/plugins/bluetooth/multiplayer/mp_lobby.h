/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Everything around a game for two players: finding the other one, the room
 * with the options, pausing while the link is away, and the result. A game
 * supplies its play screen (lib/ui) and a few functions, and calls mp_run().
 * In play it uses mp_send() and the rest of mp_session.h.
 */
#ifndef MP_LOBBY_H
#define MP_LOBBY_H

#include "lib/ui/ui.h"
#include "mp_record.h"
#include "mp_session.h"
#include "plugintexts/bluetooth.h"

struct mp_game_option
{
    ui_text_id label;
    const ui_text_id *choices;          /* each a text, or 0: then its */
    const char *const *signs;           /* sign, a number or the like */
    int count;
    int initial;
    bool computer_only;                 /* "Level": not for two people */
    bool players_only;                  /* not against the computer */
};

struct mp_game
{
    const char *id;                     /* mp_open()'s game: 15 characters */
    int version;
    const struct ui_text_table *texts;  /* &bluetooth_texts */
    /* Ids of texts, and 0 for none; help and about as in ui_app_menu */
    ui_text_id title, help, help_part, about;
    const struct mp_game_option *options;
    int option_count;                   /* at most MP_OPTIONS_MAX */
    const struct ui_screen *play;
    /* A match begins: set up from mp_game_option(), mp_moves_first() and
     * mp_seed(). `play` shows next. */
    void (*start)(void);
    /* A message of the other player's game. Check it: it comes from outside. */
    void (*message)(const uint8_t *data, int size);
    /* Play resumed after so many ticks without a link. Optional. */
    void (*resumed)(long ticks);
    /* The match is over, however it ended: put away what start() opened.
     * Optional. */
    void (*ended)(void);
    /* A local match that is left before its result can go on later: the lobby
     * writes `saved` to a file, with the match's mode and options, and then
     * offers "Continue". It may be what the game plays with; no pointers in
     * it. Optional, all or none.
     * save() gets it ready; false: not worth keeping. restore() comes in place
     * of start(), with `saved`, the options and mp_moves_first() of then; it
     * checks what it finds (it comes from a file), and says false if that
     * makes no sense. Raise `version` when `saved` changes. */
    void *saved;
    int saved_size;
    bool (*save)(void);
    bool (*restore)(void);
    /* A record for other programs of a match that is over. If can_record()
     * still says so after it, the result has a button to try again. record()
     * tells how it went. Optional, both or none. */
    bool (*can_record)(void);
    void (*record)(void);
    /* Matches on this player alone; the lobby has a button for each. 0:
     * the game doesn't have it. See mp_is_local(), mp_against_computer(). */
    ui_text_id local_label;             /* "Two players here" */
    ui_text_id computer_label;          /* "Play the computer", "Practice" */
    bool starts_at_once;                /* no room to wait in: for a chat */
    bool plays_on;                      /* its screen stays while the link is
                                         * away: it shows mp_is_paused() */
    bool uses_plugin_buffer;            /* as in struct ui_app */
};

/* The whole plugin: plugin_start() returns what this returns */
enum plugin_status mp_run(const struct mp_game *game);

bool mp_is_local(void);                 /* no other device: either of the two */
bool mp_against_computer(void);
/* Who begins changes with every match; the two sides always differ. In a
 * local match it is about the first of the two players. */
bool mp_moves_first(void);
/* The choice made in the room for options[index] */
int mp_chosen(int index);
/* The link is away and may come back; what mp_send() took goes out then */
bool mp_is_paused(void);
/* The other player's name; "" in a local match */
const char *mp_other_name(void);

/* The match is over: shows the result and offers another. Both sides call
 * it, each with its own words ("You won", "7 : 5"). These are ids of texts;
 * `first` and `second` go where {1} and {2} are in the detail, or are NULL. */
void mp_show_result(int headline, int detail, const char *first,
                    const char *second);
/* The same in a moment, so that the last move is seen first. From now on
 * mp_is_over(): the game takes no more moves, and isn't kept when left. */
void mp_show_result_soon(int headline, int detail, const char *first,
                         const char *second);
bool mp_is_over(void);
const char *mp_headline(void);          /* of the result, once it is over */
/* For a test that keeps the screen's loop waiting; not in normal builds */
void mp_poll_now(void);
/* For the play screen's Back and Menu keys: asks before it leaves */
void mp_ask_to_leave(void);

/* For a record of the match, in English as the file is: who had the first side
 * and who the second, which two players on this device are called by */
void mp_record_names(bool mine_is_first, const char *first_side,
                     const char *second_side, const char **first,
                     const char **second);
/* A toast: the text `words`, or what went wrong. Returns whether it is
 * written. */
bool mp_tell_recorded(enum mp_record_result result, int words);

#endif /* MP_LOBBY_H */
