/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How the screens of Calendar open each other, and what they share. */
#ifndef CALENDAR_H
#define CALENDAR_H

#include "lib/ui/ui.h"
#include "lib/ui/ui_files.h"
#include "item.h"

/* The player's clock, looked at once a second */
struct now {
    bool is_set;                /* false: the player has forgotten the time */
    int day, minute;            /* day: NO_DAY if it isn't set */
};
extern struct now now;

/* The day all screens are about */
extern int chosen_day;
void choose_day(int day);       /* the nearest that can be browsed */

/* Counts up when events, settings or the date may have changed */
extern unsigned calendar_version;
/* That has happened: the screen reads again what it shows */
void calendar_changed(void);
/* Read all the files again */
void calendar_reload(void);
/* Else says so. Half saved, it reads all again, and goes back to the months:
 * the numbers of events are others then. */
bool calendar_was_saved(enum ui_file_result result);

/* Always at the bottom of the stack */
extern const struct ui_screen month_screen;

/* Each of these puts its screen on top */
void day_open(void);
void agenda_open(void);
void event_open(int event, int day);
void edit_open_new(void);
void edit_open(int event);
bool edit_may_leave(void);              /* asks if a change would be lost */
void go_to_date_open(void);
void settings_open(void);
void files_open(void);

/* The menu, the same on all screens */
void calendar_menu(void);

/* What takes the place of events while they are read; false: they are */
bool draw_loading(struct rect r);

#endif
