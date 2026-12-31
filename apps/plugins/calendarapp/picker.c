/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "picker.h"
#include "calendar.h"
#include "event_row.h"
#include "plugintexts/calendarapp.h"

/* In the order Right goes through them */
enum { ID_WHEELS = 1, ID_WITHOUT = ID_WHEELS + PICKER_WHEELS, ID_DONE };

struct picker picker;

void picker_clear(void)
{
    memset(&picker, 0, sizeof(picker));
}

void picker_add_wheel(int min, int max, int value, bool wraps)
{
    picker.wheels[picker.count] = (struct ui_wheel){
        .min = min, .max = max, .value = value, .step = 1, .wraps = wraps,
        .id = ID_WHEELS + picker.count,
    };
    picker.count++;
}

/* ---- drawing ---- */

/* A time can be left out, a date can't */
static void name_wheels(void)
{
    static const ui_text_id time[] = { CALENDAR_HOUR, CALENDAR_MINUTE };
    static const ui_text_id date[] = {
        CALENDAR_DAY, CALENDAR_MONTH, CALENDAR_YEAR
    };
    int names = picker.without ? ARRAYLEN(time) : ARRAYLEN(date);

    for (int i = 0; i < MIN(picker.count, names); i++)
        ui_name(ID_WHEELS + i, ui_tr(picker.without ? time[i] : date[i]));
}

/* A time is read from the left in every language, a date isn't */
static void draw_wheels(struct rect r)
{
    bool mirrored = ui_mirrored;

    if (picker.is_without) {
        ui_text(r, picker.without, ui_colors.text, UI_CENTER);
        return;
    }
    name_wheels();
    if (picker.without)
        ui_mirror_pause();
    for (int i = 0; i < picker.count; i++)
        ui_wheel(rect_column(r, i, picker.count, ui_metrics.gap),
                 &picker.wheels[i]);
    ui_mirror_resume(mirrored);
}

static void draw_toggle(struct rect r)
{
    int radius = ui_metrics.radius;

    ui_target(r, ID_WITHOUT);
    if (ui_is_pressed(ID_WITHOUT) || ui_is_focused(ID_WITHOUT))
        ui_fill_round(r, radius, ui_colors.surface_high);
    r = rect_inset(r, ui_metrics.gap, 0);
    ui_toggle(rect_cut_right(&r, UI_SMALL ? 18 : 48), picker.is_without);
    ui_text(r, picker.without, ui_colors.text, UI_LEFT);
}

static void draw_note(struct rect *area)
{
    int height = ui_text_wrapped_height(area->w, picker.note);

    ui_text_wrapped(rect_cut_bottom(area, height), picker.note,
                    ui_colors.text_dim, UI_CENTER);
    rect_cut_bottom(area, ui_metrics.gap);
}

static void draw(void)
{
    struct rect area = ui_screen_area();
    char line[DATE_TEXT] = "";

    ui_header(&area, picker.title, false);
    ui_key_hint(&area, ui_tr(UI_DONE), ui_tr(UI_NEXT));
    if (UI_TOUCH)
        ui_button(ui_cut_buttons(&area), ui_tr(UI_DONE),
                  UI_PRIMARY, ID_DONE);
    rect_cut_bottom(&area, ui_metrics.gap);
    if (picker.note)
        draw_note(&area);
    if (picker.without)
        draw_toggle(rect_cut_bottom(&area, ui_metrics.row));
    if (picker.changed) {
        picker.changed(line);
        ui_text(rect_cut_bottom(&area, ui_metrics.text + ui_metrics.gap),
                line, ui_colors.text, UI_CENTER);
    }
    draw_wheels(rect_centered(area, area.w, MIN(area.h, area.w * 3 / 4)));
}

/* ---- events ---- */

static int last_field(void)
{
    return picker.without ? ID_WITHOUT : ID_WHEELS + picker.count - 1;
}

/* Right goes through the wheels and what is under them, and round again.
 * Left goes back that way, and from the first one leaves the screen. In a
 * language read from the right it is the other way round. */
static bool step_through_fields(enum ui_event_type direction)
{
    int focus = ui_focus();
    int first = picker.is_without ? ID_WITHOUT : ID_WHEELS;

    if (!ui_is_focused(focus))
        return false;
    if (direction == ui_onward_key()) {
        focus++;
        if (focus == ID_WHEELS + picker.count)
            focus = ID_WITHOUT;
        ui_set_focus_only(focus > last_field() ? first : focus);
    } else if (focus <= first)
        return false;
    else
        ui_set_focus_only(focus == ID_WITHOUT ? ID_WHEELS + picker.count - 1
                                              : focus - 1);
    return true;
}

static bool wheels_event(const struct ui_event *event)
{
    if (picker.is_without)
        return false;
    for (int i = 0; i < picker.count; i++)
        if (ui_wheel_event(&picker.wheels[i], event))
            return true;
    return false;
}

static void finish(void)
{
    void (*done)(void) = picker.done;

    ui_pop();
    done();
}

static bool event(const struct ui_event *event)
{
    bool is_step = event->type == UI_KEY_RIGHT || event->type == UI_KEY_LEFT;

    if (is_step && step_through_fields(event->type))
        return true;
    if (!is_step && wheels_event(event))
        return true;
    if (event->type == UI_KEY_SELECT && ui_focus() != ID_WITHOUT) {
        finish();
        return true;
    }
    if (event->type != UI_ACTIVATE)
        return false;
    if (event->target == ID_WITHOUT)
        picker.is_without = !picker.is_without;
    else if (event->target == ID_DONE)
        finish();
    return true;
}

static struct {
    int values[PICKER_WHEELS];
    bool is_without;
} opened_with;

bool picker_has_changed(void)
{
    if (picker.is_without != opened_with.is_without)
        return true;
    for (int i = 0; i < picker.count; i++)
        if (picker.wheels[i].value != opened_with.values[i])
            return true;
    return false;
}

void picker_open(void)
{
    static const struct ui_screen picker_screen = {
        .name = "picker", .draw = draw, .event = event,
    };

    opened_with.is_without = picker.is_without;
    for (int i = 0; i < picker.count; i++)
        opened_with.values[i] = picker.wheels[i].value;
    ui_push(&picker_screen);
    ui_set_focus(picker.is_without ? ID_WITHOUT : ID_WHEELS);
}

/* ---- dates ---- */

enum { WHEEL_DAY, WHEEL_MONTH, WHEEL_YEAR };

static void (*date_done)(int day);

static int date_on_wheels(void)
{
    return day_from_date((struct date){
        .day = picker.wheels[WHEEL_DAY].value,
        .month = picker.wheels[WHEEL_MONTH].value,
        .year = picker.wheels[WHEEL_YEAR].value,
    });
}

/* The day wheel ends where the month does */
static void date_changed(char text[DATE_TEXT])
{
    struct ui_wheel *day = &picker.wheels[WHEEL_DAY];
    char week[4];

    day->max = ui_days_in_month(picker.wheels[WHEEL_YEAR].value,
                                picker.wheels[WHEEL_MONTH].value);
    day->value = MIN(day->value, day->max);
    rb->snprintf(week, sizeof(week), "%d", iso_week_of(date_on_wheels()));
    ui_format(text, DATE_TEXT, ui_tr(CALENDAR_WEEKDAY_AND_WEEK),
              ui_has_few_lines() ? weekday_short_name(date_on_wheels())
                                 : weekday_name(date_on_wheels()), week);
}

static void date_finished(void)
{
    date_done(date_on_wheels());
}

void pick_date(const char *title, int day, int first_year,
               void (*done)(int day))
{
    static const char *months[12];
    struct date date = date_from_day(day);

    for (int i = 0; i < 12; i++)
        months[i] = ui_month(i);
    picker_clear();
    picker.title = title;
    picker.done = date_finished;
    picker.changed = date_changed;
    date_done = done;
    picker_add_wheel(1, 31, date.day, true);
    picker_add_wheel(1, 12, date.month, true);
    picker.wheels[WHEEL_MONTH].names = months;
    picker_add_wheel(first_year, LAST_YEAR, date.year, false);
    picker_open();
}
