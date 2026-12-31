/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The game clock: players take turns on a time of their own each, with an
 * optional limit on a move. Players count from 0. Times are in
 * centiseconds. */
#ifndef CLOCK_GAME_H
#define CLOCK_GAME_H

#include "state.h"

#define GAME_TIME_STEP    (10 * CS_PER_SECOND)
#define GAME_LONGEST_TIME (2 * CS_PER_HOUR)

enum game_result { GAME_GOES_ON, GAME_MOVE_IS_OVER, GAME_TIME_IS_OUT };

/* Set up, but not started */
void game_prepare(int players, int32_t total, int32_t move_limit);
/* The first player is to move, and the time runs */
void game_start(void);
bool game_is_running(void);             /* started, and not paused */
void game_pause(bool pause);

/* On to another player: 1 the next, -1 the one before */
void game_turn(int direction);
void game_restart_move(void);
/* Take the current player out. false: nobody is left, the game is over. */
bool game_delete_player(void);
void game_set_move_limit(int32_t limit);
/* The current player's time left, from now */
void game_set_time_left(int32_t left);

int32_t game_time_left(int player);
int32_t game_move_left(void);           /* -1: no limit */
int32_t game_move_time(void);           /* used so far */
enum game_result game_result(void);
/* The others still in the game, in the order they move; returns how many */
int game_other_players(int players[MAX_PLAYERS]);

/* Sounds the end of a time, and lights the screen near it. Call it several
 * times a second. */
void game_poll(void);

#endif
