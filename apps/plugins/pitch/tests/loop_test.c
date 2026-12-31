/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A-B repeat: where the marks can be, and when the song goes back */
#include "../../testing/check.h"
#include "../loop.h"
#include "player_stub.h"

#define SONG_LENGTH 180000

static struct song song;

static void play_song(const char *path)
{
    player.status = AUDIO_STATUS_PLAY;
    strcpy(player.track.path, path);
    player.track.length = SONG_LENGTH;
    player.track.elapsed = 0;
}

static void start(void)
{
    player_reset(false);
    player_wait(1000);
    play_song("/Music/one.mp3");
    loop_clear();
}

/* The song plays on; the app looks at it ten times a second */
static void play_to(int position)
{
    while ((int)player.track.elapsed < position) {
        player.track.elapsed += 100;
        player_wait(100);
        song_read(&song);
        loop_poll(&song);
    }
}

static void play_for(int milliseconds)
{
    for (; milliseconds > 0; milliseconds -= 100) {
        player.track.elapsed += 100;
        player_wait(100);
        song_read(&song);
        loop_poll(&song);
    }
}

static void check_marks(int a, int b)
{
    CHECK_NUMBER(loop_mark(MARK_A), a);
    CHECK_NUMBER(loop_mark(MARK_B), b);
}

/* ---- marking ---- */

/* The finger is a fifth of a second late */
static void test_marks_are_where_they_were_heard(void)
{
    start();
    play_to(10000);
    loop_mark_now(MARK_A, &song);
    check_marks(9800, NO_MARK);
    CHECK(loop_is_on());
    play_to(20000);
    loop_mark_now(MARK_B, &song);
    check_marks(9800, 19800);
}

static void test_b_alone_repeats_from_the_start(void)
{
    start();
    CHECK(!loop_is_on());
    play_to(10000);
    loop_mark_now(MARK_B, &song);
    check_marks(0, 9800);
    CHECK(loop_is_on());
}

/* There is half a second between the two, however they are set */
static void test_shortest_part(void)
{
    start();
    play_to(10000);
    loop_mark_now(MARK_A, &song);
    play_for(200);
    loop_mark_now(MARK_B, &song);
    check_marks(9800, 10300);
    loop_set(MARK_A, 10200, &song);
    check_marks(9800, 10300);
    loop_clear();
    player.track.elapsed = 100;
    song_read(&song);
    loop_mark_now(MARK_B, &song);
    check_marks(0, 500);
}

static void test_marking_beyond_the_other_starts_anew(void)
{
    start();
    song_read(&song);
    loop_set(MARK_A, 10000, &song);
    loop_set(MARK_B, 20000, &song);
    song.position = 30000;
    loop_mark_now(MARK_A, &song);
    check_marks(29800, NO_MARK);
    song.position = 5000;
    loop_mark_now(MARK_B, &song);
    check_marks(0, 4800);
}

static void test_marks_stay_in_the_song(void)
{
    start();
    song_read(&song);
    loop_set(MARK_A, -500, &song);
    loop_set(MARK_B, SONG_LENGTH + 5000, &song);
    check_marks(0, SONG_LENGTH);
}

/* ---- repeating ---- */

static void test_repeats_a_to_b(void)
{
    start();
    song_read(&song);
    loop_set(MARK_A, 10000, &song);
    loop_set(MARK_B, 12000, &song);
    play_to(11900);
    CHECK_NUMBER(player.seeks, 0);
    play_for(100);
    CHECK_NUMBER(player.seeks, 1);
    CHECK_NUMBER(player.track.elapsed, 10000);
    play_for(20000);
    CHECK_NUMBER(player.seeks, 11);
}

/* Without B, before the player goes to its next song */
static void test_repeats_a_to_the_end(void)
{
    start();
    song_read(&song);
    loop_set(MARK_A, 170000, &song);
    play_to(SONG_LENGTH - 500);
    CHECK_NUMBER(player.seeks, 0);
    play_for(100);
    CHECK_NUMBER(player.seeks, 1);
    CHECK_NUMBER(player.track.elapsed, 170000);
}

/* The player tells the old position for a moment after a jump */
static void test_jumps_once(void)
{
    start();
    song_read(&song);
    loop_set(MARK_A, 10000, &song);
    loop_set(MARK_B, 12000, &song);
    song.position = 12000;
    loop_poll(&song);
    player_wait(300);
    song.position = 12100;
    loop_poll(&song);
    CHECK_NUMBER(player.seeks, 1);
}

static void test_paused_song_stays(void)
{
    start();
    song_read(&song);
    loop_set(MARK_A, 10000, &song);
    song_seek(30000);
    song_pause(true);
    player_wait(1000);
    song_read(&song);
    loop_poll(&song);
    loop_set(MARK_B, 20000, &song);
    loop_poll(&song);
    CHECK_NUMBER(player.seeks, 1);              /* only by hand */
    song_pause(false);
    song_read(&song);
    loop_poll(&song);
    CHECK_NUMBER(player.track.elapsed, 10000);
}

static void test_marks_go_with_their_song(void)
{
    start();
    song_read(&song);
    loop_set(MARK_A, 10000, &song);
    play_song("/Music/two.mp3");
    song_read(&song);
    CHECK(loop_poll(&song));
    check_marks(NO_MARK, NO_MARK);
    CHECK_NUMBER(player.seeks, 0);
    loop_set(MARK_A, 10000, &song);
    player.status = 0;                          /* stopped */
    song_read(&song);
    CHECK(loop_poll(&song));
    CHECK(!loop_is_on());
}

int main(void)
{
    test_marks_are_where_they_were_heard();
    test_b_alone_repeats_from_the_start();
    test_shortest_part();
    test_marking_beyond_the_other_starts_anew();
    test_marks_stay_in_the_song();
    test_repeats_a_to_b();
    test_repeats_a_to_the_end();
    test_jumps_once();
    test_paused_song_stays();
    test_marks_go_with_their_song();
    return check_result();
}
