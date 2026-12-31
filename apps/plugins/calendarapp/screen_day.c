/* SPDX-License-Identifier: GPL-2.0-or-later */
/* All that is on the chosen day. */
#include "calendar.h"
#include "event_row.h"
#include "store.h"
#include "texts.h"
#include "plugintexts/calendarapp.h"

enum { ID_NEW = 1, ID_ROWS };

#define MOST_EVENTS 64

static struct occurrence events[MOST_EVENTS];

static void draw_row(struct rect r, int index, bool focused)
{
    if (focused && UI_SMALL)
        rect_cut_left(&r, ui_metrics.gap);  /* away from the focus's bar */
    event_row(r, &events[index]);
}

static struct ui_list list = { .first_id = ID_ROWS, .draw_row = draw_row };

/* How far the list is from its place, ui_onward() */
static struct ui_anim slide;

/* ---- drawing ---- */

/* Two buttons leave no room for the weekday in a touch screen's title */
static void format_title(char title[DATE_TEXT])
{
    struct date date = date_from_day(chosen_day);

    if (UI_TOUCH)
        format_day_of_month(title, date);
    else
        format_day(title, chosen_day);
}

static void draw_day_line(struct rect r)
{
    const char *nickname = day_nickname(chosen_day);
    const char *weekday = weekday_name(chosen_day);
    int year = date_from_day(chosen_day).year;
    char text[DATE_TEXT], week[DATE_TEXT], year_text[8];

    rb->snprintf(week, sizeof(week), ui_tr(CALENDAR_WEEK),
                 iso_week_of(chosen_day));
    if (!UI_TOUCH)
        rb->strlcpy(text, nickname, sizeof(text));
    else if (nickname[0])
        ui_format(text, sizeof(text), ui_tr(CALENDAR_AND_PART), nickname,
                  weekday);
    else if (now.is_set && year == date_from_day(now.day).year)
        rb->strlcpy(text, weekday, sizeof(text));
    else {
        rb->snprintf(year_text, sizeof(year_text), "%d", year);
        ui_format(text, sizeof(text), ui_tr(CALENDAR_AND_PART), weekday,
                  year_text);
    }
    if (UI_TIGHT_TOUCH) {
        ui_text(r, week, ui_colors.text_dim, UI_RIGHT);
        rect_cut_right(&r, ui_text_width(week) + ui_metrics.gap);
        week[0] = '\0';
    }
    ui_text_pair(r, text, nickname[0] ? ui_colors.accent : ui_colors.text,
                 week, ui_colors.text_dim);
}

static void draw_events(struct rect r)
{
    list.row_height = two_line_height();
    if (draw_loading(r))
        return;
    if (list.count)
        ui_list(r, &list);
    else
        ui_message(r, UI_ICON_NONE, ui_tr(CALENDAR_NOTHING),
                   ui_tr(CALENDAR_HOW_TO_ADD_HERE));
}

static void draw(void)
{
    struct rect area = ui_screen_area(), previous;
    char title[DATE_TEXT];

    format_title(title);
    ui_header_action(&area, title, true, UI_ICON_PLUS, ID_NEW);
    ui_key_hint(&area, list.count ? ui_tr(UI_OPEN) : NULL,
                ui_tr(CALENDAR_KEY_NEW));
    draw_day_line(rect_cut_top(&area, ui_metrics.text + 2));
    rect_cut_top(&area, ui_metrics.gap / 2);
    previous = ui_clip(area);
    draw_events(rect_offset(area, ui_onward(ui_anim_value(&slide)), 0));
    ui_clip_restore(previous);
    if (ui_anim_running(&slide))
        ui_animate(area);
}

static void enter(void)
{
    list.count = store_collect(chosen_day, chosen_day, events, MOST_EVENTS);
    list.selected = ui_clamp(list.selected, 0, list.count - 1);
}

/* ---- events ---- */

/* The next day comes from the side it is on */
static void turn_day(int direction)
{
    choose_day(chosen_day + direction);
    enter();
    ui_set_focus(0);
    ui_redraw();
    ui_anim_page_in(&slide, direction * LCD_WIDTH / 2);
}

static bool event(const struct ui_event *event)
{
    int swiped = ui_onward(ui_swipe(event));

    if (swiped) {
        turn_day(swiped);
        return true;
    }
    if (ui_list_event(&list, event))
        return true;
    if (ui_is_onward_press(event)) {
        edit_open_new();
        return true;
    }
    switch (event->type) {
    case UI_ACTIVATE:
        if (event->target == ID_NEW)
            edit_open_new();
        else
            event_open(events[event->target - ID_ROWS].event, chosen_day);
        return true;
    case UI_KEY_MENU:
        calendar_menu();
        return true;
    default:
        return false;
    }
}

void day_open(void)
{
    static const struct ui_screen day_screen = {
        .name = "day", .enter = enter, .draw = draw, .event = event,
    };

    list.selected = 0;
    ui_push(&day_screen);
}
