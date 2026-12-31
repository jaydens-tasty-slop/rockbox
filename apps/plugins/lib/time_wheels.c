/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "time_wheels.h"
#include "set_clock.h"
#include "lib/ui/ui_date.h"
#include "plugintexts/ui.h"

/* ---- the time ---- */

static const char *halves[2];

/* Also whenever they are drawn, for they are spoken in English */
static void name_halves(void)
{
    halves[0] = ui_tr(UI_AM);
    halves[1] = ui_tr(UI_PM);
}

static void set_up_twelve_hours(int hour)
{
    wheel_set_up(WHEEL_HOUR, ID_WHEEL_HOUR, 1, 12);
    wheels[WHEEL_HOUR].wraps = true;
    wheels[WHEEL_HOUR].value = ui_clock_hour(hour);
    name_halves();
    wheel_set_up(WHEEL_HALF, ID_WHEEL_HALF, 0, 1);
    wheels[WHEEL_HALF].names = halves;
    wheels[WHEEL_HALF].value = hour / 12;
}

void time_wheels_set_up(int hour, int minute)
{
    if (rb->global_settings->timeformat)
        set_up_twelve_hours(hour);
    else {
        wheel_set_up_digits(WHEEL_HOUR, ID_WHEEL_HOUR, 23);
        wheels[WHEEL_HOUR].value = hour;
    }
    wheel_set_up_digits(WHEEL_MINUTE, ID_WHEEL_MINUTE, 59);
    wheels[WHEEL_MINUTE].value = minute;
}

int time_wheels_count(void)
{
    return wheels[WHEEL_HOUR].max == 12 ? 3 : 2;
}

int time_wheels_hour(void)
{
    int hour = wheels[WHEEL_HOUR].value;

    return time_wheels_count() == 2 ? hour
           : hour % 12 + 12 * wheels[WHEEL_HALF].value;
}

void time_wheels_draw(struct rect r)
{
    name_halves();
    wheel_row_draw(r, &wheels[WHEEL_HOUR], time_wheels_count(), ":");
}

bool time_wheels_event(const struct ui_event *event)
{
    return wheel_row_event(&wheels[WHEEL_HOUR], time_wheels_count(), event);
}

bool is_back_from_hour(const struct ui_event *event)
{
    return event->type == ui_backward_key() && ui_is_focused(ID_WHEEL_HOUR);
}

bool step_through_time(const struct ui_event *event, int last_id)
{
    if (is_back_from_hour(event) && event->repeat > 0)
        return true;                    /* a held key stops there */
    if (!step_through_fields(event, ID_WHEEL_HOUR, last_id))
        return false;
    if (ui_focus() == ID_WHEEL_HALF && time_wheels_count() == 2)
        step_through_fields(event, ID_WHEEL_HOUR, last_id);
    return true;
}

/* ---- the date ---- */

static void limit_day(void)
{
    struct ui_wheel *day = &wheels[WHEEL_DAY];

    day->max = ui_days_in_month(wheels[WHEEL_YEAR].value,
                                wheels[WHEEL_MONTH].value + 1);
    day->value = MIN(day->value, day->max);
}

void date_wheels_set_up(const struct tm *date, int first_year)
{
    static const char *months[12];

    for (int month = 0; month < 12; month++)
        months[month] = ui_month(month);
    wheel_set_up(WHEEL_DAY, ID_WHEEL_DAY, 1, 31);
    wheels[WHEEL_DAY].wraps = true;
    wheels[WHEEL_DAY].value = date->tm_mday;
    wheel_set_up(WHEEL_MONTH, ID_WHEEL_MONTH, 0, 11);
    wheels[WHEEL_MONTH].wraps = true;
    wheels[WHEEL_MONTH].names = months;
    wheels[WHEEL_MONTH].value = date->tm_mon;
    wheel_set_up(WHEEL_YEAR, ID_WHEEL_YEAR, first_year, CLOCK_LAST_YEAR);
    wheels[WHEEL_YEAR].value = MAX(date->tm_year + 1900, first_year);
    limit_day();
}

void date_wheels_draw(struct rect r)
{
    wheel_row_draw(r, &wheels[WHEEL_DAY], DATE_WHEELS, NULL);
}

bool date_wheels_event(const struct ui_event *event)
{
    if (!wheel_row_event(&wheels[WHEEL_DAY], DATE_WHEELS, event))
        return false;
    limit_day();
    return true;
}

struct tm time_and_date_on_wheels(void)
{
    return (struct tm){
        .tm_hour = time_wheels_hour(), .tm_min = wheels[WHEEL_MINUTE].value,
        .tm_mday = wheels[WHEEL_DAY].value,
        .tm_mon = wheels[WHEEL_MONTH].value,
        .tm_year = wheels[WHEEL_YEAR].value - 1900, .tm_isdst = -1,
    };
}
