/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A time and a date on wheels and back: 12 and 24 hours, and how many days a
 * month has. The wheels are turned with the keys. */
#include "../../testing/check.h"
#include "../ui/ui_internal.h"
#include "../set_clock.h"
#include "../time_wheels.h"

/* ---- the player ---- */

static struct user_settings settings;
const struct wheels_api wheels_api = {
    &settings, snprintf, strlcpy, strncmp, atoi
};

/* ---- the rest of the library ---- */

struct ui_colors ui_colors;
struct ui_metrics ui_metrics = { .gap = 4, .text = 10 };
static int focus;

int ui_focus(void) { return focus; }
void ui_set_focus_only(int id) { focus = id; }
bool ui_is_focused(int id) { return id && id == focus; }
bool ui_is_pressed(int id) { (void)id; return false; }
bool ui_focus_can_move(enum ui_event_type direction)
{
    (void)direction;
    return true;
}
bool ui_move_focus(enum ui_event_type direction, bool wrap)
{
    (void)direction; (void)wrap;
    return false;
}
enum ui_event_type ui_onward_key(void) { return UI_KEY_RIGHT; }
enum ui_event_type ui_backward_key(void) { return UI_KEY_LEFT; }

void ui_target(struct rect r, int id) { (void)r; (void)id; }
void ui_redraw(void) {}
void ui_animate(struct rect r) { (void)r; }
int ui_anim_value(const struct ui_anim *anim) { (void)anim; return 0; }
bool ui_anim_running(const struct ui_anim *anim) { (void)anim; return false; }
void ui_anim_start(struct ui_anim *anim, int from, int to, int ticks,
                   enum ui_easing ease)
{
    (void)anim; (void)from; (void)to; (void)ticks; (void)ease;
}

/* Nothing is drawn */
bool ui_visible(struct rect r) { (void)r; return false; }
struct rect ui_clip(struct rect r) { return r; }
void ui_clip_restore(struct rect r) { (void)r; }
ui_color ui_mix(ui_color a, ui_color b, int percent)
{
    (void)b; (void)percent;
    return a;
}
void ui_fill_round(struct rect r, int radius, ui_color color)
{
    (void)r; (void)radius; (void)color;
}
void ui_outline_round(struct rect r, int radius, int width, ui_color color)
{
    (void)r; (void)radius; (void)width; (void)color;
}
void ui_text(struct rect r, const char *text, ui_color color,
             enum ui_align align)
{
    (void)r; (void)text; (void)color; (void)align;
}
void ui_digits(struct rect r, const char *digits, ui_color color,
               enum ui_align align)
{
    (void)r; (void)digits; (void)color; (void)align;
}
int ui_digits_fit(int width, int height, const char *digits)
{
    (void)width; (void)digits;
    return height;
}
void ui_key_hint(struct rect *area, const char *select, const char *right)
{
    (void)area; (void)select; (void)right;
}

/* ---- turning them ---- */

/* Up is the next value */
static void turn(int wheel, int steps)
{
    struct ui_event event = { .type = steps < 0 ? UI_KEY_DOWN : UI_KEY_UP };

    focus = wheels[wheel].id;
    for (int i = 0; i < abs(steps); i++)
        CHECK(wheel < WHEEL_DAY ? time_wheels_event(&event)
                                : date_wheels_event(&event));
}

static int press(enum ui_event_type key, int last_id)
{
    struct ui_event event = { .type = key };

    CHECK(step_through_time(&event, last_id));
    return focus;
}

static void set_up_day(int year, int month, int day)
{
    struct tm date = {
        .tm_year = year - 1900, .tm_mon = month - 1, .tm_mday = day
    };

    date_wheels_set_up(&date, CLOCK_FIRST_YEAR);
}

/* ---- the time ---- */

static void test_every_minute(void)
{
    for (int minute = 0; minute < 2 * 24 * 60; minute++) {
        settings.timeformat = minute % 2;
        time_wheels_set_up(minute / 2 / 60, minute / 2 % 60);
        CHECK_NUMBER(time_wheels_hour(), minute / 2 / 60);
        CHECK_NUMBER(wheels[WHEEL_MINUTE].value, minute / 2 % 60);
    }
}

static void check_twelve(int hour, int shown, const char *half)
{
    time_wheels_set_up(hour, 5);
    CHECK_NUMBER(time_wheels_count(), 3);
    CHECK_NUMBER(wheels[WHEEL_HOUR].value, shown);
    CHECK_TEXT(wheels[WHEEL_HALF].names[wheels[WHEEL_HALF].value], half);
    CHECK_NUMBER(time_wheels_hour(), hour);
}

static void test_twelve_hours(void)
{
    settings.timeformat = 1;
    check_twelve(0, 12, "AM");
    check_twelve(1, 1, "AM");
    check_twelve(11, 11, "AM");
    check_twelve(12, 12, "PM");
    check_twelve(13, 1, "PM");
    check_twelve(23, 11, "PM");

    /* the hour goes round within its half of the day */
    turn(WHEEL_HOUR, 1);
    CHECK_NUMBER(wheels[WHEEL_HOUR].value, 12);
    CHECK_NUMBER(time_wheels_hour(), 12);
    turn(WHEEL_HOUR, 1);
    CHECK_NUMBER(time_wheels_hour(), 13);
    turn(WHEEL_HOUR, -1);
    turn(WHEEL_HALF, -1);
    CHECK_NUMBER(time_wheels_hour(), 0);
    turn(WHEEL_HALF, -1);               /* it has ends */
    CHECK_NUMBER(time_wheels_hour(), 0);
}

static void test_twenty_four_hours(void)
{
    settings.timeformat = 0;
    time_wheels_set_up(23, 59);
    CHECK_NUMBER(time_wheels_count(), 2);
    turn(WHEEL_HOUR, 1);
    turn(WHEEL_MINUTE, 1);
    CHECK_NUMBER(time_wheels_hour(), 0);
    CHECK_NUMBER(wheels[WHEEL_MINUTE].value, 0);
}

/* Right and Left pass over AM and PM where they aren't */
static void test_steps(void)
{
    settings.timeformat = 1;
    time_wheels_set_up(12, 0);
    focus = ID_WHEEL_MINUTE;
    CHECK_NUMBER(press(UI_KEY_RIGHT, ID_WHEEL_YEAR), ID_WHEEL_HALF);
    CHECK_NUMBER(press(UI_KEY_RIGHT, ID_WHEEL_YEAR), ID_WHEEL_DAY);
    CHECK_NUMBER(press(UI_KEY_LEFT, ID_WHEEL_YEAR), ID_WHEEL_HALF);
    CHECK_NUMBER(press(UI_KEY_RIGHT, ID_WHEEL_HALF), ID_WHEEL_HOUR);

    settings.timeformat = 0;
    time_wheels_set_up(12, 0);
    focus = ID_WHEEL_MINUTE;
    CHECK_NUMBER(press(UI_KEY_RIGHT, ID_WHEEL_YEAR), ID_WHEEL_DAY);
    CHECK_NUMBER(press(UI_KEY_LEFT, ID_WHEEL_YEAR), ID_WHEEL_MINUTE);
    CHECK_NUMBER(press(UI_KEY_RIGHT, ID_WHEEL_HALF), ID_WHEEL_HOUR);
}

/* A press leaves the screen there, and a held key only comes as far */
static void test_back_from_hour(void)
{
    struct ui_event back = { .type = UI_KEY_LEFT };

    focus = ID_WHEEL_MINUTE;
    CHECK(!is_back_from_hour(&back));
    focus = ID_WHEEL_HOUR;
    CHECK(is_back_from_hour(&back));
    CHECK(!step_through_time(&back, ID_WHEEL_YEAR));
    back.repeat = 1;
    CHECK(step_through_time(&back, ID_WHEEL_YEAR));
    CHECK_NUMBER(focus, ID_WHEEL_HOUR);
}

/* ---- the date ---- */

static void check_day(int year, int month, int day)
{
    struct tm shown = time_and_date_on_wheels();

    CHECK_NUMBER(shown.tm_year + 1900, year);
    CHECK_NUMBER(shown.tm_mon + 1, month);
    CHECK_NUMBER(shown.tm_mday, day);
}

static void test_february(void)
{
    set_up_day(2028, 2, 29);
    check_day(2028, 2, 29);
    turn(WHEEL_DAY, 1);                 /* there is no 30th */
    check_day(2028, 2, 1);
    turn(WHEEL_DAY, -1);
    check_day(2028, 2, 29);
    turn(WHEEL_YEAR, 1);
    check_day(2029, 2, 28);
    turn(WHEEL_DAY, 1);
    check_day(2029, 2, 1);

    set_up_day(2027, 2, 30);            /* no such day */
    check_day(2027, 2, 28);
}

static void test_months(void)
{
    set_up_day(2026, 1, 31);
    turn(WHEEL_MONTH, 1);
    check_day(2026, 2, 28);
    turn(WHEEL_MONTH, 1);               /* it stays where it was limited */
    check_day(2026, 3, 28);

    set_up_day(2026, 10, 31);
    turn(WHEEL_MONTH, 1);
    check_day(2026, 11, 30);
    turn(WHEEL_MONTH, 1);
    turn(WHEEL_DAY, 1);
    check_day(2026, 12, 31);
    turn(WHEEL_MONTH, 1);               /* round again, in the same year */
    check_day(2026, 1, 31);
}

static void test_years(void)
{
    set_up_day(CLOCK_LAST_YEAR, 12, 31);
    turn(WHEEL_YEAR, 1);
    check_day(2099, 12, 31);
    set_up_day(CLOCK_FIRST_YEAR, 1, 1);
    turn(WHEEL_YEAR, -1);
    check_day(2025, 1, 1);
    set_up_day(2000, 1, 1);             /* before the first */
    check_day(2025, 1, 1);
}

/* ---- the clock ---- */

static void test_clock(void)
{
    struct tm built = build_time();

    CHECK(clock_is_set(&built));
    CHECK(built.tm_mon >= 0 && built.tm_mon < 12 && built.tm_mday >= 1);
    CHECK(clock_is_set(&(struct tm){ .tm_year = 125 }));
    CHECK(!clock_is_set(&(struct tm){ .tm_year = 124, .tm_mon = 11 }));
}

int main(void)
{
    test_every_minute();
    test_twelve_hours();
    test_twenty_four_hours();
    test_steps();
    test_back_from_hour();
    test_february();
    test_months();
    test_years();
    test_clock();
    return check_result();
}
