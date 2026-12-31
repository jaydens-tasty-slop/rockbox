/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The open note. */
#include "notes.h"
#include "note_actions.h"
#include "page.h"

enum { ID_ADD = 1, ID_UNDO, ID_UP, ID_DOWN, ID_DROP };

#define TITLE_SIZE 80

/* ---- the title ---- */

static char title[TITLE_SIZE];

static struct rect header_bar(struct rect area)
{
    return ui_bar_inside_corners(rect_cut_top(&area, ui_metrics.header));
}

static int title_room(void)
{
    /* three buttons, as ui_header_action() makes them */
    int button = MIN(ui_metrics.target, ui_metrics.header) - 4;
    int beside = UI_TOUCH ? 3 * (button + ui_metrics.gap)
                          : ui_metrics.icon + ui_metrics.gap +
                            ui_text_width(" 000");

    return header_bar(ui_screen_area()).w - beside;
}

bool note_title_fits(void)
{
    char whole[TITLE_SIZE];

    note_title(&note, whole, sizeof(whole));
    return (int)rb->strlen(whole) < TITLE_SIZE - 4 &&
           ui_text_width(whole) <= title_room();
}

/* ---- above the note ---- */

static struct { int open, ticked; } items;

/* From where the line ends to the far side of `part` */
static int width_from_end(struct rect bar, struct rect part)
{
    return ui_mirrored ? rect_right(part) - bar.x : rect_right(bar) - part.x;
}

/* A small screen has the number beside the title */
static void draw_header(struct rect *area)
{
    struct rect bar = *area, count = header_bar(*area);
    char left[8];
    int width;

    if (UI_TOUCH) {
        ui_header_action(area, title, true,
                         note.document.can_undo ? UI_ICON_UNDO : UI_ICON_NONE,
                         ID_UNDO);
        return;
    }
    rb->snprintf(left, sizeof(left), "%d", items.open);
    width = items.open + items.ticked ? ui_text_width(left) : 0;
    count = rect_cut_right(&count, width);
    rect_cut_right(&bar, width_from_end(bar, count) + ui_metrics.gap);
    ui_header(&bar, title, true);
    ui_text(count, left,
            items.open ? ui_colors.accent : ui_colors.positive, UI_LEFT);
    rect_cut_top(area, ui_metrics.header);
}

static void draw_progress(struct rect *area)
{
    int all = items.open + items.ticked, height = UI_SMALL ? 2 : 6;
    char left[40];
    struct rect strip;

    if (!all)
        return;
    strip = rect_cut_top(area, UI_SMALL ? height : ui_metrics.text + 4);
    if (!UI_SMALL) {
        const char *all_done = ui_tr(NOTES_ALL_DONE);

        rb->snprintf(left, sizeof(left), ui_plural(NOTES_LEFT, items.open),
                     items.open);
        if (!items.open)
            rb->strlcpy(left, all_done, sizeof(left));
        ui_text(rect_cut_right(&strip, MAX(ui_text_width(all_done),
                                           ui_text_width(left)) +
                                       ui_metrics.gap), left,
                items.open ? ui_colors.text_dim : ui_colors.positive,
                UI_RIGHT);
        rect_cut_right(&strip, ui_metrics.gap);
    }
    ui_progress(rect_centered(strip, strip.w, height),
                items.ticked * 1000 / all, ui_colors.positive);
    rect_cut_top(area, UI_SMALL ? 1 : ui_metrics.gap / 2);
}

/* What the user has to know about this note; or NULL */
static const char *notice(void)
{
    static const ui_text_id texts[] = {
        [NOTE_CAN_CHANGE] = 0,
        [NOTE_OLD_ENCODING] = 0,        /* said when it matters */
        [NOTE_TOO_BIG] = UI_SMALL ? NOTES_BIG_READ_ONLY_SHORT
                                  : NOTES_BIG_READ_ONLY,
        [NOTE_NOT_TEXT] = NOTES_NOT_PLAIN_TEXT,
        [NOTE_LONG_NAME] = NOTES_LONG_NAME_READ_ONLY,
        [NOTE_CARD_FAULT] = UI_SMALL ? NOTES_FAULT_READ_ONLY_SHORT
                                     : NOTES_FAULT_READ_ONLY,
        [NOTE_IS_DELETED] = NOTES_DELETED_READ_ONLY,
    };

    if (notes_is_unsaved())
        return NOT_SAVED_TEXT;
    if (note.access == NOTE_TOO_BIG && ui_has_large_font())
        return ui_tr(NOTES_BIG_READ_ONLY_SHORT);
    return texts[note.access] ? ui_tr(texts[note.access]) : NULL;
}

static void draw_notice(struct rect *area)
{
    if (notice())
        ui_text(rect_cut_top(area, ui_metrics.text + ui_metrics.gap / 2),
                notice(), notes_is_unsaved() ? ui_colors.negative
                                             : ui_colors.text_dim, UI_LEFT);
}

/* ---- below it ---- */

const char *page_add_label(void)
{
    return ui_tr(note_kind_to_add() == LINE_ITEM ? NOTES_ADD_ITEMS
                                                 : NOTES_ADD_TEXT);
}

static void draw_moving_buttons(struct rect r)
{
    ui_icon_button(rect_column(r, 0, 3, ui_metrics.gap), UI_ICON_UP,
                   UI_SECONDARY, ID_UP);
    ui_icon_button(rect_column(r, 1, 3, ui_metrics.gap), UI_ICON_DOWN,
                   UI_SECONDARY, ID_DOWN);
    ui_button(rect_column(r, 2, 3, ui_metrics.gap), ui_tr(UI_DONE),
              UI_PRIMARY, ID_DROP);
}

static void draw_hint(struct rect *area)
{
    int row = page_focused_row();
    enum row_type type = row < 0 ? ROW_CUT : (enum row_type)page_row(row)->type;

    if (page_is_moving())
        ui_key_hint(area, ui_tr(UI_DONE), NULL);
    else if (type <= ROW_BLANK && !page_can_move())
        ui_key_hint(area, NULL, NULL);
    else if (type == ROW_ITEM)
        ui_key_hint(area, ui_tr(NOTES_KEY_TICK), ui_tr(NOTES_KEY_MORE));
    else if (type == ROW_TEXT || type == ROW_HEADING)
        ui_key_hint(area, ui_tr(UI_CHANGE), ui_tr(NOTES_KEY_MORE));
    else
        ui_key_hint(area, ui_tr(type == ROW_ADD ? LANG_ADD : NOTES_KEY_CHOOSE),
                    NULL);
}

static void draw_buttons(struct rect *area)
{
    struct rect r;

    if (!UI_TOUCH) {
        draw_hint(area);
        return;
    }
    if (!page_can_move())
        return;
    r = ui_cut_buttons(area);
    if (page_is_moving())
        draw_moving_buttons(r);
    else
        ui_button(r, page_add_label(), UI_PRIMARY, ID_ADD);
    rect_cut_bottom(area, ui_metrics.gap / 2);
}

/* ---- the screen ---- */

static void draw(void)
{
    struct rect area = ui_screen_area();

    if (note.part == 0)                 /* a later part doesn't have it */
        note_title(&note, title, sizeof(title));
    document_count_items(&note.document, &items.open, &items.ticked);
    draw_header(&area);
    draw_buttons(&area);
    draw_notice(&area);
    draw_progress(&area);
    if (page_row_count())
        page_draw(area);
    else
        ui_message(area, UI_ICON_EDIT, ui_tr(NOTES_NOTHING_HERE_YET), NULL);
}

static bool is_first;                   /* the file isn't read yet */

void note_open_first(const char *path)
{
    rb->strlcpy(note.path, path, sizeof(note.path));
    is_first = true;
}

static void enter(void)
{
    notes_tell_colors();
    if (is_first) {
        char path[MAX_PATH];
        rb->strlcpy(path, note.path, sizeof(path));
        note_set_kind_to_add(LINE_BLANK);
        if (!notes_open(path)) {
            ui_splash(2 * HZ, ui_tr(NOTES_UNREADABLE));
            ui_quit();
        }
        is_first = false;
    }
    page_focus_first();
}

/* ---- events ---- */

/* While keys or buttons move a row */
static bool moving_event(const struct ui_event *event)
{
    int target = event->type == UI_ACTIVATE ? event->target : 0;

    if (event->type == UI_KEY_UP || target == ID_UP)
        page_move_step(-1);
    else if (event->type == UI_KEY_DOWN || target == ID_DOWN)
        page_move_step(1);
    else if (event->type == UI_KEY_SELECT || target == ID_DROP)
        page_move_drop();
    else if (event->type == ui_backward_key() || event->type == UI_KEY_BACK)
        page_move_cancel();
    else
        return event->type == ui_onward_key() || event->type == UI_KEY_MENU ||
               event->type == UI_KEY_SELECT_LONG;
    return true;
}

static void activate(int target)
{
    int row = page_row_of(target);

    if (target == ID_ADD)
        note_add_lines(note_kind_to_add());
    else if (target == ID_UNDO)
        note_undo();
    else if (row >= 0 && target >= ID_HANDLES)
        row_options(row);
    else if (row >= 0)
        row_activate(row);
}

bool note_may_leave(void)
{
    return notes_save() || ui_confirm(ui_tr(NOTES_LEAVE_UNSAVED_ASK));
}

static bool event(const struct ui_event *event)
{
    int row = page_row_of(event->type == UI_ACTIVATE_LONG ? event->target
                                                          : ui_focus());

    if (page_is_moving() && moving_event(event))
        return true;
    if (page_event(event))
        return true;
    if (ui_is_onward_press(event) && row >= 0) {
        row_options(row);
        return true;
    }
    switch (event->type) {
    case UI_ACTIVATE:
        activate(event->target);
        return true;
    case UI_ACTIVATE_LONG:
        if (!UI_TOUCH || row < 0)
            return false;
        row_options(row);
        return true;
    case UI_KEY_MENU:
        note_menu();
        return true;
    case UI_KEY_BACK:
        return !note_may_leave();
    default:
        return false;
    }
}

const struct ui_screen note_screen = {
    .name = "note", .enter = enter, .draw = draw, .event = event,
    .tick = page_tick,
};

void note_open_screen(void)
{
    note_set_kind_to_add(LINE_BLANK);
    ui_push(&note_screen);
}

void note_open_new(enum line_kind kind)
{
    note_set_kind_to_add(kind);
    ui_push(&note_screen);
    note_add_lines(kind);
}
