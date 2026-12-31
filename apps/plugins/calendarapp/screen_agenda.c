/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What comes, one event after the other, from a little before the chosen day
 * on. */
#include "calendar.h"
#include "event_row.h"
#include "state.h"
#include "store.h"
#include "texts.h"
#include "plugintexts/calendarapp.h"

enum { ID_NEW = 1, ID_ROWS };

#define MOST_EVENTS 120                 /* then "Later events" */
#define DAYS_BEFORE 14

/* Rows that aren't events */
enum { ROW_EARLIER = 0xffff, ROW_LATER = 0xfffe };

static struct occurrence rows[MOST_EVENTS + 2];
static struct ui_list list;

/* ---- what the screen shows, read when it changes ---- */

static int first_day;                   /* of the rows */
static int read_for_day;                /* chosen_day then */
static unsigned read_version;

static int find_row_from(int day)
{
    int row = 0;

    while (row < list.count - 1 &&
           (rows[row].event == ROW_EARLIER || rows[row].day < day))
        row++;
    return row;
}

static void read_rows(void)
{
    struct occurrence any;
    int count = 0, events;

    first_day = MAX(chosen_day - DAYS_BEFORE, FIRST_DAY);
    if (first_day > FIRST_DAY &&
        store_collect(FIRST_DAY, first_day - 1, &any, 1))
        rows[count++] = (struct occurrence){ 0, ROW_EARLIER };
    events = store_collect(first_day, LAST_DAY, &rows[count], MOST_EVENTS);
    count += events;
    if (events == MOST_EVENTS) {
        int last_day = rows[count - 1].day;
        rows[count++] = (struct occurrence){ last_day, ROW_LATER };
    }
    list.count = events ? count : 0;
}

/* The chosen day's first row to the top */
static void show_chosen_day(void)
{
    list.selected = find_row_from(chosen_day);
    list.row_height = two_line_height();
    ui_anim_start(&list.scroll, 0, list.selected * list.row_height, 0,
                  UI_EASE_LINEAR);
    ui_set_focus(ID_ROWS + list.selected);
}

static void enter(void)
{
    bool is_other_day = read_for_day != chosen_day;

    settings.opens_agenda = true;
    if (!is_other_day && read_version == calendar_version)
        return;
    read_for_day = chosen_day;
    read_version = calendar_version;
    read_rows();
    if (is_other_day || !list.count)
        show_chosen_day();
}

/* ---- rows ---- */

static bool is_first_of_day(int index)
{
    return index == 0 || rows[index - 1].event == ROW_EARLIER ||
           rows[index - 1].day != rows[index].day;
}

/* As wide as the widest weekday, "Wed" */
static int day_column_width(void)
{
    int width = 0;

    for (int i = 0; i < 7; i++)
        width = MAX(width, ui_text_width(ui_weekday(i)));
    return width;
}

/* The day beside its first event: "22" over "Tue" */
static void draw_day_column(struct rect r, int day)
{
    struct date date = date_from_day(day);
    bool is_today = now.is_set && day == now.day;
    bool is_past = now.is_set && day < now.day;
    char number[4];

    rb->snprintf(number, sizeof(number), "%d", date.day);
    r = rect_centered(r, r.w, 2 * ui_metrics.text + (UI_SMALL ? 0 : 2));
    ui_text(rect_cut_top(&r, ui_metrics.text), number,
            is_today ? ui_colors.accent
                     : is_past ? ui_colors.text_dim : ui_colors.text,
            UI_CENTER);
    ui_text(r, weekday_short_name(day),
            is_today ? ui_colors.accent : ui_colors.text_dim,
            UI_CENTER);
}

static void draw_command(struct rect r, enum ui_icon icon, const char *name)
{
    ui_icon(rect_cut_left(&r, ui_metrics.icon), icon, ui_colors.accent);
    rect_cut_left(&r, ui_metrics.gap);
    ui_text(r, name, ui_colors.text, UI_LEFT);
}

static void draw_row(struct rect r, int index, bool focused)
{
    struct rect day_column;

    (void)focused;
    if (rows[index].event == ROW_EARLIER) {
        draw_command(r, UI_ICON_UP, ui_tr(CALENDAR_EARLIER));
        return;
    }
    if (rows[index].event == ROW_LATER) {
        draw_command(r, UI_ICON_DOWN, ui_tr(CALENDAR_LATER));
        return;
    }
    day_column = rect_cut_left(&r, day_column_width());
    rect_cut_left(&r, ui_metrics.gap);
    if (is_first_of_day(index))
        draw_day_column(day_column, rows[index].day);
    event_row(r, &rows[index]);
}

static struct ui_list list = { .first_id = ID_ROWS, .draw_row = draw_row };

/* ---- the screen ---- */

/* The month that is at the top of the list */
static void format_title(char title[DATE_TEXT])
{
    int row = ui_anim_value(&list.scroll) / MAX(list.row_height, 1);
    struct date date;

    if (!list.count) {
        rb->strlcpy(title, ui_tr(CALENDAR_AGENDA), DATE_TEXT);
        return;
    }
    row = MIN(row, list.count - 1);
    if (rows[row].event == ROW_EARLIER)
        row++;
    date = date_from_day(rows[row].day);
    format_month(title, date, ui_month(date.month - 1));
}

static void draw(void)
{
    struct rect area = ui_screen_area();
    char title[DATE_TEXT];

    list.row_height = two_line_height();
    format_title(title);
    ui_header_action(&area, title, true, UI_ICON_PLUS, ID_NEW);
    ui_key_hint(&area, list.count ? ui_tr(UI_OPEN) : NULL,
                ui_tr(CALENDAR_KEY_NEW));
    if (draw_loading(area))
        return;
    if (list.count)
        ui_list(area, &list);
    else
        ui_message(area, UI_ICON_NONE, ui_tr(CALENDAR_NO_EVENTS),
                   ui_tr(CALENDAR_HOW_TO_ADD));
}

/* ---- events ---- */

/* Back to where there are earlier events */
static void show_earlier(void)
{
    struct occurrence any;
    int from = first_day;

    do {
        from = MAX(from - 60, FIRST_DAY);
    } while (from > FIRST_DAY && !store_collect(from, first_day - 1, &any, 1));
    choose_day(from + DAYS_BEFORE);
    enter();
    ui_redraw();
}

static void activate(int target)
{
    const struct occurrence *row = &rows[target - ID_ROWS];

    if (target == ID_NEW)
        edit_open_new();
    else if (target - ID_ROWS >= list.count)
        return;                 /* the focus is where a row was */
    else if (row->event == ROW_EARLIER)
        show_earlier();
    else {
        choose_day(row->day);
        if (row->event == ROW_LATER) {
            enter();
            ui_redraw();
        } else {
            read_for_day = chosen_day;  /* the list stays where it is */
            event_open(row->event, row->day);
        }
    }
}

/* The title follows the list */
static bool list_event(const struct ui_event *event)
{
    if (!ui_list_event(&list, event))
        return false;
    ui_redraw();
    return true;
}

static bool event(const struct ui_event *event)
{
    if (list_event(event))
        return true;
    if (ui_is_onward_press(event)) {
        edit_open_new();
        return true;
    }
    switch (event->type) {
    case UI_ACTIVATE:
        activate(event->target);
        return true;
    case UI_KEY_MENU:
        calendar_menu();
        return true;
    default:
        return false;
    }
}

void agenda_open(void)
{
    static const struct ui_screen agenda_screen = {
        .name = "agenda", .enter = enter, .draw = draw, .event = event,
    };

    read_for_day = NO_DAY;
    ui_push(&agenda_screen);
}
