/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "store.h"
#include "../../../sudoku/modern/game.h"

const char *const store_name = "Sudoku";
const bool store_is_settings = false;
struct sudoku_state_t game;

/* of game.c */
bool game_givens_conflict(void) { return false; }
void game_keep_copy(void) {}

void game_clear(void)
{
    memset(&game, 0, sizeof(game));
    memset(game.startboard, '0', sizeof(game.startboard));
    memset(game.currentboard, '0', sizeof(game.currentboard));
}

void store_load(void)
{
    if (!game_load("/game.ss"))
        game_clear();
}

int store_number(void) { return game.currentboard[8][8] - '0'; }
void store_set(int number) { game.currentboard[8][8] = '0' + number; }
bool store_save(void) { return game_save("/game.ss"); }
