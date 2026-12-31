/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * RockTrack on touch players: what its screens share.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
#ifndef ROCKTRACK_TOUCH_H
#define ROCKTRACK_TOUCH_H

#include "rt.h"
#include "lib/ui/ui.h"

/* Run the start screen, or with a song open its notes, until the user
 * leaves; what plugin_start() returns */
enum plugin_status touch_run(bool song_is_open);

extern const struct ui_screen notes_screen, song_screen, sound_screen;
extern const struct ui_screen song_settings_screen, wave_screen;

/* ---- buttons with a picture over a small word ---- */

enum { TOUCH_BUTTON_HEIGHT = 40, TOUCH_LABEL_HEIGHT = 8 };

/* Pictures beside the UI library's, from its number of icons on */
enum {
    ICON_SONG = UI_ICON_COUNT, ICON_WAVE, ICON_LOOP, ICON_START, ICON_VIEW,
    ICON_SELECT, ICON_COPY, ICON_CUT, ICON_PASTE, ICON_MUTE, ICON_SOLO,
    ICON_REPEAT,
};

void touch_button(struct rect r, int icon, const char *label, bool is_on,
                  int id);
/* Small capitals, for labels only */
void touch_label(struct rect r, const char *label, ui_color color);
/* A value in the pattern's letters, centred */
void touch_value(struct rect r, const char *value, ui_color color);

/* The bar at the top of the three main screens, cut off *screen. Its ids are
 * the first ones; a screen's own start at TOUCH_FIRST_ID. */
enum {
    BAR_PLAY = 1, BAR_NOTES, BAR_SONG, BAR_SOUND, BAR_UNDO, TOUCH_FIRST_ID = 10
};

void touch_bar(struct rect *screen);
/* true: the event was the bar's. Every event of a main screen goes here
 * first: it also starts a new undo step for every touch. */
bool touch_bar_event(const struct ui_event *event);

/* ---- a value between - and + ---- */

/* The ids are first_id (-), first_id + 1 (+) and slider->id. */
void touch_slider(struct rect r, struct ui_slider *slider, int first_id);
/* true: the slider used it; its value may have changed */
bool touch_slider_event(struct ui_slider *slider, int first_id,
                        const struct ui_event *event);
/* From UI_ACTIVATE_LONG: activate the target again and again until the
 * finger lifts */
void touch_repeat(int id);

/* ---- the piano: seven white keys of app's octave ---- */

/* `marked`: the note to point out, or 0 */
void touch_piano(struct rect r, int id, int marked);
/* The note played, once the finger lifts from it; TOUCH_PIANO_BUSY if the
 * event was the piano's but no note is done, 0 if it was not */
enum { TOUCH_PIANO_BUSY = -1 };
int touch_piano_event(int id, const struct ui_event *event);
extern int touch_octave;                /* 0..7 */
void touch_change_octave(int by);

/* ---- choosing from a list on a screen of its own ---- */

struct touch_choice {
    const char *title;
    int count, selected;
    void (*draw_row)(struct rect r, int index, bool focused);
    void (*chosen)(int index);
    bool can_add_sound;         /* a + makes a new instrument and chooses it */
};
void touch_choose(const struct touch_choice *choice);
/* Every instrument; `chosen` gets its index, from 0 */
void touch_choose_sound(void (*chosen)(int index));

/* ---- playing ---- */

extern bool touch_loop;                 /* Play repeats one pattern */

/* Something moves without a finger: keep calling the screens */
void touch_wake(void);
void touch_show_notes(void);            /* go to the notes at app.ord */
/* Stop, and keep the work for Resume: before the notes are left */
void touch_close_song(void);
/* Where Play starts from the notes */
void notes_play_position(int *ord, int *row);
void notes_play_started(void);
void notes_show_cursor(void);
void notes_reset(void);                 /* another song */
bool notes_is_marking(void);
/* Called ~25 times a second while something plays: redraw what changed */
void notes_poll(bool meters_moved);
void song_poll(void);

/* ---- Rockbox's own screens ---- */

/* Run one of the app's functions that show them, in the user's theme */
void touch_run_core(void (*function)(void));

#endif
