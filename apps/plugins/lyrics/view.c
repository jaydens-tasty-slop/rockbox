/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "view_parts.h"

#define GLIDE_TIME      (HZ * 35 / 100)
#define FLING_TIME      (HZ * 8 / 10)
#define MOVING_RATE     30              /* ticks a second */
#define FILLING_RATE    20
#define SCROLLING_RATE  20
#define RESTING_RATE    10
#define A_JUMP          2500            /* ms between two ticks: the user went
                                         * elsewhere in the song */

struct view view;

/* ---- opening ---- */

static void restart_plain(void)
{
    view.from_time = view.from_height = 0;
}

void view_new_lyrics(void)
{
    view.speed = 100;
    restart_plain();
}

static void open_in(enum mode mode, struct rect area)
{
    int old_height = view.total_height;

    view.area = area;
    view.mode = mode;
    view.current = view.before = view.held = view.marked = -1;
    layout_prepare(&lyrics, area.w, area.h,
                   mode == MODE_FOLLOW && lyrics.is_timed);
    view.total_height = distance(0, lyrics.count);
    if (view.total_height != old_height)
        /* the same place in text of another size */
        view.from_height = view.from_height / 16 * (view.total_height / 16) /
                           MAX(old_height / 256, 1);
    ui_anim_start(&view.glide, 0, 0, 0, UI_EASE_OUT);
    ui_anim_start(&view.emphasis, EMPHASIS_FULL, EMPHASIS_FULL, 0,
                  UI_EASE_OUT);
    ui_anim_start(&view.fling, 0, 0, 0, UI_EASE_OUT);
    ui_redraw();
}

void view_open(struct rect area)
{
    open_in(MODE_FOLLOW, area);
}

void view_open_to_read(struct rect area)
{
    view.look = (struct place){ 0, UI_SUBPIXELS(area.y) };
    open_in(MODE_READ, area);
}

static void redraw_all(void)
{
    ui_redraw_rect(view.area);
}

/* ---- following ---- */

/* A quick song leaves less time than the usual glide */
static int glide_time(int line)
{
    int next = lyrics_following(&lyrics, line);

    if (next >= lyrics.count)
        return GLIDE_TIME;
    int32_t lasts = lyrics.lines[next].time - lyrics.lines[line].time;
    return MAX(MIN(GLIDE_TIME, lasts / 2 * HZ / 1000), 1);
}

/* The lines stay where they are and glide to their new places from there */
static void glide_from(int old_top, int duration)
{
    int limit = view_height();

    ui_anim_start(&view.glide, 0, 0, 0, UI_EASE_OUT);
    int off = old_top - top_of(view.current);
    ui_anim_start(&view.glide, ui_clamp(off, -limit, limit), 0, duration,
                  UI_EASE_OUT);
    redraw_all();
}

static void set_current(int line)
{
    int duration = glide_time(line);

    if (view.current < 0) {             /* the first: it is just there */
        view.current = view.before = line;
        redraw_all();
        return;
    }
    int old_top = top_of(line);
    view.before = view.current;
    view.current = line;
    /* nobody has grown or shrunk yet: `emphasis` is the new line's */
    ui_anim_start(&view.emphasis, 0, EMPHASIS_FULL, duration, UI_EASE_OUT);
    glide_from(old_top, duration);
}

bool is_filling(int line)
{
    return lyrics.lines[line].kind == LINE_SUNG && view.held < 0 &&
           (options.fill == FILL_ALL || (options.fill == FILL_WORDS &&
                                         lyrics.lines[line].word_count > 0));
}

static struct rect current_line_rect(void)
{
    struct rect r = view.area;
    int next = lyrics_following(&lyrics, view.current);

    r.y = top_of(view.current) / UI_SUBPIXELS(1);
    r.h = top_of(next) / UI_SUBPIXELS(1) + 2 - r.y;
    return rect_intersection(r, view.area);
}

static bool is_moving(void)
{
    return ui_anim_running(&view.glide) || ui_anim_running(&view.emphasis) ||
           ui_anim_running(&view.fling);
}

static void redraw_what_moves(void)
{
    bool moves = is_moving();

    /* once more when it stands still, for its last step */
    if (moves || view.was_moving)
        redraw_all();
    else if (!lyrics.is_timed) {
        if (view.is_playing && view.total_height > view_height())
            redraw_all();
    } else if (view.current >= 0 && view.is_playing) {
        if (view.mode == MODE_FOLLOW && is_scrolling_line(view.current))
            redraw_all();
        else if (is_filling(view.current) ||
                 lyrics.lines[view.current].kind == LINE_BREAK)
            ui_redraw_rect(current_line_rect());
    }
    view.was_moving = moves;
}

void view_set_time(int32_t time, bool is_playing)
{
    bool jumped = abs(time - view.time) > A_JUMP;

    view.time = time;
    view.is_playing = is_playing;
    if (lyrics.count == 0)
        return;
    if (jumped && !lyrics.is_timed) {
        restart_plain();
        redraw_all();
    }
    if (lyrics.is_timed && view.mode != MODE_READ) {
        int line = view.held >= 0 ? view.held : lyrics_line_at(&lyrics, time);
        if (line >= 0 && line != view.current)
            set_current(line);
    }
    redraw_what_moves();
}

int view_tick_rate(void)
{
    if (is_moving() || view.was_moving)
        return MOVING_RATE;
    if (!view.is_playing || lyrics.count == 0 || view.mode == MODE_READ)
        return RESTING_RATE;
    if (!lyrics.is_timed)
        return SCROLLING_RATE;
    if (view.current >= 0 && is_filling(view.current))
        return FILLING_RATE;
    return RESTING_RATE;
}

int view_current_line(void)
{
    return view.current;
}

void view_hold_line(int line)
{
    view.held = line;
}

int view_speed(void)
{
    return view.speed;
}

static void plain_goes_on_from(int height)
{
    view.from_height = ui_clamp(height, 0, view.total_height);
    view.from_time = view.time;
}

void view_set_speed(int percent)
{
    plain_goes_on_from(plain_height_at(view.time));
    view.speed = percent;
}

/* ---- looking around ---- */

bool view_is_looking(void)
{
    return view.mode == MODE_LOOK;
}

static void stop_fling(void)
{
    view.look = place();
    ui_anim_start(&view.fling, 0, 0, 0, UI_EASE_OUT);
}

static void start_looking(void)
{
    if (view.mode != MODE_FOLLOW) {
        stop_fling();
        return;
    }
    view.look = follow_place();
    ui_anim_start(&view.fling, 0, 0, 0, UI_EASE_OUT);
    ui_anim_start(&view.glide, 0, 0, 0, UI_EASE_OUT);
    view.mode = MODE_LOOK;
    ui_redraw();                /* the screen shows the way back too */
}

/* How far down the text may be moved, and up: while reading it fills the
 * screen, else any line can be brought to the middle */
static int keep_in_reach(int amount)
{
    bool is_reading = view.mode == MODE_READ;
    int first = is_reading ? UI_SUBPIXELS(view.area.y) : middle();
    int last = is_reading ? UI_SUBPIXELS(rect_bottom(view.area)) : middle();
    int most_down = first - top_of(0);
    int most_up = last - top_of(lyrics.count);

    if (is_reading && view.total_height <= view_height())
        return 0;
    return ui_clamp(amount, MIN(most_up, 0), MAX(most_down, 0));
}

/* true: it was text without times, which goes on from its new place */
static bool scrolls_plain(int amount, int duration)
{
    int before = plain_height_at(view.time);

    if (view.mode != MODE_FOLLOW || lyrics.is_timed)
        return false;
    plain_goes_on_from(before - amount);
    ui_anim_start(&view.glide, plain_height_at(view.time) - before, 0,
                  duration, UI_EASE_OUT);
    redraw_all();
    return true;
}

void view_scroll(int pixels)
{
    int amount = -UI_SUBPIXELS(pixels);

    if (lyrics.count == 0 || scrolls_plain(amount, 0))
        return;
    start_looking();
    view.look.top += keep_in_reach(amount);
    redraw_all();
}

void view_scroll_rows(int rows)
{
    int amount = -rows * UI_SUBPIXELS(ui_metrics.text);
    int still_to_go = view.fling.to - ui_anim_value(&view.fling);

    if (lyrics.count == 0 || scrolls_plain(amount, GLIDE_TIME))
        return;
    start_looking();
    ui_anim_start(&view.fling, 0, keep_in_reach(amount + still_to_go),
                  GLIDE_TIME, UI_EASE_OUT);
}

void view_fling(int velocity)
{
    int amount = UI_SUBPIXELS(velocity) / 3;

    if (view.mode == MODE_FOLLOW || lyrics.count == 0)
        return;
    stop_fling();
    ui_anim_start(&view.fling, 0, whole_pixels(keep_in_reach(amount)),
                  FLING_TIME,
                  UI_EASE_OUT);
}

void view_mark_next(int step)
{
    int from = view.marked >= 0 ? view.marked : view.current;
    int line = lyrics_next_sung(&lyrics, from, step);

    start_looking();
    view.marked = line >= 0 ? line : from;
    /* bring it to the middle */
    int off = middle() - line_height(view.marked) / 2 - top_of(view.marked);
    ui_anim_start(&view.fling, 0, whole_pixels(off), GLIDE_TIME / 2,
                  UI_EASE_OUT);
    ui_redraw();                /* the hint has its time */
}

void view_point_out(int line)
{
    view.marked = line;
    redraw_all();
}

int view_marked_line(void)
{
    return view.marked;
}

int view_line_at_height(int y)
{
    struct place at = place();

    if (!lyrics.is_timed || !rect_contains(view.area, view.area.x, y))
        return -1;
    at.top += distance(at.line, 0);
    for (int i = 0; i < lyrics.count; i++) {
        at.top += line_height(i);
        if (at.top > UI_SUBPIXELS(y)) {
            i = first_of(i);
            return lyrics.lines[i].kind == LINE_SUNG ? i : -1;
        }
    }
    return -1;
}

void view_return(void)
{
    if (view.mode != MODE_LOOK)
        return;
    int old_top = top_of(view.current);
    view.mode = MODE_FOLLOW;
    view.marked = -1;
    glide_from(old_top, GLIDE_TIME);
    ui_redraw();
}
