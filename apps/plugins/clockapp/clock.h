/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How the screens of Clock open each other, and what they share. */
#ifndef CLOCK_H
#define CLOCK_H

#include "lib/ui/ui.h"
#include "lang.h"
#include "plugintexts/clockapp.h"

/* Always at the bottom of the stack */
extern const struct ui_screen dashboard_screen;

/* Each of these puts its screen on top */
void face_open(void);
void face_settings_open(void);
void set_time_open(void);
void alarms_open(void);
void alarm_edit_open(int alarm);
void stopwatch_open(void);
void timers_open(void);
void game_open(void);

/* A game's two screens take each other's place */
void game_show_setup(void);
void game_show_play(void);
/* These come on top of the game that is played */
void game_edit_move_limit(void);
void game_edit_time_left(void);

/* So do the timers' */
void timers_show_all(void);             /* the list, or the only one, or the
                                         * setup if there is none */
void timers_show_setup(void);
void timers_show(int timer);
void timers_show_list(void);
extern const struct ui_screen timer_setup_screen, timer_list_screen;
/* For the timer and the list. The first key or tap while a timer rings only
 * silences it: true, it was that. */
bool timers_silence(const struct ui_event *event);
void timers_menu(void);

/* An alarm is due: over whatever is on the screen */
void ringing_open(int alarm);
bool ringing_is_open(void);
/* Clock is leaving: an alarm that rings is over */
void ringing_abandon(void);

/* A menu with `entries` first; returns the one chosen, or -1 */
int clock_menu(int title, const ui_text_id *entries, int count);

/* The backlight as the face's settings have it */
void clock_set_backlight(void);
/* On leaving: they ring only while Clock is open */
void clock_warn_of_alarms(void);
/* Leave, and let the playlist go on */
void clock_leave_for_music(void);

#endif
