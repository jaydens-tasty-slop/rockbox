/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "view.h"
#include "brightness.h"

const struct light *view_light(void)
{
    return state.view < VIEW_SCENES ? &lights[state.view] : NULL;
}

const struct scene *view_scene(void)
{
    return state.view < VIEW_SCENES ? NULL : scenes[state.view - VIEW_SCENES];
}

const char *view_name(int view)
{
    return ui_tr(view < VIEW_SCENES ? lights[view].name
                                    : scenes[view - VIEW_SCENES]->name);
}

bool view_is_signal(void)
{
    return state.view == LIGHT_SIGNAL;
}

/* ---- brightness ---- */

int view_brightness(void)
{
    return view_light() ? state.light[state.view].brightness
                        : state.scene_brightness;
}

void view_set_brightness(int percent)
{
    int brightest = view_light() ? view_light()->brightest : 100;

    percent = ui_clamp(percent, DARKEST_PERCENT, brightest);
    if (view_light())
        state.light[state.view].brightness = percent;
    else
        state.scene_brightness = percent;
}

/* ---- colour ---- */

int view_place(void)
{
    return view_light() ? state.light[state.view].place : 0;
}

void view_set_place(int place)
{
    if (view_light())
        state.light[state.view].place = ui_clamp(place, 0, STRIP_LENGTH - 1);
}

ui_color view_color(void)
{
    return view_light() ? light_color(view_light(), view_place()) : 0;
}

/* ---- the rest ---- */

static uint8_t *look(void)
{
    return &state.look[state.view - VIEW_SCENES];
}

const char *view_detail(void)
{
    return ui_tr(view_light()
                 ? light_color_name(view_light(), view_place())
                 : view_scene()->looks[*look()]);
}

const char *view_style(void)
{
    if (view_is_signal())
        return ui_tr(signal_names[state.signal_pattern]);
    return view_scene() ? view_detail() : NULL;
}

void view_next_style(void)
{
    if (view_is_signal())
        state.signal_pattern = (state.signal_pattern + 1) % SIGNAL_COUNT;
    else if (view_scene())
        *look() = (*look() + 1) % scene_look_count(view_scene());
}
