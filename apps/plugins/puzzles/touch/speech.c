/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "speech.h"

#if UI_SPEECH

/* The one on the screen: only its number comes with an entry */
static struct gui_synclist *said_list;

static int say_entry(int entry, void *data)
{
    char text[80];

    ui_say_now(said_list->callback_get_item_name(entry, data, text,
                                                 sizeof(text)));
    return 0;
}

void say_menu_aloud(struct gui_synclist *list, const char *title)
{
    said_list = list;
    rb->gui_synclist_set_voice_callback(list, say_entry);
    if (!title)
        return;
    ui_say_now(title);
    rb->talk_force_enqueue_next();      /* the first entry waits for it */
}

void say_outcome_aloud(midend *game)
{
    static int last_status;
    int status = midend_status(game);

    if (status != last_status && status != 0)
        ui_say_now(status > 0 ? "Solved!" : "Lost");
    last_status = status;
}

#endif /* UI_SPEECH */
