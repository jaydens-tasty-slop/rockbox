/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The events of all files. Each is read once, when Calendar opens; what is
 * kept of an event is when it happens and where in which file it is. Its
 * text is read from there when it shows.
 *
 * The files: the memos (memo.h) of the calendar before this one, which go on
 * being used for all they can hold; EVENTS_FILE for the user's other events;
 * and the calendar files in IMPORT_DIR, which are only read. */
#ifndef CALENDAR_STORE_H
#define CALENDAR_STORE_H

#include "item.h"
#include "zone.h"
#include "lib/ui/ui_files.h"

#define MEMO_FILE   PLUGIN_APPS_DATA_DIR "/.memo"
#define EVENTS_FILE PLUGIN_APPS_DATA_DIR "/calendar.ics"
#define IMPORT_DIR  "/Calendar"

enum { SOURCE_MEMOS, SOURCE_EVENTS, SOURCE_IMPORTS, MAX_SOURCES = 14 };

struct source {
    char file_name[64];                 /* in IMPORT_DIR */
    char label[32];                     /* what the user sees */
    uint16_t events;
    uint16_t unread_rules;              /* events with only their first day */
    uint16_t unread_dates;              /* with exceptions or added dates
                                         * missing */
    uint16_t unread_events;             /* no usable date */
    uint16_t left_out;                  /* no room for them */
    bool is_unreadable;
    bool has_card_fault;                /* it can't be changed */
};

/* The memory is the store's from here on. `today` decides which events go
 * first if there isn't room for all; NO_DAY: not known. */
void store_open(void *memory, size_t size, int today);
/* Read all files (again), with UTC times shown in this zone */
void store_start_loading(const struct zone *zone);
/* Go on with it for some ticks; true: there is more to do */
bool store_load(int ticks);
bool store_is_loading(void);
int store_load_permille(void);
/* Close all files. Reading an event's text opens them again. */
void store_close(void);

int store_source_count(void);
const struct source *store_source(int source);
int store_event_count(void);
/* Files in IMPORT_DIR that are too many, or have too long a name */
int store_skipped_files(void);

/* ---- when events happen ---- */

struct occurrence { uint16_t day, event; };

/* The first `most` of them from day `from` to `to`, in order. An event that
 * lasts for days is on each of them. */
int store_collect(int from, int to, struct occurrence *list, int most);

/* For a grid of days: which sources have events on each. Bits, those of
 * sources from the eighth on together. */
void store_mark_days(int from, int count, uint8_t *marks);

int event_source(int event);
int event_minute(int event);            /* or ALL_DAY */
bool event_is_own(int event);           /* the user's: can be changed */

/* ---- what they say ---- */

/* Read it from its file. NULL: the card doesn't give it. What it returns is
 * good until the next call to the store. */
const struct item *store_read(int event);

/* ---- the user's events ---- */

/* UI_FILE_NOT_SAVED: the card can't be written, and nothing has changed.
 * UI_FILE_HALF_SAVED: the card failed halfway. The change may be made or not,
 * or an event be there twice; nothing may be read or changed before
 * store_start_loading().
 * Numbers of events are different after each. `item` is the caller's, not
 * what store_read() returned. */
enum ui_file_result store_add(const struct item *item);
enum ui_file_result store_delete(int event);
enum ui_file_result store_change(int event, const struct item *item);

#endif
