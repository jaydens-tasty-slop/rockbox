/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A-B repeat: the song, the part that is repeated, and its two marks. */
#include "pitch.h"
#include "loop.h"
#include "rows.h"

enum {
    ID_SET_A = 1, ID_SET_B, ID_CLEAR,
    ID_BACK, ID_PLAY, ID_ON,
};

#define TIME_TEXT  16
#define SMALLEST_DIGITS 32              /* px, with the space around them */
#define SHOW_HZ    10
#define SKIP       5000                 /* ms */
#define MOVE_SMALL 100                  /* ms a press of Up or Down */
#define MOVE_LARGE 1000                 /* and once it is held */
#define HELD_REPEAT 6
#define GRAB_WIDTH (UI_SMALL ? 8 : 22)  /* px from a mark to the finger */

static struct song song;                /* read once for each frame */

/* What the finger holds on the bar: a mark or, with -1, the position */
static struct { bool is_on; int mark; int position; } drag;

/* ---- times ---- */

static void format_position(char *text, int time)
{
    int tenths = MAX(time, 0) / 100;
    int length = rb->strlen(ui_format_seconds(text, TIME_TEXT, tenths / 10));

    rb->snprintf(text + length, TIME_TEXT - length, ".%d", tenths % 10);
    ui_number_signs(text);
}

static int shown_position(void)
{
    return drag.is_on && drag.mark < 0 ? drag.position : song.position;
}

/* ---- layout ---- */

struct layout { struct rect card, title, digits, bar, marks; };

static struct layout lay_out(void)
{
    struct layout layout;
    struct rect area = ui_screen_area();

    rect_cut_top(&area, ui_metrics.header);
    if (!ui_has_few_lines())
        ui_cut_key_hint(&area);
    rect_cut_bottom(&area, (UI_TOUCH ? 2 : 3) * ui_metrics.gap +
                           2 * ui_metrics.button);
    layout.card = area;
    area = rect_inset(area, ui_metrics.gap, UI_SMALL ? 3 : ui_metrics.gap);
    /* a large font: where the song is counts for more than its name */
    bool is_tight = (UI_TIGHT || ui_has_large_font()) &&
                    area.h < ui_metrics.text * 13 / 4 + 34 + SMALLEST_DIGITS;
    layout.title = rect_cut_top(&area, is_tight ? 0 : ui_metrics.text);
    /* with few lines the bar alone shows the marks */
    layout.marks = rect_cut_bottom(&area, ui_has_few_lines() ? 0
                                          : UI_SMALL || is_tight
                                          ? ui_metrics.text
                                          : ui_metrics.text * 9 / 4);
    layout.bar = rect_cut_bottom(&area, UI_SMALL ? 14 : is_tight ? 20 : 34);
    layout.digits = rect_inset(area, 0, UI_SMALL || is_tight ? 3 : 8);
    return layout;
}

static int bar_x(struct rect bar, int position)
{
    return bar.x + (long long)bar.w * position / MAX(song.length, 1);
}

static int bar_position(struct rect bar, int x)
{
    int along = ui_clamp(x - bar.x, 0, bar.w);

    return (long long)song.length * along / bar.w;
}

/* ---- drawing ---- */

static void draw_mark(struct rect bar, enum mark mark)
{
    int width = UI_SMALL ? 1 : 2, x;

    if (loop_mark(mark) == NO_MARK)
        return;
    x = bar_x(bar, loop_mark(mark));
    ui_fill((struct rect){ x - width / 2, bar.y, width, bar.h },
            ui_colors.accent);
}

static void draw_bar(struct rect bar)
{
    int height = UI_SMALL ? 3 : 6;
    struct rect track = rect_centered(bar, bar.w, height), part = track;

    ui_fill_round(track, height / 2, ui_colors.outline);
    if (loop_is_on()) {
        int end = loop_mark(MARK_B) != NO_MARK ? loop_mark(MARK_B)
                                               : song.length;
        part.x = bar_x(bar, loop_mark(MARK_A));
        part.w = MAX(bar_x(bar, end) - part.x, 1);
        ui_fill(part, ui_mix(ui_colors.outline, ui_colors.accent, 60));
    }
    draw_mark(bar, MARK_A);
    draw_mark(bar, MARK_B);
    ui_circle(bar_x(bar, shown_position()), rect_mid_y(bar),
              UI_SMALL ? 3 : 7, ui_colors.text);
}

static void draw_mark_time(struct rect r, enum mark mark, enum ui_align align)
{
    char text[TIME_TEXT + 12], time[TIME_TEXT];
    const char *shown = ui_tr(PITCH_END);

    if (loop_mark(mark) != NO_MARK) {
        format_position(time, loop_mark(mark));
        shown = time;
    }
    rb->snprintf(text, sizeof(text), "%c %s", mark == MARK_A ? 'A' : 'B',
                 shown);
    ui_text(r, text, ui_colors.accent, align);
}

static void draw_marks(struct rect r)
{
    if (ui_has_few_lines())
        return;
    if (!loop_is_on()) {
        ui_text_wrapped(r, ui_tr(r.h < 2 * ui_metrics.text
                                 ? PITCH_SET_A_THEN_B
                                 : PITCH_SET_A_THEN_B_LONG),
                        ui_colors.text_dim, UI_CENTER);
        return;
    }
    r = rect_cut_top(&r, ui_metrics.text);
    bool mirrored = ui_mirror_pause();  /* as on the bar */
    draw_mark_time(r, MARK_A, UI_LEFT);
    draw_mark_time(r, MARK_B, UI_RIGHT);
    ui_mirror_resume(mirrored);
}

static void draw_song(void)
{
    struct layout layout = lay_out();
    char position[TIME_TEXT];

    ui_card(layout.card, 0);
    if (layout.title.h > 0)
        ui_text(layout.title, song.title, ui_colors.text_dim, UI_CENTER);
    format_position(position, shown_position());
    int height = ui_digits_fit(layout.digits.w, layout.digits.h,
                               song.length >= UI_AN_HOUR * 1000
                                   ? "0:00:00.0" : "00:00.0");
    ui_digits(rect_centered(layout.digits, layout.digits.w, height), position,
              ui_colors.text, UI_CENTER);
    draw_bar(layout.bar);
    draw_marks(layout.marks);
}

static void draw_buttons(struct rect *area)
{
    struct rect play = ui_cut_buttons(area);
    rect_cut_bottom(area, ui_metrics.gap);
    struct rect marks = ui_cut_buttons(area);
    int gap = ui_metrics.gap;

    /* the next thing to do stands out */
    bool has_a = loop_mark(MARK_A) != NO_MARK;
    bool has_b = loop_mark(MARK_B) != NO_MARK;
    int room = rect_column(marks, 0, 3, gap).w - 2 * gap;
    ui_button(rect_column(marks, 0, 3, gap),
              ui_line_that_fits(room, ui_tr(PITCH_SET_A), "A"),
              has_a ? UI_SECONDARY : UI_PRIMARY, ID_SET_A);
    ui_button(rect_column(marks, 1, 3, gap),
              ui_line_that_fits(room, ui_tr(PITCH_SET_B), "B"),
              has_a && !has_b ? UI_PRIMARY : UI_SECONDARY, ID_SET_B);
    ui_button(rect_column(marks, 2, 3, gap),
              ui_line_that_fits(room, ui_tr(PITCH_CLEAR), "x"), UI_SECONDARY,
              ID_CLEAR);
    bool mirrored = ui_mirror_pause();  /* back is at the left, as on the bar */
    ui_button(rect_column(play, 0, 3, gap), "-5 s", UI_SECONDARY, ID_BACK);
    ui_icon_button(rect_column(play, 1, 3, gap),
                   song.is_paused ? UI_ICON_PLAY : UI_ICON_PAUSE,
                   UI_SECONDARY, ID_PLAY);
    ui_button(rect_column(play, 2, 3, gap), "+5 s", UI_SECONDARY, ID_ON);
    ui_mirror_resume(mirrored);
}

static const char *select_hint(void)
{
    enum mark mark = ui_focus() == ID_SET_A ? MARK_A : MARK_B;

    if (ui_focus() == ID_CLEAR)
        return ui_tr(PITCH_CLEAR);
    if (ui_focus() > ID_CLEAR)
        return ui_tr(ui_focus() == ID_PLAY ? PITCH_PLAY_PAUSE : PITCH_SKIP);
    return loop_mark(mark) == NO_MARK ? ui_tr(PITCH_MARK)
           : ui_hint_that_fits(ui_tr(PITCH_MARK_OR_MOVE),
                               ui_tr(PITCH_SET_OR_MOVE));
}

static void draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(PITCH_A_B_REPEAT), true);
    if (!song.is_there) {
        ui_message(area, UI_ICON_NOTE, ui_tr(PITCH_NO_SONG),
                   ui_tr(PITCH_NO_SONG_DETAIL));
        return;
    }
    ui_key_hint_if_room(&area, select_hint());
    rect_cut_bottom(&area, UI_TOUCH ? 0 : ui_metrics.gap);
    draw_buttons(&area);
    draw_song();
}

/* ---- the song goes on ---- */

static void tick(void)
{
    struct song before = song;

    song_read(&song);
    if (song.is_there != before.is_there || song.id != before.id ||
        song.is_paused != before.is_paused)
        ui_redraw();
    else if (song.position != before.position)
        ui_redraw_rect(lay_out().card);
}

static void enter(void)
{
    drag.is_on = false;
    song_read(&song);
}

/* ---- events ---- */

static void skip(int distance)
{
    song_seek(ui_clamp(song.position + distance, 0, song.length - 1));
}

static void activate(int target)
{
    song_read(&song);                   /* where it is at this moment */
    switch (target) {
    case ID_SET_A:
        loop_mark_now(MARK_A, &song);
        break;
    case ID_SET_B:
        loop_mark_now(MARK_B, &song);
        break;
    case ID_CLEAR:
        loop_clear();
        break;
    case ID_BACK:
        skip(-SKIP);
        break;
    case ID_PLAY:
        song_pause(!song.is_paused);
        song.is_paused = !song.is_paused;
        break;
    case ID_ON:
        skip(SKIP);
        break;
    }
    loop_changed();
}

/* Up and Down on Set A or Set B move a mark that is there */
static bool move_mark(const struct ui_event *event)
{
    int size = event->repeat > HELD_REPEAT ? MOVE_LARGE : MOVE_SMALL;
    enum mark mark = ui_focus() == ID_SET_A ? MARK_A : MARK_B;

    if (event->type != UI_KEY_UP && event->type != UI_KEY_DOWN)
        return false;
    if (ui_focus() > ID_SET_B || loop_mark(mark) == NO_MARK)
        return false;
    loop_set(mark, loop_mark(mark) + (event->type == UI_KEY_UP ? size : -size),
             &song);
    return true;
}

static int mark_at(struct rect bar, int x)
{
    int nearest = -1, distance = GRAB_WIDTH;

    for (int mark = MARK_A; mark < MARK_COUNT; mark++) {
        int away = abs(bar_x(bar, loop_mark(mark)) - x);
        if (loop_mark(mark) != NO_MARK && away < distance) {
            nearest = mark;
            distance = away;
        }
    }
    return nearest;
}

static struct rect bar_grip(void)
{
    struct rect bar = lay_out().bar;

    return rect_inset(bar, -ui_metrics.margin * 2, -ui_metrics.gap);
}

static bool owns_drag(int x, int y)
{
    return song.is_there && rect_contains(bar_grip(), x, y);
}

static bool drag_bar(const struct ui_event *event)
{
    struct rect bar = lay_out().bar;

    if (!owns_drag(event->start_x, event->start_y))
        return false;
    if (event->type == UI_TOUCH_DOWN) {
        drag.mark = mark_at(bar, event->x);
        return false;
    }
    drag.position = bar_position(bar, event->x);
    drag.is_on = event->type == UI_TOUCH_DRAG;
    if (drag.mark >= 0 && event->type != UI_TOUCH_TAP)
        loop_set(drag.mark, drag.position, &song);
    else if (!drag.is_on) {
        song_seek(drag.position);
        song.position = drag.position;
    }
    return true;
}

static bool event(const struct ui_event *event)
{
    const struct key_row rows[] = {
        { ID_SET_A, ID_SET_A }, { ID_BACK, ui_mirrored ? ID_ON : ID_BACK },
    };

    switch (event->type) {
    case UI_ACTIVATE:
        activate(event->target);
        return true;
    case UI_KEY_MENU:
        pitch_menu(NULL, 0);
        return true;
    case UI_TOUCH_DOWN:
    case UI_TOUCH_DRAG:
    case UI_TOUCH_UP:
    case UI_TOUCH_TAP:
        return drag_bar(event);
    default:
        return move_mark(event) || rows_event(rows, ARRAYLEN(rows), event);
    }
}

const struct ui_screen loop_screen = {
    .name = "loop", .enter = enter, .draw = draw, .event = event,
    .owns_drag = owns_drag, .tick = tick, .tick_hz = SHOW_HZ,
};
