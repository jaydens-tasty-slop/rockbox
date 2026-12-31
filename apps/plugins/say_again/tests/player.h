/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A player in a room: its microphone hears what the test says, and what comes
 * out of it is written down. Time goes on only in live(). */
#ifndef TEST_PLAYER_H
#define TEST_PLAYER_H

#include "plugin.h"

#define PLAYER_RATE 44100

/* The voice in the room: a sample from -32768 to 32767 at a time */
typedef double (*room_sound)(double seconds);

void player_reset(void);
/* Time goes on, and talk_tick() is called every hundredth of a second */
void live(double seconds, room_sound sound);

extern struct test_player {
    size_t memory;                      /* that the app can get */
    bool memory_is_taken;
    bool microphone_is_open;
    bool heard_itself;                  /* it recorded while it played */
    int music_restarts;
    long music_elapsed;
    int file_room;                      /* bytes left on the card */
    int open_files;
    int16_t played[60 * PLAYER_RATE];   /* since the last player_forget() */
    int played_count;
} player;
void player_forget(void);

#endif
