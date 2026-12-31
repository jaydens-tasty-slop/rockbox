/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2014 Franklin Wei
 *
 * Clone of 2048 by Gabriele Cirulli
 *
 * Thanks to [Saint], saratoga, and gevaerts for answering all my n00b
 * questions :)
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ***************************************************************************/

/* TODO
 * Sounds!
 * Better animations!
 */

/* includes */

#include <plugin.h>

#include "lib/highscore.h"

/* Touch players with the plugin UI library: swipe on the board (below) */
#if defined(HAVE_TOUCHSCREEN) && defined(HAVE_MODERN_PLUGINS)
#define NATIVE_TOUCH
#include "lib/ui/ui.h"
#include "lang.h"
#include "plugintexts/2048.h"
#include "plugintexts/2048_english.h"
#else
#include "lib/display_text.h"
#include "lib/helper.h"
#include "lib/playback_control.h"
#include "lib/pluginlib_actions.h"
#include "lib/pluginlib_exit.h"

#include "pluginbitmaps/_2048_background.h"
#include "pluginbitmaps/_2048_tiles.h"
#endif

/* some constants */

static const int NUM_STARTING_TILES = 2;
static const unsigned int WINNING_TILE = 2048;
#ifndef NATIVE_TOUCH
static const int ANIM_SLEEPTIME = (HZ/20);
static const int VERT_SPACING = 4;
static const int WHAT_FONT = FONT_UI;
#endif

/* must use macros for these */
#define GRID_SIZE 4
#define HISCORES_FILE PLUGIN_GAMES_DATA_DIR "/2048.score"
#define MIN_SPACE (BMPHEIGHT__2048_tiles * 0.134)
#define NUM_SCORES 5
#define RESUME_FILE PLUGIN_GAMES_DATA_DIR "/2048.save"
#define SPACES (GRID_SIZE * GRID_SIZE)

#ifndef NATIVE_TOUCH
/* screen-specific configuration */

#if (LCD_WIDTH < LCD_HEIGHT) /* tall screens */
#  define TITLE_X 0
#  define TITLE_Y 0
#  define BASE_Y (BMPHEIGHT__2048_tiles*1.5)
#if (LCD_WIDTH == 240) && (LCD_HEIGHT == 296)
/* 36 px tiles (its 128 KB arena, bitmaps SOURCES): centre their board */
#  define BASE_X ((LCD_WIDTH-BMPWIDTH__2048_background)/2+MIN_SPACE)
#else
#  define BASE_X (BMPHEIGHT__2048_tiles*.5-MIN_SPACE)
#endif
#  define SCORE_X 0
#  define SCORE_Y (max_numeral_height)
#  define BEST_SCORE_X 0
#  define BEST_SCORE_Y (2*max_numeral_height)
#else /* wide or square screens */
#  define TITLE_X 0
#  define TITLE_Y 0
#  define BASE_X (LCD_WIDTH-(GRID_SIZE*BMPHEIGHT__2048_tiles)-(((GRID_SIZE+1)*MIN_SPACE)))
#  define BASE_Y (BMPHEIGHT__2048_tiles*.5-MIN_SPACE)
#  define SCORE_X 0
#  define SCORE_Y (max_numeral_height)
#  define BEST_SCORE_X 0
#  define BEST_SCORE_Y (2*max_numeral_height)
#endif /* LCD_WIDTH < LCD_HEIGHT */

#if LCD_DEPTH > 1
/* where to draw the background bitmap */
static const int BACKGROUND_X = (BASE_X-MIN_SPACE);
static const int BACKGROUND_Y = (BASE_Y-MIN_SPACE);
#endif

/* key mappings */
#define KEY_UP PLA_UP
#define KEY_DOWN PLA_DOWN
#define KEY_LEFT PLA_LEFT
#define KEY_RIGHT PLA_RIGHT
#define KEY_UNDO PLA_SELECT

#if (CONFIG_KEYPAD == IPOD_1G2G_PAD) \
    || (CONFIG_KEYPAD == IPOD_3G_PAD) \
    || (CONFIG_KEYPAD == IPOD_4G_PAD)
#define KEY_EXIT PLA_SELECT_REPEAT
#elif CONFIG_KEYPAD == YP3_PAD   /* Left is PLA_LEFT: PLA_CANCEL never fires */
#define KEY_EXIT PLA_EXIT
#else
#define KEY_EXIT PLA_CANCEL
#endif

/* notice how "color" is spelled :P */
#ifdef HAVE_LCD_COLOR

/* colors */

static const unsigned BACKGROUND = LCD_RGBPACK(0xfa, 0xf8, 0xef);
static const unsigned BOARD_BACKGROUND = LCD_RGBPACK(0xbb, 0xad, 0xa0);
static const unsigned TEXT_COLOR = LCD_RGBPACK(0x77, 0x6e, 0x65);

#endif

/* PLA data */
static const struct button_mapping *plugin_contexts[] = { pla_main_ctx };
#endif /* !NATIVE_TOUCH */

/*** game data structures ***/

struct game_ctx_t {
    unsigned int grid[GRID_SIZE][GRID_SIZE]; /* 0 = empty */
    unsigned int score;
    unsigned int cksum;                      /* sum of grid, XORed by score */
    bool already_won;                        /* has the player gotten 2048 yet? */
} game_ctx;

static struct game_ctx_t *ctx = &game_ctx;

/*** temporary data ***/

static bool merged_grid[GRID_SIZE][GRID_SIZE];
static int old_grid[GRID_SIZE][GRID_SIZE];

#ifndef NATIVE_TOUCH
static int max_numeral_height = -1;

#if LCD_DEPTH <= 1
static int max_numeral_width;
#endif

static bool abnormal_exit = true;
#endif

static bool loaded = false; /* has a save been loaded? */

/* the high score */
static unsigned int best_score;

static struct highscore highscores[NUM_SCORES];

/***************************** UTILITY FUNCTIONS *****************************/

static inline int rand_range(int min, int max)
{
    return rb->rand() % (max-min + 1) + min;
}

/* returns 2 or 4 */
static inline int rand_2_or_4(void)
{
    /* 1 in 10 chance of a four */
    if(rb->rand() % 10 == 0)
        return 4;
    else
        return 2;
}

#ifndef NATIVE_TOUCH
/* prepares for exit */
static void cleanup(void)
{
    backlight_use_settings();
}

/* displays the help text */
static bool do_help(void)
{

#ifdef HAVE_LCD_COLOR
    rb->lcd_set_foreground(LCD_WHITE);
    rb->lcd_set_background(LCD_BLACK);
#endif

    rb->lcd_setfont(FONT_UI);

    static char* help_text[]= {"2048", "", "Aim",
                               "", "Join", "the", "numbers", "to", "get", "to", "the", "2048", "tile!", "", "",
                               "How", "to", "Play", "",
                               "", "Use", "the", "directional", "keys", "to", "move", "the", "tiles.", "When",
                               "two", "tiles", "with", "the", "same", "number", "touch,", "they", "merge", "into", "one!"};

    struct style_text style[] = {
        {0,  TEXT_CENTER | TEXT_UNDERLINE},
        {2,  C_RED},
        {15, C_RED},
        {16, C_RED},
        {17, C_RED},
        LAST_STYLE_ITEM
    };

    return display_text(ARRAYLEN(help_text), help_text, style, NULL, true);
}
#endif

/*** tile movement logic ***/

/* this function performs the tile movement */
static inline void slide_internal(int startx, int starty,
                                  int stopx, int stopy,
                                  int dx, int dy,
                                  int lookx, int looky,
                                  bool update_best)
{
    unsigned int best_score_old = best_score;

    /* loop over the rows or columns, moving the tiles in the specified direction */
    for(int y = starty; y != stopy; y += dy)
    {
        for(int x = startx; x != stopx; x += dx)
        {
            if(ctx->grid[x + lookx][y + looky] == ctx->grid[x][y] &&
               ctx->grid[x][y]                                    &&
               !merged_grid[x + lookx][y + looky]                 &&
               !merged_grid[x][y]) /* merge these two tiles */
            {
                /* Each merged tile cannot be merged again */
                merged_grid[x + lookx][y + looky] = true;
                ctx->grid[x + lookx][y + looky] = 2 * ctx->grid[x][y];
                ctx->score += ctx->grid[x + lookx][y + looky];
                ctx->grid[x][y] = 0;
            }
            else if(ctx->grid[x + lookx][y + looky] == 0) /* Empty! */
            {
                ctx->grid[x + lookx][y + looky] = ctx->grid[x][y];
                ctx->grid[x][y] = 0;
            }
        }
    }
    if(ctx->score > best_score_old && update_best)
        best_score = ctx->score;
}

/* these functions move each tile 1 space in the direction specified via calls to slide_internal */

/* Up
   0
   1 ^ ^ ^ ^
   2 ^ ^ ^ ^
   3 ^ ^ ^ ^
   0 1 2 3
*/
static void up(bool update_best)
{
    slide_internal(0, 1,  /* start values */
                   GRID_SIZE, GRID_SIZE, /* stop values */
                   1, 1, /* delta values */
                   0, -1, /* lookahead values */
                   update_best);
}

/* Down
   0 v v v v
   1 v v v v
   2 v v v v
   3
   0 1 2 3
*/
static void down(bool update_best)
{
    slide_internal(0, GRID_SIZE-2,
                   GRID_SIZE, -1,
                   1, -1,
                   0, 1,
                   update_best);
}

/* Left
   0   < < <
   1   < < <
   2   < < <
   3   < < <
   0 1 2 3
*/
static void left(bool update_best)
{
    slide_internal(1, 0,
                   GRID_SIZE, GRID_SIZE,
                   1, 1,
                   -1, 0,
                   update_best);
}

/* Right
   0 > > >
   1 > > >
   2 > > >
   3 > > >
   0 1 2 3
*/
static void right(bool update_best)
{
    slide_internal(GRID_SIZE-2, 0, /* start */
                   -1, GRID_SIZE, /* stop */
                   -1, 1, /* delta */
                   1, 0, /* lookahead */
                   update_best);
}

typedef void (*slide_step)(bool update_best);

/* a move starts: no tile has merged, and old_grid is the grid before it */
static void begin_move(void)
{
    memset(&merged_grid, 0, sizeof(merged_grid));
    memcpy(&old_grid, &ctx->grid, sizeof(old_grid));
}

/* all the steps of a move. after_step runs after each that moved a tile. */
static void slide_tiles(slide_step step, void (*after_step)(void))
{
    unsigned int before[GRID_SIZE][GRID_SIZE];

    for(int i = 0; i < GRID_SIZE - 1; ++i)
    {
        memcpy(before, ctx->grid, sizeof(before));
        step(true);
        if(after_step && memcmp(before, ctx->grid, sizeof(before)))
            after_step();
    }
}

/* copies old_grid to ctx->grid */
static inline void RESTORE_GRID(void)
{
    memcpy(&ctx->grid, &old_grid, sizeof(ctx->grid));
}

#ifndef NATIVE_TOUCH
/* slightly modified base 2 logarithm, returns 1 when given zero, and log2(n) + 1 for anything else */
static inline int ilog2(int n)
{
    if(n == 0)
        return 1;
    int log = 0;
    while(n > 1)
    {
        n >>= 1;
        ++log;
    }
    return log + 1;
}

/* low-depth displays resort to text drawing, see the #else case below */

#if LCD_DEPTH > 1

/* draws game screen + updates LCD */
static void draw(void)
{
#ifdef HAVE_LCD_COLOR
    rb->lcd_set_background(BACKGROUND);
#endif

    rb->lcd_clear_display();

    /* draw the background */

#ifdef HAVE_LCD_PALETTE
    /* the bitmap is this rectangle with its corners off, and takes 98 KB */
    rb->lcd_set_foreground(BOARD_BACKGROUND);
    rb->lcd_fillrect(BACKGROUND_X + 1, BACKGROUND_Y,
                     BMPWIDTH__2048_background - 2, BMPHEIGHT__2048_background);
    rb->lcd_fillrect(BACKGROUND_X, BACKGROUND_Y + 1,
                     BMPWIDTH__2048_background, BMPHEIGHT__2048_background - 2);
#else
    rb->lcd_bitmap(_2048_background,
                   BACKGROUND_X, BACKGROUND_Y,
                   BMPWIDTH__2048_background, BMPWIDTH__2048_background);
#endif

    /*
      grey_gray_bitmap(_2048_background, BACKGROUND_X, BACKGROUND_Y, BMPWIDTH__2048_background, BMPHEIGHT__2048_background);
    */

    /* draw the grid */

    for(int y = 0; y < GRID_SIZE; ++y)
    {
        for(int x = 0; x < GRID_SIZE; ++x)
        {
            rb->lcd_bitmap_part(_2048_tiles,                                                                                        /* source */
                                BMPWIDTH__2048_tiles - BMPHEIGHT__2048_tiles * ilog2(ctx->grid[x][y]), 0,                           /* source upper left corner */
                                STRIDE(SCREEN_MAIN, BMPWIDTH__2048_tiles, BMPHEIGHT__2048_tiles),                                   /* stride */
                                (BMPHEIGHT__2048_tiles + MIN_SPACE) * x + BASE_X, (BMPHEIGHT__2048_tiles + MIN_SPACE) * y + BASE_Y, /* dest upper-left corner */
                                BMPHEIGHT__2048_tiles, BMPHEIGHT__2048_tiles);                                                      /* size of the cut section */
        }
    }

    /* draw the title */
    char buf[32];

#ifdef HAVE_LCD_COLOR
    rb->lcd_set_foreground(TEXT_COLOR);
#endif

    rb->snprintf(buf, sizeof(buf), "%d", WINNING_TILE);

    /* check if the title will overlap the grid */
    int w, h;
    rb->lcd_setfont(FONT_UI);
    rb->font_getstringsize(buf, &w, &h, FONT_UI);
    bool draw_title = true;
    if(w + TITLE_X >= BACKGROUND_X && h + TITLE_Y >= BACKGROUND_Y)
    {
        /* if it goes into the grid, use the system font, which should be smaller */
        rb->lcd_setfont(FONT_SYSFIXED);
        rb->font_getstringsize(buf, &w, &h, FONT_SYSFIXED);
        if(w + TITLE_X >= BACKGROUND_X && h + TITLE_Y >= BACKGROUND_Y)
        {
            /* title can't fit, don't draw it */
            draw_title = false;
            h = 0;
        }
    }

    if(draw_title)
        rb->lcd_putsxy(TITLE_X, TITLE_Y, buf);

    int score_y = TITLE_Y + h + VERT_SPACING;

    /* draw the score */
    rb->snprintf(buf, sizeof(buf), "Score: %d", ctx->score);

#ifdef HAVE_LCD_COLOR
    rb->lcd_set_foreground(LCD_WHITE);
    rb->lcd_set_background(BOARD_BACKGROUND);
#endif

    rb->lcd_setfont(FONT_UI);
    rb->font_getstringsize(buf, &w, &h, FONT_UI);

    /* try making the score fit */
    if(w + SCORE_X >= BACKGROUND_X && h + SCORE_Y >= BACKGROUND_Y)
    {
        /* score overflows */
        /* first see if it fits with Score: and FONT_SYSFIXED */
        rb->lcd_setfont(FONT_SYSFIXED);
        rb->font_getstringsize(buf, &w, &h, FONT_SYSFIXED);
        if(w + SCORE_X < BACKGROUND_X)
            /* it fits, go and draw it */
            goto draw_lbl;

        /* now try with S: and FONT_UI */
        rb->snprintf(buf, sizeof(buf), "S: %d", ctx->score);
        rb->font_getstringsize(buf, &w, &h, FONT_UI);
        rb->lcd_setfont(FONT_UI);
        if(w + SCORE_X < BACKGROUND_X)
            goto draw_lbl;

        /* now try with S: and FONT_SYSFIXED */
        rb->snprintf(buf, sizeof(buf), "S: %d", ctx->score);
        rb->font_getstringsize(buf, &w, &h, FONT_SYSFIXED);
        rb->lcd_setfont(FONT_SYSFIXED);
        if(w + SCORE_X < BACKGROUND_X)
            goto draw_lbl;

        /* then try without Score: and FONT_UI */
        rb->snprintf(buf, sizeof(buf), "%d", ctx->score);
        rb->font_getstringsize(buf, &w, &h, FONT_UI);
        rb->lcd_setfont(FONT_UI);
        if(w + SCORE_X < BACKGROUND_X)
            goto draw_lbl;

        /* as a last resort, don't use Score: and use the system font */
        rb->snprintf(buf, sizeof(buf), "%d", ctx->score);
        rb->font_getstringsize(buf, &w, &h, FONT_SYSFIXED);
        rb->lcd_setfont(FONT_SYSFIXED);
        if(w + SCORE_X < BACKGROUND_X)
            goto draw_lbl;
        else
            goto skip_draw_score;
    }

draw_lbl:
    rb->lcd_putsxy(SCORE_X, score_y, buf);
    score_y += h + VERT_SPACING;

    /* draw the best score */
skip_draw_score:
    rb->snprintf(buf, sizeof(buf), "Best: %d", best_score);

#ifdef HAVE_LCD_COLOR
    rb->lcd_set_foreground(LCD_WHITE);
    rb->lcd_set_background(BOARD_BACKGROUND);
#endif

    rb->lcd_setfont(FONT_UI);
    rb->font_getstringsize(buf, &w, &h, FONT_UI);
    if(w + BEST_SCORE_X >= BACKGROUND_X && h + BEST_SCORE_Y >= BACKGROUND_Y)
    {
        /* score overflows */
        /* first see if it fits with Score: and FONT_SYSFIXED */
        rb->lcd_setfont(FONT_SYSFIXED);
        rb->font_getstringsize(buf, &w, &h, FONT_SYSFIXED);
        if(w + BEST_SCORE_X < BACKGROUND_X)
            /* it fits, go and draw it */
            goto draw_best;

        /* now try with S: and FONT_UI */
        rb->snprintf(buf, sizeof(buf), "B: %d", best_score);
        rb->font_getstringsize(buf, &w, &h, FONT_UI);
        rb->lcd_setfont(FONT_UI);
        if(w + BEST_SCORE_X < BACKGROUND_X)
            goto draw_best;

        /* now try with S: and FONT_SYSFIXED */
        rb->snprintf(buf, sizeof(buf), "B: %d", best_score);
        rb->font_getstringsize(buf, &w, &h, FONT_SYSFIXED);
        rb->lcd_setfont(FONT_SYSFIXED);
        if(w + BEST_SCORE_X < BACKGROUND_X)
            goto draw_best;

        /* then try without Score: and FONT_UI */
        rb->snprintf(buf, sizeof(buf), "%d", best_score);
        rb->font_getstringsize(buf, &w, &h, FONT_UI);
        rb->lcd_setfont(FONT_UI);
        if(w + BEST_SCORE_X < BACKGROUND_X)
            goto draw_best;

        /* as a last resort, don't use Score: and use the system font */
        rb->snprintf(buf, sizeof(buf), "%d", best_score);
        rb->font_getstringsize(buf, &w, &h, FONT_SYSFIXED);
        rb->lcd_setfont(FONT_SYSFIXED);
        if(w + BEST_SCORE_X < BACKGROUND_X)
            goto draw_best;
        else
            goto skip_draw_best;
    }
draw_best:
    rb->lcd_putsxy(BEST_SCORE_X, score_y, buf);

skip_draw_best:
    rb->lcd_update();

    /* revert the font */
    rb->lcd_setfont(WHAT_FONT);
}

#else /* LCD_DEPTH > 1 */

/* 1-bit display :( */
/* bitmaps are unreadable on these screens, so just resort to text-based drawing */
static void draw(void)
{
    rb->lcd_clear_display();

    /* Draw the grid */
    /* find the biggest tile */
    unsigned int biggest_tile = 0;
    for(int x = 0; x < GRID_SIZE; ++x)
    {
        for(int y = 0; y < GRID_SIZE; ++y)
            if(ctx->grid[x][y] > biggest_tile)
                biggest_tile = ctx->grid[x][y];
    }

    char buf[32];

    rb->snprintf(buf, 32, "%d", biggest_tile);

    int biggest_tile_width = rb->strlen(buf) * rb->font_get_width(rb->font_get(WHAT_FONT), '0') + MIN_SPACE;

    for(int y = 0; y < GRID_SIZE; ++y)
    {
        for(int x = 0; x < GRID_SIZE; ++x)
        {
            if(ctx->grid[x][y])
            {
                if(ctx->grid[x][y] > biggest_tile)
                    biggest_tile = ctx->grid[x][y];
                rb->snprintf(buf, 32, "%d", ctx->grid[x][y]);
                rb->lcd_putsxy(biggest_tile_width * x, y * max_numeral_height + max_numeral_height, buf);
            }
        }
    }

    /* Now draw the score, and the game title */
    rb->snprintf(buf, 32, "Score: %d", ctx->score);
    int buf_width, buf_height;
    rb->font_getstringsize(buf, &buf_width, &buf_height, WHAT_FONT);

    int score_leftmost = LCD_WIDTH - buf_width - 1;
    /* Check if there is enough space to display "Score: ", otherwise, only display the score */
    if(score_leftmost >= 0)
        rb->lcd_putsxy(score_leftmost, 0, buf);
    else
        rb->lcd_putsxy(score_leftmost, 0, buf + rb->strlen("Score: "));

    rb->snprintf(buf, 32, "%d", WINNING_TILE);
    rb->font_getstringsize(buf, &buf_width, &buf_height, WHAT_FONT);
    if(buf_width < score_leftmost)
        rb->lcd_putsxy(0, 0, buf);

    rb->lcd_update();
}

#endif /* LCD_DEPTH > 1 */

static void show_step(void)
{
    rb->sleep(ANIM_SLEEPTIME);
    draw();
}
#endif /* !NATIVE_TOUCH */

/* place a 2 or 4 in a random empty space */
static void place_random(void)
{
    int xpos[SPACES], ypos[SPACES];
    int back = 0;
    /* get the indexes of empty spaces */
    for(int y = 0; y < GRID_SIZE; ++y)
        for(int x = 0; x < GRID_SIZE; ++x)
        {
            if(!ctx->grid[x][y])
            {
                xpos[back] = x;
                ypos[back++] = y;
            }
        }

    if(!back)
        /* no empty spaces */
        return;

    int idx = rand_range(0, back - 1);
    ctx->grid[ xpos[idx] ][ ypos[idx] ] = rand_2_or_4();
}

/* a move ends: a new tile if any moved. old_grid is the grid from here on. */
static bool end_move(void)
{
    bool moved = memcmp(&old_grid, ctx->grid, sizeof(ctx->grid));

    if(moved)
        place_random();
    memcpy(&old_grid, ctx->grid, sizeof(ctx->grid));
    return moved;
}

/* tries each move; the grid (the same as old_grid) and score stay */
static bool has_legal_move(void)
{
    static const slide_step steps[] = { up, down, left, right };
    unsigned int oldscore = ctx->score;
    bool have_legal_move = false;

    for(unsigned int i = 0; i < ARRAYLEN(steps); ++i)
    {
        memset(&merged_grid, 0, sizeof(merged_grid));
        steps[i](false);
        if(memcmp(&old_grid, &ctx->grid, sizeof(ctx->grid)))
            have_legal_move = true;
        RESTORE_GRID();
    }
    ctx->score = oldscore;
    return have_legal_move;
}

/* true once a game, when the winning tile is first there */
static bool has_just_won(void)
{
    for(int y = 0; y < GRID_SIZE && !ctx->already_won; ++y)
        for(int x = 0; x < GRID_SIZE; ++x)
            if(ctx->grid[x][y] == WINNING_TILE)
            {
                ctx->already_won = true;
                return true;
            }
    return false;
}

#ifndef NATIVE_TOUCH
/* checks for a win or loss */
static bool check_gameover(void)
{
    if(!has_legal_move())
    {
        /* no more legal moves */
        draw(); /* Shame the player */
        rb->splash(HZ*2, "Game Over!");
        return true;
    }

    if(has_just_won())
    {
        /* Let the user see the tile in its full glory... */
        draw();
        rb->splash(HZ*2,"You win!");
    }
    return false;
}
#endif

/* loads highscores from disk */
/* creates an empty structure if the file does not exist */
static void load_hs(void)
{
    if(rb->file_exists(HISCORES_FILE))
        highscore_load(HISCORES_FILE, highscores, NUM_SCORES);
    else
        memset(highscores, 0, sizeof(struct highscore) * NUM_SCORES);
}

/* initialize the data structures */
static void init_game(bool newgame)
{
    best_score = highscores[0].score;
    if(loaded && ctx->score > best_score)
        best_score = ctx->score;

    if(newgame)
    {
        /* initialize the game context */
        memset(ctx->grid, 0, sizeof(ctx->grid));
        for(int i = 0; i < NUM_STARTING_TILES; ++i)
        {
            place_random();
        }
        ctx->score = 0;
        ctx->already_won = false;
    }

#ifndef NATIVE_TOUCH
    /* using the menu resets the font */
    /* set it again here */

    rb->lcd_setfont(WHAT_FONT);

    /* Now calculate font sizes */
    /* Now get the height of the font */
    rb->font_getstringsize("0123456789", NULL, &max_numeral_height, WHAT_FONT);
    max_numeral_height += VERT_SPACING;

#if LCD_DEPTH <= 1
    max_numeral_width = rb->font_get_width(rb->font_get(WHAT_FONT), '0');
#endif

    backlight_ignore_timeout();

    draw();
#endif
}

/* save the current game state */
static void save_game(void)
{
#ifndef NATIVE_TOUCH
    rb->splash(0, "Saving...");
#endif
    int fd = rb->open(RESUME_FILE, O_WRONLY|O_CREAT, 0666);
    if(fd < 0)
    {
        return;
    }

    /* calculate checksum */
    ctx->cksum = 0;

    for(int x = 0; x < GRID_SIZE; ++x)
        for(int y = 0; y < GRID_SIZE; ++y)
            ctx->cksum += ctx->grid[x][y];

    ctx->cksum ^= ctx->score;

    rb->write(fd, ctx, sizeof(struct game_ctx_t));
    rb->close(fd);
#ifndef NATIVE_TOUCH
    rb->lcd_update();
#endif
}

/* loads a saved game, returns true on success */
static bool load_game(void)
{
    int success = 0;
    int fd = rb->open(RESUME_FILE, O_RDONLY);
    if(fd < 0)
    {
        rb->remove(RESUME_FILE);
        return false;
    }

    int numread = rb->read(fd, ctx, sizeof(struct game_ctx_t));

    /* verify checksum */
    unsigned int calc = 0;
    for(int x = 0; x < GRID_SIZE; ++x)
        for(int y = 0; y < GRID_SIZE; ++y)
            calc += ctx->grid[x][y];

    calc ^= ctx->score;

    if(numread == sizeof(struct game_ctx_t) && calc == ctx->cksum)
        ++success;

    rb->close(fd);
    rb->remove(RESUME_FILE);

    return (success > 0);
}

/* update the highscores with ctx->score; returns its place, or -1 */
static int hs_check_update(bool noshow)
{
    /* first, find the biggest tile to show as the level */
    unsigned int biggest = 0;
    for(int x = 0; x < GRID_SIZE; ++x)
    {
        for(int y = 0; y < GRID_SIZE; ++y)
        {
            if(ctx->grid[x][y] > biggest)
                biggest = ctx->grid[x][y];
        }
    }

    int hs_idx = highscore_update(ctx->score,biggest, "", highscores,NUM_SCORES);
#ifdef NATIVE_TOUCH
    (void)noshow;               /* the board says so */
#else
    if(!noshow)
    {
        /* show the scores if there is a new high score */
        if(hs_idx >= 0)
        {
            rb->splashf(HZ*2, "New High Score: %d", ctx->score);
            rb->lcd_clear_display();
            highscore_show(hs_idx, highscores, NUM_SCORES, true);
        }
    }
#endif
    highscore_save(HISCORES_FILE, highscores, NUM_SCORES);
    return hs_idx;
}

#ifndef NATIVE_TOUCH
/* asks the user if they wish to quit */
static bool confirm_quit(void)
{
    const struct text_message prompt = { (const char*[]) {"Are you sure?", "This will clear your current game."}, 2};
    enum yesno_res response = rb->gui_syncyesno_run(&prompt, NULL, NULL);
    if(response == YESNO_NO)
        return false;
    else
        return true;
}

/* show the pause menu */
static int do_2048_pause_menu(void)
{
    int sel = 0;
    MENUITEM_STRINGLIST(menu,"2048", NULL,
                        "Resume Game",
                        "Start New Game",
                        "High Scores",
                        "Playback Control",
                        "Help",
                        "Quit without Saving",
                        "Quit");
    while(1)
    {
        switch(plugin_do_menu(&menu, &sel, NULL, false))
        {
#ifdef PLUGIN_MENU_BACK
        case GO_TO_PREVIOUS:    /* Back (the key, the theme's, the swipe):
                                 * as Resume Game */
#endif
        case 0:
            draw();
            return 0;
        case 1:
        {
            if(!confirm_quit())
                break;
            else
            {
                hs_check_update(false);
                return 1;
            }
        }
        case 2:
            highscore_show(-1, highscores, NUM_SCORES, true);
            break;
        case 3:
            playback_control(NULL);
            break;
        case 4:
            do_help();
            break;
        case 5: /* quit w/o saving */
        {
            if(!confirm_quit())
                break;
            else
            {
                return 2;
            }
        }
        case 6:
            return 3;
        default:
            break;
        }
    }
}

static void exit_handler(void)
{
    cleanup();
    if(abnormal_exit)
        save_game();
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(false); /* back to idle */
#endif
    return;
}

static bool check_hs;

/* main game loop */
static enum plugin_status do_game(bool newgame)
{
    init_game(newgame);
    rb_atexit(exit_handler);
    int made_move = 0;
    while(1)
    {
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
        rb->cpu_boost(false); /* Save battery when idling */
#endif
        /* Wait for a button press */
        int button = pluginlib_getaction(-1, plugin_contexts, ARRAYLEN(plugin_contexts));
        made_move = 0;

        begin_move();

#ifdef HAVE_ADJUSTABLE_CPU_FREQ
        rb->cpu_boost(true); /* doing work now... */
#endif
        switch(button)
        {
        case KEY_UP:
            slide_tiles(up, show_step);
            made_move = 1;
            break;
        case KEY_DOWN:
            slide_tiles(down, show_step);
            made_move = 1;
            break;
        case KEY_LEFT:
            slide_tiles(left, show_step);
            made_move = 1;
            break;
        case KEY_RIGHT:
            slide_tiles(right, show_step);
            made_move = 1;
            break;
        case KEY_EXIT:
            switch(do_2048_pause_menu())
            {
            case 0: /* resume */
                break;
            case 1: /* new game */
                init_game(true);
                made_move = 1;
                continue;
            case 2: /* quit without saving */
                check_hs = true;
                rb->remove(RESUME_FILE);
                return PLUGIN_ERROR;
            case 3: /* save and quit */
                check_hs = false;
                save_game();
                return PLUGIN_ERROR;
            }
            break;
        default:
        {
            exit_on_usb(button); /* handle poweroff and USB events */
            break;
        }
        }

        if(made_move)
        {
            /* Check if any tiles moved, then add random */
            end_move();
            if(check_gameover())
                return PLUGIN_OK;
            draw();
        }
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
        rb->cpu_boost(false); /* back to idle */
#endif
        rb->yield();
    }
}

/* decide if this_item should be shown in the main menu */
/* used to hide resume option when there is no save */
static int mainmenu_cb(int action,
                       const struct menu_item_ex *this_item,
                       struct gui_synclist *this_list)
{
    (void)this_list;
    int idx = ((intptr_t)this_item);
    if(action == ACTION_REQUEST_MENUITEM && !loaded && (idx == 0 || idx == 5))
        return ACTION_EXIT_MENUITEM;
    return action;
}

/* show the main menu */
static enum plugin_status do_2048_menu(void)
{
    int sel = 0;
    loaded = load_game();
    MENUITEM_STRINGLIST(menu,
                        "2048",
                        mainmenu_cb,
                        "Resume Game",
                        "Start New Game",
                        "High Scores",
                        "Playback Control",
                        "Help",
                        "Quit without Saving",
                        "Quit");
    while(true)
    {
        switch(plugin_do_menu(&menu, &sel, NULL, false))
        {
        case 0: /* Start new game or resume a game */
        case 1:
        {
            if(sel == 1 && loaded)
            {
                if(!confirm_quit())
                    break;
            }
            enum plugin_status ret = do_game(sel == 1);
            switch(ret)
            {
            case PLUGIN_OK:
            {
                loaded = false;
                rb->remove(RESUME_FILE);
                hs_check_update(false);
                break;
            }
            case PLUGIN_USB_CONNECTED:
                save_game();
                /* Don't bother showing the high scores... */
                return ret;
            case PLUGIN_ERROR: /* exit without menu */
                if(check_hs)
                    hs_check_update(false);
                return PLUGIN_OK;
            default:
                break;
            }
            break;
        }
        case 2:
            highscore_show(-1, highscores, NUM_SCORES, true);
            break;
        case 3:
            playback_control(NULL);
            break;
        case 4:
            do_help();
            break;
        case 5:
            if(confirm_quit())
                return PLUGIN_OK;
            break;
#ifdef PLUGIN_MENU_BACK
        case GO_TO_PREVIOUS:    /* Back (the key, the theme's, the swipe):
                                 * as Quit */
#endif
        case 6:
            if(loaded)
                save_game();
            return PLUGIN_OK;
        default:
            break;
        }
    }
}

/* plugin entry point */
enum plugin_status plugin_start(const void* param)
{
    (void)param;
    load_hs();
    rb->lcd_setfont(WHAT_FONT);

#ifdef HAVE_LCD_PALETTE
    /* the page, the board, an empty cell, the text and the tiles */
    static const fb_data colors[] = {
        FB_RGBPACK(0xfa, 0xf8, 0xef), FB_RGBPACK(0xbb, 0xad, 0xa0),
        FB_RGBPACK(0xcd, 0xc1, 0xb4), FB_RGBPACK(0x77, 0x6e, 0x65),
        FB_RGBPACK(0xff, 0xff, 0xff), FB_RGBPACK(0x00, 0x00, 0x00),
        FB_RGBPACK(0xee, 0xe4, 0xda), FB_RGBPACK(0xed, 0xe0, 0xc8),
        FB_RGBPACK(0xf2, 0xb1, 0x79), FB_RGBPACK(0xf5, 0x95, 0x63),
        FB_RGBPACK(0xf6, 0x7c, 0x5f), FB_RGBPACK(0xf6, 0x5e, 0x3b),
        FB_RGBPACK(0xed, 0xcf, 0x72), FB_RGBPACK(0xed, 0xc8, 0x50),
        FB_RGBPACK(0xed, 0xc2, 0x2e), FB_RGBPACK(0x3c, 0x3a, 0x32),
    };
    rb->lcd_set_palette(colors, ARRAYLEN(colors));
#endif

    /* now start the game menu */
    enum plugin_status ret = do_2048_menu();

    highscore_save(HISCORES_FILE, highscores, NUM_SCORES);
    cleanup();

    abnormal_exit = false;

    return ret;
}

#else /* NATIVE_TOUCH */

enum { ID_NEW_GAME = 1 };

enum {
    TILE_GAP = 6,
    SLIDE_TICKS = HZ * 12 / 100,
    POP_TICKS = HZ * 10 / 100,
    SWIPE_PIXELS = 24,          /* a finger's way that is a move */
};

static bool playing;            /* past the start menu */
static bool have_game;          /* one that can be gone on with, and saved */
static bool game_over, new_record;
static bool swiped;             /* this touch has made its move */

/* The last move, for its animation: the tiles as they were, how many cells
 * each went and which way, then the tiles that merged or are new */
static struct {
    unsigned int before[GRID_SIZE][GRID_SIZE];
    signed char cells[GRID_SIZE][GRID_SIZE];
    bool merged[GRID_SIZE][GRID_SIZE];
    int dx, dy;
    struct ui_anim time;        /* 0..SLIDE_TICKS + POP_TICKS */
} last_move;

/* ---- drawing ---- */

struct layout { struct rect board, score, best; int tile; };

static struct layout make_layout(void)
{
    struct rect area = ui_screen_area();
    struct layout layout;

    rect_cut_top(&area, ui_metrics.header + ui_metrics.gap / 2);
    layout.tile = (area.w - (GRID_SIZE + 1) * TILE_GAP) / GRID_SIZE;
    int size = GRID_SIZE * layout.tile + (GRID_SIZE + 1) * TILE_GAP;
    layout.board = rect_centered(rect_cut_top(&area, size), size, size);
    rect_cut_top(&area, ui_metrics.gap);
    layout.score = rect_column(area, 0, 2, ui_metrics.gap);
    layout.best = rect_column(area, 1, 2, ui_metrics.gap);
    return layout;
}

static struct rect cell_rect(const struct layout *layout, int x, int y)
{
    int pitch = layout->tile + TILE_GAP;

    return (struct rect){ layout->board.x + TILE_GAP + x * pitch,
                          layout->board.y + TILE_GAP + y * pitch,
                          layout->tile, layout->tile };
}

static ui_color board_color(void)
{
    return ui_mix(ui_colors.background, 0x8A7660, 45);
}

static ui_color empty_cell_color(void)
{
    return ui_mix(board_color(), ui_colors.background, 30);
}

/* For a player with a palette: a tile whose colour finds no place there is
 * shown in its neighbour's */
static void share_colors(void)
{
    const ui_color colors[] = {
        board_color(), empty_cell_color(), 0xEBDCB8, 0xD9822F, 0xBF4537,
        0xE6BE33, 0x9E2B2B, 0xF4EBDD, 0xCB6233, 0xF0D774, 0x35524A,
        0x907628,                       /* the edges of digits on gold */
    };

    ui_use_colors(colors, ARRAYLEN(colors));
}

/* On light tiles; with a palette the darkest there is has to do */
#ifdef HAVE_LCD_PALETTE
#define DARK_DIGITS 0x3A2F1E
#else
#define DARK_DIGITS 0x4C4238
#endif

/* Light tiles have dark numbers, the others white ones */
static void draw_tile(struct rect r, unsigned int value, int size)
{
    static const struct { ui_color fill, digits; } looks[] = {
        { 0xF4EBDD, DARK_DIGITS }, { 0xEBDCB8, DARK_DIGITS }, { 0xD9822F, 0xFFFFFF },
        { 0xCB6233, 0xFFFFFF }, { 0xBF4537, 0xFFFFFF }, { 0x9E2B2B, 0xFFFFFF },
        { 0xF0D774, DARK_DIGITS }, { 0xEBCB52, DARK_DIGITS }, { 0xE6BE33, 0x3A2F1E },
        { 0xE0AE17, 0x3A2F1E }, { 0xFFC400, 0x3A2F1E }, { 0x35524A, 0xFFFFFF },
    };
    unsigned int look = 0;
    char digits[12];

    while((2u << look) < value && look < ARRAYLEN(looks) - 1)
        ++look;
    r = rect_centered(r, r.w * size / 100, r.h * size / 100);
    ui_fill_round(r, 6, looks[look].fill);
    if(size < 50)
        return;
    rb->snprintf(digits, sizeof(digits), "%u", value);
    int height = ui_digits_fit(r.w - 10, r.h * 45 / 100, digits);
    ui_digits(rect_centered(r, r.w, height), digits, looks[look].digits,
              UI_CENTER);
}

/* The first part of a move: every tile on its way */
static void draw_sliding(const struct layout *layout, int time)
{
    for(int y = 0; y < GRID_SIZE; ++y)
        for(int x = 0; x < GRID_SIZE; ++x)
        {
            if(!last_move.before[x][y])
                continue;
            int way = last_move.cells[x][y] * (layout->tile + TILE_GAP) *
                      time / SLIDE_TICKS;
            draw_tile(rect_offset(cell_rect(layout, x, y),
                                  way * last_move.dx, way * last_move.dy),
                      last_move.before[x][y], 100);
        }
}

/* percent of its size: a merged tile swells for a moment */
static int tile_size(int x, int y, int time)
{
    int half = POP_TICKS / 2;

    if(!last_move.merged[x][y])
        return 100;
    return 100 + 12 * (half - abs(MIN(time, POP_TICKS) - half)) / half;
}

static void draw_board(const struct layout *layout)
{
    bool moving = ui_anim_running(&last_move.time);
    int time = ui_anim_value(&last_move.time) - SLIDE_TICKS;

    ui_fill_round(layout->board, 8, board_color());
    for(int y = 0; y < GRID_SIZE; ++y)
        for(int x = 0; x < GRID_SIZE; ++x)
            ui_fill_round(cell_rect(layout, x, y), 6, empty_cell_color());
    if(moving)
        ui_animate(layout->board);
    if(moving && time < 0)
    {
        draw_sliding(layout, time + SLIDE_TICKS);
        return;
    }
    for(int y = 0; y < GRID_SIZE; ++y)
        for(int x = 0; x < GRID_SIZE; ++x)
            if(ctx->grid[x][y])
                draw_tile(cell_rect(layout, x, y), ctx->grid[x][y],
                          moving ? tile_size(x, y, time) : 100);
}

static void draw_number(struct rect r, const char *label, unsigned int number)
{
    char digits[12];

    ui_card(r, 0);
    r = rect_inset(r, ui_metrics.gap, 0);
    ui_text(r, label, ui_colors.text_dim, UI_LEFT);
    rect_cut_left(&r, ui_text_width(label) + ui_metrics.gap / 2);
    rb->snprintf(digits, sizeof(digits), "%u", number);
    int height = ui_digits_fit(r.w, r.h / 2, digits);
    ui_digits(rect_centered(r, r.w, height), digits, ui_colors.text, UI_RIGHT);
}

static void draw_game_over(struct rect board)
{
    int gap = ui_metrics.gap;
    struct rect card = rect_centered(board, board.w - 4 * gap,
                                     2 * ui_metrics.text + ui_metrics.button +
                                     4 * gap);

    ui_fill_alpha(board, ui_colors.background, 140);
    ui_card(card, 0);
    card = rect_inset(card, gap, gap);
    ui_text(rect_cut_top(&card, ui_metrics.text), ui_tr(P2048_NO_MORE_MOVES),
            ui_colors.text, UI_CENTER);
    rect_cut_top(&card, gap);
    ui_text(rect_cut_top(&card, ui_metrics.text),
            ui_tr(new_record ? P2048_NEW_RECORD : P2048_GAME_OVER),
            new_record ? ui_colors.positive : ui_colors.text_dim, UI_CENTER);
    ui_button(rect_cut_bottom(&card, ui_metrics.button),
              ui_tr(P2048_NEW_GAME), UI_PRIMARY, ID_NEW_GAME);
}

static void board_draw(void)
{
    struct rect area = ui_screen_area();
    struct layout layout = make_layout();

    ui_header(&area, "2048", true);
    draw_board(&layout);
    draw_number(layout.score, ui_tr(P2048_SCORE), ctx->score);
    draw_number(layout.best, ui_tr(P2048_BEST), best_score);
    if(game_over && !ui_anim_running(&last_move.time))
        draw_game_over(layout.board);
}

/* ---- moves ---- */

/* Where each tile goes, by the rules of slide_internal(): line by line from
 * the wall they slide to, equal neighbours merging once */
static void plan_animation(int dx, int dy)
{
    memset(&last_move, 0, sizeof(last_move));
    memcpy(last_move.before, ctx->grid, sizeof(last_move.before));
    last_move.dx = dx;
    last_move.dy = dy;
    for(int line = 0; line < GRID_SIZE; ++line)
    {
        int free_cell = 0;              /* counted from the wall */
        unsigned int neighbour = 0;     /* the tile before it, if it can merge */

        for(int i = 0; i < GRID_SIZE; ++i)
        {
            int along = dx + dy > 0 ? GRID_SIZE - 1 - i : i;
            int x = dx ? along : line, y = dx ? line : along;
            unsigned int value = ctx->grid[x][y];

            if(!value)
                continue;
            bool merges = value == neighbour;
            int cells = i - (merges ? free_cell - 1 : free_cell++);
            neighbour = merges ? 0 : value;
            last_move.cells[x][y] = cells;
            if(merges)
                last_move.merged[x + cells * dx][y + cells * dy] = true;
        }
    }
}

static void finish_game(void)
{
    game_over = true;
    have_game = false;
    new_record = hs_check_update(true) == 0;
}

static void make_move(int dx, int dy)
{
    slide_step step = dx < 0 ? left : dx > 0 ? right : dy < 0 ? up : down;

    if(game_over)
        return;
    plan_animation(dx, dy);
    begin_move();
    slide_tiles(step, NULL);
    if(!end_move())
        return;
    ui_anim_start(&last_move.time, 0, SLIDE_TICKS + POP_TICKS,
                  SLIDE_TICKS + POP_TICKS, UI_EASE_LINEAR);
    if(!has_legal_move())
        finish_game();
    else if(has_just_won())
        ui_toast(ui_tr(P2048_YOU_WIN));
    ui_redraw();
}

/* ---- high scores ---- */

static void scores_draw(void)
{
    struct rect area = ui_screen_area();
    char score[24], tile[32];

    ui_header(&area, ui_tr(P2048_HIGH_SCORES), false);
    if(!highscores[0].score)
    {
        ui_message(area, UI_ICON_STAR, ui_tr(P2048_NO_SCORES),
                   ui_tr(P2048_PLAY_A_GAME));
        return;
    }
    for(int i = 0; i < NUM_SCORES && highscores[i].score; ++i)
    {
        rb->snprintf(score, sizeof(score), "%d.  %d", i + 1,
                     highscores[i].score);
        rb->snprintf(tile, sizeof(tile), ui_tr(P2048_TILE),
                     highscores[i].level);
        ui_list_row(rect_cut_top(&area, ui_metrics.row), UI_ICON_NONE, score,
                    tile);
    }
}

static const struct ui_screen scores_screen = {
    .name = "scores", .draw = scores_draw,
};

/* ---- the menu ---- */

static void start_game(bool new_game)
{
    if(new_game && have_game)
        hs_check_update(true);
    init_game(new_game);
    last_move.time.duration = 0;
    playing = have_game = true;
    game_over = false;
}

/* false: the menu is done */
static bool run_menu(void)
{
    enum { RESUME, NEW_GAME, SCORES, QUIT_WITHOUT_SAVING, ENTRIES };
    const char *const names[ENTRIES] = {
        ui_tr(P2048_RESUME_GAME), ui_tr(P2048_START_NEW_GAME),
        ui_tr(P2048_HIGH_SCORES), ui_tr(LANG_QUIT_WITHOUT_SAVING),
    };
    int first = have_game ? RESUME : NEW_GAME;
    const struct ui_app_menu menu = {
        .title = "2048", .entries = names + first,
        .count = (have_game ? ENTRIES : QUIT_WITHOUT_SAVING) - first,
        .help = ui_tr(P2048_HELP), .about = ui_tr(P2048_ABOUT),
    };
    int chosen = ui_app_menu(&menu);

    switch(chosen < 0 ? chosen : chosen + first)
    {
    case RESUME:
        if(!playing)
            start_game(false);
        return false;
    case NEW_GAME:
        if(have_game && !ui_confirm(ui_tr(P2048_GIVE_UP)))
            return true;
        start_game(true);
        return false;
    case SCORES:
        ui_push(&scores_screen);
        return false;
    case QUIT_WITHOUT_SAVING:
        if(!ui_confirm(ui_tr(P2048_GIVE_UP)))
            return true;
        hs_check_update(true);
        have_game = false;
        ui_quit();
        return false;
    default:
        if(!playing)
            ui_quit();
        return false;
    }
}

static void open_menu(void)
{
    while(run_menu())
        ;
    share_colors();                     /* the appearance may have changed */
}

static void board_enter(void)
{
    share_colors();
    if(!playing)
        open_menu();
}

/* ---- events ---- */

static void swipe(const struct ui_event *event)
{
    int across = event->x - event->start_x, down = event->y - event->start_y;

    if(swiped || event->start_y < make_layout().board.y ||
       MAX(abs(across), abs(down)) < SWIPE_PIXELS)
        return;
    swiped = true;
    if(abs(across) > abs(down))
        make_move(across > 0 ? 1 : -1, 0);
    else
        make_move(0, down > 0 ? 1 : -1);
}

static bool board_event(const struct ui_event *event)
{
    switch(event->type)
    {
    case UI_TOUCH_DOWN:
        swiped = false;
        return false;
    case UI_TOUCH_DRAG:
        swipe(event);
        return false;                   /* make_move() redraws */
    case UI_ACTIVATE:
        start_game(true);
        return true;
    case UI_KEY_MENU:
        open_menu();
        return true;
    case UI_KEY_LEFT:                   /* a game controller */
        make_move(-1, 0);
        return true;
    case UI_KEY_RIGHT:
        make_move(1, 0);
        return true;
    case UI_KEY_UP:
        make_move(0, -1);
        return true;
    case UI_KEY_DOWN:
        make_move(0, 1);
        return true;
    default:
        return false;
    }
}

static bool board_owns_drag(int x, int y)
{
    return x >= UI_BACK_EDGE && rect_contains(make_layout().board, x, y);
}

static void leave(enum plugin_status status)
{
    (void)status;
    if(have_game)
        save_game();
}

static const struct ui_screen board_screen = {
    .name = "board", .enter = board_enter, .draw = board_draw,
    .event = board_event, .owns_drag = board_owns_drag, .keep_awake = true,
};

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app app_2048 = {
        .name = "2048", .first = &board_screen, .leave = leave,
        .texts = &p2048_texts,
    };

    (void)parameter;
    load_hs();
    loaded = have_game = load_game();
    return ui_run(&app_2048);
}

#endif /* NATIVE_TOUCH */
