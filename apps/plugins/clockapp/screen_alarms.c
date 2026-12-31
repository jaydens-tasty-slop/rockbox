/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The list of alarms, each with its switch. */
#include "clock.h"
#include "alarms.h"
#include "calendar.h"
#include "state.h"

#define ALARM_TEXT 96

/* A row is an alarm, or one of these */
enum { ROW_SET_TIME = -1, ROW_NEW = -2 };

enum { ID_NEW = 1, ID_SET_TIME, ID_ROWS, ID_SWITCHES = ID_ROWS + 20 };

static int8_t rows[MAX_ALARMS + 2];

/* ---- texts ---- */

static void format_days(char text[ALARM_TEXT], const struct alarm *alarm)
{
    text[0] = '\0';
    for (int day = 0; day < 7; day++) {
        if (!(alarm->days & (1 << day)))
            continue;
        if (text[0])
            rb->strlcat(text, " ", ALARM_TEXT);
        rb->strlcat(text, ui_weekday((day + 1) % 7), ALARM_TEXT);
    }
}

static void format_repeat(char text[ALARM_TEXT], const struct alarm *alarm)
{
    if (alarm->missed)
        rb->strlcpy(text, ui_tr(CLOCK_MISSED), ALARM_TEXT);
    else if (alarm->days == EVERY_DAY)
        rb->strlcpy(text, ui_tr(CLOCK_EVERY_DAY), ALARM_TEXT);
    else if (alarm->days == WORKDAYS)
        rb->strlcpy(text, ui_tr(CLOCK_WORKDAYS), ALARM_TEXT);
    else if (alarm->days)
        format_days(text, alarm);
    else if (time_is_set())
        ui_format(text, ALARM_TEXT, ui_tr(CLOCK_ONCE_ON),
                  ui_weekday(alarm_once_weekday(alarm)));
    else
        rb->strlcpy(text, ui_tr(CLOCK_ONCE), ALARM_TEXT);
}

/* What is over the list, read once for each frame: minutes until the next
 * alarm rings, or one of these */
enum { NO_ALARM_IS_ON = -1, TIME_IS_UNSET = -2 };
static int minutes_to_next;

static void read_next(void)
{
    int32_t seconds;

    if (!time_is_set())
        minutes_to_next = TIME_IS_UNSET;
    else if (alarm_next(&seconds) < 0)
        minutes_to_next = NO_ALARM_IS_ON;
    else
        minutes_to_next = (seconds + 59) / 60;
}

static void format_next(char text[ALARM_TEXT])
{
    int minutes = minutes_to_next, hours = minutes / 60;

    if (minutes == TIME_IS_UNSET)
        rb->strlcpy(text, ui_tr(CLOCK_ALARMS_NEED_TIME), ALARM_TEXT);
    else if (minutes == NO_ALARM_IS_ON)
        rb->strlcpy(text, ui_tr(CLOCK_NO_ALARM_ON), ALARM_TEXT);
    else if (hours >= 24)
        rb->snprintf(text, ALARM_TEXT, ui_tr(CLOCK_NEXT_DAYS), hours / 24,
                     hours % 24);
    else if (hours)
        rb->snprintf(text, ALARM_TEXT, ui_tr(CLOCK_NEXT_HOURS), hours,
                     minutes % 60);
    else
        rb->snprintf(text, ALARM_TEXT, ui_tr(CLOCK_NEXT_MINUTES), minutes);
}

/* ---- rows ---- */

static void draw_command(struct rect r, enum ui_icon icon, const char *name,
                         ui_color color)
{
    ui_icon(rect_cut_left(&r, ui_metrics.icon), icon, color);
    rect_cut_left(&r, ui_metrics.gap);
    ui_text(r, name, color, UI_LEFT);
}

/* The time with AM or PM after it; returns the width used */
static int draw_alarm_time(struct rect r, const struct alarm *alarm)
{
    char digits[TIME_TEXT];
    const char *half = ui_format_clock_split(digits, TIME_TEXT,
                                             alarm->hour, alarm->minute);
    int width = ui_digits_width(r.h, digits);

    ui_say_times_of_day(true);
    ui_digits(r, digits, alarm->on ? ui_colors.text : ui_colors.text_dim,
              UI_LEFT);
    ui_say_times_of_day(false);
    if (!half[0])
        return width;
    rect_cut_left(&r, width + ui_metrics.gap);
    ui_text(r, half, ui_colors.text_dim, UI_LEFT);
    return width + ui_metrics.gap + ui_text_width(half);
}

/* The days are under the time by touch, and beside it with keys */
static void draw_alarm(struct rect r, int index)
{
    const struct alarm *alarm = &state.alarms[index];
    struct rect switch_area = rect_cut_right(&r, UI_SMALL ? 18 : 48);
    ui_color repeat_color = alarm->missed ? ui_colors.negative
                                          : ui_colors.text_dim;
    char repeat[ALARM_TEXT];

    format_repeat(repeat, alarm);
    ui_toggle(switch_area, alarm->on && time_is_set());
    rect_cut_right(&r, ui_metrics.gap);
    if (UI_TOUCH) {
        ui_target(switch_area, ID_SWITCHES + index);
        r = rect_inset(r, 0, ui_metrics.gap / 2);
        ui_text(rect_cut_bottom(&r, ui_metrics.text), repeat, repeat_color,
                UI_LEFT);
        draw_alarm_time(rect_inset(r, 0, 2), alarm);
    } else {
        struct rect time = rect_centered(r, r.w, ui_metrics.text + 2);
        rect_cut_left(&r, draw_alarm_time(time, alarm) + ui_metrics.gap);
        if (!alarm->missed && !alarm->days &&
            ui_text_width(repeat) > r.w)
            rb->strlcpy(repeat, ui_tr(CLOCK_ONCE), sizeof(repeat));
        ui_text(r, repeat, repeat_color, UI_LEFT);
    }
}

static void draw_row(struct rect r, int index, bool focused)
{
    (void)focused;
    switch (rows[index]) {
    case ROW_SET_TIME:
        draw_command(r, UI_ICON_CLOCK, ui_tr(CLOCK_SET_TIME),
                     ui_colors.negative);
        break;
    case ROW_NEW:
        draw_command(r, UI_ICON_PLUS,
                     ui_line_that_fits(r.w - ui_metrics.icon - ui_metrics.gap,
                                       ui_tr(CLOCK_NEW_ALARM),
                                       ui_tr(CLOCK_KEY_NEW)),
                     ui_colors.text);
        break;
    default:
        draw_alarm(r, rows[index]);
        break;
    }
}

static struct ui_list list = { .first_id = ID_ROWS, .draw_row = draw_row };

/* By touch a new alarm is a button in the title bar */
static void list_rows(void)
{
    list.count = 0;
    if (!time_is_set())
        rows[list.count++] = ROW_SET_TIME;
    for (int i = 0; i < MAX_ALARMS; i++)
        if (state.alarms[i].used)
            rows[list.count++] = i;
    if (!UI_TOUCH && alarm_has_room())
        rows[list.count++] = ROW_NEW;
}

/* ---- the screen ---- */

static int focused_row(void)
{
    int index = ui_focus() - ID_ROWS;

    return index >= 0 && index < list.count ? rows[index] : ROW_NEW;
}

static void draw_hint(struct rect *area)
{
    int row = focused_row();

    if (row == ROW_SET_TIME)
        ui_key_hint(area, ui_tr(CLOCK_KEY_SET), NULL);
    else if (row == ROW_NEW)
        ui_key_hint(area, ui_tr(CLOCK_KEY_NEW), NULL);
    else
        ui_key_hint(area, ui_tr(CLOCK_KEY_ON_OFF), ui_tr(LANG_EDIT));
}

static void draw(void)
{
    struct rect area = ui_screen_area();
    struct rect line;
    char next[ALARM_TEXT];
    const char *shorter = next;

    ui_header_action(&area, ui_tr(CLOCK_ALARMS), true,
                     alarm_has_room() ? UI_ICON_PLUS : UI_ICON_NONE, ID_NEW);
    draw_hint(&area);
    format_next(next);
    if (minutes_to_next == NO_ALARM_IS_ON)
        shorter = ui_tr(CLOCK_ALARMS_OFF);
    line = rect_cut_top(&area, ui_metrics.text + 2);
    ui_text(line, ui_line_that_fits(line.w, next, shorter),
            time_is_set() ? ui_colors.text_dim : ui_colors.negative, UI_LEFT);
    rect_cut_top(&area, ui_metrics.gap / 2);
    list.row_height = UI_TOUCH ? ui_metrics.row + ui_metrics.text : 0;
    if (list.count)
        ui_list(area, &list);
    else
        ui_message(area, UI_ICON_BELL, ui_tr(CLOCK_NO_ALARMS),
                   ui_tr(CLOCK_TAP_TO_ADD));
}

static void enter(void)
{
    if (ui_focus() == 0)
        ui_set_focus(ID_ROWS);
    list_rows();
    read_next();
}

static void tick(void)
{
    int before = minutes_to_next;

    read_next();
    if (minutes_to_next != before)
        ui_redraw();
}

/* ---- events ---- */

static void add_alarm(void)
{
    int index = alarm_add();

    if (index < 0)
        ui_toast(ui_tr(CLOCK_MOST_ALARMS));
    else
        alarm_edit_open(index);
}

static void switch_alarm(int index)
{
    struct alarm *alarm = &state.alarms[index];

    if (!time_is_set())
        return;
    alarm->on = !alarm->on;
    alarm->snooze_until = 0;
    alarm->missed = 0;
    read_next();
}

static void open_row(int row)
{
    if (row == ROW_SET_TIME)
        set_time_open();
    else if (row == ROW_NEW)
        add_alarm();
    else {
        state.alarms[row].missed = 0;
        alarm_edit_open(row);
    }
}

static void open_menu(void)
{
    static const ui_text_id entries[] = { CLOCK_NEW_ALARM, CLOCK_DELETE_ALL };

    switch (clock_menu(CLOCK_ALARMS, entries, ARRAYLEN(entries))) {
    case 0:
        add_alarm();
        break;
    case 1:
        if (ui_confirm(ui_tr(CLOCK_DELETE_ALL_ASK)))
            alarm_delete_all();
        enter();
        break;
    }
}

static void activate(int target)
{
    if (target == ID_NEW)
        add_alarm();
    else if (target >= ID_SWITCHES)
        switch_alarm(target - ID_SWITCHES);
    else if (!UI_TOUCH && focused_row() >= 0)
        switch_alarm(focused_row());
    else
        open_row(rows[target - ID_ROWS]);
}

static bool event(const struct ui_event *event)
{
    if (ui_list_event(&list, event))
        return true;
    if (ui_is_onward_press(event)) {
        open_row(focused_row());
        return true;
    }
    switch (event->type) {
    case UI_ACTIVATE:
        activate(event->target);
        return true;
    case UI_KEY_MENU:
        open_menu();
        return true;
    case UI_KEY_BACK:
        alarm_forget_missed();          /* they have been seen */
        state_save();
        return false;
    default:
        return false;
    }
}

void alarms_open(void)
{
    static const struct ui_screen alarms_screen = {
        .name = "alarms", .enter = enter, .draw = draw, .event = event,
        .tick = tick, .tick_hz = 1,
    };

    list.selected = 0;
    ui_push(&alarms_screen);
}
