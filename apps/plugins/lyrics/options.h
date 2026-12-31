/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the user chose. The file is lrcplayer.cfg, as it was for the plugin
 * this one replaces, and what both have is called the same in it. */
#ifndef LYRICS_OPTIONS_H
#define LYRICS_OPTIONS_H

#include "plugin.h"

enum fill { FILL_OFF, FILL_WORDS, FILL_ALL };

struct options {
    int text_size;                      /* 0, 1 or 2 */
    int align;                          /* enum ui_align */
    int fill;                           /* enum fill */
    bool keep_awake;
    bool read_tags;
    int encoding;                       /* a codepage; -1: the player's */
    char folder[64];                    /* "/Lyrics" */
    bool introduced;                    /* the first notice was shown */
};
extern struct options options;

void options_load(void);
void options_save(void);                /* if something changed */

/* The app's menu, with the screen's own `actions` first. Returns the action
 * chosen, or -1. The settings are changed in here. */
int options_menu(const char *const *actions, int action_count);

#endif
