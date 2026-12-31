/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the play screen shows as one song follows another, and at the end of
 * the list: with the screen on, and as it is found when it was dark. */
#include "../../testing/check.h"
#include "screens/player.h"

enum { PREVIOUS = 1, PLAY, NEXT };      /* the play screen's buttons */

static const struct test_song two_songs[] = {
    { "a long.song", 36, 4 }, { "b short.song", 23, 32 }, { 0 },
};
static const struct test_song damaged_last[] = {
    { "a.song", 5, 4 }, { "b.song", 0, 0 }, { 0 },
};

static void check_at_the_end(int line)
{
    check_text(screen.title, "b short.song", __FILE__, line, "the title");
    check_text(screen.time, "0:00", __FILE__, line, "the time");
    check_text(screen.length, "0:23", __FILE__, line, "the length");
    check_number(screen.row, 0, 0, __FILE__, line, "the row");
    check_fact(!screen.says_playing, __FILE__, line, "it says stopped");
}

static void end_in_the_light(void)
{
    player_wait(35.5);
    CHECK_TEXT(screen.time, "0:35");
    player_wait(22);
    CHECK_TEXT(screen.title, "b short.song");
    CHECK_TEXT(screen.time, "0:21");
    CHECK(screen.says_playing);
    player_wait(5);
    check_at_the_end(__LINE__);
    CHECK_NUMBER(player_wrong_pictures(), 0);
}

/* The light goes off in the first song: its time must not stay there */
static void end_in_the_dark(void)
{
    player_wait(14.5);
    CHECK_TEXT(screen.time, "0:14");
    player_light(false);
    player_wait(30);
    CHECK_TEXT(screen.title, "b short.song");
    CHECK_TEXT(screen.time, "0:00");
    CHECK(screen.says_playing);
    player_wait(20);
    check_at_the_end(__LINE__);

    player_light(true);
    player_wait(0.1);
    check_at_the_end(__LINE__);
    player_tap(PLAY);
    player_wait(2.5);
    CHECK_TEXT(screen.time, "0:02");
    CHECK(screen.says_playing);
}

/* Not even the first picture of a song has a row of the one before */
static void next_is_shorter(void)
{
    player_wait(33);
    player_forget_pictures();
    player_tap(NEXT);
    CHECK_TEXT(screen.title, "b short.song");
    CHECK_TEXT(screen.time, "0:00");
    CHECK_NUMBER(player_wrong_pictures(), 0);
}

static void back_to_the_start(void)
{
    player_wait(10);
    player_tap(PREVIOUS);
    CHECK_TEXT(screen.title, "a long.song");
    CHECK_TEXT(screen.time, "0:00");
}

static void end_with_a_damaged_song(void)
{
    player_light(false);
    player_wait(8);
    CHECK(!screen.says_playing);
}

int main(void)
{
    player_run(two_songs, end_in_the_light);
    player_run(two_songs, end_in_the_dark);
    player_run(two_songs, next_is_shorter);
    player_run(two_songs, back_to_the_start);
    player_run(damaged_last, end_with_a_damaged_song);
    return check_result();
}
