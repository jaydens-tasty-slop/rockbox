/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The light changes, clouds, waves and a boat move, and the grass is fine
 * detail. Lengths are in 1/256 of the picture's height, so the scene is the
 * same at every size. */
#include "scene.h"
#include "lib/ui/ui_numbers.h"

#define HORIZON     140
#define SHORE       196
#define TOWER_TOP   66
#define TOWER_FOOT  150
#define TOWER_WIDTH 11                  /* half of it, at the foot */

#define DAY_MS      24000
#define FLASH_MS    120

struct color { int red, green, blue; };

struct view { int x, y, middle, milliseconds, daylight; };

static struct color mix(struct color from, struct color to, int part)
{
    return (struct color){
        from.red + (to.red - from.red) * part / 256,
        from.green + (to.green - from.green) * part / 256,
        from.blue + (to.blue - from.blue) * part / 256,
    };
}

/* 0..255, without any order, but always the same at a place */
static int speckle(int x, int y)
{
    uint32_t mixed = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;

    mixed = (mixed ^ (mixed >> 13)) * 1274126177u;
    return (mixed ^ (mixed >> 16)) & 0xff;
}

/* The same, but soft: spots of `size` */
static int soft_speckle(int x, int y, int size)
{
    int column = x / size, row = y / size;
    int right = x % size * 256 / size, down = y % size * 256 / size;
    int upper = speckle(column, row) * (256 - right) +
                speckle(column + 1, row) * right;
    int lower = speckle(column, row + 1) * (256 - right) +
                speckle(column + 1, row + 1) * right;

    return (upper / 256 * (256 - down) + lower / 256 * down) / 256;
}

/* From 0 to 256 and back, once in each period */
static int swing(int value, int period)
{
    int part = value % period * 512 / period;

    return part < 256 ? part : 512 - part;
}

static struct color sky(const struct view *view)
{
    static const struct color dusk_high = { 44, 40, 92 };
    static const struct color dusk_low = { 236, 132, 92 };
    static const struct color day_high = { 62, 128, 208 };
    static const struct color day_low = { 188, 220, 240 };
    static const struct color cloud = { 250, 246, 240 };
    int height = MIN(view->y * 256 / HORIZON, 256);
    struct color color = mix(mix(dusk_high, dusk_low, height),
                             mix(day_high, day_low, height), view->daylight);
    int drift = view->x + 4096 + view->milliseconds / 160 % 65536;
    int cover = (soft_speckle(drift, view->y * 2, 48) * 2 +
                 soft_speckle(drift, view->y * 2, 13)) / 3 - 130;

    return cover > 0 ? mix(color, cloud, MIN(cover * 5, 220)) : color;
}

static bool is_sun(const struct view *view)
{
    int across = view->x - view->middle + 46, down = view->y - 46;

    return across * across + down * down < 15 * 15;
}

static bool is_hill(const struct view *view)
{
    int ridge = HORIZON - 8 - swing(view->x + 70, 190) / 9 -
                swing(view->x + 20, 61) / 40;

    return view->y > ridge && view->y <= HORIZON;
}

static struct color sea(const struct view *view)
{
    static const struct color far_water = { 88, 150, 176 };
    static const struct color near_water = { 24, 84, 116 };
    static const struct color glint = { 236, 244, 240 };
    int time = view->milliseconds % 6000000;
    int depth = (view->y - HORIZON) * 256 / (SHORE - HORIZON);
    int wave = soft_speckle(view->x * 2 + time / 30, view->y * 7 + time / 50,
                            9);
    struct color color = mix(far_water, near_water, depth);

    return wave > 170 ? mix(color, glint, (wave - 170) * 2) : color;
}

static bool is_sail(const struct view *view)
{
    int way = view->middle * 2 + 80;    /* from beyond one side to the other */
    int across = view->x + 40 - view->milliseconds / 90 % way;
    int down = view->y - (HORIZON - 12);

    return down > 0 && down < 24 && across >= 0 && across < down * 2 / 3;
}

static struct color grass(const struct view *view)
{
    static const struct color dark = { 28, 66, 24 }, light = { 150, 186, 74 };
    static const struct color flower = { 250, 214, 70 };
    int lean = swing(view->milliseconds / 4 + view->x * 3, 900) / 60;
    int blade = speckle(view->x * 3 / 2 + lean, view->y / 5);

    if (speckle(view->x / 3, view->y / 3) > 251)
        return flower;
    return mix(dark, light, blade);
}

static bool is_flash(int milliseconds)
{
    return milliseconds % 1000 < FLASH_MS;
}

/* true: the tower is here, and *color what is seen of it */
static bool tower(const struct view *view, struct color *color)
{
    static const struct color white = { 240, 236, 226 }, red = { 196, 44, 40 };
    static const struct color shadow = { 40, 34, 44 };
    static const struct color lamp_on = { 255, 250, 190 };
    static const struct color lamp_off = { 96, 100, 92 };
    int across = view->x - view->middle - 44;
    int half = TOWER_WIDTH * (view->y - TOWER_TOP + 130) /
               (TOWER_FOOT - TOWER_TOP + 130);

    if (view->y > TOWER_FOOT || view->y < TOWER_TOP - 20)
        return false;
    if (view->y < TOWER_TOP) {
        if (abs(across) > 7)
            return false;
        *color = view->y < TOWER_TOP - 14 ? red
               : is_flash(view->milliseconds) ? lamp_on : lamp_off;
        return true;
    }
    if (abs(across) > half)
        return false;
    *color = (view->y - TOWER_TOP) / 14 % 2 ? red : white;
    *color = mix(*color, shadow, (across + half) * 130 / (2 * half));
    return true;
}

static struct color look(const struct view *view)
{
    static const struct color sun = { 255, 246, 200 };
    static const struct color hill = { 74, 104, 92 };
    static const struct color sail = { 252, 250, 244 };
    struct color color;

    if (view->y >= SHORE)
        return grass(view);
    if (tower(view, &color))
        return color;
    if (is_sail(view))
        return sail;
    if (is_hill(view))
        return hill;
    if (view->y > HORIZON)
        return sea(view);
    return is_sun(view) ? sun : sky(view);
}

void scene_row(fb_data *pixels, int y, int width, int height,
               int milliseconds)
{
    static const struct color night = { 20, 22, 48 };
    struct view view = {
        .y = y * 256 / height, .middle = width * 128 / height,
        .milliseconds = milliseconds,
        .daylight = swing(milliseconds % DAY_MS + DAY_MS / 3, DAY_MS),
    };
    int light = 150 + view.daylight * 106 / 256;

    for (int x = 0; x < width; x++) {
        int noise = speckle(x + milliseconds, y) / 32 - 4;      /* a sensor's */

        view.x = x * 256 / height;
        struct color color = mix(night, look(&view), light);
        pixels[x] = FB_RGBPACK(ui_clamp(color.red + noise, 0, 255),
                               ui_clamp(color.green + noise, 0, 255),
                               ui_clamp(color.blue + noise, 0, 255));
    }
}

int scene_sound(uint32_t sample)
{
    enum { TONE_HZ = 1000, VOLUME = 9000 };
    int milliseconds = sample / (SCENE_SOUND_RATE / 1000);
    bool upper_half = sample % (SCENE_SOUND_RATE / TONE_HZ) <
                      SCENE_SOUND_RATE / TONE_HZ / 2;

    return !is_flash(milliseconds) ? 0 : upper_half ? VOLUME : -VOLUME;
}
