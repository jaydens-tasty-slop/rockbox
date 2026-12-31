/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The battery now with a graph of the last two hours, and the graph of the
 * last battery test. */
#include "pages.h"
#include "lang.h"
#include "lib/ui/ui_number_signs.h"

enum { ID_TEST = 1 };

static struct battery_reading shown;
static struct chart_series history;     /* also the test's, on its screen */

/* ---- the last battery test ---- */

static struct battery_log test_log;
static bool log_is_read;

static void draw_test_summary(struct rect r)
{
    char time[32], text[64], percent[8];

    /* the graph shows where it started */
    rb->snprintf(percent, sizeof(percent), "%d%%", test_log.last_percent);
    ui_format(text, sizeof(text), ui_tr(PLAYERINFO_TEST_REACHED), percent,
              format_rough_duration(time, sizeof(time), test_log.seconds));
    ui_text(rect_cut_top(&r, ui_metrics.text), text, ui_colors.text, UI_LEFT);

    /* a guess from a small part would be a poor one */
    int used = test_log.first_percent - test_log.last_percent;
    if (used < 20)
        return;
    rb->snprintf(text, sizeof(text), ui_tr(PLAYERINFO_FULL_CHARGE),
                 (int)((uint64_t)test_log.seconds * 100 / used + 1800) / 3600);
    ui_text(rect_cut_top(&r, ui_metrics.text), text, ui_colors.text_dim,
            UI_LEFT);
}

static void test_draw(void)
{
    struct rect area = ui_screen_area();
    char end[32];
    struct chart_line line = {
        .series = &history, .min = 0, .max = 100,
        .min_label = "0%", .max_label = "100%",
        .start_label = ui_tr(PLAYERINFO_START),
        .end_label = format_rough_duration(end, sizeof(end), test_log.seconds),
        .color = ui_colors.accent,
    };

    ui_header(&area, ui_tr(PLAYERINFO_BATTERY_TEST), true);
    if (!log_is_read || history.count < 2) {
        ui_message(area, UI_ICON_FILE, ui_tr(PLAYERINFO_NOTHING_TO_SHOW),
                   ui_tr(PLAYERINFO_NO_TEST_IN_LOG));
        return;
    }
    rect_cut_top(&area, ui_metrics.gap / 2);
    draw_test_summary(rect_cut_top(&area, 2 * ui_metrics.text));
    rect_cut_top(&area, ui_metrics.gap);
    chart_line(area, &line);
}

static const struct ui_screen test_screen = {
    .name = "battery test", .draw = test_draw, .event = menu_event,
};

static void log_status(struct ui_job_status *status)
{
    status->permille = battery_log_progress();
    status->count = test_log.seconds / 60;
    status->unit = ui_plural(PLAYERINFO_UNIT_MINUTES, status->count);
}

static void log_finish(bool complete)
{
    battery_log_stop();
    log_is_read = complete;
}

static void test_open(void)
{
    static struct ui_job job = {
        .step = battery_log_step, .status = log_status, .finish = log_finish,
    };

    job.title = ui_tr(PLAYERINFO_BATTERY_TEST);
    log_is_read = false;
    ui_push(&test_screen);
    if (battery_log_start(&test_log, &history))
        ui_job_run(&job);
}

/* ---- now ---- */

/* Their share of the width, of 20 */
static int level_words(void)
{
    return ui_has_large_font() ? 14 : UI_SMALL ? 13 : 11;
}

static void draw_level(struct rect r)
{
    char digits[8], text[BATTERY_TEXT];
    ui_color color = battery_color(&shown);

    struct rect words = rect_cut_right(&r, r.w * level_words() / 20);
    rb->snprintf(digits, sizeof(digits), "%d", shown.percent);
    draw_value(r, shown.percent < 0 ? NULL : digits,
               shown.percent < 0 ? ui_tr(PLAYERINFO_NOT_KNOWN) : "%", color,
               UI_LEFT);

    words = rect_centered(words, words.w, 2 * ui_metrics.text);
    ui_text(rect_cut_top(&words, ui_metrics.text),
            battery_describe(text, sizeof(text), &shown), ui_colors.text,
            UI_RIGHT);
    if (shown.millivolts > 0)
        ui_text(words, format_volts(text, sizeof(text), shown.millivolts),
                ui_colors.text_dim, UI_RIGHT);
}

static void draw_one_charge(struct rect r)
{
    const ui_text_id labels[] = { PLAYERINFO_IN_USE_FOR, PLAYERINFO_LONGEST };
    const int seconds[] = { rb->global_status->runtime,
                            rb->global_status->topruntime };
    char text[32];

    if (ui_has_few_lines()) {           /* one below the other */
        for (int i = 0; i < 2 && r.h >= ui_metrics.text; i++)
            ui_text_pair(rect_cut_top(&r, ui_metrics.text), ui_tr(labels[i]),
                         ui_colors.text_dim,
                         format_rough_duration(text, sizeof(text), seconds[i]),
                         ui_colors.text);
        return;
    }
    for (int i = 0; i < 2; i++)
        draw_fact_row(rect_column(r, i, 2, ui_metrics.gap), ui_tr(labels[i]),
                      format_rough_duration(text, sizeof(text), seconds[i]));
}

/* Voltages at round tenths of a volt around what is in the graph */
static void draw_history(struct rect r)
{
    const int tenth = 100;
    int min, max;
    char min_label[12], max_label[12], start[40];
    struct chart_line line = {
        .series = &history, .min_label = min_label, .max_label = max_label,
        .start_label = start, .end_label = ui_tr(PLAYERINFO_NOW),
        .color = battery_color(&shown),
    };

    if (r.h < 3 * ui_metrics.text)
        return;         /* a large font left no room for it */
    if (history.count < 2) {
        ui_text_wrapped(r, ui_tr(PLAYERINFO_GRAPH_LATER), ui_colors.text_dim,
                        UI_LEFT);
        return;
    }
    chart_series_range(&history, &min, &max);
    line.min = min / tenth * tenth;
    line.max = (max + tenth - 1) / tenth * tenth;
    if (line.max - line.min < 2 * tenth)
        line.min = line.max - 2 * tenth;
    rb->snprintf(min_label, sizeof(min_label), "%d.%d V", line.min / 1000,
                 line.min / tenth % 10);
    ui_number_signs(min_label);
    rb->snprintf(max_label, sizeof(max_label), "%d.%d V", line.max / 1000,
                 line.max / tenth % 10);
    ui_number_signs(max_label);
    rb->snprintf(start, sizeof(start), ui_tr(PLAYERINFO_MINUTES_AGO),
                 -history.points[0].x);
    chart_line(r, &line);
}

static void battery_draw(void)
{
    struct rect area = ui_screen_area();
    bool has_test = battery_log_exists();

    ui_header(&area, ui_tr(LANG_BATTERY_MENU), true);
    if (has_test && UI_SMALL)
        ui_key_hint(&area, ui_hint_that_fits(ui_tr(PLAYERINFO_LAST_TEST),
                                             ui_tr(PLAYERINFO_LAST_TEST_SHORT)), NULL);
    else if (has_test) {
        ui_key_hint(&area, ui_tr(UI_OPEN), NULL);
        ui_button(ui_cut_buttons(&area),
                  ui_tr(PLAYERINFO_LAST_TEST), UI_SECONDARY, ID_TEST);
        rect_cut_bottom(&area, ui_metrics.gap);
    }
    rect_cut_top(&area, ui_metrics.gap / 2);
    draw_level(rect_cut_top(&area, ui_metrics.text *
                                   (ui_has_few_lines() ? 2 : 3)));
    if (ui_has_few_lines()) {
        draw_one_charge(area);
        return;
    }
    rect_cut_top(&area, ui_metrics.gap);
    draw_one_charge(rect_cut_top(&area, 2 * ui_metrics.text));
    rect_cut_top(&area, ui_metrics.gap * 3 / 2);
    draw_history(area);
}

static bool battery_event(const struct ui_event *event)
{
    /* a small screen has no room for the button, only for the key's hint */
    bool selected = UI_SMALL && event->type == UI_KEY_SELECT;

    if (event->type == UI_ACTIVATE || (selected && battery_log_exists())) {
        test_open();
        return true;
    }
    return menu_event(event);
}

static void battery_update(void)
{
    shown = battery_read();
    battery_history(&history);
    ui_redraw();
}

/* The voltage moves all the time; twice a minute is live enough */
static void battery_tick(void)
{
    static long next_update;
    struct battery_reading now = battery_read();

    if (now.percent == shown.percent && now.state == shown.state &&
        TIME_BEFORE(*rb->current_tick, next_update))
        return;
    next_update = *rb->current_tick + 30 * HZ;
    battery_update();
}

static const struct ui_screen battery_screen = {
    .name = "battery", .enter = battery_update, .draw = battery_draw,
    .event = battery_event, .tick = battery_tick, .tick_hz = 1,
};

void battery_open(void)
{
    ui_push(&battery_screen);
}
