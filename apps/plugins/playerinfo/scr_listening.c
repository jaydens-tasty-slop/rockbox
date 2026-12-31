/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What is in the database and what was played most. */
#include "pages.h"
#include "lang.h"

enum { ID_COUNT = 1 };

static struct listening counting;       /* `saved` keeps the last whole one */

static void count_status(struct ui_job_status *status)
{
    status->permille = listening_progress();
    status->count = counting.tracks;
    status->unit = ui_plural(PLAYERINFO_UNIT_TRACKS, status->count);
}

static void count_finish(bool complete)
{
    listening_stop();
    if (!complete)
        return;
    saved.listening = counting;
    saved.has_listening = counting.tracks > 0;
    saved.listening_when = moment_now();
}

static void count_listening(void)
{
    static struct ui_job job = {
        .step = listening_step, .status = count_status,
        .finish = count_finish,
    };

    if (listening_state() != LISTENING_READY)
        return;
    job.title = ui_tr(PLAYERINFO_COUNTING);
    listening_start(&counting);
    ui_job_run(&job);
}

/* ---- the numbers ---- */

static void draw_number(struct rect r, int number, const char *label)
{
    char digits[12];

    ui_card(r, 0);
    r = rect_inset(r, UI_SMALL ? 1 : ui_metrics.gap / 2, ui_metrics.gap / 2);
    ui_text(rect_cut_bottom(&r, ui_metrics.text), label, ui_colors.text_dim,
            UI_CENTER);
    rb->snprintf(digits, sizeof(digits), "%d", number);
    r = rect_centered(r, r.w, ui_digits_fit(r.w, r.h - ui_metrics.gap / 2,
                                            digits));
    ui_digits(r, digits, ui_colors.text, UI_CENTER);
}

static void draw_numbers(struct rect r)
{
    const struct listening *listening = &saved.listening;

    draw_number(rect_column(r, 0, 3, ui_metrics.gap), listening->tracks,
                ui_tr(LANG_TRACKS));
    draw_number(rect_column(r, 1, 3, ui_metrics.gap), listening->albums,
                ui_tr(LANG_ALBUMS));
    draw_number(rect_column(r, 2, 3, ui_metrics.gap), listening->artists,
                ui_tr(LANG_ARTISTS));
}

/* ---- the list: a few totals, then the most played ---- */

enum total_row { TOTAL_MUSIC, TOTAL_PLAYED, TOTAL_PLAYS, TOTAL_ROWS };

static void describe_plays(char *text, size_t size)
{
    const struct listening *listening = &saved.listening;
    char plays[12], tracks[12];

    rb->snprintf(plays, sizeof(plays), "%u", (unsigned)listening->plays);
    rb->snprintf(tracks, sizeof(tracks), "%d", listening->tracks_played);
    ui_format(text, size,
              ui_plural(PLAYERINFO_PLAYS_OF_TRACKS, listening->plays),
              plays, tracks);
}

static void total_row(struct rect r, enum total_row row)
{
    static const ui_text_id labels[TOTAL_ROWS] = {
        [TOTAL_MUSIC] = PLAYERINFO_DATABASE_MUSIC,
        [TOTAL_PLAYED] = PLAYERINFO_PLAYED_FOR,
        [TOTAL_PLAYS] = PLAYERINFO_PLAYED,
    };
    const struct listening *listening = &saved.listening;
    char text[96];

    if (row == TOTAL_PLAYS)
        describe_plays(text, sizeof(text));
    else
        format_rough_duration(text, sizeof(text),
                              row == TOTAL_MUSIC ? listening->music_seconds
                                                 : listening->played_seconds);
    draw_fact_row(r, ui_tr(labels[row]), text);
}

static void played_row(struct rect r, int index)
{
    const struct played_track *track = &saved.listening.most_played[index];
    char plays[12], label[sizeof(track->title) + sizeof(track->artist) + 4];
    struct bar_row row = {
        .label = label, .value_text = plays, .value = track->plays,
        .max = saved.listening.most_played[0].plays,
        .color = chart_color(0),
    };

    /* the title first: what is cut off is the artist */
    if (track->artist[0])
        ui_format(label, sizeof(label), ui_tr(PLAYERINFO_LIST), track->title,
                  track->artist);
    else
        rb->strlcpy(label, track->title, sizeof(label));
    rb->snprintf(plays, sizeof(plays), "%u", (unsigned)track->plays);
    draw_bar_row(r, &row);
}

static void listening_row(struct rect r, int index, bool focused)
{
    (void)focused;
    if (index < TOTAL_ROWS)
        total_row(r, index);
    else
        played_row(r, index - TOTAL_ROWS);
}

static struct ui_list listening_list = { .draw_row = listening_row };

/* ---- the screen ---- */

/* Why there is nothing to see, and what to do */
static bool draw_missing(struct rect area)
{
    switch (listening_state()) {
    case LISTENING_NO_DATABASE:
        ui_message(area, UI_ICON_NOTE, ui_tr(PLAYERINFO_NO_DATABASE),
                   ui_tr(PLAYERINFO_NO_DATABASE_HERE));
        return true;
    case LISTENING_NOT_BUILT:
        if (ui_has_large_font() && !ui_is_read())
            ui_message(area, UI_ICON_NOTE, ui_tr(PLAYERINFO_NO_DATABASE_YET),
                       ui_tr(PLAYERINFO_OPEN_DATABASE));
        else
            ui_message(area, UI_ICON_NOTE,
                       ui_tr(PLAYERINFO_DATABASE_NOT_BUILT),
                       ui_tr(PLAYERINFO_BUILD_DATABASE));
        return true;
    default:
        break;
    }
    if (saved.has_listening)
        return false;
    ui_key_hint(&area, ui_tr(PLAYERINFO_COUNT), NULL);
    ui_button(ui_cut_buttons(&area),
              ui_tr(PLAYERINFO_COUNT), UI_PRIMARY, ID_COUNT);
    ui_message(area, UI_ICON_NOTE, ui_tr(PLAYERINFO_NOT_COUNTED),
               ui_tr(PLAYERINFO_STAYS_AT_ZERO));
    return true;
}

/* One line, so that the list keeps the room; the help says where it is */
static void draw_plays_hint(struct rect *area)
{
    const char *hint;

    if (listening_plays_are_counted())
        return;
    if (UI_SMALL)
        hint = ui_tr(PLAYERINFO_PLAYS_NOT_COUNTED);
    else
        hint = ui_line_that_fits(area->w, ui_tr(PLAYERINFO_PLAYS_SEE_HELP),
                                 ui_tr(PLAYERINFO_PLAYS_SEE_HELP_SHORT));
    ui_text(rect_cut_bottom(area, ui_metrics.text), hint, ui_colors.text_dim,
            UI_CENTER);
}

static void listening_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header_action(&area,
                     ui_tr(UI_TIGHT_TOUCH ? PLAYERINFO_MUSIC
                                          : PLAYERINFO_LISTENING),
                     true, UI_ICON_UNDO, ID_COUNT);
    if (draw_missing(area))
        return;
    ui_key_hint(&area, ui_tr(PLAYERINFO_COUNT_AGAIN), NULL);
    draw_numbers(rect_cut_top(&area, ui_metrics.text * 3 + ui_metrics.gap));
    rect_cut_top(&area, ui_metrics.gap);
    draw_plays_hint(&area);
    listening_list.count = TOTAL_ROWS + saved.listening.most_played_count;
    listening_list.row_height = MAX(bar_row_height(), fact_row_height());
    ui_list(area, &listening_list);
}

static bool listening_event(const struct ui_event *event)
{
    /* with keys nothing here has the focus: Select counts again */
    if (event->type == UI_ACTIVATE || event->type == UI_KEY_SELECT) {
        count_listening();
        return true;
    }
    return menu_event(event) ||
           (saved.has_listening && ui_list_event(&listening_list, event));
}

static const struct ui_screen listening_screen = {
    .name = "listening", .draw = listening_draw, .event = listening_event,
};

void listening_open(void)
{
    ui_push(&listening_screen);
    if (!saved.has_listening)
        count_listening();
}
