/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "store.h"
#include "../../../bluetooth/multiplayer/mp_saved.h"

const char *const store_name = "a local match";
const bool store_is_settings = false;
static struct mp_saved_match match = { .version = 1 };
static int board[90];

void store_load(void)
{
    if (!mp_saved_exists("game") ||
        !mp_saved_read("game", &match, board, sizeof(board)))
        memset(board, 0, sizeof(board));
}

int store_number(void) { return board[60]; }
void store_set(int number) { board[60] = number; }

bool store_save(void)
{
    return mp_saved_write("game", &match, board, sizeof(board));
}
