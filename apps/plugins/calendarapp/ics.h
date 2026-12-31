/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Calendar files (.ics, iCalendar, RFC 5545), read a piece at a time: a file
 * may be of any size, and what is in it may be anything. */
#ifndef CALENDAR_ICS_H
#define CALENDAR_ICS_H

#include "item.h"
#include "zone.h"

#define ICS_LINE_SIZE 1024              /* what is used of a line */
#define ICS_NAME_SIZE 32

struct ics_reader {
    struct item item;                   /* the event read last */
    char calendar_name[ICS_NAME_SIZE];  /* "" if the file gives none */
    uint32_t calendar_end;              /* where its last END:VCALENDAR is;
                                         * 0: none yet */

    /* the reader's own */
    struct zone zone;
    char line[ICS_LINE_SIZE];
    int line_length;
    bool line_was_cut, line_has_ended;
    uint32_t position, line_start;
    int depth;                          /* 0: outside an event, 1: in it, more:
                                         * in a part of it */
    struct ics_details {
        struct moment until;
        int count, start_shift, duration;
        int rules;                      /* RRULE lines */
        bool until_is_utc, has_unread_rule;
    } details;
};

/* `offset`: where in the file the data begins */
void ics_start(struct ics_reader *reader, const struct zone *zone,
               uint32_t offset);

/* Give it the next bytes. true: an event is complete in reader->item, and
 * the bytes after the first *used are to be given again. An event with no
 * date that can be used has start.day NO_DAY. */
bool ics_read(struct ics_reader *reader, const char *data, int size,
              int *used);
/* After the last bytes; true: one more event */
bool ics_finish(struct ics_reader *reader);

/* The event as text for a file. Returns its length. */
#define ICS_EVENT_SIZE 768
int ics_write(char text[ICS_EVENT_SIZE], const struct item *item,
              uint32_t unique, struct moment now);

/* What a file needs before and after its events */
#define ICS_HEAD "BEGIN:VCALENDAR\r\nVERSION:2.0\r\n" \
                 "PRODID:-//Rockbox//Calendar//EN\r\n"
#define ICS_TAIL "END:VCALENDAR\r\n"

#endif
