/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the list of notes says about a file, read without opening it as a
 * note. */
#ifndef NOTES_SUMMARY_H
#define NOTES_SUMMARY_H

#include "plugin.h"

/* Of a line, enough to know what it is and for the preview */
#define LINE_START 90

struct summary {
    char title[LINE_START + 1]; /* as note_title() */
    char preview[64];           /* what comes after it, open items first */
    int open, ticked;
    bool is_empty;              /* there is nothing in it */
    bool is_cut;                /* so large that the items weren't counted
                                 * to the end */
};

/* false: it can't be read, and only the title is there */
bool summary_read(struct summary *summary, const char *path);

#endif
