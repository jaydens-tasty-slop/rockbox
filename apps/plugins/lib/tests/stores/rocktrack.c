/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A song, whose tempo is the number: xm.c with song.c's memory for it */
#include "store.h"
#include "../../../rocktrack/rt.h"

#define PATH "/song.xm"

const char *const store_name = "RockTrack";
const bool store_is_settings = false;

/* The song isn't played */
const uint32_t semi_q16[13] = { [0 ... 12] = 1 << 16 };
void eng_lock(void) {}
void eng_unlock(void) {}
void eng_drop(const void *data) { (void)data; }
void eng_reset(void) {}

void store_load(void)
{
    static long memory[1 << 15];
    char error[80];

    pool_init(memory, sizeof(memory), NULL, 0);
    memset(&song, 0, sizeof(song));
    if (xm_load(PATH, error, sizeof(error)) < 0) {
        song_new(0);
        store_set(0);
    }
}

int store_number(void) { return song.bpm - 100; }
void store_set(int number) { song.bpm = 100 + number; }

/* As app_state_save() does */
bool store_save(void) { return !xm_is_unread() && xm_save(PATH) == 0; }
