/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The last video was never finished, because the player stopped: it is
 * completed in small steps before the viewfinder opens. */
#include "camera.h"
#include "avi_repair.h"
#include "memory.h"
#include "roll.h"

#define TICK_HZ    20
#define WORK_TICKS (HZ / 25)            /* in each of those */

static struct avi_repair repair;
static bool is_running;

static struct rect bar_area(void)
{
    struct rect area = ui_screen_area();

    rect_cut_top(&area, area.h * 2 / 3);
    return rect_centered(rect_cut_top(&area, ui_metrics.button), area.w * 3 / 4,
                         UI_SMALL ? 4 : 8);
}

static void draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, "Camera", false);
    area.h = area.h * 2 / 3 - ui_metrics.gap;
    ui_message(area, UI_ICON_SETTINGS, "Completing your last video",
               "It broke off when the player stopped.");
    if (is_running)
        ui_progress(bar_area(), avi_repair_progress(&repair),
                    ui_colors.accent);
}

static void enter(void)
{
    struct shot shot = roll_newest();
    char path[MAX_PATH];

    roll_path(&shot, path);
    is_running = avi_repair_begin(&repair, path, &video_memory);
}

/* false: it has come to its end */
static bool work(enum avi_result *result)
{
    long end = *rb->current_tick + WORK_TICKS;

    while (TIME_BEFORE(*rb->current_tick, end))
        if (avi_repair_step(&repair, result))
            return false;
    return true;
}

static void tick(void)
{
    enum avi_result result = AVI_FAILED;

    if (is_running && work(&result)) {
        ui_redraw_rect(bar_area());
        return;
    }
    is_running = false;
    ui_log("repair %d", result);
    if (result == AVI_EMPTY) {          /* there is no picture in it */
        struct shot shot = roll_newest();
        roll_delete(&shot);
    }
    ui_replace(&viewfinder_screen);
}

/* It can be done another time */
void repair_leave(void)
{
    if (is_running)
        avi_repair_cancel(&repair);
    is_running = false;
}

const struct ui_screen repair_screen = {
    .name = "repair", .enter = enter, .draw = draw, .tick = tick,
    .tick_hz = TICK_HZ, .keep_awake = true,
};
