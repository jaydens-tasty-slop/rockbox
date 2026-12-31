/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Asked before the list, once: the zone in the file is one that an older
 * version saved in place of another. It can be right all the same. */
#include "authenticator.h"
#include "view_state.h"
#include "zones.h"

enum { ID_CHOOSE = 1, ID_KEEP };

static void draw(void)
{
    struct rect area = ui_screen_area(), buttons;
    char zone[ZONE_TEXT], meant[ZONE_TEXT];
    char question[96], reason[160];

    write_zone(zone, accounts.zone);
    write_zone(meant, zones[zone_meant_by_old(accounts.zone)].minutes * 60);
    rb->snprintf(question, sizeof(question), ui_tr(AUTHENTICATOR_ZONE_ASK),
                 zone);
    rb->snprintf(reason, sizeof(reason), ui_tr(AUTHENTICATOR_ZONE_REASON),
                 meant);

    ui_header(&area, ui_tr(AUTHENTICATOR_TIME_ZONE), false);
    buttons = ui_cut_button_row(&area);
    ui_button(rect_cut_left(&buttons, (buttons.w - ui_metrics.gap) / 2),
              ui_tr(AUTHENTICATOR_CHOOSE), UI_PRIMARY, ID_CHOOSE);
    rect_cut_left(&buttons, ui_metrics.gap);
    ui_button(buttons, ui_tr(AUTHENTICATOR_KEEP), UI_SECONDARY, ID_KEEP);

    ui_say_changes(area);
    rect_cut_top(&area, ui_metrics.gap / 2);
    rect_cut_top(&area, ui_metrics.gap / 2 +
                 ui_text_wrapped(area, question, ui_colors.text, UI_LEFT));
    ui_text_wrapped(area, reason, ui_colors.text_dim, UI_LEFT);
}

static bool event(const struct ui_event *event)
{
    if (event->type == UI_KEY_BACK)     /* no answer: asked again next time */
        ui_replace(&list_screen);
    else if (event->type != UI_ACTIVATE)
        return false;
    else if (event->target == ID_KEEP) {
        view_state_zone_is_right();
        ui_replace(&list_screen);
    } else {
        int meant = zone_meant_by_old(accounts.zone);
        ui_replace(&list_screen);
        zone_open_at(meant);
    }
    return true;
}

const struct ui_screen old_zone_screen = {
    .name = "oldzone", .draw = draw, .event = event,
};
