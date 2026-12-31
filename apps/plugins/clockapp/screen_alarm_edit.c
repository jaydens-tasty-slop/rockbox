/* SPDX-License-Identifier: GPL-2.0-or-later */
/* One alarm: its time, days, sound and snooze. A change counts as soon as it
 * is made. */
#include "clock.h"
#include "alarms.h"
#include "calendar.h"
#include "state.h"
#include "value_row.h"
#include "lib/time_wheels.h"

/* After the wheels, in the order Right goes through them */
enum {
    ID_DAYS = ID_WHEEL_HALF + 1,
    ID_SOUND = ID_DAYS + 7, ID_SNOOZE, ID_DELETE,
};

static const uint8_t snoozes[] = { 0, 5, 10, 15, 20 };     /* minutes */

static int edited;                      /* the alarm's index */

static void use_wheels(void)
{
    struct alarm *alarm = &state.alarms[edited];

    alarm->hour = time_wheels_hour();
    alarm->minute = wheels[WHEEL_MINUTE].value;
    alarm->snooze_until = 0;
}

/* ---- drawing ---- */

static void draw_days(struct rect r)
{
    for (int day = 0; day < 7; day++) {
        struct rect cell = rect_column(r, day, 7, UI_SMALL ? 1 : 2);
        int size = MIN(cell.w, cell.h), id = ID_DAYS + day;
        bool is_on = state.alarms[edited].days & (1 << day);
        ui_color fill = is_on ? ui_colors.accent : ui_colors.surface;

        ui_target(cell, id);
        ui_name(id, ui_weekday((day + 1) % 7));
        ui_spoken_state(cell, is_on);
        if (ui_is_pressed(id))
            fill = ui_mix(fill, ui_colors.text, 25);
        cell = rect_centered(cell, size, size);
        ui_fill_round(cell, size / 2, fill);
        if (ui_is_focused(id))
            ui_outline_round(cell, size / 2, UI_SMALL ? 1 : 2,
                             ui_colors.text);
        _Static_assert(CLOCK_LETTER_SUNDAY - CLOCK_LETTER_MONDAY == 6,
                       "a letter is missing");
        ui_text(cell, ui_tr(CLOCK_LETTER_MONDAY + day),
                is_on ? ui_colors.on_accent : ui_colors.text_dim, UI_CENTER);
    }
}

static void draw_hint(struct rect *area)
{
    int focus = ui_focus();
    int select = focus < ID_DAYS ? UI_DONE
               : focus < ID_SOUND ? CLOCK_KEY_ON_OFF
               : focus < ID_DELETE ? UI_CHANGE : LANG_DELETE;

    ui_key_hint(area, ui_tr(select), ui_tr(UI_NEXT));
}

static void draw_delete_row(struct rect r)
{
    ui_target(r, ID_DELETE);
    row_background(r, ID_DELETE);
    r = rect_inset(r, ui_metrics.gap, 0);
    ui_text(r, ui_line_that_fits(r.w, ui_tr(CLOCK_DELETE_ALARM),
                                 ui_tr(LANG_DELETE)),
            ui_colors.negative, UI_LEFT);
}

static const char *sound_name(void)
{
    return ui_tr(state.alarms[edited].sound == ALARM_MUSIC
                     ? LANG_FILTER_MUSIC : CLOCK_BEEP);
}

/* In `room`, if it can be */
static const char *snooze_length(int room)
{
    static char length[32], shorter[32];
    int minutes = state.alarms[edited].snooze_minutes;

    if (!minutes)
        return ui_tr(CLOCK_SNOOZE_OFF);
    rb->snprintf(length, sizeof(length), ui_tr(CLOCK_MINUTES), minutes);
    rb->snprintf(shorter, sizeof(shorter), ui_tr(CLOCK_PRESET_SHORT), minutes);
    return ui_line_that_fits(room, length, shorter);
}

static void draw_snooze_row(struct rect r)
{
    const char *name = ui_tr(CLOCK_SNOOZE);
    int room = r.w - 3 * ui_metrics.gap - ui_text_least_width(name);

    value_row(r, name, snooze_length(room), ID_SNOOZE);
}

/* The sound and the snooze side by side, where two rows would leave the
 * wheels less than a third one */
static void draw_tiles(struct rect r)
{
    struct rect left = rect_column(r, 0, 2, ui_metrics.gap);
    struct rect right = rect_column(r, 1, 2, ui_metrics.gap);

    ui_tile(left, ui_tr(CLOCK_SOUND), sound_name(), ui_colors.text, ID_SOUND);
    ui_tile(right, ui_tr(CLOCK_SNOOZE),
            snooze_length(right.w - 3 * ui_metrics.gap), ui_colors.text,
            ID_SNOOZE);
}

static int row_height(void)
{
    return UI_TOUCH ? ui_metrics.row : ui_metrics.text + 4;
}

static int days_height(void)
{
    return UI_SMALL ? row_height() : row_height() * 3 / 4;
}

/* With a large font a small screen shows the time and the days, or the rows
 * that follow them: the part that has the focus */
static bool is_in_parts(void)
{
    return ui_has_few_lines() && !ui_is_read() &&
           ui_screen_area().h < 4 * row_height() + 3 * ui_metrics.text;
}

static bool shows_rows(int focus)
{
    return !is_in_parts() || focus >= ID_SOUND;
}

static bool shows_time(int focus)
{
    return !is_in_parts() || focus < ID_SOUND;
}

static void draw_rows(struct rect *area)
{
    int row = row_height();

    if (UI_TOUCH && area->h < 3 * row + days_height()) {
        draw_tiles(rect_cut_bottom(area, row));
        rect_cut_bottom(area, ui_metrics.gap / 2);
        return;
    }
    if (!UI_TOUCH)
        draw_delete_row(rect_cut_bottom(area, row));
    draw_snooze_row(rect_cut_bottom(area, row));
    value_row(rect_cut_bottom(area, row), ui_tr(CLOCK_SOUND),
              sound_name(), ID_SOUND);
}

static void draw(void)
{
    struct rect area = ui_screen_area();

    ui_header_action(&area, ui_tr(CLOCK_ALARM), true, UI_ICON_TRASH,
                     ID_DELETE);
    draw_hint(&area);
    if (shows_rows(ui_focus()))
        draw_rows(&area);
    if (!shows_time(ui_focus()))
        return;
    draw_days(rect_cut_bottom(&area, days_height()));
    rect_cut_bottom(&area, ui_metrics.gap / 2);
    ui_name(ID_WHEEL_HOUR, "Hour");
    ui_name(ID_WHEEL_MINUTE, "Minute");
    time_wheels_draw(area);
}

/* ---- events ---- */

static void change_snooze(void)
{
    struct alarm *alarm = &state.alarms[edited];
    unsigned next = 0;

    while (next < ARRAYLEN(snoozes) && snoozes[next] <= alarm->snooze_minutes)
        next++;
    alarm->snooze_minutes = snoozes[next % ARRAYLEN(snoozes)];
}

static void save_and_leave(void)
{
    state_save();
    ui_pop();
}

static void delete_alarm(void)
{
    if (!ui_confirm(ui_tr(CLOCK_DELETE_ALARM_ASK)))
        return;
    alarm_delete(edited);
    save_and_leave();
}

static void activate(int target)
{
    struct alarm *alarm = &state.alarms[edited];

    if (target == ID_DELETE)
        delete_alarm();
    else if (target == ID_SNOOZE)
        change_snooze();
    else if (target == ID_SOUND)
        alarm->sound = alarm->sound == ALARM_MUSIC ? ALARM_BEEP : ALARM_MUSIC;
    else if (target >= ID_DAYS)
        alarm->days ^= 1 << (target - ID_DAYS);
}

static bool go_to_field(const struct ui_event *event)
{
    int last = UI_TOUCH ? ID_SNOOZE : ID_DELETE, before = ui_focus();

    if (!step_through_time(event, last))
        return false;
    if (shows_time(ui_focus()) != shows_time(before))
        ui_redraw();
    return true;
}

static bool event(const struct ui_event *event)
{
    /* before the wheels, which lead to what is below them */
    if (go_to_field(event))
        return true;
    if (time_wheels_event(event)) {
        use_wheels();
        return true;
    }
    if (is_back_from_hour(event) ||
        is_select_on_wheel(event, ID_WHEEL_HALF)) {
        save_and_leave();
        return true;
    }
    switch (event->type) {
    case UI_ACTIVATE:
        activate(event->target);
        return true;
    case UI_KEY_MENU:
        clock_menu(CLOCK_ALARM, NULL, 0);
        return true;
    case UI_KEY_BACK:
        save_and_leave();
        return true;
    default:
        return false;
    }
}

void alarm_edit_open(int alarm)
{
    static const struct ui_screen alarm_edit_screen = {
        .name = "alarm-edit", .draw = draw, .event = event,
    };

    edited = alarm;
    time_wheels_set_up(state.alarms[alarm].hour, state.alarms[alarm].minute);
    ui_push(&alarm_edit_screen);
    ui_set_focus(ID_WHEEL_HOUR);
}
