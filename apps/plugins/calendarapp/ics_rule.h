/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The rules of calendar files (RRULE), and the times in them. */
#ifndef CALENDAR_ICS_RULE_H
#define CALENDAR_ICS_RULE_H

#include "item.h"

struct ics_rule {
    struct repeat repeat;
    int count;                          /* 0: not given */
    struct moment until;                /* day NO_DAY: not given */
    bool until_is_utc;
};

/* Reads the rule; the text is cut into pieces. false: the rule is wrong, or
 * one that struct repeat can't say. */
bool ics_rule_read(struct ics_rule *rule, char *text);

/* "20261222", "20261222T140000" or the same with a Z for UTC. false: wrong. */
bool ics_moment_read(struct moment *moment, bool *is_utc, const char *text);

/* The rule as text, without its end */
void ics_rule_write(char *text, int size, const struct repeat *repeat);

/* The next piece of *text, which goes on after `separator`; NULL: no more */
char *take_piece(char **text, char separator);

#endif
