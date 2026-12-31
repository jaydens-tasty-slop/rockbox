/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox YP3 port
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
#include "plugin.h"
#include "reader_screens.h"

enum { ID_PLACE = 1, ID_GO };

static struct ui_slider place = { .min = 0, .max = 100, .step = 1, .id = ID_PLACE };

static void go_to_enter(void)
{
    place.value = book_progress() / 10;
    ui_set_focus(ID_PLACE);
}

static void go_to_draw(void)
{
    struct rect area = ui_screen_area();
    char percent[8];

    ui_header(&area, ui_tr(READER_GO_TO), false);
    ui_key_hint_if_room(&area, ui_tr(READER_GO));
    ui_button(ui_cut_buttons(&area), ui_tr(READER_GO), UI_PRIMARY, ID_GO);
    ui_slider(rect_cut_bottom(&area, ui_metrics.button + ui_metrics.gap), &place);
    rb->snprintf(percent, sizeof(percent), "%d%%", place.value);
    ui_digits(rect_centered(area, area.w, area.h / 2), percent, ui_colors.text, UI_CENTER);
}

static bool go_to_event(const struct ui_event *event)
{
    if (ui_slider_event(&place, event))
        return true;
    if (event->type != UI_ACTIVATE)
        return false;
    /* A tap on the slider sets it; only with keys is Select there also Go. */
    if (UI_TOUCH && event->target == ID_PLACE)
        return true;
    book_go_to_progress(place.value * 10);
    ui_pop();
    return true;
}

const struct ui_screen go_to_screen = {
    .name = "go to", .enter = go_to_enter, .draw = go_to_draw, .event = go_to_event,
};
