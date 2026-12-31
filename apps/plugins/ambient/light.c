/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "light.h"
#include "state.h"
#include "lang.h"

#define EVERY_COLOR { \
    { 0xFF8420, AMBIENT_CANDLE }, { 0xFFB765, AMBIENT_WARM_WHITE }, \
    { 0xFFDDB0, AMBIENT_SOFT_WHITE }, { 0xFFFFFF, AMBIENT_WHITE }, \
    { 0xCFE2FF, AMBIENT_COOL_WHITE }, { 0x4FA0FF, AMBIENT_SKY_BLUE }, \
    { 0x0A22FF, AMBIENT_BLUE }, { 0x8A10FF, AMBIENT_VIOLET }, \
    { 0xFF10B0, AMBIENT_PINK }, { 0xFF0000, AMBIENT_RED }, \
    { 0xFF9000, AMBIENT_AMBER }, { 0x40FF00, AMBIENT_GREEN }, \
    { 0x00FFD0, AMBIENT_TURQUOISE } }

const struct light lights[LIGHT_COUNT] = {
    [LIGHT_LAMP] = {
        .name = AMBIENT_LAMP, .strip = EVERY_COLOR,
        .first_place = 60, .first_brightness = 100, .brightest = 100,
        .goes_round = true,
    },
    [LIGHT_READING] = {
        .name = AMBIENT_READING_LIGHT, .strip = {
            { 0xFFB765, AMBIENT_WARM_WHITE },
            { 0xFFD3A0, AMBIENT_SOFT_WHITE },
            { 0xFFEAD2, AMBIENT_PAPER_WHITE }, { 0xFFFFFF, AMBIENT_WHITE },
            { 0xDCE9FF, AMBIENT_COOL_WHITE },
        },
        .first_place = 100, .first_brightness = 80, .brightest = 100,
    },
    [LIGHT_NIGHT] = {
        .name = AMBIENT_NIGHT_LIGHT, .strip = {
            { 0xE00000, AMBIENT_DEEP_RED }, { 0xFF2600, AMBIENT_RED },
            { 0xFF5400, AMBIENT_ORANGE }, { 0xFF8420, AMBIENT_CANDLE },
        },
        .first_place = 0, .first_brightness = 15, .brightest = 40,
    },
    [LIGHT_SIGNAL] = {
        .name = AMBIENT_SIGNAL_LIGHT, .strip = EVERY_COLOR,
        .first_place = 60, .first_brightness = 100, .brightest = 100,
        .goes_round = true,
    },
};

static int stop_count(const struct light *light)
{
    int count = 0;

    while (count < MAX_STRIP_STOPS && light->strip[count].name)
        count++;
    return count;
}

ui_color light_color(const struct light *light, int place)
{
    static const uint8_t whitened[STRENGTH_COUNT] = { 0, 35, 65 };
    int last = stop_count(light) - 1;
    int along = place * last * 100 / STRIP_LENGTH;
    int stop = along / 100;
    ui_color color = ui_mix(light->strip[stop].color,
                            light->strip[MIN(stop + 1, last)].color,
                            along % 100);

    return ui_mix(color, 0xFFFFFF, whitened[state.color_strength]);
}

ui_text_id light_color_name(const struct light *light, int place)
{
    int last = stop_count(light) - 1;
    int nearest = (place * last + STRIP_LENGTH / 2) / STRIP_LENGTH;

    return light->strip[MIN(nearest, last)].name;
}

/* ---- the signal light ---- */

const ui_text_id signal_names[SIGNAL_COUNT] = {
    [SIGNAL_SLOW] = LANG_SLOW, [SIGNAL_FLASH] = AMBIENT_FLASH,
    [SIGNAL_QUICK] = AMBIENT_QUICK, [SIGNAL_SOS] = AMBIENT_SOS,
};

bool signal_is_lit(enum signal_pattern pattern, long since_start)
{
    /* one character for each SIGNAL_STEP */
    static const char *const steps[SIGNAL_COUNT] = {
        [SIGNAL_SLOW] = "##......", [SIGNAL_FLASH] = "##..",
        [SIGNAL_QUICK] = "#.",
        [SIGNAL_SOS] = "#.#.#...###.###.###...#.#.#.......",
    };
    const char *pattern_steps = steps[pattern];

    return pattern_steps[since_start / SIGNAL_STEP %
                         rb->strlen(pattern_steps)] == '#';
}
