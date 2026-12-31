/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "store.h"
#include "../../highscore.h"

#define SCORES 10

const char *const store_name = "high scores";
const bool store_is_settings = false;
static char path[] = PLUGIN_DATA_DIR "/game.score";
static struct highscore scores[SCORES];

void store_load(void)
{
    highscore_load(path, scores, SCORES);
}

/* So many scores */
int store_number(void)
{
    int count = 0;

    while (count < SCORES && scores[count].score > 0)
        count++;
    return count;
}

void store_set(int number)
{
    while (store_number() < number)
        highscore_update(1000, 1, "Me", scores, SCORES);
}

bool store_save(void) { return highscore_save(path, scores, SCORES) == 0; }
