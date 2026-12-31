/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Which LCD_PALETTE_COLORS colours show a screen best.
 *
 * Where the LCD has a palette (HAVE_LCD_PALETTE) that is for the whole of it,
 * and chosen anew for each of the app's screens. On other players an app can
 * have a picture look as it does there: ui_dither(). */
#include "ui_internal.h"

#ifndef HAVE_LCD_PALETTE
#define LCD_PALETTE_COLORS 16
#include "palette-match.h"
#endif

/* First the roles that the screen draws with, then the steps of the edges
 * seen most, then the app's own colours, and in what is left the colours it
 * shows worst. With few entries (16) a colour much like one that is in has to
 * do without its own. */
#define MAX_APP_COLORS  20
#define ROLES           ((int)(sizeof(ui_colors) / sizeof(ui_color)))
#define ALL_ROLES       ((1u << ROLES) - 1)
#define FEW_COLORS      (LCD_PALETTE_COLORS < 32)
/* How far a colour may be from the entry that shows for it to do without its
 * own, as color_distance(): an app's colour may be a large area, such as a
 * table. An app's first ones only do without if the LCD can't tell the two
 * apart. */
#define ALIKE           (FEW_COLORS ? 1400 : 0)
#define ALIKE_APP       (FEW_COLORS ? 200 : 0)
#define SURE_APP_COLORS 4

static ui_color app_colors[MAX_APP_COLORS];
static int app_color_count;

static ui_color entries[LCD_PALETTE_COLORS];
static ui_color entries_on_lcd[LCD_PALETTE_COLORS]; /* in its 16 bits */
static int entry_count;

/* Bits for the roles that the palette is chosen for */
static unsigned roles_loaded;

static ui_color role_color(int role)
{
    return ((const ui_color *)&ui_colors)[role];
}

/* What is drawn on what with soft edges, the most seen first */
#define ROLE(name) (offsetof(struct ui_colors, name) / sizeof(ui_color))
#define TEXT_PAIRS 2    /* the first ones: before the app's colours */
static const struct { unsigned char over, under; } role_pairs[] = {
    { ROLE(text),      ROLE(background) },
    { ROLE(text),      ROLE(surface) },
    { ROLE(accent),    ROLE(background) },
    { ROLE(text),      ROLE(surface_high) },
    { ROLE(text_dim),  ROLE(background) },
    { ROLE(text_dim),  ROLE(surface) },
    { ROLE(accent),    ROLE(surface) },
    { ROLE(accent),    ROLE(outline) },
    { ROLE(positive),  ROLE(background) },
    { ROLE(positive),  ROLE(surface) },
    { ROLE(negative),  ROLE(background) },
    { ROLE(negative),  ROLE(surface) },
    { ROLE(on_accent), ROLE(accent) },
    { ROLE(on_accent), ROLE(positive) },
    { ROLE(on_accent), ROLE(negative) },
};

/* What a different tint counts when the core looks for the nearest of a
 * colour (drivers/lcd-palette.c): only for a grey */
static int tint_weight(ui_color color)
{
    int red = (color >> 20) & 15, green = (color >> 12) & 15;
    int blue = (color >> 4) & 15;
    int most = MAX(MAX(red, green), blue), least = MIN(MIN(red, green), blue);

    return most - least <= 2 ? 4 : 0;
}

/* How different two colours look, weighed as the core does */
static int color_distance(ui_color a, ui_color b, int tint)
{
    int red = (int)(a >> 16) - (int)(b >> 16);
    int green = (int)((a >> 8) & 0xff) - (int)((b >> 8) & 0xff);
    int blue = (int)(a & 0xff) - (int)(b & 0xff);

    return 2 * red * red + 4 * green * green + 3 * blue * blue +
           tint * ((red - green) * (red - green) +
                   (blue - green) * (blue - green));
}

/* The core looks for an entry with 4 bits of each channel, and takes the
 * first one that has the same */
static ui_color coarse(ui_color color)
{
    color &= 0xF0F0F0;
    return color | color >> 4;
}

/* How far a colour is from the entry that the LCD will show for it; 0: it
 * can't tell them apart */
static int distance_to_palette(ui_color color)
{
    ui_color looked_for = coarse(color);
    int nearest = INT_MAX, shown = 0, tint = tint_weight(color);

    if (entry_count == 0)
        return INT_MAX;
    for (int i = 0; i < entry_count; i++) {
        if (coarse(entries_on_lcd[i]) == looked_for)
            return 0;
        int distance = color_distance(looked_for, entries_on_lcd[i], tint);
        if (distance < nearest) {
            nearest = distance;
            shown = i;
        }
    }
    return color_distance(color, entries[shown], tint);
}

static void put_entry(ui_color color)
{
    unsigned native = ui_native_color(color);

    entries[entry_count] = color;
    entries_on_lcd[entry_count++] = RGB_UNPACK_RED(native) << 16 |
                                    RGB_UNPACK_GREEN(native) << 8 |
                                    RGB_UNPACK_BLUE(native);
}

static void add_entry(ui_color color, int alike)
{
    if (entry_count < LCD_PALETTE_COLORS && distance_to_palette(color) > alike)
        put_entry(color);
}

static bool pair_is_used(int pair)
{
    return (roles_loaded >> role_pairs[pair].over) &
           (roles_loaded >> role_pairs[pair].under) & 1;
}

static ui_color pair_blend(int pair, int percent)
{
    return ui_mix(role_color(role_pairs[pair].under),
                  role_color(role_pairs[pair].over), percent);
}

/* The colour that the palette shows worst so far */
struct worst { ui_color color; int distance; };

static void look_at(struct worst *worst, ui_color color, int weight)
{
    int distance = distance_to_palette(color) * weight;

    if (distance > worst->distance)
        *worst = (struct worst){ color, distance };
}

static void look_at_blends(struct worst *worst, ui_color over, ui_color under)
{
    for (int percent = 25; percent < 100; percent += 25)
        look_at(worst, ui_mix(under, over, percent), 1);
}

static struct worst find_worst(void)
{
    const int area_weight = 4;          /* against an edge's */
    struct worst worst = { 0, 0 };

    for (int role = 0; role < ROLES; role++)
        if (roles_loaded & (1u << role))
            look_at(&worst, role_color(role), area_weight);
    for (int i = 0; i < app_color_count; i++) {
        look_at(&worst, app_colors[i], area_weight);
        look_at_blends(&worst, app_colors[i], ui_colors.background);
        look_at_blends(&worst, app_colors[i], ui_colors.surface);
    }
    for (int i = 0; i < (int)ARRAYLEN(role_pairs); i++)
        for (int percent = 25; percent < 100 && pair_is_used(i); percent += 25)
            look_at(&worst, pair_blend(i, percent), 1);
    return worst;
}

/* What buttons are filled with while they are pressed */
static void add_pressed_colors(void)
{
#ifdef HAVE_LCD_PALETTE
    if (!FEW_COLORS)
        return;
    add_entry(ui_pressed_fill(ui_colors.surface), ALIKE);   /* the header's */
    /* large filled buttons: what has on_accent on it */
    if (!(roles_loaded & (1u << ROLE(on_accent))))
        return;
    for (int role = ROLE(accent); role <= (int)ROLE(positive); role++)
        if (roles_loaded & (1u << role))
            add_entry(ui_pressed_fill(role_color(role)), 0);
#endif
}

static void choose_entries(void)
{
    entry_count = 0;
    for (int role = 0; role < ROLES; role++)
        if (roles_loaded & (1u << role))
            add_entry(role_color(role), ALIKE);
    for (int i = 0; i < TEXT_PAIRS; i++)
        if (pair_is_used(i))
            add_entry(pair_blend(i, 50), ALIKE);
    for (int i = 0; i < app_color_count; i++)
        add_entry(app_colors[i], i < SURE_APP_COLORS ? 0 : ALIKE_APP);
    add_pressed_colors();
    if (pair_is_used(TEXT_PAIRS))               /* large digits, dials */
        add_entry(pair_blend(TEXT_PAIRS, 50), ALIKE);
    if (!FEW_COLORS) {
        /* Cards are close to the background: they would be left without a
         * step at their corners, and they are on every screen */
        add_entry(ui_mix(ui_colors.background, ui_colors.surface, 50), 0);
        /* The faintest edge of text would else be some accent's tint */
        add_entry(ui_mix(ui_colors.background, ui_colors.text, 13), 0);
    }
    while (entry_count < LCD_PALETTE_COLORS) {
        struct worst worst = find_worst();
        if (worst.distance == 0)
            return;
        put_entry(worst.color);
    }
}

/* The app's colours; false: they are the ones it had */
static bool set_app_colors(const ui_color *colors, int count)
{
    if (count > MAX_APP_COLORS)
        ui_log_limit("ui_use_colors");
    count = MIN(count, MAX_APP_COLORS);
    if (count == app_color_count &&
        memcmp(app_colors, colors, count * sizeof(ui_color)) == 0)
        return false;

    app_color_count = count;
    memcpy(app_colors, colors, app_color_count * sizeof(ui_color));
    return true;
}

static void load_palette(unsigned roles, void (*set)(const fb_data *, int))
{
    fb_data native[LCD_PALETTE_COLORS];

    roles_loaded = roles;
    choose_entries();
    for (int i = 0; i < entry_count; i++)
        native[i] = ui_native_color(entries[i]);
    set(native, entry_count);
}

#ifdef HAVE_LCD_PALETTE
/* ---- the LCD's ---- */

/* What the screen has drawn with */
static unsigned roles_seen;
static bool screen_is_new;

/* What the last screens drew with when they opened, the current one first */
static struct known_screen {
    void (*draw)(void);
    unsigned roles;
} known_screens[6];

void ui_note_color(ui_color color)
{
    static ui_color last;

    if (!FEW_COLORS || (color == last && roles_seen))
        return;
    last = color;
    for (int role = 0; role < ROLES; role++)
        if (role_color(role) == color)
            roles_seen |= 1u << role;
}

void ui_palette_load(void)
{
    /* nothing drawn yet: ui_palette_update() will know better */
    load_palette(FEW_COLORS && roles_seen ? roles_seen : ALL_ROLES,
                 rb->lcd_set_palette);
}

void ui_palette_new_screen(void)
{
    roles_seen = 0;
    screen_is_new = true;
}

void ui_palette_before_drawing(void (*draw)(void))
{
    struct known_screen moved = { draw, 0 };

    if (!FEW_COLORS || !screen_is_new)
        return;
    for (int i = 0; i < (int)ARRAYLEN(known_screens); i++) {
        struct known_screen next = known_screens[i];

        known_screens[i] = moved;
        moved = next;
        if (moved.draw == draw) {
            known_screens[0].roles = moved.roles;
            break;
        }
    }
    if (known_screens[0].roles && known_screens[0].roles != roles_loaded) {
        roles_seen = known_screens[0].roles;
        ui_palette_load();
        roles_seen = 0;
    }
}

bool ui_palette_update(void)
{
    /* A press has to show at once, without the screen drawn again for it */
    roles_seen |= 1u << ROLE(surface_high);
    bool fits = screen_is_new ? roles_seen == roles_loaded
                              : (roles_seen & ~roles_loaded) == 0;

    if (screen_is_new)
        known_screens[0].roles = roles_seen;
    screen_is_new = false;
    if (!FEW_COLORS || fits)
        return false;
    ui_palette_load();
    return true;
}

void ui_use_colors(const ui_color *colors, int count)
{
    if (!set_app_colors(colors, count))
        return;
    ui_palette_load();
    ui_redraw();
}

/* Rockbox's own screens are made for the user's theme */
void ui_palette_lend(void)
{
    rb->lcd_set_palette(rb->global_settings->lcd_palette.colors,
                        rb->global_settings->lcd_palette.count);
}
#else
/* ---- a picture's ---- */

static void set_picture_palette(const fb_data *colors, int count)
{
    set_palette(colors, count);
}

/* The background is on every screen of the players with a palette, so its
 * colour is there too */
void ui_dither_colors(const ui_color *colors, int count)
{
    set_app_colors(colors, count);
    load_palette(1u << ROLE(background), set_picture_palette);
}

/* From x on every fourth pixel of a row. For those the pattern is the same,
 * so where the colour stays, so does its mix. */
static void __attribute__((optimize("O2")))
dither_fourths(fb_data *row, int x, int end, int y)
{
    int offset = dither_offset(x, y);
    fb_data color = palette[0], shown = palette[0];

    for (; x < end; x += 4) {
        if (UNLIKELY(row[x] != color)) {
            color = row[x];
            shown = palette[dithered_index(color, offset)];
        }
        row[x] = shown;
    }
}

void ui_dither(struct rect r)
{
    struct rect seen = rect_intersection(r, ui_clip_get());
    int stride;
    fb_data *pixels = ui_image_pixels(seen, &stride);

    for (int y = seen.y; y < rect_bottom(seen); y++)
        for (int i = 0; i < 4; i++)
            dither_fourths(pixels + y * stride, seen.x + i, rect_right(seen),
                           y);
}
#endif
