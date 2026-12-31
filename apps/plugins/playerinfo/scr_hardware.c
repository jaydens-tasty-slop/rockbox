/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What this player is, for someone who reports a problem. */
#include "pages.h"
#include "lang.h"

enum { ID_SAVE = 1 };

/* The features come last and take as many rows of the list as they need */
static enum hardware_fact known[FACT_COUNT];
static int known_count, features_rows;
#ifdef HAVE_PLUGIN_VSCROLL
/* When the page was opened: a row that the panel moves isn't drawn anew, and
 * the part that comes in later has to match */
static char on_for[16];
#endif

/* Draws in row number `row` of the features its share of the whole */
static void features_row(struct rect r, int row, const char *text)
{
    struct rect previous = ui_clip(r);

    r.y -= row * r.h;
    r.h *= features_rows;
    rect_cut_top(&r, ui_metrics.gap / 2);
    ui_text(rect_cut_top(&r, ui_metrics.text),
            hardware_label(FACT_FEATURES), ui_colors.text_dim, UI_LEFT);
    ui_text_wrapped(r, text, ui_colors.text, UI_LEFT);
    ui_clip_restore(previous);
}

static int count_features_rows(int width)
{
    char text[FACT_TEXT];
    int height = ui_metrics.gap / 2 + ui_metrics.text +
        ui_text_wrapped_height(width, hardware_value(FACT_FEATURES, text,
                                                     sizeof(text)));

    return (height + fact_row_height() - 1) / fact_row_height();
}

static void hardware_row(struct rect r, int index, bool focused)
{
    int row = MAX(index - (known_count - 1), 0);
    enum hardware_fact fact = known[index - row];
    char text[FACT_TEXT];

    (void)focused;
    hardware_value(fact, text, sizeof(text));
#ifdef HAVE_PLUGIN_VSCROLL
    if (fact == FACT_UP_TIME)
        rb->strlcpy(text, on_for, sizeof(text));
#endif
    if (fact != FACT_FEATURES)
        draw_fact_row(r, hardware_label(fact), text);
    else if (row == 0 || !ui_is_read())
        features_row(r, row, text);
}

static struct ui_list fact_list = { .draw_row = hardware_row };

/* For the tests; a log line holds some 90 characters */
static void log_fact(enum hardware_fact fact, const char *value)
{
#if defined(HAVE_DEVLOG) || defined(SIMULATOR)  /* where ui_log() does */
    for (size_t at = 0; at < rb->strlen(value); at += 50)
        ui_log("fact %s: %.50s", hardware_label(fact), value + at);
#else
    (void)fact;
    (void)value;
#endif
}

static void hardware_enter(void)
{
    char text[FACT_TEXT];

#ifdef HAVE_PLUGIN_VSCROLL
    hardware_value(FACT_UP_TIME, on_for, sizeof(on_for));
#endif
    known_count = 0;
    for (int fact = 0; fact < FACT_COUNT; fact++)
        if (hardware_value(fact, text, sizeof(text))[0]) {
            known[known_count++] = fact;
            log_fact(fact, text);
        }
}

static void hardware_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(PLAYERINFO_THIS_PLAYER), true);
    ui_key_hint(&area, ui_tr(LANG_SAVE), NULL);
    rect_cut_bottom(&area, UI_SMALL ? ui_metrics.gap : 0);
    ui_button(ui_cut_buttons(&area),
              ui_tr(PLAYERINFO_SAVE_REPORT), UI_PRIMARY, ID_SAVE);
    rect_cut_bottom(&area, ui_metrics.gap);
    fact_list.row_height = fact_row_height();
    /* less the list's own edges and its scroll bar */
    features_rows = count_features_rows(area.w - 2 * ui_metrics.gap - 4);
    fact_list.count = known_count - 1 + features_rows;
    ui_list(area, &fact_list);
}

static bool hardware_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE) {
        save_report();
        return true;
    }
    return menu_event(event) || ui_list_event(&fact_list, event);
}

static const struct ui_screen hardware_screen = {
    .name = "hardware", .enter = hardware_enter, .draw = hardware_draw,
    .event = hardware_event,
};

void hardware_open(void)
{
    ui_push(&hardware_screen);
}
