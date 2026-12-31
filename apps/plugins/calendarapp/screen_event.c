/* SPDX-License-Identifier: GPL-2.0-or-later */
/* One event, and what can be done with it. */
#include "calendar.h"
#include "event_row.h"
#include "store.h"
#include "texts.h"
#include "lang.h"
#include "plugintexts/calendarapp.h"

enum { ID_EDIT = 1, ID_DELETE };

static int shown_event, shown_day;

/* ---- what the screen shows, read when it opens ---- */

#define MOST_FIELDS 8

static struct { ui_text_id name; char value[DETAIL_TEXT]; }
fields[MOST_FIELDS];
static bool fields_are_read;            /* to be spoken: in English */
static struct ui_list list;
static char title[TITLE_SIZE];
static bool is_own;

static char *add_field(int name)
{
    int index = MIN(list.count, MOST_FIELDS - 1);

    fields[index].name = name;
    fields[index].value[0] = '\0';
    list.count = index + 1;
    return fields[index].value;
}

static void add_time_field(const struct event_text *text)
{
    char *value = add_field(CALENDAR_TIME), part[DATE_TEXT];

    format_clock_time(value, text->start.minute);
    if (text->end.day == text->start.day &&
        text->end.minute > text->start.minute) {
        format_clock_time(part, text->end.minute);
        rb->strlcat(value, " - ", DETAIL_TEXT);
        rb->strlcat(value, part, DETAIL_TEXT);
    }
}

static void format_rule(char value[DETAIL_TEXT], const struct item *item)
{
    int last_start = item->last_start;
    char rule[DETAIL_TEXT], day[DATE_TEXT];

    format_repeat(value, &item->repeat);

    if (last_start == NO_DAY || last_start > LAST_DAY)
        return;
    format_full_day(day, last_start);
    rb->strcpy(rule, value);
    ui_format(value, DETAIL_TEXT, ui_tr(CALENDAR_REPEAT_UNTIL), rule, day);
}

static void add_text_field(int name, int text)
{
    rb->strlcpy(add_field(name), ui_tr(text), DETAIL_TEXT);
}

/* What isn't as the file means it is said here, not left out */
static void add_problems(const struct item *item)
{
    if (item->time_basis == TIME_IN_UTC)
        add_text_field(CALENDAR_TIME_ZONE, UI_SMALL ? CALENDAR_IN_UTC_SHORT
                                                    : CALENDAR_IN_UTC);
    if (item->time_basis == TIME_IN_ZONE)
        rb->strlcpy(add_field(CALENDAR_TIME_ZONE), item->zone,
                    DETAIL_TEXT);
    if (item->problems & PROBLEM_RULE)
        add_text_field(CALENDAR_REPEATS, CALENDAR_RULE_NOT_KNOWN);
    if (item->problems & PROBLEM_DATES)
        add_text_field(CALENDAR_NOT_SHOWN, CALENDAR_SOME_DATES);
}

static void read_fields(void)
{
    const struct event_text *text = event_text(shown_event);
    const struct item *item = store_read(shown_event);
    char years[DATE_TEXT];
    int day = shown_day;

    list.count = 0;
    fields_are_read = ui_is_read();
    is_own = item && event_is_own(shown_event);
    rb->strlcpy(title, item && item->title[0] ? item->title : event_title(text),
                sizeof(title));
    if (!item)
        return;
    format_full_day(add_field(item->is_birthday ? CALENDAR_BIRTHDAY : LANG_DATE),
                    day);
    format_years(years, text, day);
    if (years[0])
        rb->strlcpy(add_field(item->is_birthday ? CALENDAR_AGE
                                                : CALENDAR_SINCE_THEN),
                    years, DETAIL_TEXT);
    if (item->end.day != NO_DAY && item->end.day > item->start.day &&
        !text->repeats)
        format_full_day(add_field(CALENDAR_LAST_DAY), item->end.day);
    if (item->start.minute != ALL_DAY)
        add_time_field(text);
    if (text->repeats && !item->is_birthday)
        format_rule(add_field(CALENDAR_REPEATS), item);
    if (item->place[0])
        rb->strlcpy(add_field(CALENDAR_PLACE), item->place, DETAIL_TEXT);
    add_problems(item);
    if (!is_own)
        rb->strlcpy(add_field(CALENDAR_NAME),
                    store_source(event_source(shown_event))->label,
                    DETAIL_TEXT);
}

/* ---- drawing ---- */

static void draw_field(struct rect r, int index, bool focused)
{
    (void)focused;
    r = rect_centered(r, r.w, 2 * ui_metrics.text);
    ui_text(rect_cut_top(&r, ui_metrics.text),
            ui_tr(fields[index].name),
            ui_colors.text_dim, UI_LEFT);
    ui_text(r, fields[index].value, ui_colors.text, UI_LEFT);
}

static struct ui_list list = { .draw_row = draw_field };

static void draw_title(struct rect *area)
{
    int bar_width = UI_SMALL ? 2 : 4, padding = UI_SMALL ? 0 : ui_metrics.gap;
    int width = area->w - 3 * ui_metrics.gap - bar_width;
    int most = 3 * ui_metrics.text + ui_metrics.text / 2;  /* three lines */
    int height = MIN(ui_text_wrapped_height(width, title), most);
    struct rect r = rect_cut_top(area, height + 2 * padding);
    struct rect bar;

    if (!UI_SMALL)
        ui_card(r, 0);
    r = rect_inset(r, ui_metrics.gap, padding);
    bar = rect_cut_left(&r, bar_width);
    ui_fill_round(bar, bar_width / 2,
                  source_color(event_source(shown_event)));
    rect_cut_left(&r, ui_metrics.gap);
    ui_text_wrapped(r, title, ui_colors.text, UI_LEFT);
    rect_cut_top(area, ui_metrics.gap);
}

static void draw_buttons(struct rect *area)
{
    ui_key_hint(area, is_own ? ui_tr(LANG_EDIT) : NULL,
                is_own ? ui_tr(LANG_DELETE) : NULL);
    if (!UI_TOUCH || !is_own)
        return;

    ui_button_pair(area,
                   (struct ui_choice){ ui_tr(LANG_DELETE), UI_NEGATIVE,
                                       ID_DELETE },
                   (struct ui_choice){ ui_tr(LANG_EDIT), UI_PRIMARY,
                                       ID_EDIT });
    rect_cut_bottom(area, ui_metrics.gap);
}

static void draw(void)
{
    struct rect area = ui_screen_area();

    if (ui_is_read() != fields_are_read)
        read_fields();
    ui_header(&area, ui_tr(CALENDAR_EVENT), false);
    draw_buttons(&area);
    draw_title(&area);
    list.row_height = two_line_height();
    ui_list(area, &list);
}

/* ---- events ---- */

static void delete_event(void)
{
    const struct item *item = store_read(shown_event);
    bool is_repeated = item && item->repeat.frequency != ONCE;

    if (!is_own || !ui_confirm(ui_tr(is_repeated ? CALENDAR_DELETE_ALL_DAYS
                                                 : CALENDAR_DELETE_EVENT)))
        return;
    if (!calendar_was_saved(store_delete(shown_event)))
        return;
    calendar_changed();
    ui_pop();
}

static bool event(const struct ui_event *event)
{
    if (ui_list_event(&list, event))
        return true;
    if (ui_is_onward_press(event)) {
        delete_event();
        return true;
    }
    switch (event->type) {
    case UI_KEY_SELECT:
        if (UI_TOUCH && ui_is_focused(ui_focus()))
            return false;               /* a controller's, on a button */
        if (is_own)
            edit_open(shown_event);
        return true;
    case UI_ACTIVATE:
        if (event->target == ID_EDIT)
            edit_open(shown_event);
        else
            delete_event();
        return true;
    default:
        return false;
    }
}

void event_open(int event_number, int day)
{
    static const struct ui_screen event_screen = {
        .name = "event", .draw = draw, .event = event,
    };

    shown_event = event_number;
    shown_day = day;
    read_fields();
    list.selected = 0;
    list.scroll = (struct ui_anim){ 0 };
    ui_push(&event_screen);
}
