/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "touchpad.h"
#include "reports.h"
#include "plugintexts/remote.h"

#define ID_LEFT         50
#define ID_RIGHT        51
#define DRAG_AFTER_TAP  (HZ * 2 / 5)
#define SCROLL_PIXELS   12              /* a line of the page over there */
#define KEY_SPEED_MAX   14              /* pixels a tick */

static struct rect pad, strip;
static enum { IDLE, MOVING, SCROLLING } finger;
static int last_x, last_y;
static long tapped_at;
static bool tapped;                     /* tapped_at is set */

/* ---- Drawing ---- */

static void draw_strip(void)
{
    struct rect arrows = strip;

    ui_fill_round(strip, ui_metrics.radius, ui_colors.surface);
    ui_icon(rect_cut_top(&arrows, strip.w), UI_ICON_UP, ui_colors.text_dim);
    ui_icon(rect_cut_bottom(&arrows, strip.w), UI_ICON_DOWN,
            ui_colors.text_dim);
}

static void draw_with_touch(struct rect area)
{
    struct rect buttons = rect_cut_bottom(&area, ui_metrics.button * 5 / 4);

    ui_button(rect_column(buttons, 0, 2, ui_metrics.gap),
              ui_tr(REMOTE_LEFT_BUTTON), UI_SECONDARY, ID_LEFT);
    ui_button(rect_column(buttons, 1, 2, ui_metrics.gap),
              ui_tr(REMOTE_RIGHT_BUTTON), UI_SECONDARY, ID_RIGHT);
    rect_cut_bottom(&area, ui_metrics.gap);
    strip = rect_cut_right(&area, ui_metrics.target * 3 / 4);
    rect_cut_right(&area, ui_metrics.gap);
    pad = area;
    draw_strip();
    ui_fill_round(pad, ui_metrics.radius, ui_colors.surface);
    ui_text_wrapped(rect_centered(pad, pad.w - 2 * ui_metrics.margin,
                                  ui_metrics.text * 3),
                    ui_tr(REMOTE_PAD), ui_colors.text_dim, UI_CENTER);
}

static void draw_with_keys(struct rect area)
{
    static const enum ui_icon icons[3][3] = {
        { UI_ICON_NONE, UI_ICON_UP, UI_ICON_NONE },
        { UI_ICON_BACK, UI_ICON_NONE, UI_ICON_FORWARD },
        { UI_ICON_NONE, UI_ICON_DOWN, UI_ICON_NONE },
    };

    for (int i = 0; i < 9; i++)
    {
        struct rect cell = rect_cell(area, i % 3, 3, i / 3, 3, ui_metrics.gap);
        if (i % 2 == 0 && i != 4)
            continue;
        ui_fill_round(cell, ui_metrics.radius, ui_colors.surface);
        if (i == 4)
            ui_text(cell, ui_tr(REMOTE_CLICK), ui_colors.text, UI_CENTER);
        else
            ui_icon(rect_centered(cell, ui_metrics.icon, ui_metrics.icon),
                    icons[i / 3][i % 3], ui_colors.text);
    }
}

void touchpad_draw(struct rect area)
{
    if (UI_TOUCH)
        draw_with_touch(area);
    else
        draw_with_keys(area);
}

/* ---- A finger ---- */

/* A quick finger goes further than a slow one, which can aim */
static int faster(int distance)
{
    int percent = 130 + MIN(abs(distance) * 22, 350);
    return distance * percent / 100;
}

static void finger_down(const struct ui_event *event)
{
    last_x = event->x;
    last_y = event->y;
    if (rect_contains(strip, event->x, event->y))
        finger = SCROLLING;
    else if (rect_contains(pad, event->x, event->y))
        finger = MOVING;
    else
        finger = IDLE;
}

static void finger_moved(const struct ui_event *event)
{
    if (finger == MOVING)
    {
        if (tapped && TIME_BEFORE(*rb->current_tick, tapped_at + DRAG_AFTER_TAP))
            reports_hold(MOUSE_LEFT);
        tapped = false;
        reports_move(faster(event->x - last_x), faster(event->y - last_y));
        last_x = event->x;
        last_y = event->y;
    }
    else if (finger == SCROLLING)
    {
        int lines = (last_y - event->y) / SCROLL_PIXELS;
        reports_scroll(lines);
        last_y -= lines * SCROLL_PIXELS;
    }
}

static void finger_tapped(void)
{
    if (finger == MOVING)
    {
        reports_tap(REPORT_BUTTONS, MOUSE_LEFT);
        ui_log("click");
        tapped = true;
        tapped_at = *rb->current_tick;
    }
    finger = IDLE;
}

/* ---- Keys ---- */

/* Held keys move it, faster and faster */
static void move_by_keys(void)
{
#if !UI_TOUCH
    static int speed;
    int buttons = rb->button_status();
    int x = !!(buttons & BUTTON_RIGHT) - !!(buttons & BUTTON_LEFT);
    int y = !!(buttons & BUTTON_DOWN) - !!(buttons & BUTTON_UP);

    if ((x == 0 && y == 0) || (buttons & BUTTON_SELECT))
        speed = 0;
    else
    {
        speed = MIN(speed + 1, KEY_SPEED_MAX * 3);
        reports_move(x * (speed / 3 + 1), y * (speed / 3 + 1));
    }
#endif
}

/* ---- */

bool touchpad_event(const struct ui_event *event)
{
    switch (event->type)
    {
    case UI_TOUCH_DOWN:
        finger_down(event);
        return true;
    case UI_TOUCH_DRAG:
        finger_moved(event);
        return true;
    case UI_TOUCH_UP:
        touchpad_release();
        return true;
    case UI_TOUCH_TAP:
        finger_tapped();
        return true;
    case UI_KEY_SELECT:
        reports_tap(REPORT_BUTTONS, MOUSE_LEFT);
        return true;
    case UI_KEY_UP:
    case UI_KEY_DOWN:
    case UI_KEY_LEFT:
    case UI_KEY_RIGHT:
        return true;            /* move_by_keys() */
    case UI_ACTIVATE:
        if (event->target != ID_LEFT && event->target != ID_RIGHT)
            return false;
        reports_tap(REPORT_BUTTONS,
                    event->target == ID_LEFT ? MOUSE_LEFT : MOUSE_RIGHT);
        return true;
    default:
        return false;
    }
}

void touchpad_tick(void)
{
    move_by_keys();
}

bool touchpad_contains(int x, int y)
{
    return rect_contains(pad, x, y) || rect_contains(strip, x, y);
}

void touchpad_release(void)
{
    finger = IDLE;
    reports_hold(0);
}
