/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The game clock. It has a time for each player and a limit for a move, and
 * neither increments nor delays. */
#include "../../testing/check.h"
#include "player.h"
#include "../game.h"

#define SECOND CS_PER_SECOND
#define MINUTE CS_PER_MINUTE

static void start_game(int players, int32_t total, int32_t move_limit)
{
    set_clock("Wed 2026-12-23 20:00:00");
    game_prepare(players, total, move_limit);
    game_start();
    beeps_played = 0;
}

/* The one to move thinks for so long */
static void think(int32_t centiseconds)
{
    pass_ticks(centiseconds);
    game_poll();
}

static void test_turns(void)
{
    start_game(2, 5 * MINUTE, 0);
    think(60 * SECOND);
    CHECK_NUMBER(game_time_left(0), 4 * MINUTE);
    CHECK_NUMBER(game_time_left(1), 5 * MINUTE);
    game_turn(1);
    think(90 * SECOND + 1);
    CHECK_NUMBER(game_move_time(), 90 * SECOND + 1);
    game_turn(1);
    think(30 * SECOND);
    CHECK_NUMBER(game_time_left(0), 3 * MINUTE + 30 * SECOND);
    CHECK_NUMBER(game_time_left(1), 3 * MINUTE + 30 * SECOND - 1);
    CHECK_NUMBER(game_move_left(), -1);
}

/* No tick is lost or counted twice, however often the turn changes */
static void test_many_turns(void)
{
    int32_t used[2] = { 0, 0 };

    srand(1);
    start_game(2, 120 * MINUTE, 0);
    for (int turn = 0; turn < 1000; turn++) {
        int32_t time = rand() % 700;
        think(time);
        used[turn % 2] += time;
        game_turn(1);
    }
    CHECK_NUMBER(game_time_left(0), 120 * MINUTE - used[0]);
    CHECK_NUMBER(game_time_left(1), 120 * MINUTE - used[1]);
}

static void test_flag_falls_at_0(void)
{
    start_game(2, 1 * MINUTE, 0);
    think(1 * MINUTE - 1);
    CHECK_NUMBER(game_time_left(0), 1);
    CHECK_NUMBER(game_result(), GAME_GOES_ON);
    CHECK_NUMBER(beeps_played, 0);
    think(1);
    CHECK_NUMBER(game_time_left(0), 0);
    CHECK_NUMBER(game_result(), GAME_TIME_IS_OUT);
    CHECK_NUMBER(beeps_played, 1);
    think(10 * SECOND);
    CHECK_NUMBER(game_time_left(0), 0);         /* not below */
    CHECK_NUMBER(beeps_played, 1);              /* only once */
}

static void test_flag_falls_in_a_later_turn(void)
{
    start_game(2, 1 * MINUTE, 0);
    think(40 * SECOND);
    game_turn(1);
    think(10 * SECOND);
    game_turn(1);
    think(20 * SECOND - 1);
    CHECK_NUMBER(game_result(), GAME_GOES_ON);
    think(1);
    CHECK_NUMBER(game_result(), GAME_TIME_IS_OUT);
    game_turn(1);
    CHECK_NUMBER(game_result(), GAME_GOES_ON);
    CHECK_NUMBER(game_time_left(1), 50 * SECOND);
    game_turn(1);
    CHECK_NUMBER(game_result(), GAME_TIME_IS_OUT);
}

static void test_move_limit(void)
{
    start_game(2, 5 * MINUTE, 30 * SECOND);
    think(30 * SECOND - 1);
    CHECK_NUMBER(game_move_left(), 1);
    CHECK_NUMBER(game_result(), GAME_GOES_ON);
    think(1);
    CHECK_NUMBER(game_result(), GAME_MOVE_IS_OVER);
    CHECK_NUMBER(beeps_played, 1);
    think(20 * SECOND);
    /* what comes after the limit is not taken from the player's time */
    CHECK_NUMBER(game_time_left(0), 4 * MINUTE + 30 * SECOND);
    game_turn(1);
    CHECK_NUMBER(game_time_left(0), 4 * MINUTE + 30 * SECOND);
    CHECK_NUMBER(game_move_left(), 30 * SECOND);
    game_set_move_limit(10 * SECOND);
    think(10 * SECOND);
    CHECK_NUMBER(game_result(), GAME_MOVE_IS_OVER);
    CHECK_NUMBER(beeps_played, 2);
    game_restart_move();
    CHECK_NUMBER(game_result(), GAME_GOES_ON);
    CHECK_NUMBER(game_time_left(1), 5 * MINUTE);
}

static void test_less_time_left_than_a_move_may_take(void)
{
    start_game(2, 1 * MINUTE, 40 * SECOND);
    think(40 * SECOND);
    game_turn(1);
    game_turn(1);
    think(20 * SECOND);
    CHECK_NUMBER(game_result(), GAME_TIME_IS_OUT);
    CHECK_NUMBER(game_time_left(0), 0);
}

static void test_pause(void)
{
    start_game(2, 5 * MINUTE, 0);
    think(10 * SECOND);
    game_pause(true);
    think(100 * SECOND);
    CHECK(!game_is_running());
    CHECK_NUMBER(game_time_left(0), 290 * SECOND);
    game_turn(1);                       /* the next one's time stands, too */
    think(100 * SECOND);
    CHECK_NUMBER(game_time_left(1), 300 * SECOND);
    game_pause(false);
    think(5 * SECOND);
    CHECK_NUMBER(game_time_left(1), 295 * SECOND);
}

/* ---- more than two ---- */

static void test_order_and_leaving(void)
{
    int others[MAX_PLAYERS];

    start_game(4, 5 * MINUTE, 0);
    game_turn(-1);
    CHECK_NUMBER(state.game.current, 3);
    game_turn(1);
    CHECK_NUMBER(state.game.current, 0);
    game_turn(1);
    CHECK(game_delete_player());                /* the second */
    CHECK_NUMBER(state.game.current, 2);
    CHECK_NUMBER(game_other_players(others), 2);
    CHECK_NUMBER(others[0], 3);
    CHECK_NUMBER(others[1], 0);
    game_turn(-1);
    CHECK_NUMBER(state.game.current, 0);
    game_turn(1);
    CHECK_NUMBER(state.game.current, 2);
    CHECK(game_delete_player());
    CHECK(game_delete_player());
    CHECK_NUMBER(state.game.current, 0);
    CHECK(!game_delete_player());               /* nobody is left */
    CHECK(!state.game.started);
    CHECK_NUMBER(state.game.players, 4);
}

static void test_time_is_corrected(void)
{
    start_game(2, 5 * MINUTE, 0);
    think(100 * SECOND);
    game_set_time_left(4 * MINUTE);
    CHECK_NUMBER(game_time_left(0), 4 * MINUTE);
    think(10 * SECOND);
    CHECK_NUMBER(game_time_left(0), 230 * SECOND);
}

/* ---- the player is switched off during a game ---- */

static void test_restart(void)
{
    start_game(3, 5 * MINUTE, 60 * SECOND);
    think(25 * SECOND);
    game_turn(1);
    think(12 * SECOND);
    game_pause(true);                           /* as Clock does on leaving */
    state_save();
    memset(&state, 0, sizeof(state));
    switch_off_for(2 * HOURS);
    state_load();
    CHECK(state.game.started && state.game.paused);
    CHECK_NUMBER(state.game.current, 1);
    CHECK_NUMBER(game_time_left(0), 275 * SECOND);
    CHECK_NUMBER(game_time_left(1), 288 * SECOND);
    CHECK_NUMBER(game_move_left(), 48 * SECOND);
    game_pause(false);
    think(1 * SECOND);
    CHECK_NUMBER(game_time_left(1), 287 * SECOND);
}

/* A file that says so would have the turn go round for ever */
static void test_file_without_a_player_left(void)
{
    start_game(3, 5 * MINUTE, 0);
    game_pause(true);
    state.game.deleted = 7;
    state_save();
    state_load();
    CHECK_NUMBER(state.game.deleted, 0);
}

static void test_number_of_players(void)
{
    start_game(0, 5 * MINUTE, 0);
    CHECK_NUMBER(state.game.players, 1);
    game_turn(1);
    CHECK_NUMBER(state.game.current, 0);
    start_game(MAX_PLAYERS + 1, 5 * MINUTE, 0);
    CHECK_NUMBER(state.game.players, MAX_PLAYERS);
}

int main(void)
{
    state_load();                               /* no file: the usual one */
    test_turns();
    test_many_turns();
    test_flag_falls_at_0();
    test_flag_falls_in_a_later_turn();
    test_move_limit();
    test_less_time_left_than_a_move_may_take();
    test_pause();
    test_order_and_leaving();
    test_time_is_corrected();
    test_restart();
    test_file_without_a_player_left();
    test_number_of_players();
    return check_result();
}
