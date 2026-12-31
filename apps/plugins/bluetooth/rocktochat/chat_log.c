/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "chat.h"

#define LOG_MAX         12
#define DRAWING_TICKS   (5 * HZ / 2)    /* after they last said so */

enum { ID_WRITE = 1, ID_NOTES = 10 };

static struct { struct note note; bool mine; } entries[LOG_MAX];
static int first, count;
static int scale;                       /* of the notes in the list */
static long they_drew_at;
static bool they_draw;

static void draw_entry(struct rect r, int index, bool focused);
static struct ui_list list = { .draw_row = draw_entry, .first_id = ID_NOTES };

static int position(int index)
{
    return (first + index) % LOG_MAX;
}

void chat_log_clear(void)
{
    first = count = 0;
    they_draw = false;
}

/* Enough to see in both logs that it is the same one */
static unsigned note_sum(const struct note *note)
{
    const uint8_t *bytes = &note->rows[0][0];
    unsigned sum = 0;

    for (int i = 0; i < NOTE_HEIGHT * NOTE_ROW_BYTES; i++)
        sum = sum * 31 + bytes[i];
    return sum;
}

void chat_log_add(const struct note *note, bool mine)
{
    char line[96];

    ui_log("chat: note %s, sum %08x", mine ? "sent" : "came", note_sum(note));

    if (count == LOG_MAX)
        first = position(1);
    else
        count++;
    entries[position(count - 1)].note = *note;
    entries[position(count - 1)].mine = mine;
    list.count = count;
    ui_list_show(&list, count - 1);
    ui_redraw();
    if (mine)
        return;
    they_draw = false;
    if (ui_current() != &chat_screen)
    {
        rb->snprintf(line, sizeof(line), ui_tr(BT_CHAT_CAME), mp_other_name());
        ui_toast(line);
    }
}

void chat_log_they_draw(void)
{
    they_drew_at = *rb->current_tick;
    if (!they_draw)
        ui_redraw();
    they_draw = true;
}

/* ---- The screen ---- */

/* The name on top, in the frame's own colour, then the note */
static void draw_entry(struct rect r, int index, bool focused)
{
    bool mine = entries[position(index)].mine;
    ui_color color = mine ? ui_colors.accent : ui_colors.text_dim;
    struct rect name = rect_cut_top(&r, ui_metrics.text + 2);
    struct rect paper = rect_centered(r, NOTE_WIDTH * scale,
                                      NOTE_HEIGHT * scale);

    name.x = paper.x;
    name.w = paper.w;
    ui_text(name, mine ? ui_tr(BT_CHAT_YOU) : mp_other_name(), color,
            mine ? UI_RIGHT : UI_LEFT);
    ui_fill_round(paper, ui_metrics.radius, ui_colors.surface);
    note_draw(paper, &entries[position(index)].note, ui_colors.text);
    ui_outline_round(paper, ui_metrics.radius, focused ? 2 : 1,
                     focused ? ui_colors.accent : ui_colors.outline);
}

static void chat_draw(void)
{
    struct rect area = ui_screen_area();
    char title[96];

    rb->snprintf(title, sizeof(title), mp_is_paused() ? ui_tr(BT_CHAT_NO_LINK)
                 : they_draw ? ui_tr(BT_CHAT_THEY_DRAW) : "%s",
                 mp_other_name());
    ui_header(&area, title, false);
    ui_key_hint(&area, ui_tr(ui_focus() >= ID_NOTES ? BT_CHAT_DRAW_ON
                                                    : BT_SELECT), NULL);
    ui_button(ui_cut_buttons(&area), ui_tr(BT_CHAT_NEW),
              UI_PRIMARY, ID_WRITE);
    rect_cut_bottom(&area, ui_metrics.gap);
    if (count == 0)
    {
        ui_message(area, UI_ICON_EDIT, ui_tr(BT_CHAT_NONE),
                   ui_tr(BT_CHAT_NONE_HINT));
        return;
    }
    list.count = count;
    scale = note_scale(area.w);
    list.row_height = ui_metrics.text + 2 + ui_metrics.gap
                    + NOTE_HEIGHT * scale;
    ui_list(area, &list);
}

static bool chat_event(const struct ui_event *event)
{
    int index = event->target - ID_NOTES;

    if (event->type == UI_KEY_BACK)
    {
        mp_ask_to_leave();
        return true;
    }
    if (event->type != UI_ACTIVATE)
        return count > 0 && ui_list_event(&list, event);
    if (event->target == ID_WRITE)
        ui_push(&write_screen);
    else if (index >= 0 && index < count)
    {
        write_on_copy(&entries[position(index)].note);
        ui_push(&write_screen);
    }
    else
        return false;
    return true;
}

static void chat_enter(void)
{
    ui_set_focus(ID_WRITE);
}

static void chat_tick(void)
{
    outbox_poll();
    if (they_draw && *rb->current_tick - they_drew_at > DRAWING_TICKS)
    {
        they_draw = false;
        ui_redraw();
    }
}

const struct ui_screen chat_screen = {
    .name = "chat", .enter = chat_enter, .draw = chat_draw,
    .event = chat_event, .tick = chat_tick, .tick_hz = CHAT_TICK_HZ,
    .keep_awake = true,
};
