/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The card for tests of saving: one file, and how much goes on it */
#ifndef GAME_RECORDS_TEST_CARD_H
#define GAME_RECORDS_TEST_CARD_H

#include "plugin.h"

struct card
{
    char path[64];
    char bytes[1 << 16];
    int size, room;
    bool exists, has_folder, is_open, close_fails;
};

extern struct card card;
extern struct tm card_today;
extern const struct plugin_api card_api;

void card_empty(int room);

#endif /* GAME_RECORDS_TEST_CARD_H */
