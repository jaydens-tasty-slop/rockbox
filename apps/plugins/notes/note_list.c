/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "note_list.h"
#include "folder.h"
#include "note.h"
#include "notes.h"

enum { ID_NOTES = 100 };

/* Notes are read as they come into view: in the first moment without a word,
 * then in pieces so that scrolling stays smooth */
#define READING_HZ     20
#define READING_TICKS  (HZ / 25)
#define FIRST_READ     9

static struct ui_list list;             /* below */
static bool has_new_row;

/* ---- the notes that must be read ---- */

static int missing[16];
static int missing_count;

static void note_is_missing(int index)
{
    if (missing_count < (int)ARRAYLEN(missing))
        missing[missing_count++] = index;
    ui_set_tick_rate(READING_HZ);
}

void note_list_tick(void)
{
    long end = *rb->current_tick + READING_TICKS;
    int done = 0;

    if (!missing_count)
        ui_set_tick_rate(0);
    while (done < missing_count && TIME_BEFORE(*rb->current_tick, end))
        folder_summarize(missing[done++]);
    if (done)
        ui_list_redraw_rows(&list, missing, done);
    missing_count = 0;                  /* drawing finds the others */
}

/* ---- rows ---- */

/* How many items are open, or that all are done */
static int draw_items_left(struct rect r, const struct summary *summary)
{
    char text[8];
    int height = ui_metrics.text + (UI_SMALL ? 1 : 6), width;

    if (summary->open + summary->ticked == 0)
        return 0;
    if (!summary->open) {
        width = MIN(ui_metrics.icon, height);
        ui_icon(rect_centered(rect_cut_right(&r, width), width, width),
                UI_ICON_CHECK, ui_colors.positive);
        return width + ui_metrics.gap;
    }
    rb->snprintf(text, sizeof(text), "%d%s", summary->open,
                 summary->is_cut ? "+" : "");
    width = MAX(ui_text_width(text) + height * 2 / 3, height);
    struct rect pill = rect_centered(rect_cut_right(&r, width), width, height);
    ui_fill_round(pill, height / 2, notes_pill_color());
    ui_text(pill, text, ui_colors.text, UI_CENTER);
    return width + ui_metrics.gap;
}

static int pin_size(void)
{
    return MIN(ui_metrics.icon * 3 / 4, ui_metrics.text);
}

/* Beside the pin, if there is one */
static int title_width(int width, bool is_pinned)
{
    return is_pinned ? width - pin_size() - ui_metrics.gap / 2 : width;
}

static void draw_title(struct rect r, const char *title, bool is_pinned)
{
    int size = pin_size(), width = title_width(r.w, is_pinned);
    struct rect name = r, pin;

    rect_cut_right(&name, r.w - width);
    ui_text(name, title, ui_colors.text, UI_LEFT);
    if (!is_pinned)
        return;
    rect_cut_left(&r, MIN(ui_text_width(title), width) + ui_metrics.gap / 2);
    pin = rect_cut_left(&r, size);
    ui_icon(rect_centered(pin, size, size), UI_ICON_BOOKMARK,
            ui_colors.accent);
    ui_spoken(pin, ui_tr(NOTES_BOOKMARK));
}

/* From the word that `width` cuts off; "" if all of the title fits */
static const char *rest_of_title(const char *title, int width)
{
    int fits, start;

    if (ui_text_width(title) <= width)
        return "";
    fits = rb->font_measurestring((const unsigned char *)title,
                                  rb->strlen(title),
                                  width - ui_text_width("..."), NULL, NULL,
                                  FONT_UI);
    for (start = fits; start > 0 && title[start - 1] != ' '; start--)
        ;
    return title + (start > 0 ? start : fits);
}

/* Speech says the title and how much is left: a preview would be spelled */
static const char *preview_of(const struct summary *summary, int width)
{
    if (summary->is_empty)
        return ui_tr(NOTES_EMPTY_NOTE);
    if (!summary->preview[0] && summary->ticked)
        return ui_tr(NOTES_ALL_DONE);
    if (ui_is_read())
        return "";
    return summary->preview[0] ? summary->preview
                               : rest_of_title(summary->title, width);
}

static void draw_note(struct rect r, int index)
{
    const struct summary *summary = folder_summary(index);
    char title[LINE_START + 1];
    bool is_pinned = folder_is_pinned(index);

    if (summary && !ui_has_few_lines())
        rect_cut_right(&r, draw_items_left(r, summary));
    r = rect_centered(r, r.w, 2 * ui_metrics.text + (UI_SMALL ? 1 : 4));
    path_title(title, sizeof(title), folder_name(index));
    draw_title(rect_cut_top(&r, ui_metrics.text),
               summary ? summary->title : title, is_pinned);
    int title_room = title_width(r.w, is_pinned);
    r = rect_cut_bottom(&r, ui_metrics.text);
    if (summary && ui_has_few_lines())  /* the title has the whole width */
        rect_cut_right(&r, draw_items_left(r, summary));
    if (summary)
        ui_text(r, preview_of(summary, title_room), ui_colors.text_dim,
                UI_LEFT);
    else
        note_is_missing(index);
}

static void draw_row(struct rect r, int index, bool focused)
{
    (void)focused;
    if (index < folder_count())
        draw_note(r, index);
    else
        ui_list_row(r, UI_ICON_PLUS, ui_tr(NOTES_NEW_NOTE), NULL);
}

static struct ui_list list = { .first_id = ID_NOTES, .draw_row = draw_row };

static int two_line_height(void)
{
    return 2 * ui_metrics.text + (UI_SMALL ? 5 : 3 * ui_metrics.gap);
}

/* ---- */

void note_list_load(const char *folder, bool new_row, const char *path)
{
    size_t size;
    char *memory = notes_memory(&size);
    int selected, first;

    list.row_height = two_line_height();
    first = list.scroll.to / list.row_height;
    if (!folder_read(folder, memory, size))
        ui_toast(ui_tr(NOTES_TOO_MANY));
    has_new_row = new_row;
    list.count = folder_count() + (new_row ? 1 : 0);
    missing_count = 0;
    selected = path ? folder_find(path) : -1;
    list.selected = selected >= 0 ? selected
                                  : ui_clamp(list.selected, 0, list.count - 1);
    ui_set_focus(ID_NOTES + list.selected);
    if (list.area.h > 0)
        ui_list_show(&list, list.selected);
    for (int i = 0; i < FIRST_READ; i++)
        folder_summarize(first + i);
}

void note_list_draw(struct rect area)
{
    if (list.count)
        ui_list(area, &list);
}

bool note_list_event(const struct ui_event *event)
{
    return ui_list_event(&list, event);
}

int note_list_index(int target)
{
    int index = target - ID_NOTES;

    if (index >= 0 && index < folder_count())
        return index;
    return has_new_row && index == folder_count() ? NOTE_LIST_NEW : -1;
}
