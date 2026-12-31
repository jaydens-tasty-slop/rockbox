/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "live.h"
#include "memory.h"
#include "recorder.h"
#include "saved.h"
#include "lib/helper.h"
#include "lib/ui/ui.h"

#define REST_AFTER (120 * HZ)

static enum live_state state;
static struct rect shown;
static void (*marks)(void);
static bool is_clean;                   /* it has a picture without marks */
static long rest_at;

const struct camera_mode *live_chosen_mode(enum camera_use use)
{
    const struct camera_mode *modes;
    int count = camera_modes(use, &modes);

    for (int i = 0; i < count; i++)
        if (modes[i].width == saved.size[use].width &&
            modes[i].height == saved.size[use].height)
            return &modes[i];
    return count ? modes : NULL;
}

static void set_state(enum live_state new_state)
{
    static bool was_on;
    bool is_on = new_state == LIVE_ON;

    if (state != new_state)
        ui_log("camera %d", new_state);
    state = new_state;
    if (!is_on) {
        camera_close();
        shown.w = 0;
    }
    if (is_on == was_on)
        return;
    was_on = is_on;
    if (is_on)
        backlight_ignore_timeout();
    else
        backlight_use_settings();
    ui_boost_cpu(is_on);
}

void live_start(enum camera_use use)
{
    const struct camera_mode *mode = live_chosen_mode(use);
    enum camera_result result = CAMERA_MISSING;
    size_t size;

    camera_close();
    shown.w = 0;
    if (mode)
        result = camera_open(use, mode, memory_after(0, &size));
    set_state(result == CAMERA_OK ? LIVE_ON
              : result == CAMERA_MISSING ? LIVE_MISSING : LIVE_FAILED);
    live_keep_on();
}

void live_stop(void)
{
    set_state(LIVE_OFF);
}

enum live_state live_state(void)
{
    return state;
}

struct rect live_shown(void)
{
    return shown;
}

void live_show(struct rect area, void (*draw_marks)(void))
{
    marks = draw_marks;
    if (state != LIVE_ON || rb->memcmp(&area, &shown, sizeof(area)) == 0)
        return;
    shown = area;
    is_clean = false;
    camera_preview(area);
}

void live_hide(void)
{
    live_show((struct rect){ 0, 0, 0, 0 }, NULL);
}

void live_keep_on(void)
{
    rest_at = *rb->current_tick + REST_AFTER;
}

void live_set_failed(void)
{
    set_state(LIVE_FAILED);
}

bool live_step(void)
{
    enum camera_result result;
    bool has_picture;

    if (state != LIVE_ON)
        return false;
    rb->reset_poweroff_timer();
    result = camera_step(&has_picture);
    if (has_picture && !rect_is_empty(shown)) {
        is_clean = !marks;
        if (marks)
            marks();
        rb->lcd_update_rect(shown.x, shown.y, shown.w, shown.h);
    }
    /* the recorder knows why it stopped the camera */
    if (result != CAMERA_OK && result != CAMERA_STOPPED) {
        live_set_failed();
        return true;
    }
    if (recorder_is_on())
        live_keep_on();
    else if (TIME_AFTER(*rb->current_tick, rest_at)) {
        set_state(LIVE_RESTING);
        return true;
    }
    return false;
}

bool live_remove_marks(void)
{
    long give_up_at = *rb->current_tick + HZ / 2;

    marks = NULL;
    while (state == LIVE_ON && !rect_is_empty(shown) && !is_clean &&
           TIME_BEFORE(*rb->current_tick, give_up_at)) {
        live_step();
        rb->sleep(1);
    }
    return state == LIVE_ON && !rect_is_empty(shown) && is_clean;
}
