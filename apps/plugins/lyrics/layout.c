/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "layout.h"
#include "options.h"

#define MAX_ROW_BYTES   240
#define FIRST_CJK       0x2E80          /* scripts written without spaces */
#define MAX_ROWS        255
#define WIDTH_STEPS     64              /* lyric_line.narrower counts these */

/* The small size and the large one, for each text size the user can choose */
static const struct { short small, large; } sizes[] = {
    { 256, 320 }, { 256, 400 }, { 320, 512 },
};
/* Text without times has one size */
static const short plain_sizes[] = { 256, 320, 400 };

/* A line's large size, when that would take up most of the view: this much
 * of the way from small to large */
static const short emphasis_of_size[] = { 256, 128, 0 };
#define SMALLEST ((int)ARRAYLEN(emphasis_of_size) - 1)

static int view_width;                  /* pixels */
static bool has_sizes;

int layout_scale(const struct lyrics *lyrics, int line, int emphasis)
{
    int small = sizes[options.text_size].small;
    int large = sizes[options.text_size].large;

    if (!has_sizes)
        return plain_sizes[options.text_size];
    if (lyrics->lines[line].kind == LINE_SECOND)
        return small;
    emphasis = emphasis * emphasis_of_size[lyrics->lines[line].size] / 256;
    return small + (large - small) * emphasis / EMPHASIS_FULL;
}

int layout_row_height(int scale)
{
    return UI_SUBPIXELS(ui_metrics.text) * scale / FULL_SIZE;
}

int layout_line_height(const struct lyrics *lyrics, int line, int emphasis)
{
    const struct lyric_line *this_line = &lyrics->lines[line];
    int row_height = layout_row_height(layout_scale(lyrics, line, emphasis));
    /* in whole pixels: text at its own size is sharpest there */
    int gap = UI_SUBPIXELS(ui_metrics.text * (has_sizes ? 5 : 2) / 8);

    switch (this_line->kind) {
    case LINE_BLANK:
        return UI_SUBPIXELS(ui_metrics.text / 2);
    case LINE_BREAK:                    /* it opens while it is on */
        return gap + row_height * emphasis / EMPHASIS_FULL;
    default:
        break;
    }
    if (line + 1 < lyrics->count && this_line[1].kind == LINE_SECOND)
        gap = UI_SUBPIXELS(ui_metrics.text / 5);
    return this_line->rows * row_height + gap;
}

/* ---- breaking ---- */

/* The font takes long to answer, and a line is measured several times */
#define KNOWN_WIDTHS 256
static struct {
    ucschar_t characters[KNOWN_WIDTHS]; /* 0: none here */
    uint8_t widths[KNOWN_WIDTHS];
} known;

static int measure_character(ucschar_t character)
{
    if (rb->is_diacritic(character, NULL))
        return 0;
    return rb->font_get_width(rb->font_get(FONT_UI), character);
}

static int character_width(ucschar_t character)
{
    unsigned place = character % KNOWN_WIDTHS;

    if (character == 0 || known.characters[place] != character) {
        int width = measure_character(character);

        if (width > UINT8_MAX)
            return width;
        known.characters[place] = character;
        known.widths[place] = width;
    }
    return known.widths[place];
}

int layout_text_width(const char *text, int length)
{
    const unsigned char *at = (const unsigned char *)text;
    const unsigned char *end = at + length;
    int width = 0;

    while (at < end) {
        ucschar_t character;
        at = rb->utf8decode(at, &character);
        width += character_width(character);
    }
    return width;
}

/* These don't start a row */
static bool is_closing(ucschar_t character)
{
    static const uint16_t closing[] = {
        0x3001, 0x3002, 0x300D, 0x300F, 0x30FC, 0xFF01, 0xFF09, 0xFF0C,
        0xFF0E, 0xFF1A, 0xFF1B, 0xFF1F,
    };

    for (unsigned i = 0; i < ARRAYLEN(closing); i++)
        if (character == closing[i])
            return true;
    return false;
}

static bool can_break_between(ucschar_t before, ucschar_t after)
{
    if (before == ' ' || before == '-')
        return true;
    return (before >= FIRST_CJK || after >= FIRST_CJK) && after != ' ' &&
           !is_closing(after);
}

/* As much of the text as fits in `width`. Returns where the next row
 * starts. */
static const char *break_row(const char *text, int width, struct row *row)
{
    const char *at = text, *break_at = NULL;
    ucschar_t character = 0, before = 0;
    int used = 0, break_width = 0;

    while (*at && at - text < MAX_ROW_BYTES) {
        const char *next = (const char *)rb->utf8decode(
            (const unsigned char *)at, &character);
        if (at > text && can_break_between(before, character)) {
            break_at = at;
            break_width = used;
        }
        int advance = character_width(character);
        if (used + advance > width && at > text && character != ' ')
            break;
        used += advance;
        before = character;
        at = next;
    }
    if (*at && break_at) {
        at = break_at;
        used = break_width;
    }
    row->length = at - text;
    row->width = used;
    return at;
}

static void drop_last_spaces(const char *text, struct row *row)
{
    while (row->length > 0 && text[row->length - 1] == ' ') {
        row->length--;
        row->width -= character_width(' ');
    }
}

static int row_width(const struct lyric_line *line)
{
    return view_width * (WIDTH_STEPS - line->narrower) / WIDTH_STEPS;
}

bool layout_next_row(const struct lyrics *lyrics, int line, struct row *row)
{
    const struct lyric_line *this_line = &lyrics->lines[line];
    const char *text = lyrics_text(lyrics, this_line);
    int scale = layout_scale(lyrics, line, EMPHASIS_FULL);
    int start = row->start + row->length;

    if (this_line->kind != LINE_SUNG && this_line->kind != LINE_SECOND)
        return false;
    while (text[start] == ' ')
        start++;
    if (start >= this_line->length)
        return false;
    row->start = start;
    break_row(text + start, row_width(this_line) * FULL_SIZE / scale, row);
    drop_last_spaces(text + start, row);
    return true;
}

static int count_rows(const struct lyrics *lyrics, int line)
{
    struct row row = { 0, 0, 0 };
    int count = 0;

    while (count < MAX_ROWS && layout_next_row(lyrics, line, &row))
        count++;
    return count;
}

/* No row with a single word at the end: the rows get as narrow as they can
 * without becoming more */
static void balance_rows(const struct lyrics *lyrics, int line)
{
    struct lyric_line *this_line = &lyrics->lines[line];
    int step = WIDTH_STEPS / 4;

    if (this_line->rows < 2)
        return;
    for (; step > 0; step /= 2) {
        this_line->narrower += step;
        if (count_rows(lyrics, line) != this_line->rows)
            this_line->narrower -= step;
    }
}

/* The largest size at which the line leaves room for others */
static void fit_line(struct lyrics *lyrics, int line, int height)
{
    struct lyric_line *this_line = &lyrics->lines[line];
    int limit = UI_SUBPIXELS(height) * 45 / 100;

    for (this_line->size = 0; ; this_line->size++) {
        int row_height = layout_row_height(
            layout_scale(lyrics, line, EMPHASIS_FULL));
        this_line->rows = count_rows(lyrics, line);
        if (this_line->size == SMALLEST ||
            this_line->rows * row_height <= limit)
            return;
    }
}

void layout_prepare(struct lyrics *lyrics, int width, int height,
                    bool lines_have_sizes)
{
    has_sizes = lines_have_sizes;
    view_width = width;
    rb->memset(&known, 0, sizeof(known));       /* the font may be another */
    for (int i = 0; i < lyrics->count; i++) {
        rb->yield();
        lyrics->lines[i].narrower = 0;
        if (has_sizes)
            fit_line(lyrics, i, height);
        else
            lyrics->lines[i].rows = count_rows(lyrics, i);
        balance_rows(lyrics, i);
    }
}
