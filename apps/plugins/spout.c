/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Spout: climb a cave on a jet whose exhaust wears the rock away. The game
 * is Kuni's, for the P/ECE; its rules are from EXL's version of the source,
 * https://github.com/EXL/Spout (4a0997de), under the MIT license:
 *
 * Copyright (c) 2002-2006 Kuni
 * Copyright (c) 2015-2023 EXL
 * Rockbox version: rockslop, 2026
 *
 * (the license's text: licenses/LICENSE.spout)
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
#include "lib/appearance.h"
#include "lib/configfile.h"
#include "lib/display_text.h"
#include "lib/helper.h"
#include "lib/highscore.h"
#include "lib/playback_control.h"

#ifdef HAVE_ONSCREEN_PAD
#include "lib/pad_game.h"
#undef LCD_HEIGHT
#define LCD_HEIGHT ONSCREEN_PAD_CANVAS_H
#define plugin_start game_start
#endif

#define SCORE_FILE  PLUGIN_GAMES_DATA_DIR "/spout.score"
#define CFG_FILE    "spout.cfg"
#define NUM_SCORES  5

/*
 * The cave, in cells of SCALE pixels. It is as wide as Kuni's on every
 * screen: 120 cells between walls of 4 (off the screen where there is no
 * room for them, its edges are the walls then). A taller screen shows more
 * of the way up: from the ship to the bottom, where it falls to its end, it
 * is as far as ever.
 */
#define WALL        4
#define COLS        128
#define SCALE       (LCD_WIDTH / (COLS - 2 * WALL))
#define VIEW_COLS   MIN(COLS, LCD_WIDTH / SCALE)
#define VIEW_COL    ((COLS - VIEW_COLS) / 2)
#define VIEW_X      ((LCD_WIDTH - VIEW_COLS * SCALE) / 2)

#define STATUS_H    (LCD_WIDTH < 200 ? 10 : 12)
#define STATUS_Y    (LCD_HEIGHT - STATUS_H)
#ifdef LCD_CORNER_RADIUS
#define STATUS_X    (LCD_CORNER_RADIUS * 5 / 8)
#else
#define STATUS_X    2
#endif

#define VIEW_ROWS   (STATUS_Y / SCALE)
#define BELOW       38                      /* rows from the ship down */
#define SHIP_ROW    (VIEW_ROWS - BELOW)     /* higher, and the cave moves */
#define KUNI_ROW    40                      /* SHIP_ROW in his 78 rows */
#define HIDDEN      50                      /* rows above the view, being dug */
#define ROWS        (VIEW_ROWS + HIDDEN)    /* round and round */
#define CELLS       (ROWS * COLS)

#define FPS         60
#define MAX_GRAINS  500
#define MAX_TIME    (99 * FPS)
#define CHECKPOINT  128                     /* metres from one to the next */

/* a cell: a grain's index, or rock */
#define GRAIN       0x8000
#define HITS        0x03    /* it takes to break; none with SOLID */
#define SOLID       0x04
#define LINE        0x08    /* a checkpoint's */
#define ROCK        HITS

struct grain
{
    int16_t x, y;           /* in its cell, 1/256 */
    int16_t vx, vy;
    uint16_t cell;
    uint8_t life;           /* the hits it has left */
};

static uint16_t cells[CELLS];
static bool changed[ROWS];
static struct grain grains[MAX_GRAINS];
static int grain_count;

static struct
{
    int x, y;               /* 1/256 cells, in the view */
    int vx, vy;
    int heading;            /* 1/64 turns: where the jet points */
} ship;

static int top;             /* the view's first row in cells[] */
static int height, score, shown_score, time_left;
static bool over;
static int sound = 1;

static struct highscore scores[NUM_SCORES];

static const struct configdata config[] = {
    { TYPE_INT, 0, 1, { .int_p = &sound }, "sound", NULL },
};

/* keys */
#ifdef TS17_LARK
/* the ring and the centre can't be pressed together, vol+ and the ring can */
#define SPOUT_THRUST    (BUTTON_VOL_UP | BUTTON_SELECT)
#define SPOUT_MENU      BUTTON_POWER
#define THRUST_NAME     "Vol+"
#define MENU_NAME       "On/off"
#elif defined(HAVE_ONSCREEN_PAD)
#define SPOUT_THRUST    BUTTON_PAD_A
#define SPOUT_MENU      (BUTTON_PAD_MENU | BUTTON_BACK)     /* the player's own key */
#define THRUST_NAME     "A"
#define MENU_NAME       "Start"
#elif defined(M7_SL6806)
/* its touch keys work one at a time; the volume keys (up, down) go with them */
#define SPOUT_THRUST    (BUTTON_UP | BUTTON_DOWN | BUTTON_SELECT)
#define SPOUT_MENU      (BUTTON_BACK | BUTTON_MENU)
#define THRUST_NAME     "Vol+"
#define MENU_NAME       "Back"
#elif CONFIG_KEYPAD == YP3_PAD
#define SPOUT_THRUST    BUTTON_SELECT
#define SPOUT_MENU      BUTTON_UP
#ifdef HAVE_GAME_KEYS
#define THRUST_NAME     "Menu"
#define MENU_NAME       "Hold Center"
#else
#define THRUST_NAME     "Select"
#define MENU_NAME       "SELECT+UP"
#endif
#else
#error "No keymap defined!"
#endif

/* what a key or the touchscreen asks for */
#define TURN_LEFT       1
#define TURN_RIGHT      2
#define THRUST          4

enum color { SPACE, WORN, ROUGH, WHOLE, INK, FLAME, HULL, NUM_COLORS };

static const fb_data looks[2][NUM_COLORS] = {
    {   /* light */
        LCD_RGBPACK(240, 236, 222), LCD_RGBPACK(196, 186, 170),
        LCD_RGBPACK(158, 147, 133), LCD_RGBPACK(118, 108, 98),
        LCD_RGBPACK(40, 36, 34),    LCD_RGBPACK(214, 84, 32),
        LCD_RGBPACK(24, 88, 168),
    },
    {   /* dark */
        LCD_RGBPACK(12, 14, 20),    LCD_RGBPACK(44, 50, 66),
        LCD_RGBPACK(66, 74, 98),    LCD_RGBPACK(94, 104, 134),
        LCD_RGBPACK(216, 220, 228), LCD_RGBPACK(255, 164, 56),
        LCD_RGBPACK(112, 216, 255),
    },
};
static const fb_data *colors;

/* the ship and the dots that show where its jet points */
static struct { int16_t row, col; uint8_t color; } marks[20];
static int mark_count;
static int phase;               /* of the dots */

/* the text over the cave */
static const char *message;

static bool shown_all;          /* false: draw everything */
static int shown_time, shown_height;

/* sin(turn / 64), 4096 for 1 */
static int sine(int turn)
{
    static const int16_t quarter[] = {
        0, 401, 799, 1189, 1567, 1931, 2276, 2598, 2896,
        3166, 3406, 3612, 3784, 3920, 4017, 4076, 4096
    };
    int i = turn & 15;

    if (turn & 16)
        i = 16 - i;
    return turn & 32 ? -quarter[i] : quarter[i];
}

static int cosine(int turn)
{
    return sine(turn + 16);
}

/* 0 to n - 1 */
static int any(int n)
{
    return rb->rand() % n;
}

static void beep(int frequency, int ms)
{
    if (sound)
        rb->beep_play(frequency, ms, 1500);
}

/*** the cave ***/

static int row_of(int view_row)
{
    int row = top + view_row;

    if (row < 0)
        return row + ROWS;
    return row < ROWS ? row : row - ROWS;
}

static void set_cell(int cell, unsigned what)
{
    cells[cell] = what;
    changed[cell / COLS] = true;
}

static void add_grain(int cell, int vx, int vy)
{
    if (cells[cell] || grain_count == MAX_GRAINS)
        return;

    struct grain *g = &grains[grain_count];
    *g = (struct grain) { .vx = vx, .vy = vy, .cell = cell, .life = 3 };
    set_cell(cell, GRAIN | grain_count++);
}

/* its cell is the caller's */
static void remove_grain(int index)
{
    struct grain *last = &grains[--grain_count];

    if (index == grain_count)
        return;
    grains[index] = *last;
    cells[last->cell] = GRAIN | index;
}

static void fill_row(int row, unsigned what)
{
    for (int col = WALL; col < COLS - WALL; col++)
    {
        int cell = row * COLS + col;

        if (cells[cell] & GRAIN)
            remove_grain(cells[cell] & ~GRAIN);
        set_cell(cell, what);
    }
}

/* The grain meets something on its way, along the axis of speed *v: false
 * if that was its last hit. */
static bool grain_hits(struct grain *g, int cell, int16_t *v, bool falling)
{
    if (cells[cell] & GRAIN)
    {
        struct grain *other = &grains[cells[cell] & ~GRAIN];
        int vx = g->vx, vy = g->vy;

        g->vx = other->vx;
        g->vy = other->vy;
        other->vx = vx;
        other->vy = vy;
        if (falling)
        {
            int aside = 31 - any(64);
            g->vx += aside;
            other->vx -= aside;
        }
        return true;
    }

    *v = -*v / 2;
    if (falling)
        g->vx += 15 - any(32);
    if (!(cells[cell] & SOLID))
        set_cell(cell, (cells[cell] & HITS) > 1 ? cells[cell] - 1 : 0);
    if (!g->life)
        return false;
    g->life--;
    return true;
}

static int next_cell(int cell, int step)
{
    cell += step;
    if (cell < 0)
        return cell + CELLS;
    return cell < CELLS ? cell : cell - CELLS;
}

/* along one axis, a cell at a time; step: to the next one down or right */
static bool move_grain(struct grain *g, int16_t *at, int16_t *v, int step)
{
    while (*at >= 256 || *at <= -256)
    {
        bool forward = *at > 0;
        int cell = next_cell(g->cell, forward ? step : -step);

        *at -= forward ? 256 : -256;
        if (cells[cell])
            return grain_hits(g, cell, v, forward && step == COLS);
        g->cell = cell;
    }
    return true;
}

static void move_grains(void)
{
    for (int i = 0; i < grain_count; )
    {
        struct grain *g = &grains[i];

        g->vy += 8;
        g->x += g->vx;
        g->y += g->vy;

        set_cell(g->cell, 0);
        if (move_grain(g, &g->y, &g->vy, COLS) &&
            move_grain(g, &g->x, &g->vx, 1))
            set_cell(g->cell, GRAIN | i++);
        else
            remove_grain(i);
    }
}

/* a hole in the rock above the view; the higher, the smaller they get */
static void dig(void)
{
    int most = MAX(4, 20 - (height + SHIP_ROW - KUNI_ROW + 40) / 64);
    int w = 4 + any(most), h = 4 + any(most);
    int col = 4 + any(120 - w);
    int row = -20 - any(8);

    for (int y = 0; y < h; y++)
    {
        int cell = row_of(row - y) * COLS + col;

        for (int x = 0; x < w; x++, cell++)
            if (!(cells[cell] & GRAIN))
                set_cell(cell, 0);
    }
}

/* the cave comes down one row */
static void climb(void)
{
    top = row_of(-1);
    height++;
    ship.y += 256;

    if (height > 0)
    {
        score++;
        if (height % CHECKPOINT == 0)
        {
            score += (time_left + FPS - 1) / FPS * 10;
            time_left = MIN(time_left + 60 * FPS, MAX_TIME);
            beep(1319, 120);
        }
        if ((height + SHIP_ROW + 1) % CHECKPOINT == 0)
        {
            fill_row(row_of(-1), 0);
            fill_row(row_of(-2), ROCK | LINE);
            fill_row(row_of(-3), 0);
        }
    }
    dig();

    /* the floor, and new rock below it that comes round at the top */
    fill_row(row_of(VIEW_ROWS - 1), SOLID);
    fill_row(row_of(VIEW_ROWS), ROCK);
    shown_all = false;
}

static void new_game(void)
{
    grain_count = 0;
    top = 0;
    rb->memset(cells, 0, sizeof(cells));
    for (int row = 0; row < ROWS; row++)
    {
        /* the first rock, out of sight */
        fill_row(row, row >= VIEW_ROWS && row < VIEW_ROWS + 18 ? ROCK : 0);
        for (int col = 0; col < WALL; col++)
        {
            cells[row * COLS + col] = SOLID;
            cells[row * COLS + COLS - 1 - col] = SOLID;
        }
    }

    /* a tall view starts with what it sees more of */
    height = -(18 + SHIP_ROW);
    for (int i = KUNI_ROW; i < SHIP_ROW; i++)
        climb();

    ship.x = 40 * 256;
    ship.y = (SHIP_ROW - KUNI_ROW) * 256;
    ship.vx = ship.vy = 0;
    ship.heading = 44;
    score = shown_score = 0;
    time_left = 60 * FPS;
    over = false;
    message = NULL;
}

static void end_game(void)
{
    if (over)
        return;
    over = true;
    message = "Game over";
    beep(196, 400);
}

static void fire_jet(void)
{
    static int8_t nozzle[] = { -2, 2, -1, 1, 0 };
    int i = any(4);
    int8_t swap = nozzle[i];
    int vx = ship.vx / 16 + cosine(ship.heading) / 8;
    int vy = ship.vy / 16 - sine(ship.heading) / 8;

    nozzle[i] = nozzle[i + 1];
    nozzle[i + 1] = swap;
    for (i = 0; i < (int)ARRAYLEN(nozzle); i++)
    {
        int x = nozzle[i];
        int row = row_of(ship.y / 256 - 1 + abs(x));

        add_grain(row * COLS + ship.x / 256 + x, vx, vy);
    }
}

static void step_ship(int keys)
{
    if (keys & TURN_RIGHT)
        ship.heading--;
    else if (keys & TURN_LEFT)
        ship.heading++;
    if (keys & THRUST)
    {
        ship.vx -= cosine(ship.heading) / 128;
        ship.vy += sine(ship.heading) / 128;
    }
    ship.vy += 8;
    ship.vx = MIN(MAX(ship.vx, -1024), 1024);
    ship.vy = MIN(MAX(ship.vy, -1024), 1024);
    ship.x += ship.vx / 16;
    ship.y += ship.vy / 16;

    if (ship.x >= (COLS - 3) * 256 || ship.x <= 2 * 256)
    {
        ship.x = MIN(MAX(ship.x, 3 * 256), (COLS - 4) * 256);
        end_game();
    }
    if (ship.y >= VIEW_ROWS * 256)
    {
        ship.y = (VIEW_ROWS - 1) * 256;
        end_game();
    }
    if (ship.y < SHIP_ROW * 256)
        climb();
    if ((keys & THRUST) && !over)
        fire_jet();
}

/* 1/60 s */
static void step(int keys)
{
    if (!over)
        step_ship(keys);
    move_grains();

    unsigned here = cells[row_of(ship.y / 256) * COLS + ship.x / 256];
    if (here && !(here & GRAIN))
        end_game();
    if (!over && --time_left == 0)
        end_game();
    shown_score = MIN(shown_score + 2, score);
    phase = (phase + 1) & 15;
}

/*** drawing ***/

static void add_mark(int x, int y, enum color color)
{
    marks[mark_count].row = row_of(y);
    marks[mark_count].col = x;
    marks[mark_count++].color = color;
    changed[row_of(y)] = true;
}

static void mark_ship(void)
{
    static const uint8_t gap[] = { 1, 1, 2 };
    int dx = cosine(ship.heading), dy = -sine(ship.heading);
    int x = ship.x + dx * phase / 64, y = ship.y + dy * phase / 64;

    /* where they were */
    for (int i = 0; i < mark_count; i++)
        changed[marks[i].row] = true;
    mark_count = 0;

    for (int i = 0; i < 9 && !over; i++)
    {
        if (y < 0 || y >= (VIEW_ROWS - 1) * 256 ||
            x < WALL * 256 || x >= (COLS - WALL) * 256)
            break;
        add_mark(x / 256, y / 256, INK);
        x += dx * gap[i % 3] / 16;
        y += dy * gap[i % 3] / 16;
    }

    x = ship.x / 256;
    y = ship.y / 256;
    for (int i = 0; i < 9; i++)
    {
        int col = x - 1 + i % 3, row = y - 1 + i / 3;

        if (row >= 0 && row < VIEW_ROWS)
            add_mark(col, row, i == 4 ? SPACE : HULL);
    }
}

static enum color cell_color(unsigned cell)
{
    if (cell & GRAIN)
        return FLAME;
    if (cell & (SOLID | LINE))
        return INK;
    return cell;            /* the hits left: SPACE, WORN, ROUGH, WHOLE */
}

static void draw_row(int y, int row)
{
    static fb_data line[VIEW_COLS * SCALE * SCALE];
    const uint16_t *cell = &cells[row * COLS + VIEW_COL];
    uint8_t shade[VIEW_COLS];
    fb_data *out = line;

    for (int i = 0; i < VIEW_COLS; i++)
        shade[i] = cell_color(cell[i]);
    for (int i = 0; i < mark_count; i++)
    {
        int col = marks[i].col - VIEW_COL;

        if (marks[i].row == row && col >= 0 && col < VIEW_COLS)
            shade[col] = marks[i].color;
    }

    for (int i = 0; i < VIEW_COLS; i++)
        for (int j = 0; j < SCALE; j++)
            *out++ = colors[shade[i]];
    for (int i = 1; i < SCALE; i++)
        rb->memcpy(&line[i * VIEW_COLS * SCALE], line,
                   VIEW_COLS * SCALE * sizeof(fb_data));
    rb->lcd_bitmap(line, VIEW_X, y * SCALE, VIEW_COLS * SCALE, SCALE);
}

static void draw_status(void)
{
    int w, h, y;
    int seconds = (time_left + FPS - 1) / FPS;
    char text[12];

    rb->lcd_getstringsize("0", &w, &h);
    y = STATUS_Y + (STATUS_H - h + 1) / 2;
    rb->lcd_set_drawmode(DRMODE_SOLID | DRMODE_INVERSEVID);
    rb->lcd_fillrect(0, STATUS_Y, LCD_WIDTH, STATUS_H);
    rb->lcd_set_drawmode(DRMODE_SOLID);
    rb->lcd_hline(0, LCD_WIDTH - 1, STATUS_Y);

    rb->lcd_set_foreground(colors[seconds > 10 ? INK : FLAME]);
    rb->lcd_putsxyf(STATUS_X, y, "%ds", seconds);
    rb->lcd_set_foreground(colors[INK]);
    rb->snprintf(text, sizeof(text), "%dm", MAX(height, 0));
    rb->lcd_putsxy((LCD_WIDTH - w * (int)rb->strlen(text)) / 2, y, text);
    rb->snprintf(text, sizeof(text), "%d", shown_score);
    rb->lcd_putsxy(LCD_WIDTH - STATUS_X - w * (int)rb->strlen(text), y, text);
    rb->lcd_update_rect(0, STATUS_Y, LCD_WIDTH, STATUS_H);
}

static void draw_message(int y, int h)
{
    int w;

    rb->lcd_getstringsize(message, &w, NULL);
    rb->lcd_set_drawmode(DRMODE_SOLID | DRMODE_INVERSEVID);
    rb->lcd_fillrect((LCD_WIDTH - w) / 2 - 6, y, w + 12, h);
    rb->lcd_set_drawmode(DRMODE_SOLID);
    rb->lcd_drawrect((LCD_WIDTH - w) / 2 - 6, y, w + 12, h);
    rb->lcd_putsxy((LCD_WIDTH - w) / 2, y + 4, message);
}

static void draw(void)
{
    static int drawn_score;
    int first = VIEW_ROWS, last = -1;
    int message_h = 8 + rb->font_get(FONT_SYSFIXED)->height;
    int message_y = STATUS_Y / 3;
    int seconds = (time_left + FPS - 1) / FPS;

    mark_ship();
    for (int y = 0; y < VIEW_ROWS; y++)
    {
        int row = row_of(y);
        bool under = message && (y + 1) * SCALE > message_y &&
                     y * SCALE < message_y + message_h;

        if (shown_all && !changed[row] && !under)
            continue;
        draw_row(y, row);
        first = MIN(first, y);
        last = y;
    }
    rb->memset(changed, 0, sizeof(changed));
    if (message)
        draw_message(message_y, message_h);
    if (last >= first)
        rb->lcd_update_rect(0, first * SCALE, LCD_WIDTH,
                            (last - first + 1) * SCALE);

    if (!shown_all || seconds != shown_time || shown_score != drawn_score ||
        height != shown_height)
        draw_status();
    shown_time = seconds;
    drawn_score = shown_score;
    shown_height = height;
    shown_all = true;
}

/* the game's screen again, after a menu */
static void begin_screen(void)
{
    colors = looks[appearance_dark()];
#ifdef HAVE_LCD_PALETTE
    rb->lcd_set_palette(colors, NUM_COLORS);
#endif
    rb->lcd_set_viewport(NULL);
    rb->lcd_set_backdrop(NULL);
    rb->lcd_setfont(FONT_SYSFIXED);
    rb->lcd_set_foreground(colors[INK]);
    rb->lcd_set_background(colors[SPACE]);
    rb->lcd_clear_display();
    /* the pad is drawn already, but maybe in other colours */
#if !defined(HAVE_ONSCREEN_PAD) || defined(HAVE_LCD_PALETTE)
    rb->lcd_update();
#endif
    shown_all = false;
    rb->button_clear_queue();
    backlight_ignore_timeout();
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(true);
#endif
}

static void end_screen(void)
{
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(false);
#endif
    backlight_use_settings();
    rb->lcd_setfont(FONT_UI);
}

/*** input ***/

#ifdef HAVE_ONSCREEN_PAD
/* A finger in the cave: the ship flies there. The keys that bring it nearer
 * to the speed it should have for that, against its weight. */
static int touch_keys(int data)
{
    int x = ((data >> 16) - VIEW_X) / SCALE + VIEW_COL - ship.x / 256;
    int y = (data & 0xffff) / SCALE - ship.y / 256;
    int push_x = (MIN(MAX(x * 32, -500), 500) - ship.vx) / 8;
    int push_y = (MIN(MAX(y * 32, -500), 500) - ship.vy) / 8 - 8;
    int best = 0, most = -1;

    for (int turn = 0; turn < 64; turn++)
    {
        int push = push_y * sine(turn) - push_x * cosine(turn);

        if (push > most)
        {
            most = push;
            best = turn;
        }
    }

    int turn = ((best - ship.heading + 32) & 63) - 32;
    return (turn > 0 ? TURN_LEFT : turn < 0 ? TURN_RIGHT : 0) |
           (abs(turn) < 8 && most > 16 * 4096 ? THRUST : 0);
}
#endif

static int read_keys(void)
{
#ifdef HAVE_ONSCREEN_PAD
    int data, status = rb->button_status_wdata(&data);

    if (status & BUTTON_TOUCHSCREEN)
        return touch_keys(data);
#endif
    int held = rb->button_status(), keys = 0;

    if (held & BUTTON_LEFT)
        keys |= TURN_LEFT;
    if (held & BUTTON_RIGHT)
        keys |= TURN_RIGHT;
    if (held & SPOUT_THRUST)
        keys |= THRUST;
#ifdef HAVE_PAD_BUTTONS
    if (held & BUTTON_PAD_L1)
        keys |= TURN_LEFT;
    if (held & BUTTON_PAD_R1)
        keys |= TURN_RIGHT;
    if (held & BUTTON_PAD_A)
        keys |= THRUST;
#endif
    return keys;
}

enum play { PLAY_MENU, PLAY_OVER, PLAY_QUIT, PLAY_USB };

static enum play play(void)
{
    enum play end = PLAY_MENU;
    long start, steps = 0;
    int over_steps = 0;

    begin_screen();
    start = *rb->current_tick;
    while (true)
    {
        /* what the clock asks for; a slow screen drops pictures, and a very
         * slow one slows the game */
        long due = (*rb->current_tick - start) * FPS / HZ;
        if (due - steps > 4)
        {
            start = *rb->current_tick;
            steps = due = 0;
        }
        if (due == steps)
        {
            rb->sleep(1);
            continue;
        }
        for (int keys = read_keys(); steps < due; steps++)
        {
            step(keys);
            over_steps += over;
        }
        draw();

        int button;
        while ((button = rb->button_get(false)) != BUTTON_NONE)
        {
#ifdef HAVE_PAD_BUTTONS
            if (!IS_SYSEVENT(button) && (button & BUTTON_PAD_HOME))
            {
                end = PLAY_QUIT;
                goto out;
            }
            if (!IS_SYSEVENT(button) && (button & BUTTON_PAD_MENU))
                goto out;
#endif
            if (!IS_SYSEVENT(button) && !(button & BUTTON_REL))
            {
                /* the thrust of the crash doesn't close the game */
                if (over_steps > FPS && !(button & BUTTON_REPEAT))
                {
                    end = PLAY_OVER;
                    goto out;
                }
                if (button & SPOUT_MENU)
                    goto out;
            }
#ifndef HAVE_ONSCREEN_PAD
            else if (button == SYS_POWEROFF)    /* the thrust, held */
                continue;
#endif
            if (rb->default_event_handler(button) == SYS_USB_CONNECTED)
            {
                end = PLAY_USB;
                goto out;
            }
        }
        rb->yield();
    }
out:
    end_screen();
    return end;
}

/*** menus ***/

static void show_scores(int position)
{
#ifdef HAVE_ONSCREEN_PAD
    pad_full_ui_begin();
#endif
    highscore_show(position, scores, NUM_SCORES, true);
#ifdef HAVE_ONSCREEN_PAD
    pad_full_ui_end();
#endif
    rb->lcd_setfont(FONT_UI);
}

static bool show_words(int count, char **words)
{
    static struct style_text style[] = {
        { 0, TEXT_CENTER | TEXT_UNDERLINE }, LAST_STYLE_ITEM
    };

#ifdef HAVE_ONSCREEN_PAD
    pad_full_ui_begin();
#endif
    bool usb = display_text(count, words, style, NULL, true);
#ifdef HAVE_ONSCREEN_PAD
    pad_full_ui_end();
#endif
    return usb;
}

static bool show_help(void)
{
    static char *words[] = {
        "Spout", "", "Climb", "as", "high", "as", "you", "can.", "Your",
        "jet", "lifts", "you", "and", "wears", "the", "rock", "away.",
        "Don't", "touch", "rock", "or", "walls,", "and", "don't", "fall",
        "out", "of", "the", "picture.", "",
        "A", "line", "every", "128", "metres:", "60", "seconds", "more,",
        "and", "10", "points", "for", "each", "that", "was", "left.", "", "",
        "Left,", "Right:", "turn", "",
        THRUST_NAME ":", "fire", "the", "jet", "",
#ifdef HAVE_ONSCREEN_PAD
        "Or", "hold", "a", "finger", "in", "the", "cave:", "the", "ship",
        "flies", "there.", "",
#endif
        MENU_NAME ":", "menu",
    };

    return show_words(ARRAYLEN(words), words);
}

static bool show_about(void)
{
    static char *words[] = {
        "Spout", "", "Game", "by", "Kuni", "(2002-2006),", "for", "the",
        "P/ECE.", "", "From", "EXL's", "version", "(2015-2023):",
        "github.com/EXL/Spout", "", "", "MIT", "license.", "",
        "Rockbox", "version:", "rockslop,", "2026.",
    };

    return show_words(ARRAYLEN(words), words);
}

static bool playing;

static int menu_callback(int action, const struct menu_item_ex *item,
                         struct gui_synclist *list)
{
    (void)list;
    if (action == ACTION_REQUEST_MENUITEM && (intptr_t)item == 0 && !playing)
        return ACTION_EXIT_MENUITEM;
    return action;
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct opt_items onoff[] = {
        { "Off", -1 }, { "On", -1 }
    };
    MENUITEM_STRINGLIST(menu, "Spout", menu_callback, "Resume", "New Game",
                        "High Scores", "Sound", "Appearance", "Help", "About",
                        "Playback Control", "Quit");
    enum plugin_status status = PLUGIN_OK;
    int selected = 0;
    (void)parameter;

    rb->srand(*rb->current_tick);
    highscore_load(SCORE_FILE, scores, NUM_SCORES);
    configfile_load(CFG_FILE, config, ARRAYLEN(config), 0);

    while (true)
    {
        int choice = plugin_do_menu(&menu, &selected, NULL, false);
        if (choice == GO_TO_PREVIOUS)   /* Back: to the game, or out if none runs */
            choice = playing ? 0 : 8;

        switch (choice)
        {
        case 1:
            new_game();
            /* fall through */
        case 0:
        {
            enum play end = play();

            selected = 0;
            playing = end == PLAY_MENU && !over;
            if (!playing)
            {
                int position = highscore_update(score, MAX(height, 0), "",
                                                scores, NUM_SCORES);
                if (position >= 0)
                {
                    highscore_save(SCORE_FILE, scores, NUM_SCORES);
                    if (end == PLAY_MENU || end == PLAY_OVER)
                        show_scores(position);
                }
            }
            if (end == PLAY_USB)
                status = PLUGIN_USB_CONNECTED;
            if (end == PLAY_USB || end == PLAY_QUIT)
                goto quit;
            break;
        }
        case 2:
            show_scores(-1);
            break;
        case 3:
        {
            int was = sound;
            rb->set_option("Sound", &sound, RB_INT, onoff, 2, NULL);
            if (sound != was)
                configfile_save(CFG_FILE, config, ARRAYLEN(config), 0);
            break;
        }
        case 4:
            appearance_menu();
            break;
        case 5:
        case 6:
            if (choice == 5 ? show_help() : show_about())
            {
                status = PLUGIN_USB_CONNECTED;
                goto quit;
            }
            break;
        case 7:
            if (playback_control(NULL))
            {
                status = PLUGIN_USB_CONNECTED;
                goto quit;
            }
            break;
        case MENU_ATTACHED_USB:
            status = PLUGIN_USB_CONNECTED;
            goto quit;
        default:
            goto quit;
        }
    }
quit:
    rb->lcd_set_drawmode(DRMODE_SOLID);
    return status;
}

#ifdef HAVE_ONSCREEN_PAD
#undef plugin_start
enum plugin_status plugin_start(const void *parameter)
{
    return pad_game_run(game_start, parameter, LCD_HEIGHT);
}
#endif
