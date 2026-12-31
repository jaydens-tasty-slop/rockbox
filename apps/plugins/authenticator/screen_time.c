/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The two things that codes from the time depend on: the player's clock, and
 * the zone it is in. The world time says whether both are right. */
#include "authenticator.h"
#include "moment.h"
#include "zones.h"

#define TICK_HZ 5

enum { ID_SET_CLOCK = 1, ID_ZONE };

static struct moment now;

struct layout { struct rect time, world, rows, note; };

static struct layout lay_out(void)
{
    struct layout layout;
    struct rect area = ui_screen_area();

    rect_cut_top(&area, ui_metrics.header);
    layout.time = rect_cut_top(&area, area.h / 4);
    layout.world = rect_cut_top(&area, ui_metrics.text + ui_metrics.gap);
    rect_cut_top(&area, ui_metrics.gap);
    layout.rows = rect_cut_top(&area, 2 * ui_metrics.row);
    rect_cut_top(&area, ui_metrics.gap);
    layout.note = area;
    return layout;
}

/* ---- drawing ---- */

static void draw_local_time(struct rect r)
{
    char text[TIME_TEXT] = "--:--:--";
    int hour = now.local.tm_hour;

    if (now.is_set && rb->global_settings->timeformat) {
        ui_text(rect_cut_right(&r, ui_text_width(ui_tr(UI_PM)) +
                                   ui_metrics.gap),
                ui_tr(hour < 12 ? UI_AM : UI_PM), ui_colors.text, UI_RIGHT);
        rb->snprintf(text, sizeof(text), "%d:%02d:%02d",
                     ui_clock_hour(hour), now.local.tm_min,
                     now.local.tm_sec);
    } else if (now.is_set)
        rb->snprintf(text, sizeof(text), "%02d:%02d:%02d", hour,
                     now.local.tm_min, now.local.tm_sec);
    r = rect_centered(r, r.w, ui_digits_fit(r.w, r.h * 4 / 5, "00:00:00"));
    ui_digits(r, text, now.is_set ? ui_colors.text : ui_colors.text_dim,
              UI_CENTER);
}

static void draw_time(const struct layout *layout)
{
    char time[TIME_TEXT], world[80], world_short[24];
    struct tm utc = moment_utc_time_of_day(&now);

    draw_local_time(layout->time);
    rb->snprintf(time, sizeof(time), "%02d:%02d:%02d", utc.tm_hour,
                 utc.tm_min, utc.tm_sec);
    rb->snprintf(world, sizeof(world), ui_tr(AUTHENTICATOR_WORLD_TIME), time);
    rb->snprintf(world_short, sizeof(world_short), "UTC: %s", time);
    if (now.is_set)
        ui_text(layout->world, text_that_fits(layout->world.w, world,
                                              world_short), ui_colors.text_dim,
                UI_CENTER);
    else
        ui_text(layout->world, ui_tr(AUTHENTICATOR_CLOCK_NOT_SET),
                ui_colors.negative, UI_CENTER);
}

static void draw_row(struct rect r, enum ui_icon icon, const char *label,
                     const char *value, int id)
{
    ui_target(r, id);
    ui_row_background(r, id);
    ui_list_row(rect_inset(r, ui_metrics.gap, 0), icon, label, value);
}

static void draw(void)
{
    struct rect area = ui_screen_area();
    struct layout layout = lay_out();
    char zone[ZONE_TEXT];

    ui_header(&area, ui_tr(AUTHENTICATOR_TIME), true);
    draw_time(&layout);
    write_zone(zone, accounts.zone);
    draw_row(rect_row(layout.rows, 0, 2, 0), UI_ICON_CLOCK,
             ui_tr(AUTHENTICATOR_SET_CLOCK), NULL, ID_SET_CLOCK);
    draw_row(rect_row(layout.rows, 1, 2, 0), UI_ICON_SETTINGS,
             ui_tr(AUTHENTICATOR_ZONE), zone, ID_ZONE);
    draw_advice(layout.note, ui_tr(AUTHENTICATOR_SUMMER_TIME));
}

/* ---- */

static void tick(void)
{
    struct moment before = now;
    struct layout layout = lay_out();

    now = moment_now();
    if (now.local.tm_sec != before.local.tm_sec ||
        now.is_set != before.is_set)
        ui_redraw_rect(rect_union(layout.time, layout.world));
}

static void enter(void)
{
    now = moment_now();
}

static bool event(const struct ui_event *event)
{
    if (plain_menu_event(ui_tr(AUTHENTICATOR_TIME_AND_ZONE), event))
        return true;
    if (event->type != UI_ACTIVATE)
        return false;
    if (event->target == ID_SET_CLOCK)
        set_clock_open();
    else
        zone_open();
    return true;
}

void time_open(void)
{
    static const struct ui_screen time_screen = {
        .name = "time", .enter = enter, .draw = draw, .event = event,
        .tick = tick, .tick_hz = TICK_HZ,
    };

    ui_push(&time_screen);
    ui_set_focus(ID_SET_CLOCK);
}
