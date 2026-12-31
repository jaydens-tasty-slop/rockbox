/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The games choose their colours for a light grey window. With a dark look
 * they are turned round: what is lighter than the window's grey stays near
 * the background, what is darker comes nearer to the text's colour, and a
 * coloured thing keeps its hue. */
#include "touch.h"

#define WINDOW_GREY 230         /* the games' background, 0..255 */
#define NEARLY_GREY 24          /* the difference between the channels */

struct channels { int red, green, blue; };

ui_color *palette;

static ui_color packed(struct channels c)
{
    return c.red << 16 | c.green << 8 | c.blue;
}

static struct channels unpacked(ui_color color)
{
    return (struct channels){ color >> 16, (color >> 8) & 0xff,
                              color & 0xff };
}

static int lightness(ui_color color)
{
    struct channels c = unpacked(color);

    return (c.red * 3 + c.green * 6 + c.blue) / 10;
}

static bool is_grey(ui_color color)
{
    struct channels c = unpacked(color);

    return MAX(MAX(c.red, c.green), c.blue) -
           MIN(MIN(c.red, c.green), c.blue) < NEARLY_GREY;
}

static bool look_is_dark(void)
{
    return lightness(ui_colors.background) < 128;
}

/* Would the games' own grey do better than the look's background? They work
 * their shades out from it and expect it to be light. */
static ui_color window_color(void)
{
    if (!look_is_dark() && lightness(ui_colors.background) >= 200)
        return ui_colors.background;
    return packed((struct channels){ WINDOW_GREY, WINDOW_GREY, WINDOW_GREY });
}

/* Greys down to this are shades of the window: shadows of raised tiles, or
 * what is selected or done. Darker ones are ink: lines, letters, black
 * pieces. */
#define DARKEST_SHADE 145
#define INK 140                 /* coloured ink is darker than this by day */

static ui_color grey_by_night(int grey)
{
    bool shadows = game_input()->flags & GAME_RAISED;
    int light;          /* percent of the way to the text's colour */

    if (grey >= WINDOW_GREY)
        light = 15 + (grey - WINDOW_GREY) * 17 / (255 - WINDOW_GREY);
    else if (grey >= DARKEST_SHADE)
        light = shadows ? 15 - MIN((WINDOW_GREY - grey) / 2, 15)
                        : 15 + (WINDOW_GREY - grey) * 2 / 5;
    else
        light = 100 - grey * 60 / DARKEST_SHADE;
    return ui_mix(ui_colors.background, ui_colors.text, light);
}

static ui_color by_night(ui_color color, bool keep_hue)
{
    struct channels c = unpacked(color);
    int most = MAX(MAX(c.red, c.green), c.blue);
    int least = MIN(MIN(c.red, c.green), c.blue);
    int turn = 255 - most - least;

    if (is_grey(color))
        return grey_by_night((most + least) / 2);
    if (keep_hue)
        return color;

    ui_color turned = packed((struct channels){
        c.red + turn, c.green + turn, c.blue + turn });
    /* a strong blue is as dark as before, but ink must be light now */
    for (int i = 0; i < 4 && lightness(color) < INK && lightness(turned) < INK;
         i++)
        turned = ui_mix(turned, 0xFFFFFF, 25);
    return turned;
}

/* The colour for the player's look */
static ui_color adapted(ui_color color)
{
    int flags = game_input()->flags;

    if (!look_is_dark())
        return color;
    if (flags & GAME_FIXED_COLORS)
        return ui_mix(color, 0x000000, 18);     /* only less glaring */
    return by_night(color, flags & GAME_FIXED_HUES);
}

void frontend_default_colour(frontend *fe, float *out)
{
    struct channels window = unpacked(window_color());

    (void)fe;
    out[0] = window.red / 255.0f;
    out[1] = window.green / 255.0f;
    out[2] = window.blue / 255.0f;
}

#ifdef HAVE_LCD_PALETTE
/* ---- few colours at a time ---- */

/* The LCD's palette takes shades nearer than this, of 255, for one */
#define SHADE_STEP 17

static ui_color lighter(ui_color color, int by)
{
    struct channels c = unpacked(color);

    return packed((struct channels){ MIN(c.red + by, 255),
                                     MIN(c.green + by, 255),
                                     MIN(c.blue + by, 255) });
}

/* By how much color must be lighter to be seen on any of the darker shades */
static int missing_step(ui_color color, int count)
{
    int level = lightness(color), missing = 0;

    for (int i = 0; i < count; i++) {
        int above = level - lightness(palette[i]);
        if (is_grey(palette[i]) && palette[i] != color && above >= 0 &&
            above < SHADE_STEP)
            missing = MAX(missing, SHADE_STEP - above);
    }
    return missing;
}

/* By night the window and what is on it are all dark: a grid's lines, holes
 * and the edges of tiles would be lost */
static void keep_shades_apart(int count)
{
    for (int pass = 0; pass < 4; pass++)
        for (int i = 0; i < count; i++) {
            ui_color shade = palette[i];
            int step = is_grey(shade) ? missing_step(shade, count) : 0;

            for (int j = i; j < count && step; j++)
                if (palette[j] == shade)
                    palette[j] = lighter(shade, step);
        }
}

static ui_color shown[20];
static int shown_count;

static void show_color(ui_color color)
{
    if (shown_count < (int)ARRAYLEN(shown))
        shown[shown_count++] = color;
}

/* The games list what is large first. Where the hues are the puzzle, they go
 * before that, the last ones first: a cursor's are ahead of them. */
static void show_colors(int count)
{
    bool hues_first = game_input()->flags & GAME_FIXED_HUES;

    shown_count = 0;
    show_color(palette[game_input()->background]);
    for (int i = count - 1; i >= 0 && hues_first; i--)
        if (!is_grey(palette[i]))
            show_color(palette[i]);
    for (int i = 0; i < count; i++)
        if (!hues_first || is_grey(palette[i]))
            show_color(palette[i]);
    ui_use_colors(shown, shown_count);
}
#endif

void palette_load(void)
{
    int count;
    float *given = midend_colours(puzzle, &count);

    sfree(palette);
    palette = snewn(count, ui_color);
    for (int i = 0; i < count; i++) {
        const float *part = given + 3 * i;
        palette[i] = adapted(packed((struct channels){
            part[0] * 255.0f, part[1] * 255.0f, part[2] * 255.0f }));
    }
    sfree(given);
    if (game_input()->pale_ink && look_is_dark())
        palette[game_input()->pale_ink] =
            ui_mix(palette[game_input()->background],
                   palette[game_input()->pale_ink - 1], 60);
#ifdef HAVE_LCD_PALETTE
    if (look_is_dark())
        keep_shades_apart(count);
    show_colors(count);
#endif
}
