/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the file says of itself, a page of text for each kind. */
#include "app.h"
#include "player.h"
#include "words.h"

#define TEXT_SIZE   (8 * 1024 + 256)    /* the longest messages are 8000 */
#define MAX_LINES   400
#define MAX_PAGES   4

enum { ID_PAGE = 1 };

static char text[TEXT_SIZE];
static char *lines[MAX_LINES];
static struct ui_list list;

/* The pages that this song has */
static ui_text_id page_names[MAX_PAGES];
static uint8_t page_index[MAX_PAGES];
static int page_count, present;

/* ---- lines ---- */

/* How many characters of the line fit, cut at a space if there is one */
static int fitting_length(char *line, int width)
{
    int length = rb->strlen(line), last_space = 0;
    char kept;

    if (ui_text_width(line) <= width)
        return length;
    for (int i = 1; i <= length; i++) {
        if (ui_utf8_is_inside(line + i))
            continue;                   /* inside a character */
        kept = line[i];
        line[i] = '\0';
        int used = ui_text_width(line);
        line[i] = kept;
        if (used > width)
            return last_space ? last_space : MAX(i - 1, 1);
        if (kept == ' ')
            last_space = i;
    }
    return length;
}

/* A long line goes on in the next, which takes the text from `line` on. Its
 * cut is a space where possible; else a character goes to a copy. */
static void add_line(char *line, int width)
{
    static char pieces[2048];
    static size_t pieces_used;

    if (list.count == 0)
        pieces_used = 0;
    while (list.count < MAX_LINES) {
        int length = fitting_length(line, width);

        lines[list.count++] = line;
        if (!line[length])
            return;
        if (line[length] == ' ') {
            line[length] = '\0';
            line += length + 1;
            continue;
        }
        if (pieces_used + length + 1 > sizeof(pieces))
            return;
        char *piece = pieces + pieces_used;
        rb->strlcpy(piece, line, length + 1);
        lines[list.count - 1] = piece;
        pieces_used += length + 1;
        line += length;
    }
}

static void break_into_lines(int width)
{
    char *line = text, *end;

    list.count = 0;
    while (line) {
        end = find_character(line, '\n');
        if (end)
            *end++ = '\0';
        add_line(line, width);
        line = end;
    }
}

static void draw_row(struct rect row, int index, bool focused)
{
    (void)focused;
    ui_text(row, lines[index], ui_colors.text, UI_LEFT);
}

/* ---- the screen ---- */

static void show_page(int page)
{
    int width = ui_screen_area().w - 2 * ui_metrics.gap - 4;

    present = page;
    list = (struct ui_list){
        .row_height = ui_metrics.text + 2, .draw_row = draw_row,
    };
    text[0] = '\0';
    if (page_count)
        app_format()->pages[page_index[page]].write(text, sizeof(text));
    break_into_lines(width);
}

static void find_pages(void)
{
    const struct format *format = app_format();

    page_count = 0;
    for (int i = 0; i < format->page_count && player_has_song(); i++) {
        if (page_count == MAX_PAGES || !format->pages[i].write(text, TEXT_SIZE))
            continue;
        page_names[page_count] = format->pages[i].name;
        page_index[page_count++] = i;
    }
}

static void pages_draw(void)
{
    struct rect area = ui_screen_area();
    const char *names[MAX_PAGES];

    ui_header(&area, ui_tr(TUNES_ABOUT_SONG), false);
    if (!page_count) {
        ui_message(area, UI_ICON_NOTE, ui_tr(TUNES_NO_SONG_YET), NULL);
        return;
    }
    ui_tr_all(names, page_names, page_count);
    ui_segments(rect_cut_top(&area, UI_TOUCH ? ui_metrics.button
                                             : ui_metrics.row),
                names, page_count, present, ID_PAGE);
    rect_cut_top(&area, ui_metrics.gap);
    ui_list(area, &list);
}

static bool pages_event(const struct ui_event *event)
{
    if (ui_list_event(&list, event))
        return true;
    if (event->type != UI_ACTIVATE || event->target < ID_PAGE)
        return false;
    show_page(event->target - ID_PAGE);
    return true;
}

static void pages_enter(void)
{
    find_pages();
    show_page(0);
    ui_set_focus(ID_PAGE);
}

const struct ui_screen pages_screen = {
    .name = "pages", .enter = pages_enter, .draw = pages_draw,
    .event = pages_event,
};
