/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef CALC_HISTORY_H
#define CALC_HISTORY_H

#include "editor.h"

#define HISTORY_SIZE 20

struct history_entry {
    char tokens[EDITOR_MAX_TOKENS + 1];
    double value;
};

struct history {
    struct history_entry entries[HISTORY_SIZE];
    int count;
};

/* The oldest falls out when it is full */
void history_add(struct history *history, const char *tokens, double value);
/* 0 is the newest */
const struct history_entry *history_get(const struct history *history,
                                        int index);

#endif
