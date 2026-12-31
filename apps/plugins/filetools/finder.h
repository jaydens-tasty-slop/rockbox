/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The search itself, in small steps. What it finds goes to results.h. */
#ifndef FILETOOLS_FINDER_H
#define FILETOOLS_FINDER_H

#include "results.h"

enum finder_start_result {
    FINDER_STARTED, FINDER_NO_WORDS, FINDER_NO_PLACE, FINDER_CARD_FULL
};
enum finder_start_result finder_start(const struct search *search);
/* false: finished, by itself or because the card is full */
bool finder_step(void);
/* At any time, also when it isn't running */
void finder_stop(void);
bool finder_is_running(void);

int finder_seen(void);                  /* names looked at */
const char *finder_place(void);         /* the folder it is in */
bool finder_was_cut_short(void);        /* the card was full */
/* Folders that can't be read, and files whose path is too long to open */
int finder_not_seen(void);

#endif
