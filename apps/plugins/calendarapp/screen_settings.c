/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "calendar.h"
#include "event_row.h"
#include "picker.h"
#include "state.h"
#include "texts.h"
#include "lang.h"
#include "plugintexts/calendarapp.h"

enum { ID_WEEK_START = 1, ID_WEEK_NUMBERS, ID_ZONE, ID_SUMMER };

static const ui_text_id summer_names[SUMMER_CHOICES] = {
    [SUMMER_NONE] = CALENDAR_SUMMER_NONE,
    [SUMMER_EUROPE] = CALENDAR_SUMMER_EUROPE,
    [SUMMER_NORTH_AMERICA] = CALENDAR_SUMMER_NORTH_AMERICA,
};

static void choose_week_start(void)
{
    const char *names[7];
    int chosen;

    for (int i = 0; i < 7; i++)
        names[i] = ui_tr(CALENDAR_MONDAY + i);
    chosen = ui_choose(ui_tr(CALENDAR_WEEKS_BEGIN), names, 7,
                       settings.first_weekday);

    if (chosen < 0)
        return;
    settings.first_weekday = chosen;
    calendar_changed();
}

static void toggle_week_numbers(void)
{
    settings.week_numbers = !settings.week_numbers;
}

/* ---- the time zone ---- */

enum { WHEEL_HOURS, WHEEL_QUARTERS };

static int offset_on_wheels(void)
{
    int hours = picker.wheels[WHEEL_HOURS].value;
    int minutes = picker.wheels[WHEEL_QUARTERS].value * 15;

    return hours * 60 + (hours < 0 ? -minutes : minutes);
}

static void zone_changed(char text[DATE_TEXT])
{
    if (!picker.is_without)
        format_offset(text, offset_on_wheels());
}

static void zone_done(void)
{
    settings.zone_is_set = !picker.is_without;
    settings.zone_offset = offset_on_wheels();
    calendar_reload();
}

static void edit_zone(void)
{
    static const char *const quarters[] = { ":00", ":15", ":30", ":45" };

    picker_clear();
    picker.title = ui_tr(CALENDAR_TIME_ZONE);
    picker.without = ui_tr(CALENDAR_LEAVE_IN_UTC);
    picker.is_without = !settings.zone_is_set;
    picker.note = ui_tr(CALENDAR_IN_WINTER);
    picker.changed = zone_changed;
    picker.done = zone_done;
    picker_add_wheel(-12, 14, settings.zone_offset / 60, false);
    picker_add_wheel(0, 3, abs(settings.zone_offset) % 60 / 15, false);
    picker.wheels[WHEEL_QUARTERS].names = quarters;
    picker_open();
}

static void choose_summer(void)
{
    const char *names[SUMMER_CHOICES];
    int chosen;

    ui_tr_all(names, summer_names, SUMMER_CHOICES);
    chosen = ui_choose(ui_tr(CALENDAR_SUMMER_TIME), names, SUMMER_CHOICES,
                       settings.summer_time);

    if (chosen < 0 || chosen == settings.summer_time)
        return;
    settings.summer_time = chosen;
    calendar_reload();
}

/* ---- the screen ---- */

static void draw(void)
{
    struct rect area = ui_screen_area();
    int height = UI_TOUCH ? ui_metrics.row : ui_metrics.text + 5;
    char offset[DATE_TEXT];
    const char *zone = ui_tr(CALENDAR_NOT_SET);

    ui_header(&area, ui_tr(LANG_SETTINGS), false);
    ui_key_hint_if_room(&area, ui_tr(UI_CHANGE));
    if (settings.zone_is_set) {
        format_offset(offset, settings.zone_offset);
        zone = offset;
    }
    value_row(rect_cut_top(&area, height), ui_tr(CALENDAR_WEEKS_BEGIN),
              ui_tr(CALENDAR_MONDAY + settings.first_weekday), ID_WEEK_START);
    value_row(rect_cut_top(&area, height), ui_tr(CALENDAR_WEEK_NUMBERS),
              ui_tr(settings.week_numbers ? LANG_ON : LANG_OFF),
              ID_WEEK_NUMBERS);
    value_row(rect_cut_top(&area, height), ui_tr(CALENDAR_TIME_ZONE), zone,
              ID_ZONE);
    value_row(rect_cut_top(&area, height), ui_tr(CALENDAR_SUMMER_TIME),
              ui_tr(summer_names[settings.summer_time]), ID_SUMMER);
}

static bool event(const struct ui_event *event)
{
    static void (*const actions[])(void) = {
        [ID_WEEK_START] = choose_week_start,
        [ID_WEEK_NUMBERS] = toggle_week_numbers,
        [ID_ZONE] = edit_zone, [ID_SUMMER] = choose_summer,
    };

    if (event->type != UI_ACTIVATE)
        return false;
    actions[event->target]();
    return true;
}

void settings_open(void)
{
    static const struct ui_screen settings_screen = {
        .name = "settings", .draw = draw, .event = event,
    };

    ui_push(&settings_screen);
}
