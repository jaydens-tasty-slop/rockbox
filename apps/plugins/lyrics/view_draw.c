/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "view_parts.h"
#include "text_row.h"

/* The way of the letters decides where a line's colour comes from. Hebrew,
 * Arabic and their neighbours are in these blocks. */
static bool is_right_to_left(const char *text)
{
    const unsigned char *at = (const unsigned char *)text;
    ucschar_t character;

    while (*at) {
        at = rb->utf8decode(at, &character);
        if ((character >= 0x0590 && character < 0x0900) ||
            (character >= 0xFB1D && character < 0xFDFE) ||
            (character >= 0xFE70 && character < 0xFEFF))
            return true;
        if (character >= 'A' && character != 0xD7 && character != 0xF7)
            return false;
    }
    return false;
}

/* A word as it is broken over rows: how much of it is in this one, before
 * it, and in all (pixels) */
static int filled_part(const char *text, struct lyric_word word, int word_end,
                       const struct row *row, int permille)
{
    int start = MAX(word.start, row->start);
    int end = MIN(word_end, row->start + row->length);

    if (start >= end)
        return 0;
    int before = layout_text_width(text + word.start, start - word.start);
    int here = layout_text_width(text + start, end - start);
    int all = layout_text_width(text + word.start, word_end - word.start);
    return ui_clamp(all * permille / 1000 - before, 0, here);
}

/* The part of the row that is sung, in pixels at full size */
static int filled_width(int line, const struct row *row)
{
    const struct lyric_line *this_line = &lyrics.lines[line];
    static const struct lyric_word whole_line = { 0, 0 };
    bool has_words = this_line->word_count > 0;
    const struct lyric_word *words = has_words
        ? lyrics_words(&lyrics, this_line) : &whole_line;
    int count = has_words ? this_line->word_count : 1;
    int32_t time = view.time - this_line->time;
    int filled = 0;

    for (int i = 0; i < count && words[i].time <= time; i++) {
        int32_t end = has_words ? lyrics_word_end(&lyrics, line, i)
            : lyrics.lines[MIN(lyrics_following(&lyrics, line),
                               lyrics.count - 1)].time - this_line->time;
        int permille = part_of(time - words[i].time, end - words[i].time,
                               1000);
        filled += filled_part(lyrics_text(&lyrics, this_line), words[i],
                              i + 1 < count ? words[i + 1].start
                                            : this_line->length,
                              row, permille);
    }
    return filled;
}

/* Text fades out where there is more of it. Over how many pixels? */
static void find_fades(void)
{
    int zone = ui_metrics.text * 3 / 2;
    int above = view.area.y - top_of(0) / UI_SUBPIXELS(1);
    int below = top_of(lyrics.count) / UI_SUBPIXELS(1) -
                rect_bottom(view.area);

    view.fade_above = ui_clamp(above, 0, zone);
    view.fade_below = ui_clamp(below, 0, zone);
}

static struct row_look line_look(int line)
{
    int percent = emphasis(line) * 100 / EMPHASIS_FULL;
    ui_color bright = ui_colors.text;
    struct row_look look = {
        .background = ui_colors.background,
        .fade_above = view.fade_above, .fade_below = view.fade_below,
    };

    if (view.mode == MODE_READ || !lyrics.is_timed) {
        look.text = ui_colors.text;
        return look;
    }
    if (is_filling(line))               /* leave room for the colour */
        bright = ui_mix(ui_colors.text_dim, ui_colors.text, 60);
    look.text = ui_mix(ui_colors.text_dim, bright, percent);
    look.filled = ui_mix(ui_colors.text_dim, ui_colors.accent, percent);
    look.from_right = is_right_to_left(lyrics_text(&lyrics,
                                                   &lyrics.lines[line]));
    if (line == view.marked)
        look.text = ui_colors.accent;
    return look;
}

static int aligned(int width)
{
    int room = view.area.w - width;

    return view.area.x + (options.align == UI_LEFT ? 0
                          : options.align == UI_RIGHT ? room : room / 2);
}

static void draw_text_line(int line, int top)
{
    int scale = layout_scale(&lyrics, line, emphasis(line));
    int row_height = layout_row_height(scale);
    struct row_look look = line_look(line);
    bool fills = emphasis(line) > 0 && is_filling(line);
    struct row row = { 0, 0, 0 };

    for (; layout_next_row(&lyrics, line, &row); top += row_height) {
        if (top > UI_SUBPIXELS(rect_bottom(view.area)))
            return;
        if (fills)
            look.filled_width = filled_width(line, &row) * scale / FULL_SIZE;
        text_row_draw(view.area, aligned(row.width * scale / FULL_SIZE), top,
                      lyrics_text(&lyrics, &lyrics.lines[line]) + row.start,
                      row.length, row.width, scale, &look);
    }
}

/* A ring that empties and the time left, until the singing goes on */
static void draw_break(int line, int top)
{
    int next = lyrics_next_sung(&lyrics, line, 1);
    int size = ui_metrics.text;
    char text[12];

    if (line != view.current || view.mode == MODE_READ || next < 0)
        return;
    int32_t end = lyrics.lines[next].time, start = lyrics.lines[line].time;
    int32_t left = ui_clamp(end - view.time, 0, end - start);
    ui_format_seconds(text, sizeof(text), (left + 999) / 1000);
    int width = size + ui_metrics.gap + ui_text_width(text);
    struct rect r = { aligned(width), top / UI_SUBPIXELS(1), width + 1, size };
    int fade = emphasis(line) * 100 / EMPHASIS_FULL;
    ui_color color = ui_mix(ui_colors.background, ui_colors.text_dim, fade);
    struct rect ring = rect_cut_left(&r, size);
    int radius = size / 2 - 1;

    ui_ring(rect_mid_x(ring), rect_mid_y(ring), radius, 2,
            ui_mix(ui_colors.background, ui_colors.outline, fade));
    if (left > 0)
        ui_arc(rect_mid_x(ring), rect_mid_y(ring), radius, 2,
               360 - part_of(left, end - start, 360), 360,
               ui_mix(ui_colors.background, ui_colors.accent, fade));
    rect_cut_left(&r, ui_metrics.gap);
    ui_text(r, text, color, UI_LEFT);
}

static void draw_line(int line, int top)
{
    if (lyrics.lines[line].kind == LINE_BREAK)
        draw_break(line, top);
    else
        draw_text_line(line, top);
}

void view_draw(void)
{
    struct place at = place();
    struct rect previous = ui_clip(view.area);
    int bottom = UI_SUBPIXELS(rect_bottom(view.area));

    if (lyrics.count > 0) {
        find_fades();
        while (at.line > 0 && at.top > UI_SUBPIXELS(view.area.y))
            at.top -= line_height(--at.line);
        for (; at.line < lyrics.count && at.top < bottom; at.line++) {
            draw_line(at.line, at.top);
            at.top += line_height(at.line);
        }
    }
    ui_clip_restore(previous);
}
