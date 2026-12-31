/* SPDX-License-Identifier: GPL-2.0-or-later */
/* For the simulator of a player without pitch control only: the app is not
 * built for the player itself, and its simulator has it to show the small
 * screen. A clock stands in for the song. */
#include "player.h"
#include "lib/ui/ui.h"

static struct tuning now = { .speed = NORMAL, .pitch = NORMAL };
static bool can_stretch;

static int song_position = 61000;
static bool song_is_paused;
static long song_tick;                  /* when song_position was so */

void player_open(void)
{
    song_tick = *rb->current_tick;
}

void player_close(void)
{
}

struct tuning player_get(void)
{
    return now;
}

void player_set(const struct tuning *tuning)
{
    now = *tuning;
    ui_log("speed %d pitch %d stretch %d", now.speed, now.pitch,
           tuning_stretch(&now));
}

bool player_can_stretch(void)
{
    return can_stretch;
}

bool player_allow_stretch(bool allow)
{
    can_stretch = allow;
    return true;
}

static bool semitones;

bool player_shows_semitones(void)
{
    return semitones;
}

void player_show_semitones(bool show)
{
    semitones = show;
}

void player_save_settings(bool apart)
{
    (void)apart;
}

static void run_song(void)
{
    long passed = *rb->current_tick - song_tick;

    song_tick += passed;
    if (!song_is_paused)
        song_position += passed * 1000 / HZ;
}

void song_read(struct song *song)
{
    run_song();
    *song = (struct song){
        .is_there = true, .is_paused = song_is_paused,
        .position = song_position, .length = 214000, .id = 1,
        .title = "A song that isn't there",
    };
}

void song_seek(int position)
{
    run_song();
    song_position = position;
}

void song_pause(bool pause)
{
    run_song();
    song_is_paused = pause;
}
