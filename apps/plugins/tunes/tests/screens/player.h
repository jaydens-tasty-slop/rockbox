/* SPDX-License-Identifier: GPL-2.0-or-later */
/* In the place of a player around the whole app: a folder of songs, time that
 * passes when the test says so, a backlight, and a screen to read. */
#ifndef TEST_SCREENS_PLAYER_H
#define TEST_SCREENS_PLAYER_H

#include <stdbool.h>

/* A song is only a length and a number of channels */
struct test_song { const char *name; int seconds, channels; };

/* Opens the first of these songs, which end with one that has no name, and
 * calls `test` while the app runs */
void player_run(const struct test_song *songs, void (*test)(void));

void player_wait(double seconds);
void player_light(bool on);
void player_tap(int target);            /* also switches the light on */

/* What is on the screen, or would be if it were lit */
struct screen {
    char title[64], time[16], length[16];
    bool says_playing;                  /* the button is Pause */
    int row;                            /* that the picture has marked */
};
extern struct screen screen;
/* Pictures drawn since then with a row that the song on them doesn't have */
void player_forget_pictures(void);
int player_wrong_pictures(void);

#endif
