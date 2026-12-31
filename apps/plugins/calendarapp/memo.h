/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The memo file of the calendar before this one: a line for each event,
 *
 *     DDMMYYYYwtText
 *
 * where w is the weekday (0: Monday) and t what it does: 0 weekly, 1 monthly,
 * 2 yearly, 3 once. */
#ifndef CALENDAR_MEMO_H
#define CALENDAR_MEMO_H

#include "item.h"

/* The old plugin shows this many bytes of a text, with the end */
#define MEMO_TITLE_SIZE 64
#define MEMO_LINE_SIZE  (MEMO_TITLE_SIZE + 12)

/* Reads a file a piece at a time, as struct ics_reader does. A line that is
 * no event gives an item with start.day NO_DAY. */
struct memo_reader {
    struct item item;

    /* the reader's own */
    char line[TITLE_SIZE + 16];         /* what is used of a line */
    int line_length;
    bool line_was_cut;
    uint32_t position, line_start;
};

void memo_start(struct memo_reader *reader, uint32_t offset);
bool memo_read(struct memo_reader *reader, const char *data, int size,
               int *used);
/* After the last bytes: the last line may have no end */
bool memo_finish(struct memo_reader *reader);

/* Can a memo say all of the event? */
bool memo_can_hold(const struct item *item);
/* The line with its end. Returns its length. */
int memo_write(char line[MEMO_LINE_SIZE], const struct item *item);

#endif
