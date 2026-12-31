/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "page_row.h"
#include "notes.h"
#include "page.h"
#include "wrap.h"

#define TICKED_FULLY 256

static int page_width;

void row_use_page_width(int width)
{
    page_width = width;
}

/* ---- sizes ---- */

static int line_height(void)
{
    return ui_metrics.text + ui_metrics.text / 8;
}

static int box_size(void)
{
    return UI_SMALL ? MIN(ui_metrics.text, 11) : ui_metrics.icon;
}

/* An item within an item stands further right, but never far */
static int indent_width(int columns)
{
    return MIN(columns * ui_metrics.text / 3, page_width / 3);
}

static int handle_width(void)
{
    return UI_TOUCH ? ui_metrics.icon + ui_metrics.gap : 0;
}

/* Where the words are in a row of the page's width */
static struct rect words_area(struct rect r, enum line_kind kind, int indent)
{
    r = rect_inset(r, UI_SMALL ? 3 : ui_metrics.gap, 0);
    if (kind == LINE_ITEM) {
        rect_cut_left(&r, indent_width(indent) + box_size() + ui_metrics.gap);
        rect_cut_right(&r, handle_width());
    }
    return r;
}

int row_measure(const struct document *document, const struct line *line)
{
    struct rect page = { 0, 0, page_width, 1 };

    return wrap_count(document->text + line->words, line->end - line->words,
                      words_area(page, line->kind, line->indent).w);
}

int row_height(const struct row *row)
{
    int lines = row->lines * line_height();

    switch (row->type) {
    case ROW_BLANK:
        return ui_metrics.text / 2;
    case ROW_TEXT:
        return lines + (UI_SMALL ? 2 : ui_metrics.gap);
    case ROW_HEADING:
        return lines + 2 * ui_metrics.gap;
    default:
        return MAX(lines + ui_metrics.gap, ui_metrics.row);
    }
}

struct rect row_handle(struct rect r, const struct row *row)
{
    struct rect none = { 0, 0, 0, 0 };

    if (!UI_TOUCH || row->type != ROW_ITEM || !page_can_move())
        return none;
    return rect_cut_right(&r, handle_width() + ui_metrics.gap);
}

/* ---- words ---- */

/* As text that can be drawn: `room` with the 0 at its end */
static void copy_words(char *line, int room, const char *text, int length)
{
    length = MIN(length, room - 1);
    for (int i = 0; i < length; i++)
        line[i] = (unsigned char)text[i] < ' ' ? ' ' : text[i];
    line[length] = '\0';
}

#if UI_SPEECH
/* To its full stop, with that */
static int sentence_length(const char *text, int length)
{
    for (int i = 0; i + 1 < length; i++)
        if ((text[i] == '.' || text[i] == '!' || text[i] == '?') &&
            text[i + 1] == ' ')
            return i + 1;
    return length;
}
#endif

/* Said by the sentence, not by the line: a break may be in the middle of
 * "you won" */
static bool are_words_read(struct rect r, const char *words, int length)
{
#if UI_SPEECH
    char text[128];

    if (ui_is_read()) {
        for (int i = 0, part; i < length; i += part) {
            part = MIN(sentence_length(words + i, length - i),
                       (int)sizeof(text) - 1);
            copy_words(text, sizeof(text), words + i, part);
            ui_spoken(r, text);
        }
        return true;
    }
#endif
    return false;
}

/* The line through what is done, drawn from where the line begins */
static void strike_through(struct rect r, const char *line, int ticked,
                           ui_color color)
{
    int thickness = UI_SMALL ? 1 : 2;
    int width = MIN(ui_text_width(line), r.w) * ticked / TICKED_FULLY;
    struct rect done = rect_cut_left(&r, width);

    ui_fill((struct rect){ done.x, rect_mid_y(r), done.w, thickness }, color);
}

static void draw_words(struct rect r, const struct line *line, ui_color color,
                       int ticked)
{
    static char text[SCREEN_LINE + 1];
    const char *words = note.document.text + line->words;
    int length = line->end - line->words, i = 0;

    if (are_words_read((struct rect){ r.x, r.y, r.w, ui_metrics.text },
                       words, length))
        return;
    while (i < length) {
        int part = wrap_length(words + i, length - i, r.w);
        struct rect strip = { r.x, r.y, r.w, ui_metrics.text };
        if (ui_visible(strip)) {
            copy_words(text, sizeof(text), words + i, part);
            ui_text(strip, text, color, UI_LEFT);
            if (ticked)
                strike_through(strip, text, ticked, color);
        }
        i = wrap_skip_spaces(words, length, i + part);
        r.y += line_height();
    }
}

/* ---- items ---- */

static void draw_box(struct rect r, int ticked)
{
    int radius = r.w / 4, thickness = UI_SMALL ? 1 : 2;
    int filled = r.w * ticked / TICKED_FULLY;

    ui_outline_round(r, radius, thickness,
                     ui_mix(ui_colors.text_dim, ui_colors.positive,
                            ticked * 100 / TICKED_FULLY));
    if (!ticked)
        return;
    ui_fill_round(rect_centered(r, filled, filled), radius,
                  ui_colors.positive);
    if (ticked > TICKED_FULLY / 2)
        ui_icon(rect_inset(r, r.w / 8, r.h / 8), UI_ICON_CHECK,
                ui_colors.on_accent);
}

static void draw_handle(struct rect r)
{
    int width = ui_metrics.icon * 2 / 3, spacing = ui_metrics.icon / 4;
    struct rect lines = r;
    int x;

    if (rect_is_empty(r))
        return;
    rect_cut_right(&lines, ui_metrics.gap);
    x = rect_cut_right(&lines, width).x;
    for (int i = -1; i <= 1; i++)
        ui_fill((struct rect){ x, rect_mid_y(r) + i * spacing - 1, width, 2 },
                notes_handle_color());
}

/* Before the words of an item, in a row of the page's width */
static struct rect box_column(struct rect r, int indent)
{
    r = rect_inset(r, UI_SMALL ? 3 : ui_metrics.gap, 0);
    rect_cut_left(&r, indent_width(indent));
    return rect_cut_left(&r, box_size());
}

static void draw_item(struct rect r, const struct row *row,
                      const struct line *line, const struct row_look *look)
{
    struct rect words = words_area(r, LINE_ITEM, line->indent);
    int size = box_size(), height = row->lines * line_height();
    struct rect box = { box_column(r, line->indent).x, 0, size, size };
    ui_color color = ui_mix(ui_colors.text, ui_colors.text_dim,
                            look->ticked * 100 / TICKED_FULLY);

    words.y = r.y + (r.h - height + line_height() - ui_metrics.text) / 2;
    /* beside the first line */
    box.y = words.y + (ui_metrics.text - size) / 2;
    draw_box(box, look->ticked);
    ui_spoken_state(r, look->ticked > TICKED_FULLY / 2);
    draw_words(words, line, color, look->ticked);
    draw_handle(row_handle(r, row));
}

static void draw_heading(struct rect r, const struct line *line)
{
    struct rect words = words_area(r, LINE_HEADING, 0);

    words.y += ui_metrics.gap * 3 / 2;
    draw_words(words, line, ui_colors.accent, 0);
}

/* ---- rows that are no lines ---- */

static void draw_command(struct rect r, enum row_type type)
{
    char text[64], part[8], parts[8];
    int hidden = page_hidden_items();

    r = rect_inset(r, UI_SMALL ? 3 : ui_metrics.gap, 0);
    switch (type) {
    case ROW_ADD:
        ui_list_row(r, UI_ICON_PLUS, page_add_label(), NULL);
        break;
    case ROW_HIDDEN:
        rb->snprintf(text, sizeof(text), ui_plural(NOTES_HIDDEN, hidden),
                     hidden);
        ui_list_row(r, hidden ? UI_ICON_DOWN : UI_ICON_UP,
                    hidden ? text : ui_tr(NOTES_HIDE_TICKED), NULL);
        break;
    case ROW_LATER:
        rb->snprintf(part, sizeof(part), "%d", note.part + 1);
        rb->snprintf(parts, sizeof(parts), "%d", note.parts);
        ui_format(text, sizeof(text), ui_tr(NOTES_PART_OF), part, parts);
        ui_list_row(r, UI_ICON_DOWN, ui_tr(NOTES_NEXT_PART), text);
        break;
    case ROW_EARLIER:
        ui_list_row(r, UI_ICON_UP, ui_tr(NOTES_PART_BEFORE), NULL);
        break;
    default:
        ui_text(r, ui_tr(NOTES_MORE_LINES), ui_colors.text_dim, UI_LEFT);
        break;
    }
}

/* ---- */

static void draw_behind(struct rect r, const struct row *row,
                        const struct row_look *look)
{
    int radius = ui_metrics.radius;
    /* a text that is read keeps the plain page behind it */
    bool is_plain = row->type == ROW_TEXT && !look->is_moving &&
                    !look->is_pressed;

    if (!look->is_focused && !look->is_pressed && !look->is_moving)
        return;
    if (!is_plain)
        ui_fill_round(r, radius, ui_colors.surface_high);
    if (look->is_moving)
        ui_outline_round(r, radius, UI_SMALL ? 1 : 2, ui_colors.accent);
    else if (look->is_focused) {
        struct rect side = r;
        struct rect mark = rect_cut_left(&side, 2);

        mark.y += MIN(radius, r.h / 2) / 2;
        mark.h -= MIN(radius, r.h / 2);
        ui_fill(mark, ui_colors.accent);
    }
}

void row_draw(struct rect r, const struct row *row,
              const struct row_look *look)
{
    struct line line;

    draw_behind(r, row, look);
    if (!row_is_line(row)) {
        draw_command(r, row->type);
        return;
    }
    line = document_line(&note.document, row->offset);
    switch (row->type) {
    case ROW_ITEM:
        draw_item(r, row, &line, look);
        break;
    case ROW_HEADING:
        draw_heading(r, &line);
        break;
    case ROW_TEXT:
        r = words_area(r, LINE_TEXT, 0);
        r.y += UI_SMALL ? 1 : ui_metrics.gap / 2;
        draw_words(r, &line, ui_colors.text, 0);
        break;
    default:
        break;
    }
}
