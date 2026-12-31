/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A menu for the on-screen pad's Start in a game that has none of its own:
 *   PAD_PAUSE_MENU("Name")
 * defines pad_pause_menu(), true when the game is to end. The game's canvas
 * is black afterwards. */
#ifndef PLUGIN_PAD_PAUSE_H
#define PLUGIN_PAD_PAUSE_H

#define PAD_PAUSE_MENU(title)                                            \
static bool pad_pause_menu(void)                                         \
{                                                                        \
    MENUITEM_STRINGLIST(menu, title, NULL, "Resume game", "Quit");       \
    int selected = 0;                                                    \
                                                                         \
    rb->button_clear_queue();                                            \
    int chosen = rb->do_menu(&menu, &selected, NULL, false);             \
    return chosen != 0 && chosen != GO_TO_PREVIOUS &&                    \
           chosen != GO_TO_ROOT;                                         \
}

#endif
