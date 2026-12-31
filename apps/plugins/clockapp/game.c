/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "game.h"
#include "sound.h"
#include "lib/ui/ui.h"
#include "lib/ui/ui_numbers.h"

#define LIGHT_AT (10 * CS_PER_SECOND)   /* left: the screen lights up */

static struct game *const game = &state.game;

static bool end_was_sounded;

/* ---- times ---- */

/* The move's time that counts: it stops at whichever limit comes first */
static int32_t counted_move_time(void)
{
    int32_t time = running_time_value(&game->move);
    int32_t left = game->total - game->used[game->current];

    if (game->move_limit)
        time = MIN(time, game->move_limit);
    return MAX(MIN(time, left), 0);
}

int32_t game_time_left(int player)
{
    int32_t left = game->total - game->used[player];

    if (game->started && player == game->current)
        left -= counted_move_time();
    return left;
}

int32_t game_move_time(void)
{
    return running_time_value(&game->move);
}

int32_t game_move_left(void)
{
    if (!game->move_limit)
        return -1;
    return MAX(game->move_limit - game_move_time(), 0);
}

enum game_result game_result(void)
{
    if (!game->started)
        return GAME_GOES_ON;
    if (game_time_left(game->current) <= 0)
        return GAME_TIME_IS_OUT;
    return game_move_left() == 0 ? GAME_MOVE_IS_OVER : GAME_GOES_ON;
}

/* ---- playing ---- */

bool game_is_running(void)
{
    return game->started && !game->paused;
}

static void silence(void)
{
    end_was_sounded = false;
    sound_stop(SOUND_GAME);
}

void game_prepare(int players, int32_t total, int32_t move_limit)
{
    memset(game, 0, sizeof(*game));
    game->players = ui_clamp(players, 1, MAX_PLAYERS);
    game->total = total;
    game->move_limit = move_limit;
    silence();
}

void game_start(void)
{
    game->started = 1;
    running_time_reset(&game->move);
    running_time_start(&game->move);
    ui_log("game start %d", game->players);
}

void game_pause(bool pause)
{
    if (!game->started || game->paused == pause)
        return;
    game->paused = pause;
    if (pause) {
        running_time_stop(&game->move);
        sound_stop(SOUND_GAME);
    } else
        running_time_start(&game->move);
    ui_log("game %s", pause ? "pause" : "resume");
}

void game_restart_move(void)
{
    running_time_reset(&game->move);
    if (game_is_running())
        running_time_start(&game->move);
    silence();
}

static bool is_deleted(int player)
{
    return game->deleted & (1 << player);
}

/* At least one player must be left */
static void go_to_player(int direction)
{
    do
        game->current = (game->current + game->players + direction) %
                        game->players;
    while (is_deleted(game->current));
    game_restart_move();
    ui_log("game next %d", game->current + 1);
}

void game_turn(int direction)
{
    game->used[game->current] += counted_move_time();
    go_to_player(direction);
}

int game_other_players(int players[MAX_PLAYERS])
{
    int count = 0;

    for (int i = 1; i < game->players; i++) {
        int player = (game->current + i) % game->players;
        if (!is_deleted(player))
            players[count++] = player;
    }
    return count;
}

bool game_delete_player(void)
{
    int others[MAX_PLAYERS];

    game->deleted |= 1 << game->current;
    if (game_other_players(others) > 0) {
        go_to_player(1);
        return true;
    }
    game_prepare(game->players, game->total, game->move_limit);
    return false;
}

void game_set_move_limit(int32_t limit)
{
    game->move_limit = MIN(limit, game->total);
    end_was_sounded = false;
}

void game_set_time_left(int32_t left)
{
    game->used[game->current] = game->total - left;
    game_restart_move();
}

/* ---- the end of a time ---- */

static bool is_end_near(void)
{
    int32_t move_left = game_move_left();

    return game_time_left(game->current) <= LIGHT_AT ||
           (move_left >= 0 && move_left <= LIGHT_AT);
}

void game_poll(void)
{
    enum game_result result = game_result();

    if (!game_is_running())
        return;
    if (is_end_near())
        rb->backlight_on();
    if (result != GAME_GOES_ON && !end_was_sounded) {
        end_was_sounded = true;
        ui_log("game %s %d",
               result == GAME_TIME_IS_OUT ? "timeout" : "roundup",
               game->current + 1);
        sound_start(SOUND_GAME);
    }
}
