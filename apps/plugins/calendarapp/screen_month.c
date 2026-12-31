/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A month, and under it what is on the chosen day. */
#include "calendar.h"
#include "event_row.h"
#include "month_grid.h"
#include "state.h"
#include "store.h"
#include "texts.h"
#include "plugintexts/calendarapp.h"

enum { ID_GRID = 1, ID_DAY, ID_NEW, ID_EVENTS };

#define SLIDE_TICKS     (HZ / 4)

/* ---- what the screen shows, read when it changes ---- */

/* More than fit; the count says how many there are if it isn't reached */
#define MOST_EVENTS 24

static struct {
    unsigned version;
    int day;
    int count;
    struct occurrence events[MOST_EVENTS];
} shown;

static void read_day(void)
{
    if (shown.version == calendar_version && shown.day == chosen_day)
        return;
    shown.version = calendar_version;
    shown.day = chosen_day;
    shown.count = store_collect(chosen_day, chosen_day, shown.events,
                                MOST_EVENTS);
}

/* ---- layout ---- */

struct layout {
    struct rect weekdays;
    struct rect grid;                   /* with room for six weeks */
    struct rect weeks;                  /* the part of it that is seen */
    struct rect day, events;
};

/* A small screen leaves out the weeks the month doesn't need */
static int weeks_shown(void)
{
    return UI_SMALL ? month_grid_weeks(month_start(chosen_day)) : GRID_WEEKS;
}

/* With few lines there is the month and nothing under it; the days are drawn
 * as high as they can be */
static struct layout lay_out_month(struct rect area)
{
    struct layout layout;
    int weeks = weeks_shown();

    layout.weekdays = rect_cut_top(&area, ui_metrics.text);
    layout.grid = layout.weeks = area;
    layout.weeks.h = area.h / weeks * weeks;
    layout.grid.h = area.h / weeks * GRID_WEEKS;
    rect_cut_top(&area, area.h);
    layout.day = layout.events = area;
    return layout;
}

static struct layout lay_out(void)
{
    struct layout layout;
    struct rect area = ui_screen_area();
    int weeks = weeks_shown();
    int week_height = ui_metrics.text + 2;

    rect_cut_top(&area, ui_metrics.header);
    if (ui_has_few_lines())
        return lay_out_month(area);
    ui_cut_key_hint(&area);
    layout.weekdays = rect_cut_top(&area, ui_metrics.text);
    if (!UI_SMALL)
        week_height = area.h * 59 / 100 / GRID_WEEKS;
    layout.grid = layout.weeks = area;
    layout.grid.h = GRID_WEEKS * week_height;
    layout.weeks.h = weeks * week_height;
    rect_cut_top(&area, layout.weeks.h + 2);
    layout.day = rect_cut_top(&area, UI_TOUCH ? ui_metrics.target
                                              : ui_metrics.text + 2);
    layout.events = area;
    return layout;
}

/* ---- the slide from month to month ---- */

/* How far from its place the month is, ui_onward(), in pixels */
static struct ui_anim slide;

static void slide_from(int distance)
{
    ui_anim_start(&slide, distance, 0, SLIDE_TICKS, UI_EASE_OUT);
}

static void draw_months(const struct layout *layout)
{
    struct rect r = layout->grid;
    int offset = ui_anim_value(&slide), width = r.w + ui_metrics.margin;
    int month = month_start(chosen_day);
    struct rect previous = ui_clip(layout->weeks);

    month_grid_draw(rect_offset(r, ui_onward(offset), 0), month);
    if (offset > 0)
        month_grid_draw(rect_offset(r, ui_onward(offset - width), 0),
                        add_months(month, -1));
    if (offset < 0)
        month_grid_draw(rect_offset(r, ui_onward(offset + width), 0),
                        add_months(month, 1));
    ui_clip_restore(previous);
    if (ui_anim_running(&slide))
        ui_animate(layout->weeks);
}

/* Choose a day; the grid slides if it is in the month before or after */
static void go_to_day(int day)
{
    int month = month_start(chosen_day), width;

    width = lay_out().grid.w + ui_metrics.margin;
    choose_day(day);
    if (month_start(chosen_day) == add_months(month, 1))
        slide_from(ui_anim_value(&slide) + width);
    else if (month_start(chosen_day) == add_months(month, -1))
        slide_from(ui_anim_value(&slide) - width);
    read_day();
}

/* ---- drawing ---- */

static void draw_title(struct rect *area)
{
    struct date date = date_from_day(chosen_day);
    char title[DATE_TEXT];
    int other_things = UI_TOUCH ? 2 * (ui_metrics.target + ui_metrics.gap)
                                : ui_metrics.icon + ui_metrics.gap;

    format_month(title, date, month_name(date.month));
    struct rect bar = *area;
    bar.h = ui_metrics.header;
    bar = ui_bar_inside_corners(bar);
    if (ui_text_width(title) > bar.w - other_things)
        format_month(title, date, ui_month(date.month - 1));
    ui_header(area, title, true);
}

/* "Today, 22 Dec" or "Wed 23 Dec" */
static void format_day_line(char text[DATE_TEXT], int day)
{
    const char *nickname = day_nickname(day);
    struct date date = date_from_day(day);
    char day_and_month[DATE_TEXT];

    if (!nickname[0]) {
        format_day(text, day);
        return;
    }
    format_day_of_month(day_and_month, date);
    ui_format(text, DATE_TEXT, ui_tr(CALENDAR_AND_PART), nickname,
              day_and_month);
}

/* The day, and at the right how many of its events don't fit */
static void draw_day_line(struct rect r, int hidden)
{
    char text[DATE_TEXT];

    if (UI_TOUCH) {
        int size = ui_metrics.target - 6;
        struct rect button = rect_cut_right(&r, size);
        ui_icon_button(rect_centered(button, size, size), UI_ICON_PLUS,
                       UI_SECONDARY, ID_NEW);
        ui_target(r, ID_DAY);
        if (ui_is_pressed(ID_DAY))
            ui_fill_round(rect_inset(r, 0, 2), ui_metrics.radius,
                          ui_colors.surface_high);
        rect_cut_right(&r, ui_metrics.gap);
    }
    format_day_line(text, chosen_day);
    ui_text(r, text, ui_colors.text, UI_LEFT);
    rect_cut_left(&r, ui_text_width(text) + ui_metrics.gap);
    if (hidden > 0) {
        rb->snprintf(text, sizeof(text), "+%d", hidden);
        ui_text(r, text, ui_colors.text_dim, UI_RIGHT);
    }
}

/* The grid for who doesn't see it: the chosen day, and then its events */
static void name_day(void)
{
    char text[DATE_TEXT];

    if (!ui_is_read())
        return;
    format_day_line(text, chosen_day);
    ui_name(ID_GRID, text);
}

static void draw_nothing(struct rect r)
{
    r = rect_cut_top(&r, ui_metrics.text + ui_metrics.gap);
    if (now.is_set)
        ui_text(r, ui_tr(CALENDAR_NOTHING), ui_colors.text_dim, UI_LEFT);
    else
        ui_text(r, ui_tr(UI_SMALL ? CALENDAR_CLOCK_NOT_SET_SHORT
                                  : CALENDAR_CLOCK_NOT_SET),
                ui_colors.negative, UI_LEFT);
}

static int event_line_height(void)
{
    return UI_TOUCH ? ui_metrics.text + ui_metrics.gap
                    : ui_metrics.text + (UI_SMALL ? 1 : 4);
}

static void draw_event(struct rect row, int index)
{
    if (UI_TOUCH)
        ui_target(row, ID_EVENTS + index);
    if (ui_is_pressed(ID_EVENTS + index))
        ui_fill_round(row, ui_metrics.radius, ui_colors.surface_high);
    event_line(row, &shown.events[index]);
}

static bool is_over(int index)
{
    const struct occurrence *occurrence = &shown.events[index];

    return event_is_past(event_text(occurrence->event), occurrence->day);
}

static void draw_events(struct rect r)
{
    int height = event_line_height();

    for (int i = 0; i < shown.count && r.h >= height; i++)
        draw_event(rect_cut_top(&r, height), i);
}

/* Today what is still to come goes first if there isn't room for all */
static void draw_events_of_today(struct rect r)
{
    int height = event_line_height();

    for (int over = 0; over < 2; over++)
        for (int i = 0; i < shown.count && r.h >= height; i++)
            if (is_over(i) == over)
                draw_event(rect_cut_top(&r, height), i);
}

static void draw(void)
{
    struct layout layout = lay_out();
    struct rect area = ui_screen_area();
    int fitting = layout.events.h / event_line_height();

    draw_title(&area);
    ui_key_hint_if_room(&area, ui_tr(UI_OPEN));
    weekday_row_draw(layout.weekdays);
    ui_target(layout.weeks, ID_GRID);
    name_day();
    draw_months(&layout);
    if (ui_has_few_lines())
        return;
    draw_day_line(layout.day, shown.count - fitting);
    if (draw_loading(layout.events))
        return;
    if (shown.count)
        ui_say_changes(layout.events);
    if (!shown.count)
        draw_nothing(layout.events);
    else if (chosen_day == now.day && shown.count > fitting &&
             shown.count <= KEPT_TEXTS)
        draw_events_of_today(layout.events);
    else
        draw_events(layout.events);
}

static void enter(void)
{
    static bool was_open;

    source_colors_tell();
    ui_set_focus(ID_GRID);
    read_day();
    if (!was_open && settings.opens_agenda) {
        was_open = true;
        agenda_open();
        return;
    }
    was_open = true;
    settings.opens_agenda = false;
}

/* ---- events ---- */

static void tap_grid(int x, int y)
{
    int day = month_grid_day_at(lay_out().grid, month_start(chosen_day), x, y);

    if (day == NO_DAY)
        return;
    if (day == chosen_day)
        day_open();
    else
        go_to_day(day);
}

static void activate(const struct ui_event *event)
{
    if (event->target == ID_NEW)
        edit_open_new();
    else if (event->target >= ID_EVENTS)
        event_open(shown.events[event->target - ID_EVENTS].event, chosen_day);
    else if (event->target == ID_GRID && event->y > 0)
        tap_grid(event->x, event->y);
    else
        day_open();
}

/* Up and Down go by weeks, and held by months, one slide after the other */
static void move_vertically(const struct ui_event *event)
{
    int direction = event->type == UI_KEY_UP ? -1 : 1;

    if (event->repeat == 0)
        go_to_day(chosen_day + direction * 7);
    else if (!ui_anim_running(&slide))
        go_to_day(add_months(chosen_day, direction));
}

static bool is_sideways_on_grid(const struct ui_event *event)
{
    return rect_contains(lay_out().grid, event->start_x, event->start_y);
}

static void drag(const struct ui_event *event)
{
    int distance = ui_onward(event->x - event->start_x);

    ui_anim_start(&slide, distance, distance, 0, UI_EASE_LINEAR);
    ui_redraw_rect(lay_out().grid);
}

/* Far enough or fast enough: the next month; else back to where it was */
static void let_go(const struct ui_event *event)
{
    int distance = ui_onward(event->x - event->start_x);
    int swiped = ui_onward(ui_swipe(event));

    if (swiped)
        go_to_day(add_months(chosen_day, swiped));
    if (ui_anim_value(&slide) == distance)
        slide_from(distance);
}

static bool event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_ACTIVATE:
        activate(event);
        return true;
    case UI_ACTIVATE_LONG:
        if (event->target != ID_GRID || event->y == 0)
            return false;
        go_to_date_open();
        return true;
    case UI_KEY_LEFT:
    case UI_KEY_RIGHT:
        go_to_day(chosen_day + (event->type == ui_onward_key() ? 1 : -1));
        return true;
    case UI_KEY_UP:
    case UI_KEY_DOWN:
        move_vertically(event);
        return true;
    case UI_KEY_MENU:
        calendar_menu();
        return true;
    case UI_TOUCH_DRAG:
        if (is_sideways_on_grid(event))
            drag(event);
        return true;
    case UI_TOUCH_UP:
        if (is_sideways_on_grid(event))
            let_go(event);
        return true;
    default:
        return false;
    }
}

const struct ui_screen month_screen = {
    .name = "month", .enter = enter, .draw = draw, .event = event,
    .grid = true,               /* Left is the day before */
};
