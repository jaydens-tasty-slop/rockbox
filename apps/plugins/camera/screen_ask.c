/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Asked when music plays: the camera needs its memory. */
#include "camera.h"
#include "memory.h"

enum { ID_NO = 1, ID_YES };

static void draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, "Camera", false);
    ui_key_hint_if_room(&area, "Choose");
    rect_cut_bottom(&area, UI_TOUCH ? 0 : ui_metrics.gap);
    ui_button_pair(&area,
                   (struct ui_choice){ UI_SMALL ? "No" : "Not now",
                                       UI_SECONDARY, ID_NO },
                   (struct ui_choice){ UI_SMALL ? "Yes" : "Stop it",
                                       UI_PRIMARY, ID_YES });
    ui_message(area, UI_ICON_NOTE, "Stop the music?",
               "The camera needs the memory that music plays from.");
}

static void enter(void)
{
    ui_set_focus(ID_YES);
}

static bool event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return false;
    if (event->target == ID_NO || !memory_take())
        ui_quit();
    else
        ui_replace(camera_first_screen());
    return true;
}

const struct ui_screen ask_screen = {
    .name = "ask", .enter = enter, .draw = draw, .event = event,
};
