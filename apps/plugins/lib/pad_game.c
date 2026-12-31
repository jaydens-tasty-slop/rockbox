/***************************************************************************
*             __________               __   ___.
*   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
*   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
*   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
*   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
*                     \/            \/     \/    \/            \/
*
* This program is free software; you can redistribute it and/or
* modify it under the terms of the GNU General Public License
* as published by the Free Software Foundation; either version 2
* of the License, or (at your option) any later version.
*
* This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
* KIND, either express or implied.
*
****************************************************************************/

/* The glue between a game and the on-screen pad (pad_game.h) */
#include "plugin.h"
#include "appearance.h"
#include "pad_draw.h"
#include "pad_keys.h"
#include "pad_game.h"

static struct plugin_api pad_api;

static const struct plugin_api *real;
static struct viewport *dvp;        /* the core's default viewport */
static int canvas;                  /* the game's height */
static enum touchscreen_mode touch_mode;   /* to give back at the end */
static int full_ui;                 /* menus open (they nest) */
static const bool *running;         /* pad_game_home_waits_for() */

/* the dev log's "padgame: ..." lines, for arb's pad scenario */
#ifdef HAVE_DEVLOG
#define PLOG(...) real->dev_msg("padgame", __VA_ARGS__)
#elif defined(SIMULATOR)
#define PLOG(fmt, ...) real->debugf("padgame: " fmt "\n", ##__VA_ARGS__)
#else
#define PLOG(...) do { } while (0)
#endif

/* The LCD's palette is shared: what the pad leaves is the game's own colours
 * (rb->lcd_set_palette()), or else ones for any game that the core picks to
 * complement the pad's. A menu has the theme's. */
#ifdef HAVE_LCD_PALETTE
static int pad_scheme;
static fb_data game_colors[LCD_PALETTE_COLORS - PAD_COLORS];
static int game_color_count;

/* For a game that doesn't say; yellow and grey are near the pad's own */
static const fb_data any_game[] = {
    LCD_RGBPACK(0, 0, 0), LCD_RGBPACK(255, 255, 255),
    LCD_RGBPACK(224, 48, 40), LCD_RGBPACK(48, 176, 72),
    LCD_RGBPACK(48, 104, 224), LCD_RGBPACK(80, 208, 224),
    LCD_RGBPACK(176, 56, 176),
};

static void palette_for_game(void)
{
    fb_data all[LCD_PALETTE_COLORS];
    int count = pad_colors(pad_scheme, all);

    rb->memcpy(all + count, game_colors, game_color_count * sizeof(fb_data));
    real->lcd_set_palette(all, count + game_color_count);
}

/* The framebuffer holds the palette's indices: the pad, drawn with the old
 * ones, is drawn again. The game draws its own picture again. */
static void pg_lcd_set_palette(const fb_data *colors, int count)
{
    count = MIN(count, (int)ARRAYLEN(game_colors));
    if (count == game_color_count &&
        !rb->memcmp(game_colors, colors, count * sizeof(fb_data)))
        return;
    game_color_count = count;
    rb->memcpy(game_colors, colors, count * sizeof(fb_data));
    if (full_ui)
        return;                         /* it gets them after the menu */
    palette_for_game();
    pad_show(real->onscreen_pad_held(), true);
}

static void palette_for_menu(void)
{
    real->lcd_set_palette(real->global_settings->lcd_palette.colors,
                          real->global_settings->lcd_palette.count);
}
#else
static inline void palette_for_game(void) { }
static inline void palette_for_menu(void) { }
#endif

static void pad_redraw(void)
{
    if (full_ui)
        return;
    unsigned held = real->onscreen_pad_held();
    if (pad_show(held, false))
        PLOG("held %03x", held);
}

/* The player's Power key as Start. A press comes alone, whatever a thumb
 * holds: many games look for the exact code. */
static long power_as_start(long event)
{
    if (full_ui || !is_menu_key(event))
        return event;
    if (!(event & (BUTTON_REL | BUTTON_REPEAT)))
        return BUTTON_PAD_MENU;
    return (event & ~PAD_MENU_KEYS) | BUTTON_PAD_MENU;
}

static bool power_held(void)
{
    return !full_ui && (real->button_status() & PAD_MENU_KEYS);
}

/* for a game that reads the pad itself */
static unsigned pg_onscreen_pad_held(void)
{
    return real->onscreen_pad_held() | (power_held() ? OSP_START : 0);
}

static long pg_button_get(bool block)
{
    long b = real->button_get(block);
    pad_redraw();
    return power_as_start(b);
}

static long pg_button_get_w_tmo(int ticks)
{
    long b = real->button_get_w_tmo(ticks);
    pad_redraw();
    return power_as_start(b);
}

/* action reads: pluginlib_getaction() comes here */
static int pg_get_action(int context, int timeout)
{
    int a = real->get_action(context, timeout);
    pad_redraw();
    return a;
}

static int pg_get_custom_action(int context, int timeout,
                                const struct button_mapping *(*map)(int))
{
    int a = real->get_custom_action(context, timeout, map);
    pad_redraw();
    return a;
}

/* a menu takes the panel and the touches; the pad comes back after it */
void pad_full_ui_begin(void)
{
    if (full_ui++)
        return;
    PLOG("menu");
    /* A game that polls button_status() can leave the press that opened the
     * menu in the queue: with its release it would close it again. */
    real->button_clear_queue();
    palette_for_menu();
    real->onscreen_pad_enable(0);
    dvp->height = LCD_HEIGHT;
}

void pad_full_ui_end(void)
{
    if (--full_ui)
        return;
    PLOG("back");
    palette_for_game();
    dvp->height = canvas;
    real->onscreen_pad_enable(canvas);
    real->lcd_set_viewport(NULL);
    real->lcd_clear_display();
    pad_show(0, true);
}

void pad_game_home_waits_for(const bool *is_running)
{
    running = is_running;
}

/* Games know Back, and have their way to end; few know Home. Home is Back
 * to them, unless that would throw a paused game away. */
static int pg_do_menu(const struct menu_item_ex *menu, int *start,
                      struct viewport parent[NB_SCREENS], bool hide_theme)
{
    pad_full_ui_begin();
    int r = real->do_menu(menu, start, parent, hide_theme);
    pad_full_ui_end();
    if (r == GO_TO_ROOT && !(running && *running))
        return GO_TO_PREVIOUS;
    return r;
}

static bool pg_set_int(const unsigned char *string, const char *unit,
                       int voice_unit, const int *variable,
                       void (*function)(int), int step, int min, int max,
                       const char *(*formatter)(char *, size_t, int,
                                                const char *))
{
    pad_full_ui_begin();
    bool r = real->set_int(string, unit, voice_unit, variable, function,
                           step, min, max, formatter);
    pad_full_ui_end();
    return r;
}

static bool pg_set_option(const char *string, const void *variable,
                          enum optiontype type,
                          const struct opt_items *options, int numoptions,
                          void (*function)(int))
{
    pad_full_ui_begin();
    bool r = real->set_option(string, variable, type, options, numoptions,
                              function);
    pad_full_ui_end();
    return r;
}

/* The core reports a press made while others are held alone at first, which
 * leaves the held ones out of button_status() for a moment: a game that
 * polls would see them let go. Its button_status() has them all. */
static int pg_button_status(void)
{
    static const struct { unsigned control; int button; } map[] = {
        { OSP_UP, BUTTON_PAD_UP },       { OSP_DOWN, BUTTON_PAD_DOWN },
        { OSP_LEFT, BUTTON_PAD_LEFT },   { OSP_RIGHT, BUTTON_PAD_RIGHT },
        { OSP_A, BUTTON_PAD_A },         { OSP_B, BUTTON_PAD_B },
        { OSP_START, BUTTON_PAD_MENU },  { OSP_SELECT, BUTTON_PAD_Y },
        { OSP_QUIT, BUTTON_PAD_HOME },
    };
    int status = real->button_status();
    unsigned held = pg_onscreen_pad_held();

    if (!full_ui)
        status &= ~PAD_MENU_KEYS;

    for (unsigned i = 0; i < ARRAYLEN(map); i++)
        if (held & map[i].control)
            status |= map[i].button;
    return status;
}

bool pad_game_begin(int canvas_h)
{
    real = rb;
    pad_init();
    if (canvas_h > pad_get()->fit) {
        rb->splashf(HZ * 3, "Pad: the game needs %d rows, %d fit",
                    canvas_h, pad_get()->fit);
        return false;
    }

    /* every call through rb, the game's and pluginlib's (its getaction
     * among them), meets ours for the run */
    pad_api = *real;
    pad_api.button_get = pg_button_get;
    pad_api.button_status = pg_button_status;
    pad_api.onscreen_pad_held = pg_onscreen_pad_held;
    pad_api.button_get_w_tmo = pg_button_get_w_tmo;
    pad_api.get_action = pg_get_action;
    pad_api.get_custom_action = pg_get_custom_action;
    pad_api.do_menu = pg_do_menu;
    pad_api.set_int = pg_set_int;
    pad_api.set_option = pg_set_option;
#ifdef HAVE_LCD_PALETTE
    pad_api.lcd_set_palette = pg_lcd_set_palette;
    game_color_count = MIN(ARRAYLEN(any_game), ARRAYLEN(game_colors));
    rb->memcpy(game_colors, any_game, game_color_count * sizeof(fb_data));
#endif

    canvas = canvas_h;
    full_ui = 0;
    running = NULL;
    real->lcd_set_viewport(NULL);
    dvp = real->lcd_set_viewport(NULL);
    /* in grid mode a finger on the picture would press directions too */
    touch_mode = real->touchscreen_get_mode();
    real->touchscreen_set_mode(TOUCHSCREEN_POINT);
    real->onscreen_pad_enable(canvas);
    int scheme = appearance_dark() ? PAD_TIDEPOOL : PAD_OAT;
#ifdef HAVE_LCD_PALETTE
    pad_scheme = scheme;
#endif
    palette_for_game();
    pad_prepare(scheme);
    dvp->height = canvas;
    real->lcd_clear_display();
    pad_show(0, true);

    PLOG("on %d", canvas);
    rb = &pad_api;
    return true;
}

void pad_game_end(void)
{
    if (rb != &pad_api)
        return;
    rb = real;
    PLOG("off");

    real->onscreen_pad_enable(0);
    real->touchscreen_set_mode(touch_mode);
    palette_for_menu();
    real->lcd_set_viewport(NULL);
    dvp->height = LCD_HEIGHT;
    real->lcd_clear_display();
    real->lcd_update();
}

enum plugin_status pad_game_run(enum plugin_status (*start)(const void *),
                                const void *parameter, int canvas_h)
{
    if (!pad_game_begin(canvas_h))
        return PLUGIN_ERROR;
    enum plugin_status st = start(parameter);
    pad_game_end();
    return st;
}
