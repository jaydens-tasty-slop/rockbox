/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The conversation, from the microphone to the sound output */
#include <stdio.h>
#include <unistd.h>
#include "../../testing/check.h"
#include "../saved.h"
#include "../talk.h"
#include "made_sounds.h"
#include "player.h"

static double voice(double seconds) { return vowel(200, seconds, 5000); }
static double loud_voice(double seconds) { return vowel(200, seconds, 60000); }
static double quiet_room(double seconds) { (void)seconds; return hiss(20); }

static void start(void)
{
    player_reset();
    CHECK(talk_start());
    live(1, quiet_room);
}

static void say_something(void)
{
    live(1, voice);
    live(0.75, quiet_room);
}

static double seconds_played(void)
{
    return player.played_count / (double)PLAYER_RATE;
}

/* ---- it says it again ---- */

static void test_says_it_again_once(void)
{
    start();
    CHECK_NUMBER(talk_state(), TALK_WAITING);
    live(0.5, voice);
    CHECK_NUMBER(talk_state(), TALK_HEARING);
    live(0.5, voice);
    CHECK_NUMBER(player.played_count, 0);
    live(0.75, quiet_room);
    CHECK_NUMBER(talk_state(), TALK_SPEAKING);
    live(10, quiet_room);
    CHECK_NUMBER(talk_state(), TALK_WAITING);
    /* a second and a little before and after it, a fifth faster */
    CHECK_NEAR(seconds_played(), 1.3 / 1.22, 0.05);
    CHECK_NEAR(pitch_of(player.played + 22050, 11025, PLAYER_RATE), 336, 8);
    CHECK_NEAR(peak_of(player.played, player.played_count), 26000, 2000);
    CHECK(!player.heard_itself);
}

static void test_much_too_loud(void)
{
    start();
    live(1, loud_voice);
    live(5, quiet_room);
    CHECK_NEAR(peak_of(player.played, player.played_count), 26000, 3000);
    CHECK_NEAR(pitch_of(player.played + 22050, 11025, PLAYER_RATE), 336, 8);
}

static void test_silence_is_not_answered(void)
{
    start();
    live(120, quiet_room);
    live(60, NULL);
    CHECK_NUMBER(player.played_count, 0);
    CHECK(!talk_has_phrase());
}

/* The app was busy for a moment: some sound is lost, and all goes on */
static void test_microphone_was_not_read_in_time(void)
{
    start();
    live(0.5, voice);
    rb->sleep(100);
    live(0.5, voice);
    live(5, quiet_room);
    CHECK(player.played_count > PLAYER_RATE / 2);
    CHECK_NUMBER(talk_state(), TALK_WAITING);
}

/* ---- stopped early ---- */

static void test_stopped_while_it_hears(void)
{
    start();
    live(1, voice);
    talk_stop(true);
    CHECK_NUMBER(talk_state(), TALK_OFF);
    CHECK(!player.microphone_is_open && !player.memory_is_taken);
    live(5, quiet_room);
    CHECK_NUMBER(player.played_count, 0);
}

static void test_stopped_while_it_speaks(void)
{
    start();
    say_something();
    live(0.2, quiet_room);
    talk_stop(true);
    CHECK_NUMBER(rb->mixer_channel_status(0), CHANNEL_STOPPED);
    /* it faded out, without a click */
    CHECK_NEAR(player.played[player.played_count - 1], 0, 150);
    CHECK(!player.memory_is_taken);
    talk_stop(true);                    /* a second time: nothing */
    CHECK_NUMBER(player.music_restarts, 1);
}

/* A menu is opened: the half phrase is forgotten, the microphone is off */
static void test_paused_while_it_hears(void)
{
    start();
    live(1, voice);
    talk_pause();
    CHECK(!player.microphone_is_open);
    live(5, voice);
    CHECK_NUMBER(player.played_count, 0);
    talk_resume();
    CHECK(!talk_has_phrase());
    say_something();
    live(5, quiet_room);
    CHECK_NEAR(seconds_played(), 1.3 / 1.22, 0.05);
}

static void test_paused_while_it_speaks(void)
{
    start();
    say_something();
    live(0.2, quiet_room);
    talk_pause();
    player_forget();
    live(5, quiet_room);
    CHECK_NUMBER(player.played_count, 0);
    talk_resume();
    CHECK_NUMBER(talk_state(), TALK_WAITING);
    CHECK(talk_has_phrase());
}

/* ---- the last phrase ---- */

static void test_again_in_another_voice(void)
{
    start();
    talk_repeat(VOICE_GIANT);           /* nothing was said yet */
    CHECK_NUMBER(talk_state(), TALK_WAITING);
    say_something();
    live(5, quiet_room);
    player_forget();
    talk_repeat(VOICE_GIANT);
    live(5, quiet_room);
    CHECK_NEAR(seconds_played(), 1.3 / 0.86, 0.05);
    CHECK_NEAR(pitch_of(player.played + 22050, 11025, PLAYER_RATE), 124, 4);
}

static void test_noises(void)
{
    start();
    talk_make_noise(NOISE_HICCUP);
    live(0.05, quiet_room);
    CHECK(!player.microphone_is_open);
    live(1, quiet_room);
    CHECK_NEAR(seconds_played(), 0.1, 0.01);
    CHECK_NUMBER(talk_state(), TALK_WAITING);
    live(0.5, voice);
    player_forget();
    talk_make_noise(NOISE_HICCUP);      /* not while someone speaks */
    live(0.1, voice);
    CHECK_NUMBER(player.played_count, 0);
}

/* ---- keeping it ---- */

static int16_t file_samples[5 * PLAYER_RATE];

/* Reads the only file there is; returns its samples, or -1 */
static int read_kept_file(void)
{
    unsigned char header[44];
    char path[100];

    snprintf(path, sizeof(path), "Recordings/%s", keep_name());
    FILE *file = fopen(path, "rb");
    if (!file || fread(header, 44, 1, file) != 1)
        return -1;
    int count = fread(file_samples, 2, 5 * PLAYER_RATE, file);
    fclose(file);
    CHECK(memcmp(header, "RIFF", 4) == 0);
    CHECK(memcmp(header + 8, "WAVEfmt \x10\0\0\0", 12) == 0);
    CHECK(memcmp(header + 20, "\1\0\1\0\x44\xac\0\0", 8) == 0);
    CHECK_NUMBER(header[4] + header[5] * 256 + header[6] * 65536,
                 36 + 2 * count);
    CHECK_NUMBER(header[40] + header[41] * 256 + header[42] * 65536,
                 2 * count);
    return count;
}

static void test_file_is_what_was_played(void)
{
    start();
    say_something();
    live(5, quiet_room);
    talk_keep();
    live(5, quiet_room);
    CHECK_NUMBER(talk_keep_result(), KEEP_DONE);
    CHECK_NUMBER(talk_keep_result(), KEEP_GOES_ON);     /* only once */
    CHECK_TEXT(keep_name(), "obbo_0001.wav");
    int count = read_kept_file();
    CHECK_NEAR(player.played_count, count, 256);
    CHECK(memcmp(file_samples, player.played, 2 * count) == 0);
    CHECK_NUMBER(player.open_files, 0);
    CHECK_NUMBER(talk_state(), TALK_WAITING);
}

static void test_card_is_full(void)
{
    start();
    say_something();
    live(5, quiet_room);
    player.file_room = 30000;
    talk_keep();
    live(5, quiet_room);
    CHECK_NUMBER(talk_keep_result(), KEEP_FAILED);
    CHECK_NUMBER(player.open_files, 0);
    CHECK(access("Recordings/obbo_0002.wav", F_OK) != 0);
    CHECK_NUMBER(talk_state(), TALK_WAITING);
}

static void test_left_while_it_writes(void)
{
    start();
    say_something();
    live(5, quiet_room);
    player_forget();
    talk_repeat(VOICE_SQUEAKY);
    live(5, quiet_room);
    talk_keep();
    talk_stop(true);
    CHECK_NEAR(read_kept_file(), player.played_count, 256);
    CHECK_NUMBER(player.open_files, 0);
}

/* ---- memory and music ---- */

static void test_too_little_memory(void)
{
    player_reset();
    player.memory = 100000;             /* two seconds are 88200 and more */
    CHECK(!talk_start());
    CHECK(!player.memory_is_taken && !player.microphone_is_open);
    CHECK_NUMBER(talk_state(), TALK_OFF);
}

static void test_music_goes_on_where_it_was(void)
{
    start();
    talk_stop(true);
    CHECK_NUMBER(player.music_restarts, 1);
    CHECK_NUMBER(player.music_elapsed, 61000);
    start();
    talk_stop(false);                   /* the player is turned off */
    CHECK_NUMBER(player.music_restarts, 0);
}

int main(void)
{
    test_says_it_again_once();
    test_much_too_loud();
    test_silence_is_not_answered();
    test_microphone_was_not_read_in_time();
    test_stopped_while_it_hears();
    test_stopped_while_it_speaks();
    test_paused_while_it_hears();
    test_paused_while_it_speaks();
    test_again_in_another_voice();
    test_noises();
    test_file_is_what_was_played();
    test_card_is_full();
    test_left_while_it_writes();
    test_too_little_memory();
    test_music_goes_on_where_it_was();
    player_reset();
    return check_result();
}
