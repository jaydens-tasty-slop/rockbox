/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The files the events are from, and what in them can't be shown. */
#include "calendar.h"
#include "event_row.h"
#include "store.h"
#include "texts.h"
#include "plugintexts/calendarapp.h"

/* "2 events": `what` is a plural */
static void add_count(char text[DETAIL_TEXT], int count, int what)
{
    char part[DETAIL_TEXT];

    if (!count)
        return;
    rb->snprintf(part, sizeof(part), ui_plural(what, count), count);
    add_part(text, part);
}

/* What is wrong comes first: a small screen has no room for all */
static void format_state(char text[DETAIL_TEXT], const struct source *source)
{
    text[0] = '\0';
    if (source->is_unreadable) {
        add_part(text, ui_tr(!source->has_card_fault ? CALENDAR_UNREADABLE
                             : UI_SMALL ? CALENDAR_FAULT_UNREADABLE_SHORT
                             : CALENDAR_FAULT_UNREADABLE));
        return;
    }
    if (source->has_card_fault)
        add_part(text, ui_tr(UI_SMALL ? CALENDAR_FAULT_READ_ONLY_SHORT
                                      : CALENDAR_FAULT_READ_ONLY));
    add_count(text, source->unread_rules, CALENDAR_UNKNOWN_REPEATS);
    add_count(text, source->unread_dates, CALENDAR_HIDDEN_CHANGES);
    add_count(text, source->unread_events, CALENDAR_UNREAD_EVENTS);
    add_count(text, source->left_out, CALENDAR_LEFT_OUT_EVENTS);
    add_count(text, source->events, CALENDAR_EVENTS);
    if (!text[0])
        add_part(text, ui_tr(CALENDAR_NO_EVENTS));
}

/* The user's own have a name of ours, the others one from the file */
static const char *source_name(int source)
{
    if (source == SOURCE_MEMOS)
        return ui_tr(CALENDAR_MEMOS);
    if (source == SOURCE_EVENTS)
        return ui_tr(CALENDAR_MY_EVENTS);
    return store_source(source)->label;
}

static void draw_row(struct rect r, int index, bool focused)
{
    char text[DETAIL_TEXT];
    struct rect bar = rect_cut_left(&r, UI_SMALL ? 2 : 4);

    (void)focused;
    rect_cut_left(&r, ui_metrics.gap);
    if (index == store_source_count()) {
        rb->snprintf(text, sizeof(text), ui_tr(CALENDAR_MORE_FILES),
                     store_skipped_files());
        two_line_row(r, text, ui_tr(CALENDAR_SKIPPED_FILES),
                     ui_colors.text);
        return;
    }
    ui_fill_round(rect_inset(bar, 0, ui_metrics.gap / 2), bar.w / 2,
                  source_color(index));
    format_state(text, store_source(index));
    two_line_row(r, source_name(index), text, ui_colors.text);
}

static struct ui_list list = { .draw_row = draw_row };

static void draw(void)
{
    struct rect area = ui_screen_area();
    const char *hint = ui_tr(CALENDAR_COPY_FILES);
    int height = ui_text_wrapped_height(area.w, hint);

    ui_header(&area, ui_tr(CALENDAR_FILES), false);
    if (draw_loading(area))
        return;
    ui_text_wrapped(rect_cut_bottom(&area, height), hint, ui_colors.text_dim,
                    UI_LEFT);
    rect_cut_bottom(&area, ui_metrics.gap);
    list.row_height = two_line_height();
    list.count = store_source_count() + (store_skipped_files() ? 1 : 0);
    ui_list(area, &list);
}

static bool event(const struct ui_event *event)
{
    return ui_list_event(&list, event);
}

void files_open(void)
{
    static const struct ui_screen files_screen = {
        .name = "files", .draw = draw, .event = event,
    };

    ui_push(&files_screen);
}
