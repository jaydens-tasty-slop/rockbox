/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "store.h"
#include "../../../cards/card_save.h"

const char *const store_name = "Solitaire, Blackjack";
const bool store_is_settings = false;
static int game[700];

void store_load(void)
{
    if (!card_save_read("/cards.dat", 1, game, sizeof(game)))
        memset(game, 0, sizeof(game));
}

int store_number(void) { return game[600]; }
void store_set(int number) { game[600] = number; }
bool store_save(void) { return card_save_write(1); }
