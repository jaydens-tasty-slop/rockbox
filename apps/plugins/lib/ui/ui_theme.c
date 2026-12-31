/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ui_internal.h"
#include "../appearance.h"
#include "../theme_colors.h"

static const struct ui_colors dark_colors = {
    .background   = 0x0F1317,
    .surface      = 0x1A2027,
    .surface_high = 0x252D36,
    .outline      = 0x2C3540,
    .text         = 0xEEE7DA,
    .text_dim     = 0x8B9099,
    .accent       = 0xE3A93F,
    .positive     = 0x69C3A2,
    .negative     = 0xF06A4C,
    .on_accent    = 0x0F1317,
};

/* Warm paper; the accents are deep enough to read as text on it */
static const struct ui_colors light_colors = {
    .background   = 0xF3EEE4,
    .surface      = 0xE7E0D3,
    .surface_high = 0xD9D0BF,
    .outline      = 0xCBC2B1,
    .text         = 0x1B2026,
    .text_dim     = 0x676C74,
    .accent       = 0xB0740F,
    .positive     = 0x2C8665,
    .negative     = 0xC8462A,
    .on_accent    = 0xFFFAF0,
};

struct ui_colors ui_colors;
struct ui_metrics ui_metrics;

/* A length on the glass, in tenths of a millimetre, as pixels */
#define TENTH_MM(tenths) ((tenths) * LCD_DPI / 254)

static void load_metrics(void)
{
    int width, text;

    rb->font_getstringsize("Ag", &width, &text, FONT_UI);
#if UI_TOUCH
    /* Set by fingers: the same size on the glass whatever the panel */
    ui_metrics = (struct ui_metrics){
        .margin = 10, .gap = 8,
        .header = MAX(TENTH_MM(70), text + 8),
        .button = MAX(TENTH_MM(80), text + 20),
        .row    = MAX(TENTH_MM(75), text + 16),
        .target = TENTH_MM(70),
        .hint = 0, .icon = 22, .radius = 12,
    };
#elif UI_SMALL
    ui_metrics = (struct ui_metrics){
        .margin = 4, .gap = 4,
        .header = MAX(15, text + 4),
        .button = text + 8,
        .row    = text + 7,
        .target = 0,
        .hint = MAX(13, text + 2), .icon = 11, .radius = 4,
    };
#else
    ui_metrics = (struct ui_metrics){
        .margin = 10, .gap = 6,
        .header = MAX(30, text + 12),
        .button = text + 18,
        .row    = text + 16,
        .target = 0,
        .hint = MAX(26, text + 10), .icon = 18, .radius = 8,
    };
#endif
    ui_metrics.text = text;
}

ui_color ui_mix(ui_color from, ui_color to, int percent)
{
    ui_color mixed = 0;

    percent = ui_clamp(percent, 0, 100);
    for (int shift = 0; shift <= 16; shift += 8) {
        int a = (from >> shift) & 0xff, b = (to >> shift) & 0xff;
        mixed |= (ui_color)(a + (b - a) * percent / 100) << shift;
    }
    return mixed;
}

/* ---- the theme's own colours ---- */

/* How light a colour looks, 0..65025 */
static int luminance(ui_color color)
{
    int red = (color >> 16) & 0xff, green = (color >> 8) & 0xff;
    int blue = color & 0xff;

    return (red * red * 21 + green * green * 72 + blue * blue * 7) / 100;
}

/* The contrast ratio of two colours, times 10: from 10 to 210 */
static int contrast(ui_color a, ui_color b)
{
    const int glare = 65025 / 20;
    int light = MAX(luminance(a), luminance(b)) + glare;
    int dark = MIN(luminance(a), luminance(b)) + glare;

    return light * 10 / dark;
}

/* `color`, made lighter or darker until it stands out from the background */
static ui_color made_readable(ui_color color, ui_color background,
                              int wanted_contrast)
{
    ui_color away = contrast(background, 0xFFFFFF) >
                    contrast(background, 0x000000) ? 0xFFFFFF : 0x000000;
    ui_color readable = color;

    for (int percent = 10; percent <= 100 &&
         contrast(readable, background) < wanted_contrast; percent += 10)
        readable = ui_mix(color, away, percent);
    return readable;
}

/* Many themes leave the accent at the text's grey, which marks nothing */
static bool is_grey(ui_color color)
{
    int red = (color >> 16) & 0xff, green = (color >> 8) & 0xff;
    int blue = color & 0xff;

    return MAX(MAX(red, green), blue) - MIN(MIN(red, green), blue) < 32;
}

/* The theme gives a background, a text and an accent colour at least. The
 * others come from those, and the green and red from the plain look. */
static struct ui_colors theme_look(const struct ui_colors *plain)
{
    enum { TEXT_CONTRAST = 45, DIM_CONTRAST = 35, SHAPE_CONTRAST = 32 };
    struct theme_colors theme;
    const uint32_t *given = theme.rgb;

    theme_colors_load(&theme);
    ui_color background = given[TC_BACKGROUND];
    ui_color text = made_readable(given[TC_TEXT], background, TEXT_CONTRAST);
    struct ui_colors look = {
        .background   = background,
        .surface      = ui_mix(background, text, 9),
        .surface_high = ui_mix(background, text, 17),
        .outline      = ui_mix(background, text, 25),
        .text         = text,
        .text_dim     = ui_mix(text, background, 40),
        .accent       = is_grey(given[TC_ACCENT]) ? plain->accent
                                                  : given[TC_ACCENT],
        .positive     = plain->positive,
        .negative     = plain->negative,
        .on_accent    = background,
    };

#define TAKE(role, field) \
    if (theme.set & (1u << (role))) look.field = given[role]
    TAKE(TC_SURFACE, surface);
    TAKE(TC_SURFACE_HIGH, surface_high);
    TAKE(TC_OUTLINE, outline);
    TAKE(TC_TEXT_DIM, text_dim);
    TAKE(TC_POSITIVE, positive);
    TAKE(TC_NEGATIVE, negative);
    TAKE(TC_ON_ACCENT, on_accent);
#undef TAKE

    look.text_dim = made_readable(look.text_dim, background, DIM_CONTRAST);
    look.accent = made_readable(look.accent, background, SHAPE_CONTRAST);
    look.positive = made_readable(look.positive, background, SHAPE_CONTRAST);
    look.negative = made_readable(look.negative, background, SHAPE_CONTRAST);
    return look;
}

void ui_look_load(void)
{
    const struct ui_colors *plain = appearance_dark() ? &dark_colors
                                                      : &light_colors;

    ui_colors = appearance_get() == APPEARANCE_THEME ? theme_look(plain)
                                                     : *plain;
    load_metrics();
}

#ifdef UI_CANVAS_BORDER
/* the panel around the canvas follows the colour the screen is cleared in */
static void color_border(void)
{
    unsigned last = rb->lcd_get_background();

    rb->lcd_set_background(ui_native_color(ui_colors.background));
    rb->lcd_clear_display();
    rb->lcd_set_background(last);
}
#endif

void ui_theme_load(void)
{
    ui_look_load();
    ui_palette_load();
#ifdef UI_CANVAS_BORDER
    color_border();
#endif
}
