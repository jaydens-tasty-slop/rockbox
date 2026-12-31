/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Canyon Kite: fly a kite through the rings in a canyon by tilting the
 * player. canyon.c has the rules, view.c the 3D drawing. */
#define TEXTS_FOR_canyonkite
#include "canyon.h"
#include "view.h"
#include "lib/tilt/angle.h"
#include "lib/tilt/saved.h"
#include "../common/shell.h"
#include "plugintexts/tilt_english.h"

#define SAVED_FILE    "canyonkite.dat"
#define SAVED_VERSION 1

static struct {
    int32_t best;                       /* rings, against the clock */
    int32_t flies_free;                 /* no clock: just look around */
} saved;

static struct flight flight;

static void begin(void)
{
    flight_begin(&flight, *rb->current_tick, !saved.flies_free);
    view_begin(&flight);
}

static bool is_best_now;                /* the last result */

static void result_title(char *text, size_t size)
{
    rb->strlcpy(text, ui_tr(TILT_KITE_OVER), size);
}

static void result_detail(char *text, size_t size)
{
    const char *rings = ui_plural(TILT_KITE_RINGS, flight.rings);
    char best[12];

    rb->snprintf(best, sizeof(best), "%d", (int)saved.best);
    if (is_best_now)
        rb->strlcpy(text, rings, size);
    else
        ui_format(text, size, ui_tr(TILT_KITE_RINGS_BEST), rings, best);
}

static void finish(void)
{
    struct shell_result result = {
        .title = result_title, .detail = result_detail, .next = TILT_AGAIN,
        .is_best = flight.rings > saved.best,
    };

    rb->snprintf(result.value, sizeof(result.value), "%d", flight.rings);
    is_best_now = result.is_best;
    saved.best = MAX(saved.best, flight.rings);
    shell_finish(&result);
}

static void step(void)
{
    struct lean lean = tilt_lean();
    enum flight_event event = flight_step(&flight, lean.x, lean.y);

    view_step(&flight, event, lean.x);
    if (flight.has_clock && flight.steps_left == 0)
        finish();
}

static void draw(void)
{
    view_draw(&flight);
}

static const char *best(void)
{
    static char text[48];

    if (saved.best == 0)
        return NULL;
    rb->snprintf(text, sizeof(text), ui_plural(TILT_KITE_BEST, saved.best),
                 (int)saved.best);
    return text;
}

static const char *clock_option(void)
{
    return ui_tr(saved.flies_free ? TILT_KITE_FREE : TILT_KITE_TIMED);
}

static void change_clock(void)
{
    saved.flies_free = !saved.flies_free;
}

static void save(void)
{
    saved_write(SAVED_FILE, SAVED_VERSION, &saved, sizeof(saved));
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct shell_app canyon_kite = {
        .name = "Canyon Kite",
        .title = TILT_KITE_NAME, .how = TILT_KITE_HOW,
        .help = TILT_KITE_HELP, .about = TILT_KITE_ABOUT,
        .picture = view_picture, .best = best,
        .option = clock_option, .change_option = change_clock,
        .begin = begin, .step = step, .redraw = ui_redraw, .draw = draw,
        .save = save,
    };

    (void)parameter;
    saved_read(SAVED_FILE, SAVED_VERSION, &saved, sizeof(saved));
    return shell_run(&canyon_kite);
}
