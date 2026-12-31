/*****************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _// __ \_/ ___\|  |/ /| __ \ / __ \  \/  /
 *   Jukebox    |    |   ( (__) )  \___|    ( | \_\ ( (__) )    (
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2006 - 2008 Alexander Papst
 * Idea from http://www.tetris1d.org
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

#include "plugin.h"

/* Touch players with the plugin UI library: tap to drop (below) */
#if defined(HAVE_TOUCHSCREEN) && defined(HAVE_MODERN_PLUGINS)
#define NATIVE_TOUCH
#include "lib/ui/ui.h"
#include "plugintexts/rockblox1d.h"
#include "plugintexts/rockblox1d_english.h"
#else
#include "lib/pluginlib_actions.h"
#endif

#define mrand(max) (short)(rb->rand()%max)

#define TILES 11

static int pos_cur_brick;       /* its top block's row; above 0 at first */
static int type_cur_brick;      /* its length in blocks, 2 to 4 */
static int type_next_brick;
static unsigned long score;

static void new_game(void)
{
    pos_cur_brick = 0;
    type_cur_brick = 2 + mrand(3);
    type_next_brick = 2 + mrand(3);
    score = 34126;
}

/* One row down, or the next brick once this one is on the floor */
static void step_game(void)
{
    if (pos_cur_brick + type_cur_brick < TILES) {
        ++pos_cur_brick;
        return;
    }
    type_cur_brick = type_next_brick;
    type_next_brick = 2 + mrand(3);
    score += (type_cur_brick - 1) * 2;
    pos_cur_brick = 1 - type_cur_brick;
}

#ifndef NATIVE_TOUCH

/* this set the context to use with PLA */
static const struct button_mapping *plugin_contexts[] = { pla_main_ctx };
#define ONEDROCKBLOX_DOWN              PLA_DOWN
#define ONEDROCKBLOX_DOWN_REPEAT       PLA_DOWN_REPEAT
#define ONEDROCKBLOX_QUIT              PLA_EXIT

#if (CONFIG_KEYPAD == IPOD_1G2G_PAD) \
    || (CONFIG_KEYPAD == IPOD_3G_PAD) \
    || (CONFIG_KEYPAD == IPOD_4G_PAD)
#define ONEDROCKBLOX_QUIT2             PLA_UP
#else
#define ONEDROCKBLOX_QUIT2             PLA_CANCEL
#endif

/**********
** Lots of defines for the drawing stuff :-)
** The most ugly way i could think of...
*/

#if (LCD_WIDTH > LCD_HEIGHT)
   /* Any screens larger than the minis LCD */
#if (LCD_WIDTH > 132)
     /* Max size of one block */
#    define WIDTH (int)((LCD_HEIGHT * 0.85) / TILES)
     /* Align the playing filed centered */
#    define CENTER_X (int)(LCD_WIDTH/2-(WIDTH/2))
#    define CENTER_Y (int)(LCD_HEIGHT/2-((WIDTH*TILES+TILES)/2))
     /* Score box */
#    define SCORE_X (int)(((CENTER_X+WIDTH+4) + (LCD_WIDTH-(CENTER_X+WIDTH+4))/2)-(f_width/2))
#    define SCORE_Y (int)((LCD_HEIGHT/2)-(f_height/2))
     /* Max. size of bricks is 4 blocks */
#    define NEXT_H (WIDTH*4+3)
#    define NEXT_X (int)(CENTER_X/2-WIDTH/2)
#    define NEXT_Y (int)(LCD_HEIGHT/2-NEXT_H/2)
#else
     /* Max size of one block */
#    define WIDTH (int)((LCD_HEIGHT * 0.85) / TILES)
     /* Align the playing left centered */
#    define CENTER_X (int)(LCD_WIDTH*0.2)
#    define CENTER_Y (int)(LCD_HEIGHT/2-((WIDTH*TILES+TILES)/2))
     /* Score box */
#    define SCORE_X (int)(((CENTER_X+WIDTH+4) + (LCD_WIDTH-(CENTER_X+WIDTH+4))/2)-(f_width/2))
#    define SCORE_Y 16
     /* Max. size of bricks is 4 blocks */
#    define NEXT_H (WIDTH*4+3)
#    define NEXT_X (score_x+f_width+7)
#    define NEXT_Y (int)(LCD_HEIGHT-((4*WIDTH)+13))
#endif
#else
   /* Max size of one block */
#  define WIDTH (int)((LCD_HEIGHT * 0.8) / TILES)
   /* Align the playing filed centered */
#  define CENTER_X (int)(LCD_WIDTH/2-(WIDTH/2))
#  define CENTER_Y 2
   /* Score box */
#  define SCORE_X (int)((LCD_WIDTH/2)-(f_width/2))
#  define SCORE_Y (LCD_HEIGHT-(f_height+2))
   /* Max. size of bricks is 4 blocks */
#  define NEXT_H (WIDTH*4+3)
#  define NEXT_X (int)(CENTER_X/2-WIDTH/2)
#  define NEXT_Y (int)((LCD_HEIGHT * 0.8)/2-NEXT_H/2)
#endif

static void draw_brick(int pos, int length) {
    int i = pos;
    rb->lcd_set_drawmode(DRMODE_BG|DRMODE_INVERSEVID);
    rb->lcd_fillrect(CENTER_X, CENTER_Y, WIDTH, WIDTH * TILES + TILES);
    rb->lcd_set_drawmode(DRMODE_SOLID);

    for (i = pos; i < length + pos; ++i) {
        if (i >= 0) rb->lcd_fillrect(CENTER_X, CENTER_Y+i+(WIDTH*i), WIDTH, WIDTH);
    }
}

enum plugin_status plugin_start(const void* parameter)
{
    int i;
    int f_width, f_height;
    int score_x;

    bool quit = false;
    int button;
    
    int cycletime = 300;
    int end;

    (void)parameter;

#if LCD_DEPTH > 1
    rb->lcd_set_backdrop(NULL);
    rb->lcd_set_background(LCD_BLACK);
    rb->lcd_set_foreground(LCD_WHITE);
#endif

    rb->lcd_setfont(FONT_SYSFIXED);
    
    rb->lcd_getstringsize("100000000", &f_width, &f_height);
    
    rb->lcd_clear_display();
    
    /***********
    ** Draw EVERYTHING
    */
    
    /* Playing filed box */
    rb->lcd_vline(CENTER_X-2, CENTER_Y, CENTER_Y + (WIDTH*TILES+TILES));
    rb->lcd_vline(CENTER_X + WIDTH + 1, CENTER_Y,
                  CENTER_Y + (WIDTH*TILES+TILES));
    rb->lcd_hline(CENTER_X-2, CENTER_X + WIDTH + 1, 
                  CENTER_Y + (WIDTH*TILES+TILES));

    /* Score box */
#if (LCD_WIDTH > LCD_HEIGHT)
    rb->lcd_drawrect(SCORE_X-4, SCORE_Y-5, f_width+8, f_height+9);
    rb->lcd_putsxy(SCORE_X-4, SCORE_Y-6-f_height, "score");
#else
    rb->lcd_hline(0, LCD_WIDTH, SCORE_Y-5);
    rb->lcd_putsxy(2, SCORE_Y-6-f_height, "score");
#endif
    score_x = SCORE_X;
    
    /* Next box */
    rb->lcd_getstringsize("next", &f_width, NULL);
#if (LCD_WIDTH > LCD_HEIGHT) && !(LCD_WIDTH > 132)
    rb->lcd_drawrect(NEXT_X-5, NEXT_Y-5, WIDTH+10, NEXT_H+10);
    rb->lcd_putsxy(score_x-4, NEXT_Y-5, "next");
#else
    rb->lcd_drawrect(NEXT_X-5, NEXT_Y-5, WIDTH+10, NEXT_H+10);
    rb->lcd_putsxy(NEXT_X-5, NEXT_Y-5-f_height-1, "next");
#endif

    /***********
    ** GAMELOOP
    */

    new_game();

    do {
        end = *rb->current_tick + (cycletime * HZ) / 1000;
        
        draw_brick(pos_cur_brick, type_cur_brick);

        /* Draw next brick */
        rb->lcd_set_drawmode(DRMODE_BG|DRMODE_INVERSEVID);
        rb->lcd_fillrect(NEXT_X, NEXT_Y, WIDTH, WIDTH * 4 + 4);
        rb->lcd_set_drawmode(DRMODE_SOLID);

        for (i = 0; i < type_next_brick; ++i) {
            rb->lcd_fillrect(NEXT_X, 
                             NEXT_Y + ((type_next_brick % 2) ? (int)(WIDTH/2) : ((type_next_brick == 2) ? (WIDTH+1) : 0)) + (WIDTH*i) + i,
                             WIDTH, WIDTH);
        } 

        /* Score box */
        rb->lcd_putsxyf(score_x, SCORE_Y, "%8ld0", score);

        rb->lcd_update();

        /*We get button from PLA this way */
        button = pluginlib_getaction(TIMEOUT_NOBLOCK, plugin_contexts,
                               ARRAYLEN(plugin_contexts));

        switch(button) {
            case ONEDROCKBLOX_DOWN:
            case ONEDROCKBLOX_DOWN_REPEAT:
                cycletime = 100;
                break;
            case ONEDROCKBLOX_QUIT:
            case ONEDROCKBLOX_QUIT2:
                quit = true;
                break;
            default:
                cycletime = 300;
                if(rb->default_event_handler(button) == SYS_USB_CONNECTED) {
                    quit = true;
                }
        }
        
        step_game();

        if (TIME_BEFORE(*rb->current_tick, end))
            rb->sleep(end-*rb->current_tick);
        else
            rb->yield();

    } while (!quit);
 
    return PLUGIN_OK;
}

#else /* NATIVE_TOUCH */

enum {
    TICK_HZ = 10,
    FALL_TICKS = 3,             /* for each row */
    LANDED_TICKS = 5,           /* a dropped brick's way down and its rest */
};

static int ticks_to_step;
static struct ui_anim drop;     /* pixels still to fall */

struct layout {
    struct rect score, well, next, hint;
    int block;                  /* a block's side; the next is a pixel on */
};

/* The well is as tall as the screen allows, with the score at its left and
 * the next brick at its right */
static struct layout make_layout(void)
{
    const int wall = 3;
    struct rect area = ui_screen_area();
    struct layout layout;

    rect_cut_top(&area, ui_metrics.header + ui_metrics.gap);
    layout.block = (area.h - wall) / TILES - 1;

    int well_width = layout.block + 2 * wall + 2;
    int side_width = (area.w - well_width) / 2 - ui_metrics.gap;
    layout.score = rect_cut_left(&area, side_width);
    layout.next = rect_cut_right(&area, side_width);
    layout.hint = rect_cut_bottom(&layout.score, 3 * ui_metrics.text);
    layout.well = rect_centered(area, well_width,
                                (layout.block + 1) * TILES + wall);
    return layout;
}

static const ui_color brick_colors[] = { 0x3E93D0, 0xD98A2B, 0x9468CC };

static ui_color brick_color(int length)
{
    return brick_colors[length - 2];
}

static void draw_brick(int x, int y, int block, int length, ui_color color)
{
    for (int i = 0; i < length; i++)
        ui_fill_round((struct rect){ x, y + i * (block + 1), block, block },
                      3, color);
}

static void draw_well(const struct layout *layout)
{
    struct rect inside = rect_inset(layout->well, 3, 0);
    int pitch = layout->block + 1;
    ui_color color = brick_color(type_cur_brick);

    ui_fill(layout->well, ui_colors.outline);
    rect_cut_bottom(&inside, 3);
    ui_fill(inside, ui_colors.surface);

    /* on the floor every brick is a full line, and lights up as one */
    if (pos_cur_brick + type_cur_brick == TILES && !ui_anim_running(&drop))
        color = ui_mix(color, ui_colors.text, 50);
    struct rect previous = ui_clip(inside);
    draw_brick(inside.x + 1,
               inside.y + pos_cur_brick * pitch - ui_anim_value(&drop),
               layout->block, type_cur_brick, color);
    ui_clip_restore(previous);
    if (ui_anim_running(&drop))
        ui_animate(layout->well);
}

static void draw_score(struct rect area)
{
    char digits[16];

    ui_text(rect_cut_top(&area, ui_metrics.text), ui_tr(ROCKBLOX1D_SCORE),
            ui_colors.text_dim, UI_LEFT);
    rect_cut_top(&area, ui_metrics.gap);
    rb->snprintf(digits, sizeof(digits), "%lu0", score);
    int height = ui_digits_fit(area.w, 2 * ui_metrics.text, digits);
    ui_digits(rect_cut_top(&area, height), digits, ui_colors.text, UI_LEFT);
}

static void draw_next(struct rect area, int block)
{
    ui_text(rect_cut_top(&area, ui_metrics.text), ui_tr(ROCKBLOX1D_NEXT),
            ui_colors.text_dim, UI_RIGHT);
    rect_cut_top(&area, ui_metrics.gap);
    draw_brick(rect_cut_right(&area, block).x, area.y, block, type_next_brick,
               brick_color(type_next_brick));
}

static void game_draw(void)
{
    struct rect area = ui_screen_area();
    struct layout layout = make_layout();

    ui_header(&area, "Rockblox 1D", true);
    draw_well(&layout);
    draw_score(layout.score);
    draw_next(layout.next, layout.block);
    ui_text_wrapped(layout.hint, ui_tr(ROCKBLOX1D_TAP_TO_DROP),
                    ui_colors.text_dim, UI_LEFT);
}

static void game_tick(void)
{
    if (--ticks_to_step > 0)
        return;
    ticks_to_step = FALL_TICKS;

    unsigned long score_before = score;
    struct layout layout = make_layout();
    step_game();
    ui_redraw_rect(layout.well);
    if (score != score_before) {        /* the next brick is in */
        ui_redraw_rect(layout.score);
        ui_redraw_rect(layout.next);
    }
}

static void drop_brick(void)
{
    struct layout layout = make_layout();
    int rows = TILES - type_cur_brick - pos_cur_brick;

    if (rows == 0)
        return;
    pos_cur_brick += rows;
    ticks_to_step = LANDED_TICKS;
    ui_anim_start(&drop, rows * (layout.block + 1), 0, HZ / 6,
                  UI_EASE_LINEAR);
    ui_redraw_rect(layout.well);
}

static void open_menu(void)
{
    const char *const entries[] = { ui_tr(ROCKBLOX1D_NEW_GAME) };
    const struct ui_app_menu menu = {
        .title = "Rockblox 1D", .entries = entries,
        .count = ARRAYLEN(entries),
        .help = ui_tr(ROCKBLOX1D_HELP),
    };

    if (ui_app_menu(&menu) == 0)
        new_game();
}

static bool game_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_TOUCH_DOWN:
        if (event->target)
            return false;
        drop_brick();
        return true;
    case UI_KEY_DOWN:                   /* a game controller */
    case UI_KEY_SELECT:
        if (event->repeat == 0)
            drop_brick();
        return true;
    case UI_KEY_MENU:
        open_menu();
        return true;
    default:
        return false;
    }
}

static void game_enter(void)
{
    ui_use_colors(brick_colors, ARRAYLEN(brick_colors));
}

static const struct ui_screen game_screen = {
    .name = "game", .enter = game_enter, .draw = game_draw, .event = game_event,
    .tick = game_tick, .tick_hz = TICK_HZ, .keep_awake = true,
    UI_PAUSES_LOCKED(ui_always, NULL)
};

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app rockblox1d = {
        .name = "rockblox1d", .first = &game_screen,
        .texts = &rockblox1d_texts,
    };

    (void)parameter;
    new_game();
    return ui_run(&rockblox1d);
}

#endif /* NATIVE_TOUCH */
