/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ui.h"
#include "ui_job.h"
#include "plugintexts/ui.h"

/* 30 ms of work in every 50: enough is left for the music and the keys */
#define TURNS_A_SECOND 20
#define WORK_TICKS     MAX(HZ * 3 / 100, 1)
#define REDRAW_TICKS   (HZ / 5)

enum { ID_STOP = 1 };

static const struct ui_job *job;
static struct rect moving;              /* the part that changes */
static long next_redraw;

static void finish(bool complete)
{
    const struct ui_job *finished = job;

    job = NULL;
    if (finished)
        finished->finish(complete);
}

void ui_job_abandon(void)
{
    finish(false);
}

/* ---- the screen ---- */

/* A ring that fills, or a piece of one going around */
static void draw_ring(struct rect r, int permille)
{
    int radius = MIN(r.w, r.h) / 2, thickness = MAX(radius / 9, 3);
    int x = rect_mid_x(r), y = rect_mid_y(r);

    ui_ring(x, y, radius, thickness, ui_colors.outline);
    if (permille >= 0)
        ui_arc(x, y, radius, thickness, 0, permille * 360 / 1000,
               ui_colors.accent);
    else {
        int start = ui_now() * 180 / HZ % 360;
        ui_arc(x, y, radius, thickness, start, start + 70, ui_colors.accent);
    }
}

static void draw_count(struct rect r, const struct ui_job_status *status)
{
    int width = MIN(r.w, r.h) * 6 / 10;
    char digits[12];

    rb->snprintf(digits, sizeof(digits), "%u", status->count);
    r = rect_centered(r, width, r.h / 3);
    ui_text(rect_cut_bottom(&r, ui_metrics.text), status->unit,
            ui_colors.text_dim, UI_CENTER);
    r = rect_centered(r, r.w, ui_digits_fit(r.w, r.h, digits));
    ui_digits(r, digits, ui_colors.text, UI_CENTER);
}

static void job_draw(void)
{
    struct rect area = ui_screen_area();
    struct ui_job_status status = { .permille = -1, .unit = "" };

    if (!job)
        return;
    job->status(&status);
    ui_header(&area, job->title, false);
    ui_key_hint_if_room(&area, ui_tr(UI_STOP));
    ui_button(ui_cut_buttons(&area), ui_tr(UI_STOP),
              UI_SECONDARY, ID_STOP);
    rect_cut_bottom(&area, ui_metrics.gap);

    moving = area;
    if (status.place)
        ui_text(rect_cut_bottom(&area, ui_metrics.text + ui_metrics.gap),
                status.place, ui_colors.text_dim, UI_CENTER);
    area = rect_inset(area, 0, ui_metrics.gap);
    draw_ring(area, status.permille);
    draw_count(area, &status);
}

static void job_tick(void)
{
    long end = *rb->current_tick + WORK_TICKS;

    while (job && TIME_BEFORE(*rb->current_tick, end)) {
        if (!job->step()) {
            finish(true);
            ui_pop();
            return;
        }
        rb->yield();
    }
    if (TIME_AFTER(*rb->current_tick, next_redraw)) {
        next_redraw = *rb->current_tick + REDRAW_TICKS;
        ui_redraw_rect(moving);
    }
}

static bool job_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE && event->type != UI_KEY_BACK)
        return false;
    finish(false);
    ui_pop();
    return true;
}

static const struct ui_screen job_screen = {
    .name = "job", .draw = job_draw, .event = job_event,
    .tick = job_tick, .tick_hz = TURNS_A_SECOND,
};

void ui_job_run(const struct ui_job *the_job)
{
    job = the_job;
    next_redraw = *rb->current_tick;
    ui_push(&job_screen);
}
