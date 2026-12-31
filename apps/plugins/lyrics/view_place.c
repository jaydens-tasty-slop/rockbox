/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Where each line is. */
#include "view_parts.h"

/* ---- heights ---- */

int view_height(void)
{
    return UI_SUBPIXELS(view.area.h);
}

int first_of(int line)
{
    while (line > 0 && lyrics.lines[line].kind == LINE_SECOND)
        line--;
    return line;
}

int emphasis(int line)
{
    int of_current = ui_anim_value(&view.emphasis);

    line = first_of(line);
    if (view.mode == MODE_READ || !lyrics.is_timed)
        return 0;
    if (line == view.current)
        return of_current;
    return line == view.before ? EMPHASIS_FULL - of_current : 0;
}

int line_height(int line)
{
    return layout_line_height(&lyrics, line, emphasis(line));
}

int distance(int from, int to)
{
    int height = 0;

    for (int i = MIN(from, to); i < MAX(from, to); i++)
        height += line_height(i);
    return from < to ? height : -height;
}

int middle(void)
{
    return UI_SUBPIXELS(view.area.y) + view_height() * 45 / 100;
}

/* ---- where the lyrics are ---- */

int part_of(int32_t passed, int32_t whole, int scale)
{
    while (whole > INT32_MAX / 1024) {
        whole /= 2;
        passed /= 2;
    }
    return whole > 0 ? ui_clamp(passed, 0, whole) * scale / whole : scale;
}

/* 0..1000 of the line's time */
static int line_progress(int line)
{
    int next = lyrics_following(&lyrics, line);
    int32_t start = lyrics.lines[line].time;

    if (next >= lyrics.count || lyrics.lines[next].time <= start)
        return 0;
    return part_of(view.time - start, lyrics.lines[next].time - start, 1000);
}

bool is_scrolling_line(int line)
{
    return distance(line, lyrics_following(&lyrics, line)) >
           view_height() * 8 / 10;
}

/* The height within the current line that belongs in the middle: its own
 * middle, or for one too high for the view, what is being sung */
static int reading_height(int line)
{
    int height = distance(line, lyrics_following(&lyrics, line));
    int too_high = height - view_height() * 8 / 10;

    if (too_high <= 0)
        return height / 2;
    return height / 2 + too_high * (line_progress(line) - 500) / 1000;
}

int plain_height_at(int32_t time)
{
    int32_t passed = time - view.from_time;
    int song_seconds = MAX(song.length / 1000, 1);
    /* the seconds and the rest apart, for 32 bits to be enough */
    int way = view.total_height * (passed / 1000) / song_seconds +
              view.total_height * (passed % 1000) / 1000 / song_seconds;
    int height = view.from_height + way * view.speed / 100;

    return ui_clamp(height, 0, view.total_height);
}

static struct place plain_place(void)
{
    int top = UI_SUBPIXELS(view.area.y);

    if (view.total_height <= view_height())     /* it needs no scrolling */
        return (struct place){ 0, top + (view_height() -
                                         view.total_height) / 2 };
    return (struct place){ 0, middle() - plain_height_at(view.time) +
                              ui_anim_value(&view.glide) };
}

int whole_pixels(int height)
{
    return height & ~(UI_SUBPIXELS(1) - 1);
}

struct place follow_place(void)
{
    if (!lyrics.is_timed)
        return plain_place();
    int line = MAX(view.current, 0);    /* until the time is known */
    int top = middle() - reading_height(line);
    if (!ui_anim_running(&view.emphasis) && !is_scrolling_line(line))
        top = whole_pixels(top);        /* the small text is sharper there */
    return (struct place){ line, top + ui_anim_value(&view.glide) };
}

struct place place(void)
{
    struct place place = view.look;

    if (view.mode == MODE_FOLLOW)
        return follow_place();
    place.top += ui_anim_value(&view.fling);
    return place;
}

int top_of(int line)
{
    struct place from = place();

    return from.top + distance(from.line, line);
}
