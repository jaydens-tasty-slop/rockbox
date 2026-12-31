/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Which zone the player's clock is in. */
#include "authenticator.h"
#include "view_state.h"
#include "zones.h"

#define ID_ROWS 100

/* All of the names that fit beside the zone; it must never be cut */
static const char *names_that_fit(const struct zone *zone, int width)
{
    if (!zone->names || ui_text_width(zone->first_name) > width)
        return NULL;
    return text_that_fits(width, zone->names, zone->first_name);
}

static void draw_row(struct rect r, int index, bool focused)
{
    struct rect mark = rect_cut_left(&r, ui_metrics.icon);
    char zone[ZONE_TEXT];

    (void)focused;
    if (view_state.zone_is_chosen && zone_index(accounts.zone) == index)
        ui_icon(rect_centered(mark, ui_metrics.icon, ui_metrics.icon),
                UI_ICON_CHECK, ui_colors.accent);
    rect_cut_left(&r, ui_metrics.gap);
    write_zone(zone, zones[index].minutes * 60);
    ui_list_row(r, UI_ICON_NONE, zone,
                names_that_fit(&zones[index], r.w - ui_text_width(zone) -
                                              2 * ui_metrics.gap));
}

static struct ui_list list = {
    .count = ZONE_COUNT, .draw_row = draw_row, .first_id = ID_ROWS,
};

static void draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(AUTHENTICATOR_TIME_ZONE), true);
    ui_list(area, &list);
}

static bool event(const struct ui_event *event)
{
    if (ui_list_event(&list, event) ||
        plain_menu_event(ui_tr(AUTHENTICATOR_TIME_ZONE), event))
        return true;
    if (event->type != UI_ACTIVATE)
        return false;
    if (was_saved(accounts_set_zone(zones[event->target - ID_ROWS].minutes *
                                    60))) {
        view_state_zone_is_right();
        ui_pop();
    }
    return true;
}

void zone_open(void)
{
    zone_open_at(zone_index(accounts.zone));
}

void zone_open_at(int index)
{
    static const struct ui_screen zone_screen = {
        .name = "zone", .draw = draw, .event = event,
    };

    list.area.h = 0;                    /* scrolls to the selected one */
    list.selected = index >= 0 ? index : zone_index(0);
    ui_push(&zone_screen);
}
