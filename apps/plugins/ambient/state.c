/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "state.h"
#include "brightness.h"
#include "lib/ui/ui_saved.h"

#define STATE_FILE    PLUGIN_DATA_DIR "/lamp.dat"
#define STATE_VERSION 0x4c4d5001

struct lamp_state state;
static struct ui_saved file = {
    .path = STATE_FILE, .parts = { { &state, sizeof(state) } },
};

static void set_defaults(void)
{
    state = (struct lamp_state){
        .version = STATE_VERSION, .scene_brightness = 60,
        .signal_pattern = SIGNAL_FLASH, .follows_music = 1,
        .sleep_minutes = 30,
    };
    for (int i = 0; i < LIGHT_COUNT; i++) {
        state.light[i].place = lights[i].first_place;
        state.light[i].brightness = lights[i].first_brightness;
    }
}

static bool brightness_is_good(int percent, int brightest)
{
    return percent >= DARKEST_PERCENT && percent <= brightest;
}

/* What is an index must be good whatever the file holds */
static bool is_usable(void)
{
    bool usable = state.version == STATE_VERSION && state.view < VIEW_COUNT &&
                  brightness_is_good(state.scene_brightness, 100) &&
                  state.color_strength < STRENGTH_COUNT &&
                  state.opens <= OPENS_LAST_VIEW &&
                  state.sleep_action <= SLEEP_PLAYER_OFF &&
                  state.shows_clock <= 1 && state.follows_music <= 1 &&
                  state.signal_pattern < SIGNAL_COUNT;

    for (int i = 0; i < LIGHT_COUNT; i++)
        usable = usable && state.light[i].place < STRIP_LENGTH &&
                 brightness_is_good(state.light[i].brightness,
                                    lights[i].brightest);
    for (int i = 0; i < SCENE_COUNT; i++)
        usable = usable && state.look[i] < scene_look_count(scenes[i]);
    return usable;
}

void state_load(void)
{
    if (!ui_saved_load_settings(&file) || !is_usable())
        set_defaults();
    if (state.opens == OPENS_LAMP)
        state.view = VIEW_LAMP;
    state.is_dithered = state.is_dithered == 1;
}

void state_save(void)
{
    ui_saved_store_settings(&file);
}
