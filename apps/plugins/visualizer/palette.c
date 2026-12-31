/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "palette.h"
#include "level.h"
#include "options.h"

#define HEAT_STEPS  64
#define STOPS       3                   /* after the background */

/* Quiet, middling and loud; on a light background loud is dark */
static const ui_color sets[][2][STOPS] = {
    /* Amber */  { { 0x6B3A2A, 0xE3A93F, 0xFFF1C9 },
                   { 0xE3B565, 0xB0650F, 0x4A1F12 } },
    /* Lagoon */ { { 0x1F4B6E, 0x35B3B0, 0xE4FBE0 },
                   { 0x8CC7C4, 0x1D7F8E, 0x122C4E } },
    /* Orchid */ { { 0x4A2F72, 0xD9608F, 0xFFE3C2 },
                   { 0xE0A3B8, 0xA83A78, 0x331850 } },
    /* Meadow */ { { 0x26533A, 0x86BF4B, 0xF8F5B4 },
                   { 0xB3CB82, 0x4C8630, 0x14381F } },
    /* Plain */  { { 0x4A525C, 0xA9AFB8, 0xFFFFFF },
                   { 0xB3AEA3, 0x6A6D72, 0x101317 } },
};

/* Where the stops are on the way up */
static const int16_t stop_positions[STOPS + 1] = { 0, 300, 650, FULL_POSITION };

static ui_color heat[HEAT_STEPS + 1];

static bool background_is_dark(void)
{
    ui_color color = ui_colors.background;
    int brightness = (color >> 16) + 2 * (color >> 8 & 0xff) + (color & 0xff);

    return brightness < 4 * 128;
}

static ui_color heat_at(const ui_color *stops, int position)
{
    int above = 1;

    while (above < STOPS && position > stop_positions[above])
        above++;

    int from = stop_positions[above - 1], to = stop_positions[above];
    ui_color below = above == 1 ? ui_colors.background : stops[above - 2];
    return ui_mix(below, stops[above - 1],
                  (position - from) * 100 / (to - from));
}

void palette_load(void)
{
    const ui_color *stops = sets[options.values[OPTION_COLORS]]
                                [background_is_dark() ? 0 : 1];

    for (int i = 0; i <= HEAT_STEPS; i++)
        heat[i] = heat_at(stops, i * FULL_POSITION / HEAT_STEPS);
}

ui_color palette_heat(int position)
{
    return heat[position * HEAT_STEPS / FULL_POSITION];
}

ui_color palette_bar(int position)
{
    return palette_heat(300 + position * 6 / 10);
}

ui_color palette_first(void)
{
    return palette_heat(650);
}

ui_color palette_second(void)
{
    return palette_heat(background_is_dark() ? 850 : 900);
}
