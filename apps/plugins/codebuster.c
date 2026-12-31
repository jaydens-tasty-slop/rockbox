/***************************************************************************
*             __________               __   ___.
*   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
*   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
*   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
*   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
*                     \/            \/     \/    \/            \/
*
* Copyright (C) 2009 Clément Pit--Claudel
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
#include "lib/configfile.h"

/* Touch players with the plugin UI library have a front of their own, at the
 * end */
#if defined(HAVE_TOUCHSCREEN) && defined(HAVE_MODERN_PLUGINS)
#define NATIVE_TOUCH
#include "lib/ui/ui.h"
#include "lang.h"
#include "plugintexts/codebuster.h"
#include "plugintexts/codebuster_english.h"
#else
#include "lib/playback_control.h"
#include "lib/pluginlib_actions.h"
#endif
#ifdef HAVE_MODERN_PLUGINS
#include "lib/ui/ui_saved.h"
#endif


/* Limits */
#define MAX_PIECES_COUNT 5
#define MAX_COLORS_COUNT 8
#define MAX_GUESSES_COUNT 10

#ifndef NATIVE_TOUCH
const struct button_mapping *plugin_contexts[] = {
    pla_main_ctx,
#ifdef HAVE_REMOTE_LCD
    pla_remote_ctx,
#endif
};
#endif

/*
 * Screen structure:
 * * (guesses_count) lines of guesses,
 * * 1 center line of solution (hidden),
 * * 1 line showing available colors.
 *
 * Status vars:
 * * quit: exit the plugin
 * * leave: restart the plugin (leave the current game)
 * * game_ended: the game has ended
 * * found: the combination has been found
 *
 * Colors used are taken from the Tango project.
 *
 * Due to integer truncations, 2 vars are used for some objects' dimensions
 * (eg. true_guess_w, true_score_w). The actual dimension of these objects is
 * stored in the corresponding var. without the "true" prefix.
 */

struct mm_score {
    int correct;
    int misplaced;
};

struct mm_line {
    struct mm_score score;
    int pieces[MAX_PIECES_COUNT];
};

#ifdef NATIVE_TOUCH
#define PIECE_COLOR(r, g, b)    ((r) << 16 | (g) << 8 | (b))
#else
#define PIECE_COLOR(r, g, b)    LCD_RGBPACK(r, g, b)
#endif

const int colors[MAX_COLORS_COUNT] = {
    PIECE_COLOR(252, 233,  79),
    PIECE_COLOR(206,  92,   0),
    PIECE_COLOR(143,  89,   2),
    PIECE_COLOR( 78, 154,   6),
    /* PIECE_COLOR( 32,  74, 135), */
    PIECE_COLOR( 52, 101, 164),
    /* PIECE_COLOR(114, 159, 207), */
    PIECE_COLOR(117,  80, 123),
    /* PIECE_COLOR(173, 127, 168), */
    PIECE_COLOR(164,   0,   0),
    PIECE_COLOR(238, 238, 236),
};

/* Flags */
static bool found, game_ended;

/* Settings */
struct settings {
    int pieces;
    int colors;
    int guesses;
    bool labeling;
    bool framing;
};
static struct settings settings = {
    5, 7, 10, false, false,
};
static struct settings old_settings;
static int pieces_count;
static int colors_count;
static int guesses_count;

#ifndef NATIVE_TOUCH
static bool quit, leave, usb;
#ifdef HAVE_MODERN_PLUGINS
static bool goes_on;            /* the next game is the one of the last visit */
#endif

/* Display */
#define ALUMINIUM   LCD_RGBPACK(136, 138, 133)

#define MARGIN  5
#define X_MARGIN    (LCD_WIDTH / 20)
#define Y_MARGIN    (LCD_HEIGHT / 20)
#define GAME_H      (LCD_HEIGHT - (2 * Y_MARGIN))
#define LINE_W      (LCD_WIDTH  - (2 * X_MARGIN))
#endif

#define CONFIG_FILE_NAME "codebuster.cfg"

static struct configdata config[] = {
    {TYPE_INT, 0, MAX_PIECES_COUNT, { .int_p = &settings.pieces }, "pieces", NULL},
    {TYPE_INT, 0, MAX_COLORS_COUNT, { .int_p = &settings.colors }, "colors", NULL},
    {TYPE_INT, 0, MAX_GUESSES_COUNT, { .int_p = &settings.guesses }, "guesses", NULL},
    {TYPE_BOOL, 0, 1, { .bool_p = &settings.labeling }, "labeling", NULL},
    {TYPE_BOOL, 0, 1, { .bool_p = &settings.framing }, "framing", NULL},
};

/* Guesses and solution */
struct mm_line solution, hidden;
struct mm_line guesses[MAX_GUESSES_COUNT];

#ifndef NATIVE_TOUCH
static int line_h;
static int piece_w, tick_w;
static int true_guess_w, true_score_w, guess_w, score_w;

/* Alias for pluginlib_getaction */
static inline int get_button(void) {
    return pluginlib_getaction(TIMEOUT_BLOCK, plugin_contexts,
                               ARRAYLEN(plugin_contexts));
}

/* Computes the margin to center an element */
static inline int get_margin(int width, int full_w) {
    return ((full_w - width) / 2);
}

static inline bool stop_game(void) {
    return (quit || leave || found);
}

static void fill_color_rect(int x, int y, int w, int h, int color) {
    rb->lcd_set_foreground(color);
    rb->lcd_fillrect(x, y, w, h);
    rb->lcd_set_foreground(LCD_WHITE);
}

static void overfill_rect(int x, int y, int w, int h) {
    rb->lcd_fillrect(x - 2, y - 2, w + 4, h + 4);
}

static void draw_piece(int x, int y, int w, int h, int color_id, bool emph) {
    int color = LCD_BLACK;

    if (color_id >= 0)
        color = colors[color_id];
    else if (color_id == -2) /* Hidden piece */
        color = ALUMINIUM;

    if (emph)
        overfill_rect(x, y, w, h);

    if (color_id == -1) /* Uninitialised color */
        rb->lcd_drawrect(x, y, w, h);
    else
        fill_color_rect(x, y, w, h, color);

    if (!emph && settings.framing)
        rb->lcd_drawrect(x, y, w, h);

    if (settings.labeling && color_id >= 0) {
        char text[2];
        rb->snprintf(text, sizeof(text), "%d", color_id);

        int fw, fh; rb->font_getstringsize(text, &fw, &fh, FONT_SYSFIXED);
        rb->lcd_putsxy(x + get_margin(fw, w), y + get_margin(fh, h), text);
    }
}

#endif /* !NATIVE_TOUCH */

/* Compute the score for a given guess (expressed in ticks) */
static void validate_guess(struct mm_line* guess) {
    bool solution_match[MAX_PIECES_COUNT];
    bool guess_match[MAX_PIECES_COUNT];

    guess->score.misplaced = 0;
    guess->score.correct = 0;

    int guess_pos;

    /* Initialisation with 0s */
    for (guess_pos = 0; guess_pos < pieces_count; guess_pos++)
        solution_match[guess_pos] = guess_match[guess_pos] = false;

    /* 1st step : detect correctly positioned pieces */
    for (guess_pos = 0; guess_pos < pieces_count; guess_pos++) {
        if (solution.pieces[guess_pos] == guess->pieces[guess_pos]) {
            guess->score.correct += 1;

            guess_match[guess_pos] = solution_match[guess_pos]
                                   = true;
        }
    }

    /* Second step : detect mispositioned pieces */
    for (guess_pos = 0; guess_pos < pieces_count; guess_pos++) {
        if (guess_match[guess_pos]) continue;

        int sol_pos;
        for (sol_pos = 0; sol_pos < pieces_count; sol_pos++) {
            if (guess_match[guess_pos]) break;
            if (solution_match[sol_pos]) continue;

            if (guess->pieces[guess_pos] == solution.pieces[sol_pos]) {
                guess->score.misplaced += 1;

                solution_match[sol_pos] = true;
                break;
            }
        }
    }
}

#ifndef NATIVE_TOUCH
static void draw_guess(int line, struct mm_line* guess, int cur_guess,
                        int cur_piece, bool show_score) {
    int cur_y = (Y_MARGIN + MARGIN) + 2 * line_h * line;
    int l_margin = X_MARGIN + (show_score ? 0 : get_margin(guess_w, LINE_W));

    int piece;
    for (piece = 0; piece < pieces_count; piece++) {
        int cur_x = l_margin + 2 * piece_w * piece;
        draw_piece(cur_x, cur_y, piece_w, line_h, guess->pieces[piece],
                   line == cur_guess && piece == cur_piece);
    }
}

static void draw_score(int line, struct mm_line* guess) {
    int cur_y = (Y_MARGIN + MARGIN) + 2 * line_h * line;
    int l_margin = X_MARGIN + true_guess_w + MARGIN;

    int tick = 0;
    for (; tick < guess->score.correct; tick++) {
        int cur_x = l_margin + 2 * tick_w * tick;

        fill_color_rect(cur_x, cur_y, tick_w, line_h, LCD_RGBPACK(239, 41, 41));
    }

    for (; tick < guess->score.correct + guess->score.misplaced; tick++) {
        int cur_x = l_margin + 2 * tick_w * tick;

        fill_color_rect(cur_x, cur_y, tick_w, line_h, LCD_RGBPACK(211, 215, 207));
    }
}

static void draw_board(int cur_guess, int cur_piece) {
    rb->lcd_clear_display();

    int line = 0;
    for (; line < guesses_count; line++) {
        draw_guess(line, &guesses[line], cur_guess, cur_piece, true);
        if (line < cur_guess) draw_score(line, &guesses[line]);
    }

    int color;
    int colors_margin = 2;
    int cur_y = (Y_MARGIN + MARGIN) + 2 * line_h * line;
    int color_w = (LINE_W - colors_margin * (colors_count - 1)) / colors_count;

    for (color = 0; color < colors_count; color++) {
        int cur_x = X_MARGIN + color * (color_w + colors_margin);
        draw_piece(cur_x, cur_y, color_w, line_h, color,
                   color == guesses[cur_guess].pieces[cur_piece]);
    }

    line++;

    if(game_ended)
        draw_guess(line, &solution, cur_guess, cur_piece, false);
    else
        draw_guess(line, &hidden, cur_guess, cur_piece, false);

    rb->lcd_update();
}
#endif /* !NATIVE_TOUCH */

static void init_vars(void) {
    found = game_ended = false;

    int guess, piece;
    for (guess = 0; guess < guesses_count; guess++) {
        for (piece = 0; piece < pieces_count; piece++)
            guesses[guess].pieces[piece] = -1;
    }
    for (piece = 0; piece < pieces_count; piece++) {
        guesses[0].pieces[piece] = 0;
        hidden.pieces[piece] = -2;
    }
}

static void init_counts(void) {
    pieces_count = settings.pieces;
    colors_count = settings.colors;
    guesses_count = settings.guesses;
}

#ifndef NATIVE_TOUCH
static void init_board(void) {
#ifdef HAVE_MODERN_PLUGINS
    if (!goes_on)
#endif
        init_counts();
    quit = leave = usb = false;

    line_h = GAME_H / (2 * (guesses_count + 2) - 1);

    true_score_w = LINE_W * 0.25;
    true_guess_w = LINE_W - (true_score_w + MARGIN);

    tick_w  = true_score_w / (2 * pieces_count - 1);
    piece_w = true_guess_w / (2 * pieces_count - 1);

    /* Readjust (due to integer divisions) */
    score_w = tick_w  * (2 * pieces_count - 1);
    guess_w = piece_w * (2 * pieces_count - 1);
}

#endif /* !NATIVE_TOUCH */

static void randomize_solution(void) {
    int piece_id;
    for (piece_id = 0; piece_id < pieces_count; piece_id++)
        solution.pieces[piece_id] = rb->rand() % colors_count;
}

#ifdef HAVE_MODERN_PLUGINS
/* The game goes on at the next start, with the numbers of pegs, colours and
 * guesses that it began with */
static struct {
    int is_going_on;
    int pieces, colors, guesses;
    int guess;                          /* the present one */
    struct mm_line solution, lines[MAX_GUESSES_COUNT];
} kept;
static struct ui_saved kept_file = {
    .path = PLUGIN_GAMES_DATA_DIR "/codebuster.save",
    .parts = { { &kept, sizeof(kept) } },
};

/* `guess`: the present one, or -1: there is no game to go on with */
static void keep_game(int guess)
{
    rb->memset(&kept, 0, sizeof(kept));
    if (guess >= 0) {
        kept.is_going_on = true;
        kept.pieces = pieces_count;
        kept.colors = colors_count;
        kept.guesses = guesses_count;
        kept.guess = guess;
        kept.solution = solution;
        rb->memcpy(kept.lines, guesses, sizeof(kept.lines));
    }
    ui_saved_store(&kept_file);
}

static bool is_from(int number, int least, int most)
{
    return number >= least && number <= most;
}

/* A piece may still have no colour, -1, but not in what was tried */
static bool line_is_good(const struct mm_line *line, int least)
{
    for (int piece = 0; piece < kept.pieces; piece++)
        if (!is_from(line->pieces[piece], least, kept.colors - 1))
            return false;
    return true;
}

static bool kept_is_good(void)
{
    if (!kept.is_going_on || !is_from(kept.pieces, 1, MAX_PIECES_COUNT) ||
        !is_from(kept.colors, 1, MAX_COLORS_COUNT) ||
        !is_from(kept.guesses, 1, MAX_GUESSES_COUNT) ||
        !is_from(kept.guess, 0, kept.guesses - 1) ||
        !line_is_good(&kept.solution, 0))
        return false;
    for (int guess = 0; guess <= kept.guess; guess++)
        if (!line_is_good(&kept.lines[guess], guess < kept.guess ? 0 : -1))
            return false;
    return true;
}

static bool load_kept_game(void)
{
    return ui_saved_load(&kept_file) && kept_is_good();
}

/* Returns the present guess */
static int go_on(void)
{
    pieces_count = kept.pieces;
    colors_count = kept.colors;
    guesses_count = kept.guesses;
    init_vars();
    solution = kept.solution;
    rb->memcpy(guesses, kept.lines, sizeof(kept.lines));
    for (int guess = 0; guess < kept.guess; guess++)
        validate_guess(&guesses[guess]);
    return kept.guess;
}
#endif

#ifndef NATIVE_TOUCH
static void settings_menu(void) {
    MENUITEM_STRINGLIST(settings_menu, "Settings", NULL,
                        "Number of colours", "Number of pegs",
                        "Number of guesses",
                        "Display labels", "Display frames");
    int cur_item = 0;
    bool menu_quit = false;

    while(!menu_quit) {

        switch(rb->do_menu(&settings_menu, &cur_item, NULL, false)) {
            case 0:
                rb->set_int("Number of colours", "", UNIT_INT, &settings.colors,
                            NULL, -1, MAX_COLORS_COUNT, 1, NULL);
                break;
            case 1:
                rb->set_int("Number of pegs", "", UNIT_INT, &settings.pieces,
                            NULL, -1, MAX_PIECES_COUNT, 1, NULL);
                break;
            case 2:
                rb->set_int("Number of guesses", "", UNIT_INT, &settings.guesses,
                            NULL, -1, MAX_GUESSES_COUNT, 1, NULL);
                break;
            case 3:
                rb->set_bool("Display labels", &settings.labeling);
                break;
            case 4:
                rb->set_bool("Display frames", &settings.framing);
                break;
            case GO_TO_PREVIOUS:
                menu_quit = true;
                break;
            default:
                break;
        }
    }
}

static bool resume;
static int menu_cb(int action,
                   const struct menu_item_ex *this_item,
                   struct gui_synclist *this_list)
{
    (void)this_list;
    int i = ((intptr_t)this_item);
    if ((action == ACTION_REQUEST_MENUITEM) && (!resume && (i==0)))
        return ACTION_EXIT_MENUITEM;
    return action;
}

static void main_menu(void) {
    MENUITEM_STRINGLIST(main_menu, "Codebuster", menu_cb,
                        "Resume Game", "Start New Game", "Settings",
                        "Playback Control", "Quit");
    int cur_item = 0;
    bool menu_quit = false;

    while(!menu_quit) {

        switch(plugin_do_menu(&main_menu, &cur_item, NULL, false)) {
            case 0:
                resume = true;
                menu_quit = true;
                break;
            case 1:
                leave = true;
                menu_quit = true;
                break;
            case 2:
                settings_menu();
                break;
            case 3:
                playback_control(NULL);
                break;
            case 4:
                quit = menu_quit = true;
                break;
#ifdef PLUGIN_MENU_BACK
            case GO_TO_PREVIOUS:    /* Back (the key, the theme's, the
                                     * swipe): the game resumed, or left */
                if (!resume)
                    quit = true;
                menu_quit = true;
                break;
#endif
            case MENU_ATTACHED_USB:
                usb = menu_quit = true;
                break;
            default:
                break;
        }
    }
}

#ifdef HAVE_MODERN_PLUGINS
/* The player gives the card to USB, or switches off */
static void keep_before(void *guess)
{
    keep_game(*(int *)guess);
}
#endif

enum plugin_status plugin_start(const void* parameter) {
    (void)parameter;


    rb->lcd_setfont(FONT_SYSFIXED);
    rb->lcd_set_backdrop(NULL);
    rb->lcd_set_foreground(LCD_WHITE);
    rb->lcd_set_background(LCD_BLACK);

    configfile_load(CONFIG_FILE_NAME, config, ARRAYLEN(config), 0);
    rb->memcpy(&old_settings, &settings, sizeof(settings));

#ifdef HAVE_MODERN_PLUGINS
    resume = load_kept_game();
#endif
    main_menu();
    while (!quit) {
#ifdef HAVE_MODERN_PLUGINS
        int first_guess = 0;

        goes_on = resume && !leave;     /* only in the first round */
        if (goes_on)
            first_guess = go_on();
        init_board();
        if (!goes_on) {
            randomize_solution();
            init_vars();
        }
        draw_board(first_guess, 0);
#else
        init_board();
        randomize_solution();
        init_vars();

        draw_board(0, 0);
#endif
        int button = 0, guess = 0, piece = 0;
#ifdef HAVE_MODERN_PLUGINS
        for (guess = first_guess; guess < guesses_count && !stop_game();
             guess++) {
#else
        for (guess = 0; guess < guesses_count && !stop_game(); guess++) {
#endif
            while(!stop_game()) {
                draw_board(guess, piece);

                button = get_button();
                if (button == PLA_SELECT)
                    break;

#if (CONFIG_KEYPAD == IPOD_1G2G_PAD) \
    || (CONFIG_KEYPAD == IPOD_3G_PAD) \
    || (CONFIG_KEYPAD == IPOD_4G_PAD)
                if (button == PLA_UP) /* Menu button */
                    button = PLA_CANCEL;
#endif

                switch (button) {

                    /* Exit */
                    case PLA_EXIT:
                    case PLA_CANCEL:
                        resume = true;
                        main_menu();
                        break;

                    /* Next piece */
                    case PLA_RIGHT:
                    case PLA_RIGHT_REPEAT:
                        piece = (piece + 1) % pieces_count;
                        break;

                    /* Previous piece */
                    case PLA_LEFT:
                    case PLA_LEFT_REPEAT:
                        piece = (piece + pieces_count - 1) % pieces_count;
                        break;

                    /* Next color */
#ifdef HAVE_SCROLLWHEEL
                    case PLA_SCROLL_FWD:
                    case PLA_SCROLL_FWD_REPEAT:
#endif
                    case PLA_DOWN:
                    case PLA_DOWN_REPEAT:
                         guesses[guess].pieces[piece] =
                            (guesses[guess].pieces[piece] + 1)
                            % colors_count;
                        break;

                    /* Previous color */
#ifdef HAVE_SCROLLWHEEL
                    case PLA_SCROLL_BACK:
                    case PLA_SCROLL_BACK_REPEAT:
#endif
                    case PLA_UP:
                    case PLA_UP_REPEAT:
                        guesses[guess].pieces[piece] =
                            (guesses[guess].pieces[piece] + colors_count - 1)
                            % colors_count;
                        break;

                    default:
#ifdef HAVE_MODERN_PLUGINS
                        if (rb->default_event_handler_ex(button, keep_before,
                                                         &guess) ==
                            SYS_USB_CONNECTED)
#else
                        if (rb->default_event_handler(button) == SYS_USB_CONNECTED)
#endif
                            quit = usb = true;
                }

                if (guesses[guess].pieces[piece] == -1)
                    guesses[guess].pieces[piece] = 0;
            }

            if (!quit) {
                validate_guess(&guesses[guess]);

                if (guesses[guess].score.correct == pieces_count)
                    found = true;

                if (guess + 1 < guesses_count && !found)
                    guesses[guess + 1] = guesses[guess];
            }
        }

#ifdef HAVE_MODERN_PLUGINS
        /* the loop has gone one further */
        keep_game(quit && !found ? guess - 1 : -1);
#endif
        game_ended = true;
        resume = false;
        if (!quit && !leave) {
            draw_board(guess, piece);

            if (found)
                rb->splash(HZ, "Well done :)");
            else
                rb->splash(HZ, "Wooops :(");
            do {
                button = rb->button_get(true);
                if (rb->default_event_handler(button) == SYS_USB_CONNECTED) {
                    quit = usb = true;
                }
            } while( ( button == BUTTON_NONE )
                  || ( button & (BUTTON_REL|BUTTON_REPEAT) ) );
            main_menu();
        }
    }
    if (rb->memcmp(&old_settings, &settings, sizeof(settings)))
        configfile_save(CONFIG_FILE_NAME, config, ARRAYLEN(config), 0);

    rb->lcd_setfont(FONT_UI);
    return (usb) ? PLUGIN_USB_CONNECTED : PLUGIN_OK;
}

#else /* NATIVE_TOUCH */

enum {
    PALETTE_COLUMNS = 4,
    HISTORY_ROWS = 5,           /* in a column, of which there are two */
    NO_PIECE = -1,
};

enum { ID_TRY = 1, ID_PIECE = 10, ID_COLOR = 20 };

static int cur_guess;           /* how many have been tried */
static int chosen_piece;        /* whose colour the palette sets */

/* ---- a piece ---- */

/* Every colour has a mark too, in a 100 x 100 box: a bar, a post, a plus, a
 * cross, a triangle, a dot, a square and a hook */
static const struct mark {
    int count, thickness;               /* of 100 */
    struct ui_stroke strokes[4];
} marks[MAX_COLORS_COUNT] = {
    { 1, 22, { { 5, 50, 95, 50 } } },
    { 1, 22, { { 50, 5, 50, 95 } } },
    { 2, 22, { { 5, 50, 95, 50 }, { 50, 5, 50, 95 } } },
    { 2, 22, { { 15, 15, 85, 85 }, { 85, 15, 15, 85 } } },
    { 3, 22, { { 50, 5, 95, 85 }, { 95, 85, 5, 85 }, { 5, 85, 50, 5 } } },
    { 1, 75, { { 50, 50, 50, 50 } } },
    { 4, 22, { { 12, 12, 88, 12 }, { 88, 12, 88, 88 }, { 88, 88, 12, 88 },
               { 12, 88, 12, 12 } } },
    { 2, 22, { { 5, 25, 50, 80 }, { 50, 80, 95, 25 } } },
};

static ui_color ink_on(int color)
{
    int light = (color >> 16 & 0xff) * 3 + (color >> 8 & 0xff) * 6 +
                (color & 0xff);

    return light > 1500 ? 0x1B2026 : 0xFFFFFF;
}

static void draw_mark(struct rect r, int color)
{
    ui_color ink = ink_on(colors[color]);

    if (settings.labeling) {
        const char number[] = { '1' + color, '\0' };
        ui_digits(rect_centered(r, r.w, r.h * 11 / 20), number, ink,
                  UI_CENTER);
        return;
    }
    int side = r.w * 9 / 20;
    ui_strokes(rect_centered(r, side, side), marks[color].strokes,
               marks[color].count,
               MAX((side * marks[color].thickness + 50) / 100, 1), ink);
}

static void draw_piece(struct rect r, int color)
{
    int side = MIN(r.w, r.h);
    int x = rect_mid_x(r), y = rect_mid_y(r);

    if (color < 0) {
        ui_ring(x, y, side / 2, 2, ui_colors.outline);
        return;
    }
    ui_circle(x, y, side / 2, colors[color]);
    draw_mark(rect_centered(r, side, side), color);
    if (settings.framing)
        ui_ring(x, y, side / 2, MAX(side / 16, 1), ui_colors.text);
#ifdef HAVE_LCD_PALETTE
    /* the white one, which light backgrounds are too near to here */
    else if (color == MAX_COLORS_COUNT - 1)
        ui_ring(x, y, side / 2, 1, ui_colors.text_dim);
#endif
}

/* ---- the screen ---- */

struct layout {
    struct rect history, guess, actions;
};

static struct layout make_layout(void)
{
    struct rect area = ui_screen_area();
    struct layout layout;

    rect_cut_top(&area, ui_metrics.header + ui_metrics.gap / 2);
    layout.actions = rect_cut_bottom(&area, 2 * ui_metrics.target +
                                            ui_metrics.gap / 2);
    rect_cut_bottom(&area, ui_metrics.gap);
    layout.guess = rect_cut_bottom(&area, ui_metrics.target);
    if (UI_TIGHT_TOUCH) {               /* each piece as wide as can be */
        layout.guess.x = 0;
        layout.guess.w = LCD_WIDTH;
    }
    rect_cut_bottom(&area, ui_metrics.gap);
    layout.history = area;
    return layout;
}

/* A disc for each piece in its place, a ring for each that is elsewhere */
static void draw_tick(int x, int y, bool is_correct)
{
    if (is_correct)
        ui_circle(x, y, 4, ui_colors.positive);
    else
        ui_ring(x, y, 4, 2, ui_colors.text);
}

static void draw_score(struct rect r, const struct mm_score *score)
{
    const int columns = (MAX_PIECES_COUNT + 1) / 2, pitch = 10;
    int ticks = score->correct + score->misplaced;
    int rows = (ticks + columns - 1) / columns;
    struct rect box = rect_centered(r, columns * pitch, rows * pitch);

    for (int tick = 0; tick < ticks; tick++)
        draw_tick(box.x + pitch / 2 + tick % columns * pitch,
                  box.y + pitch / 2 + tick / columns * pitch,
                  tick < score->correct);
}

static void draw_tried_guess(struct rect r, const struct mm_line *guess)
{
    draw_score(rect_cut_right(&r, 30), &guess->score);
    int side = MIN(r.h - 2, r.w / pieces_count - 1);
    for (int piece = 0; piece < pieces_count; piece++)
        draw_piece(rect_centered(rect_cut_left(&r, side + 1), side, side),
                   guess->pieces[piece]);
}

static void draw_history(struct rect r)
{
    int columns = guesses_count > HISTORY_ROWS ? 2 : 1;
    int rows = columns == 2 ? HISTORY_ROWS : guesses_count;

    if (cur_guess == 0) {
        ui_text_wrapped(r, ui_tr(CODEBUSTER_INTRO), ui_colors.text_dim,
                        UI_LEFT);
        return;
    }
    for (int i = 0; i < cur_guess; i++)
        draw_tried_guess(rect_cell(r, i / rows, columns, i % rows, rows, 3),
                         &guesses[i]);
}

static struct rect piece_cell(struct rect row, int piece)
{
    int width = pieces_count * row.h + (pieces_count - 1);

    return rect_column(rect_centered(row, MIN(width, row.w), row.h), piece,
                       pieces_count, 1);
}

static void draw_current_guess(struct rect row)
{
    const struct mm_line *line = game_ended ? &solution : &guesses[cur_guess];
    int side = MIN(row.h, row.w / pieces_count) - 10;

    for (int piece = 0; piece < pieces_count; piece++) {
        struct rect cell = piece_cell(row, piece);

        if (!game_ended)
            ui_target(cell, ID_PIECE + piece);
        if (!game_ended && piece == chosen_piece)
            ui_ring(rect_mid_x(cell), rect_mid_y(cell),
                    (UI_TIGHT_TOUCH ? MIN(cell.w, cell.h) : cell.h) / 2, 3,
                    ui_colors.accent);
        draw_piece(rect_centered(cell, side, side), line->pieces[piece]);
    }
}

static void draw_palette(struct rect r)
{
    int rows = (colors_count + PALETTE_COLUMNS - 1) / PALETTE_COLUMNS;

    for (int color = 0; color < colors_count; color++) {
        struct rect cell = rect_cell(r, color % PALETTE_COLUMNS,
                                     PALETTE_COLUMNS, color / PALETTE_COLUMNS,
                                     rows, ui_metrics.gap / 2);
        int id = ID_COLOR + color;
        bool is_set = guesses[cur_guess].pieces[chosen_piece] == color;

        ui_card(cell, id);
        if (is_set)
            ui_outline_round(cell, ui_metrics.radius, 2, ui_colors.accent);
        draw_piece(rect_inset(cell, 4, 4), color);
    }
}

static void draw_legend_row(struct rect r, bool is_correct, const char *text)
{
    struct rect tick = rect_cut_left(&r, 14);

    draw_tick(rect_mid_x(tick), rect_mid_y(tick), is_correct);
    ui_text(r, text, ui_colors.text_dim, UI_LEFT);
}

static void draw_actions(struct rect r)
{
    ui_button(rect_cut_bottom(&r, ui_metrics.target),
              ui_tr(game_ended ? CODEBUSTER_NEW_GAME : CODEBUSTER_TRY),
              UI_PRIMARY, ID_TRY);
    rect_cut_bottom(&r, ui_metrics.gap / 2);
    if (game_ended) {
        ui_text(r, ui_tr(found ? CODEBUSTER_WELL_DONE
                               : CODEBUSTER_THIS_WAS_IT),
                found ? ui_colors.positive : ui_colors.negative, UI_CENTER);
        return;
    }
    draw_legend_row(rect_row(r, 0, 2, 0), true,
                    ui_tr(CODEBUSTER_RIGHT_PLACE));
    draw_legend_row(rect_row(r, 1, 2, 0), false,
                    ui_tr(CODEBUSTER_ELSEWHERE));
}

static void game_draw(void)
{
    struct rect area = ui_screen_area();
    struct layout layout = make_layout();
    char title[48], guess[4], of[4];

    if (game_ended)
        rb->strlcpy(title, ui_tr(found ? CODEBUSTER_SOLVED
                                       : CODEBUSTER_NOT_SOLVED), sizeof(title));
    else {
        rb->snprintf(guess, sizeof(guess), "%d", cur_guess + 1);
        rb->snprintf(of, sizeof(of), "%d", guesses_count);
        ui_format(title, sizeof(title), ui_tr(CODEBUSTER_GUESS), guess, of);
    }
    ui_header(&area, title, true);
    draw_history(layout.history);
    draw_current_guess(layout.guess);
    if (chosen_piece != NO_PIECE)
        draw_palette(layout.actions);
    else
        draw_actions(layout.actions);
}

/* ---- playing ---- */

/* The first piece from `piece` on, around the end, without a colour */
static int next_empty_piece(int piece)
{
    for (int i = 0; i < pieces_count; i++) {
        int next = (piece + i) % pieces_count;
        if (guesses[cur_guess].pieces[next] < 0)
            return next;
    }
    return NO_PIECE;
}

/* For players with few colours at a time: those of this game */
static void share_colors(void)
{
    ui_use_colors((const ui_color *)colors, colors_count);
}

static void new_game(void)
{
    init_counts();
    randomize_solution();
    init_vars();
    cur_guess = 0;
    /* fingers fill in the first guess; keys start from the first colour */
    for (int piece = 0; piece < pieces_count; piece++)
        guesses[0].pieces[piece] = -1;
    chosen_piece = 0;
}

static void choose_color(int color)
{
    guesses[cur_guess].pieces[chosen_piece] = color;
    chosen_piece = next_empty_piece(chosen_piece);
}

static void try_guess(void)
{
    validate_guess(&guesses[cur_guess]);
    found = guesses[cur_guess].score.correct == pieces_count;
    cur_guess++;
    game_ended = found || cur_guess == guesses_count;
    if (!game_ended)
        guesses[cur_guess] = guesses[cur_guess - 1];
}

/* A number from 1 to `max` */
static void choose_number(const char *title, int *number, int max)
{
    static const char *const numbers[] = {
        "1", "2", "3", "4", "5", "6", "7", "8", "9", "10"
    };
    int chosen = ui_choose(title, numbers, max, *number - 1);

    if (chosen >= 0)
        *number = chosen + 1;
}

static void choose_switch(const char *title, bool *value)
{
    const char *const answers[] = {
        ui_tr(LANG_SET_BOOL_NO), ui_tr(LANG_SET_BOOL_YES),
    };
    int chosen = ui_choose(title, answers, ARRAYLEN(answers), *value);

    if (chosen >= 0)
        *value = chosen == 1;
}

static void settings_menu(void)
{
    const char *const entries[] = {
        ui_tr(CODEBUSTER_COLOURS), ui_tr(CODEBUSTER_PEGS),
        ui_tr(CODEBUSTER_GUESSES), ui_tr(CODEBUSTER_NUMBERS),
        ui_tr(CODEBUSTER_FRAMES),
    };
    int chosen = 0;

    while ((chosen = ui_choose(ui_tr(LANG_SETTINGS), entries,
                               ARRAYLEN(entries), chosen)) >= 0) {
        switch (chosen) {
        case 0:
            choose_number(entries[0], &settings.colors, MAX_COLORS_COUNT);
            break;
        case 1:
            choose_number(entries[1], &settings.pieces, MAX_PIECES_COUNT);
            break;
        case 2:
            choose_number(entries[2], &settings.guesses, MAX_GUESSES_COUNT);
            break;
        case 3:
            choose_switch(entries[3], &settings.labeling);
            break;
        case 4:
            choose_switch(entries[4], &settings.framing);
            break;
        }
    }
}

static void open_menu(void)
{
    const char *const entries[] = {
        ui_tr(CODEBUSTER_NEW_GAME), ui_tr(LANG_SETTINGS),
    };
    const struct ui_app_menu menu = {
        .title = "Codebuster", .entries = entries,
        .count = ARRAYLEN(entries),
        .help = ui_tr(CODEBUSTER_HELP), .about = ui_tr(CODEBUSTER_ABOUT),
    };

    switch (ui_app_menu(&menu)) {
    case 0:
        new_game();
        share_colors();
        break;
    case 1:
        settings_menu();
        break;
    }
}

static void activate(int id)
{
    if (id >= ID_COLOR)
        choose_color(id - ID_COLOR);
    else if (id >= ID_PIECE)            /* a second tap closes the palette */
        chosen_piece = id - ID_PIECE != chosen_piece ? id - ID_PIECE :
                       next_empty_piece(chosen_piece);
    else if (game_ended) {
        new_game();
        share_colors();
    } else
        try_guess();
}

static bool game_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_ACTIVATE:
        activate(event->target);
        return true;
    case UI_KEY_MENU:
        open_menu();
        return true;
    default:
        return false;
    }
}

static void save(enum plugin_status status)
{
    (void)status;
    keep_game(game_ended ? -1 : cur_guess);
    if (rb->memcmp(&old_settings, &settings, sizeof(settings)))
        configfile_save(CONFIG_FILE_NAME, config, ARRAYLEN(config), 0);
}

static const struct ui_screen game_screen = {
    .name = "game", .enter = share_colors, .draw = game_draw, .event = game_event,
};

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app codebuster = {
        .name = "codebuster", .first = &game_screen, .leave = save,
        .texts = &codebuster_texts,
    };

    (void)parameter;
    configfile_load(CONFIG_FILE_NAME, config, ARRAYLEN(config), 0);
    /* a damaged file may have a 0 */
    settings.pieces = MAX(settings.pieces, 1);
    settings.colors = MAX(settings.colors, 1);
    settings.guesses = MAX(settings.guesses, 1);
    old_settings = settings;
    if (load_kept_game())
        cur_guess = go_on();
    else
        new_game();
    if (!game_ended)
        chosen_piece = next_empty_piece(0);
    return ui_run(&codebuster);
}

#endif /* NATIVE_TOUCH */
