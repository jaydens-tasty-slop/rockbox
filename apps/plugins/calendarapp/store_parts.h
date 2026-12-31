/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the files of the store share. The rest of Calendar uses store.h. */
#ifndef CALENDAR_STORE_PARTS_H
#define CALENDAR_STORE_PARTS_H

#include "store.h"
#include "ics.h"
#include "memo.h"

/* ---- the table: store_table.c ---- */

/* The largest values of fields in struct event */
#define NEVER_ENDS      ((1 << 17) - 1)
#define MINUTE_ALL_DAY  ((1 << 11) - 1)
#define MOST_EXTRA_DAYS ((1 << 7) - 1)
#define LARGEST_FILE    (1 << 25)

struct event {
    int32_t first_day : 18;
    uint32_t source : 6;
    uint32_t rule : 8;          /* index in rules; 0: once */
    uint32_t last_day : 17;     /* that it is on; NEVER_ENDS */
    uint32_t minute : 11;
    uint32_t has_exceptions : 1;
    uint32_t spare : 3;
    uint32_t offset : 25;       /* in the source's file */
    uint32_t extra_days : 7;    /* how many more than one it lasts each time
                                 * it repeats */
};
_Static_assert(sizeof(struct event) == 12, "events take more memory");

/* What belongs to an event but few have. While a file is read there are also
 * notes about UIDs in it: an event that repeats, and one that takes the
 * place of a repeating one on a day, find each other by them. */
enum { NOTE_REPEATS = 0xffff, NOTE_REPLACES = 0xffff };
struct note {
    uint32_t uid_hash;
    uint16_t event;             /* or NOTE_REPLACES */
    uint16_t day;               /* that it isn't on; or NOTE_REPEATS */
};

/* The events grow from the start of the memory and the notes from its end */
extern struct event *events;
extern struct note *notes, *notes_end;
extern int event_count;
extern struct repeat rules[];
extern struct source sources[MAX_SOURCES];
extern int source_count;

/* No events, and only the user's own files */
void table_clear(void);
/* Returns the number of the event, or -1 if it isn't in the list */
int list_event(const struct item *item, int source);
void unlist_event(int number);
/* A file is read: a changed day becomes one that the repeating event isn't
 * on, and the notes about UIDs go */
void settle_notes(void);

/* ---- the files, read: store_files.c ---- */

/* One reader for all: loading is over before texts are read */
union reader {
    struct item item;           /* first in both */
    struct memo_reader memo;
    struct ics_reader ics;
};
extern union reader reader;
extern int open_file;           /* or -1 */

const char *source_path(int source);
/* The file stays open for the next text, which is often in the same one */
bool open_at(int source, uint32_t offset);
/* Times in UTC are shown in this zone from now on */
void set_reader_zone(const struct zone *zone);
void start_reader(int source, uint32_t offset);
/* true: reader.item is complete, after *used bytes */
bool feed_reader(int source, const char *data, int size, int *used);
bool finish_reader(int source);
/* The event at `offset` into reader.item */
bool read_item_at(int source, uint32_t offset);

/* ---- loading: store_load.c ---- */

/* Where EVENTS_FILE's last END:VCALENDAR is; 0: it has none */
extern uint32_t calendar_end;

#endif
