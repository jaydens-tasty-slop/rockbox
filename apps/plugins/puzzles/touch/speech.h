/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The front end for keys (../rockbox.c) aloud, where Rockbox's menus speak:
 * its lists, and how a game ended. The puzzles themselves are for the eye. */
#ifndef PUZZLES_SPEECH_H
#define PUZZLES_SPEECH_H

#include "lib/ui/ui.h"
#include "src/puzzles.h"

/* A list for rb->do_menu(), from its callback: the title, if there is one,
 * and then the entry that is chosen */
#define say_menu(list, title) \
    do { if (ui_speaks()) say_menu_aloud(list, title); } while (0)
/* The same for a list that a loop of the front end's own shows */
#define say_list(list, title) \
    do { if (ui_speaks()) { say_menu_aloud(list, title); \
                            rb->gui_synclist_speak_item(list); } } while (0)

/* After a key: "Solved!", once */
#define say_outcome(game) \
    do { if (ui_speaks()) say_outcome_aloud(game); } while (0)

void say_menu_aloud(struct gui_synclist *list, const char *title);
void say_outcome_aloud(midend *game);

#endif
