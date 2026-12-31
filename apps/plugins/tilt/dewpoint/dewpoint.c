/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Dew Point: a drop of dew bounces up a garden, and tilting the player steers
 * it. climb.c has the rules, garden.c the drawing. */
#define TEXTS_FOR_dewpoint
#include "climb.h"
#include "garden.h"
#include "lib/tilt/saved.h"
#include "../common/shell.h"
#include "plugintexts/tilt_english.h"

#define SAVED_FILE    "dewpoint.dat"
#define SAVED_VERSION 1

/* So far is as fast as it goes */
#define FULL_LEAN DEGREES(18)

static struct { int32_t best; } saved;  /* centimetres */
static struct climb climb;

static void begin(void)
{
    climb_begin(&climb, VIEW_HEIGHT, *rb->current_tick);
    garden_begin();
}

static void print_metres(char *text, size_t size, int centimetres)
{
    rb->snprintf(text, size, "%d.%02d", centimetres / 100, centimetres % 100);
}

static bool is_best_now;                /* the last result */

static void result_title(char *text, size_t size)
{
    rb->strlcpy(text, ui_tr(climb.water > 0 ? TILT_DEW_FELL
                                            : TILT_DEW_DRIED), size);
}

static void result_detail(char *text, size_t size)
{
    char best[16];

    print_metres(best, sizeof(best), saved.best);
    ui_format(text, size, ui_tr(is_best_now ? TILT_METRES : TILT_METRES_BEST),
              best);
}

static void finish(void)
{
    int reached = climb.highest / (METRE / 100);
    struct shell_result result = {
        .title = result_title, .detail = result_detail, .next = TILT_AGAIN,
        .is_best = reached > saved.best,
    };

    print_metres(result.value, sizeof(result.value), reached);
    is_best_now = result.is_best;
    saved.best = MAX(saved.best, reached);
    shell_finish(&result);
}

static void step(void)
{
    int steering = tilt_lean().x * 1000 / FULL_LEAN;
    bool goes_on = climb_step(&climb, steering);

    garden_step(&climb, steering);
    if (!goes_on)
        finish();
}

static void redraw(void)
{
    garden_redraw(&climb);
}

static void draw(void)
{
    garden_draw(&climb);
}

static const char *best(void)
{
    static char text[48];
    char metres[16];

    if (saved.best == 0)
        return NULL;
    print_metres(metres, sizeof(metres), saved.best);
    ui_format(text, sizeof(text), ui_tr(TILT_BEST_METRES), metres);
    return text;
}

static void save(void)
{
    saved_write(SAVED_FILE, SAVED_VERSION, &saved, sizeof(saved));
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct shell_app dew_point = {
        .name = "Dew Point",
        .title = TILT_DEW_NAME, .how = TILT_DEW_HOW,
        .help = TILT_DEW_HELP, .about = TILT_DEW_ABOUT,
        .picture = garden_picture, .best = best,
        .begin = begin, .step = step, .redraw = redraw, .draw = draw,
        .save = save,
    };

    (void)parameter;
    saved_read(SAVED_FILE, SAVED_VERSION, &saved, sizeof(saved));
    return shell_run(&dew_point);
}
