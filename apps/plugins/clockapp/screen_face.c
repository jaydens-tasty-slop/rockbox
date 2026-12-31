/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A clock face over the whole screen. The buttons show for a while and then
 * fade, so that only the time is left. */
#include "clock.h"
#include "calendar.h"
#include "faces.h"
#include "state.h"

#define TICKS_PER_SECOND  10    /* looks at the clock */
#define BUTTONS_SHOW_FOR  (3 * HZ)
#define FADED             55    /* percent, towards the background */

/* What the screen shows, as tick() last read it */
static struct tm shown;
static bool buttons_shown;

static long buttons_until;

static void show_buttons(void)
{
    buttons_until = *rb->current_tick + BUTTONS_SHOW_FOR;
    buttons_shown = true;
    ui_redraw();
}

/* ---- drawing ---- */

static struct rect dots_area(void)
{
    struct rect area = ui_screen_area();

    return ui_cut_footer(&area, ui_metrics.margin * 2);
}

static struct rect face_area(void)
{
    struct rect area = ui_screen_area();

    ui_cut_footer(&area, dots_area().h);
    rect_cut_top(&area, MAX(ui_metrics.margin, ui_corner_rows()));
    return area;
}

static void draw_corner_button(struct rect corner, enum ui_icon icon, int id)
{
    int size = UI_TOUCH ? corner.w / 2 : ui_metrics.icon;
    ui_color color = buttons_shown ? ui_colors.text
                   : ui_mix(ui_colors.text, ui_colors.background, FADED);

    ui_target(corner, id);
    if (UI_TOUCH && buttons_shown)
        ui_circle(rect_mid_x(corner), rect_mid_y(corner), corner.w / 2,
                  ui_colors.surface);
    ui_icon(rect_centered(corner, size, size), icon, color);
}

static void draw_buttons(void)
{
    struct rect area = ui_screen_area();
    struct rect bar = rect_cut_top(&area, ui_metrics.header);
    int size = UI_TOUCH ? bar.h - 4 : ui_metrics.icon;

    bar = ui_bar_inside_corners(bar);
    bar = rect_centered(bar, bar.w, size);
    draw_corner_button(rect_cut_left(&bar, size), UI_ICON_BACK, UI_ID_BACK);
    if (UI_TOUCH && buttons_shown)
        draw_corner_button(rect_cut_right(&bar, size), UI_ICON_MORE,
                           UI_ID_MENU);
}

static void format_shown(char text[TIME_TEXT])
{
    ui_format_clock(text, TIME_TEXT, shown.tm_hour, shown.tm_min);
}

/* The faces are pictures */
static void name_screen(void)
{
    char text[TIME_TEXT];

    format_shown(text);
    ui_say_times_of_day(true);
    ui_name(UI_ID_SCREEN, text);
    ui_say_times_of_day(false);
}

static void say_time(void)
{
    char text[TIME_TEXT];

    if (!ui_speaks())
        return;
    format_shown(text);
    ui_say_times_of_day(true);
    ui_say(text);
    ui_say_times_of_day(false);
}

static void draw(void)
{
    if (ui_is_read())
        name_screen();
    bool mirrored = ui_mirror_pause();
    faces[face_chosen()].draw(face_area(), &shown);
    ui_mirror_resume(mirrored);
    draw_buttons();
    ui_page_dots(dots_area(), face_chosen(), FACE_COUNT);
}

/* ---- the clock goes on ---- */

static void tick(void)
{
    struct tm before = shown;

    if (buttons_shown && !TIME_BEFORE(*rb->current_tick, buttons_until)) {
        buttons_shown = false;
        ui_redraw();
    }
    shown = *time_now();
    if (shown.tm_sec == before.tm_sec && shown.tm_min == before.tm_min)
        return;
    if (shown.tm_min != before.tm_min || shown.tm_hour != before.tm_hour)
        ui_redraw();
    else {
        bool mirrored = ui_mirror_pause();
        faces[face_chosen()].redraw(face_area(), &before, &shown);
        ui_mirror_resume(mirrored);
    }
}

static void enter(void)
{
    shown = *time_now();
    show_buttons();
}

/* ---- events ---- */

static void change_look(int step)
{
    face_choose((face_chosen() + step + FACE_COUNT) % FACE_COUNT);
    show_buttons();
}

static void open_menu(void)
{
    static const ui_text_id entries[] = { CLOCK_FACE_SETTINGS };

    if (clock_menu(CLOCK_FACE, entries, ARRAYLEN(entries)) == 0)
        face_settings_open();
}

static bool is_sideways_swipe(const struct ui_event *event)
{
    int across = abs(event->x - event->start_x);

    return across > LCD_WIDTH / 4 &&
           across > 2 * abs(event->y - event->start_y);
}

static bool event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_KEY_UP:
    case UI_KEY_DOWN:
        if (event->repeat == 0)
            change_look(event->type == UI_KEY_UP ? -1 : 1);
        return true;
    case UI_TOUCH_UP:
        if (!is_sideways_swipe(event))
            return false;
        change_look(event->x < event->start_x ? 1 : -1);
        return true;
    case UI_TOUCH_TAP:
    case UI_KEY_SELECT:
        show_buttons();
        say_time();
        return true;
    case UI_KEY_MENU:
        open_menu();
        return true;
    case UI_KEY_BACK:
        state_save();
        return false;
    default:
        return false;
    }
}

void face_open(void)
{
    static const struct ui_screen face_screen = {
        .name = "face", .enter = enter, .draw = draw, .event = event,
        .tick = tick, .tick_hz = TICKS_PER_SECOND,
    };

    ui_push(&face_screen);
}
