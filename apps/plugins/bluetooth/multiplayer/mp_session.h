/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A match between two players, over player_link.h: finding someone, agreeing
 * on the rules, playing, and carrying on after the link broke. It draws
 * nothing (mp_lobby.h has the screens) and is plain C, tested natively.
 *
 * mp_send() is for what must arrive: moves, chat. Such messages are kept until
 * the other side has them, and sent again after a lost link, so a game never
 * notices one. mp_send_latest() is for what is soon out of date, such as where
 * a bat is now: it may be lost with the link.
 */
#ifndef MP_SESSION_H
#define MP_SESSION_H

#include "player_link.h"

#define MP_MESSAGE_MAX  480     /* bytes; mp_message_max() may say less */
#define MP_OPTIONS_MAX  4

enum mp_state
{
    MP_CLOSED,
    MP_LOBBY,           /* looking for someone, or waiting to be found */
    MP_JOINING,         /* the link is being made, versions compared */
    MP_ROOM,            /* together; the host sets the options and starts */
    MP_PLAYING,
    MP_RECONNECTING,    /* the link broke; play is paused */
};

enum mp_event
{
    MP_EVENT_NONE,
    MP_EVENT_FOUND,         /* mp_found() has changed, or a search ended */
    MP_EVENT_JOINED,        /* now in the room */
    MP_EVENT_NOT_JOINED,    /* mp_problem() says why */
    MP_EVENT_OPTIONS,       /* the host changed them */
    MP_EVENT_START,         /* a match, also the next one with this player */
    MP_EVENT_MESSAGE,       /* mp_message() has it */
    MP_EVENT_PAUSED,        /* the link broke */
    MP_EVENT_RESUMED,
    MP_EVENT_LEFT,          /* the other player has gone; back in the lobby */
};

enum mp_problem
{
    MP_PROBLEM_NONE,
    MP_PROBLEM_NO_ANSWER,
    MP_PROBLEM_VERSION,     /* the two have different versions of the game */
    MP_PROBLEM_LEFT,        /* they chose to leave */
    MP_PROBLEM_LOST,        /* they did not come back */
};

/* `game` names the game and is what others are found by (15 characters);
 * `version` goes up when its messages or rules change. `now_ms` is a clock; it
 * is also called while waiting, so on a player it should yield. Returns an enum player_link_error. */
int mp_open(const struct player_link_api *link, long (*now_ms)(void),
            const char *game, int version, const char *my_name);
void mp_close(void);        /* tells the other player */

/* Does what is due and returns the next event. Call it at least 20 times a
 * second, each time until it returns MP_EVENT_NONE. */
enum mp_event mp_poll(void);
enum mp_state mp_state(void);
enum mp_problem mp_problem(void);

/* The lobby. A search is repeated until someone is joined. */
void mp_search(bool on);
bool mp_is_searching(void);
int mp_found(struct player_link_found *list, int max);
void mp_join(const struct player_link_address *who);
void mp_leave(void);        /* the room or the match; back to the lobby */

/* The room and the match */
const char *mp_opponent(void);
bool mp_is_host(void);
int mp_option(int index);
void mp_set_option(int index, int value);   /* the host */
void mp_start(uint32_t seed);               /* the host */
/* The same on both sides; new for every match */
uint32_t mp_seed(void);

/* What the present link takes; at least 200 */
int mp_message_max(void);
/* false: too much is waiting, or the message is too long; try again after the next mp_poll() */
bool mp_send(const void *data, int size);
bool mp_send_latest(const void *data, int size);
/* Packets not on their way yet. Whoever sends a stream leaves some out when
 * this grows. */
int mp_send_waiting(void);
/* Before a question or the keyboard, which keep mp_poll() from being called:
 * the other side then waits longer before it takes the link for broken. */
void mp_away(void);
/* The message of the present MP_EVENT_MESSAGE, until the next mp_poll() */
const void *mp_message(int *size);

/* A message there and back, ms, smoothed; 0: not known yet */
int mp_round_trip(void);
/* Every one measured since mp_delays_restart(), ms, for the log */
struct mp_delays
{
    int count, shortest, average, longest;
};
void mp_delays_restart(void);
struct mp_delays mp_delays(void);

#endif /* MP_SESSION_H */
