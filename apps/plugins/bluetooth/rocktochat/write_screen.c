/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The paper and the tools. By touch one draws with the finger; with keys a
 * cursor moves over the paper, and Select puts the pen down and lifts it. */
#include "chat.h"

enum { ID_PAPER = 1, ID_PEN, ID_TEXT, ID_UNDO, ID_CLEAR, ID_SEND };
enum { TOOLS = 5 };

/* The cursor counts in 1/256 of a pixel, so that it can start slowly */
#define FINE            256
#define CURSOR_SLOW     (16 * FINE)     /* a second */
#define CURSOR_FAST     (60 * FINE)
#define CURSOR_FASTER   (70 * FINE)     /* a second, every second */
#define KEY_TICK_HZ     50

static const struct { ui_text_id name; int size; bool ink; } pens[] = {
    { BT_CHAT_PEN, 1, true }, { BT_CHAT_THICK_PEN, 3, true },
    { BT_CHAT_ERASER, 7, false },
};

static struct note paper, before;       /* `before`: for Undo */
static bool can_undo;
static int pen;
static int text_line;                   /* where the next text goes */
static struct rect paper_at;

static struct
{
    bool active;                        /* the keys move it */
    bool down;
    int x, y;                           /* fine */
    int speed;
    long moved_at;
} cursor;

static struct { bool drawing; int x, y; } finger;

/* ---- The paper ---- */

static void remember(void)
{
    before = paper;
    can_undo = true;
}

void write_clear(void)
{
    note_clear(&paper);
    can_undo = false;
    text_line = 0;
}

void write_on_copy(const struct note *note)
{
    remember();
    paper = *note;
    text_line = 0;
}

static int scale(void)
{
    return MAX(paper_at.w / NOTE_WIDTH, 1);
}

/* The part of the screen around a line on the paper */
static struct rect around(int x0, int y0, int x1, int y1, int margin)
{
    int left = MIN(x0, x1) - margin, top = MIN(y0, y1) - margin;
    int right = MAX(x0, x1) + margin + 1, bottom = MAX(y0, y1) + margin + 1;

    return (struct rect) {
        paper_at.x + left * scale(), paper_at.y + top * scale(),
        (right - left) * scale(), (bottom - top) * scale(),
    };
}

static void draw_stroke(int x0, int y0, int x1, int y1)
{
    note_line(&paper, x0, y0, x1, y1, pens[pen].size, pens[pen].ink);
    ui_redraw_rect(around(x0, y0, x1, y1, pens[pen].size));
    outbox_tell_drawing();
}

/* ---- Text on the paper, in the small fixed font ---- */

#define TEXT_LEFT   3                   /* clear of the round corners */
#define TEXT_TOP    2
#define TEXT_LINE   9
#define TEXT_LINES  ((NOTE_HEIGHT - TEXT_TOP) / TEXT_LINE)

static void put_letter(struct font *font, int left, int top, int letter)
{
    const unsigned char *columns = rb->font_get_bits(font, letter);
    int width = rb->font_get_width(font, letter);

    for (int i = 0; i < width * 8; i++)
        if (columns[i / 8] >> (i % 8) & 1)
            note_set(&paper, left + i / 8, top + i % 8, true);
}

static int word_length(const char *text)
{
    int length = 0;

    while (text[length] && text[length] != ' ')
        length++;
    return length;
}

static void put_text(const char *text)
{
    struct font *font = rb->font_get(FONT_SYSFIXED);
    int letter_width = rb->font_get_width(font, 'n');
    int columns = (NOTE_WIDTH - 2 * TEXT_LEFT) / letter_width, column = 0;

    for (; *text; text++)
    {
        bool word_starts = column > 0 && text[-1] == ' ';
        if (column == columns
            || (word_starts && column + word_length(text) > columns
                && word_length(text) <= columns))
        {
            column = 0;
            text_line++;
        }
        if (text_line >= TEXT_LINES)
            text_line = 0;
        if (column > 0 || *text != ' ')
            put_letter(font, TEXT_LEFT + column++ * letter_width,
                       TEXT_TOP + text_line * TEXT_LINE,
                       (unsigned char)*text);
    }
    text_line++;
}

static void write_text(void)
{
    static char text[128];

    text[0] = '\0';
    mp_away();
    if (rb->kbd_input(text, sizeof(text), NULL) < 0 || !text[0])
        return;
    remember();
    put_text(text);
}

/* ---- Drawing the screen ---- */

/* The pen as it is: its size, and hollow for the eraser */
static void draw_pen_button(struct rect r)
{
    int radius = pens[pen].size + (UI_SMALL ? 0 : 2);

    ui_icon_button(r, UI_ICON_NONE, UI_SECONDARY, ID_PEN);
    if (pens[pen].ink)
        ui_circle(rect_mid_x(r), rect_mid_y(r), radius, ui_colors.text);
    else
        ui_ring(rect_mid_x(r), rect_mid_y(r), radius, 2, ui_colors.text);
}

/* Narrower than a button with a label may be */
static void draw_text_button(struct rect r)
{
    ui_icon_button(r, UI_ICON_NONE, UI_SECONDARY, ID_TEXT);
    ui_text(r, ui_tr(BT_CHAT_LETTERS), ui_colors.text, UI_CENTER);
}

static void draw_tools(struct rect row)
{
    draw_pen_button(rect_column(row, 0, TOOLS, ui_metrics.gap));
    draw_text_button(rect_column(row, 1, TOOLS, ui_metrics.gap));
    ui_icon_button(rect_column(row, 2, TOOLS, ui_metrics.gap), UI_ICON_UNDO,
                   UI_SECONDARY, ID_UNDO);
    ui_icon_button(rect_column(row, 3, TOOLS, ui_metrics.gap), UI_ICON_TRASH,
                   UI_SECONDARY, ID_CLEAR);
    ui_icon_button(rect_column(row, 4, TOOLS, ui_metrics.gap), UI_ICON_CHECK,
                   UI_PRIMARY, ID_SEND);
}

/* A cross around the point it is on, thicker with the pen down */
static void draw_cursor(void)
{
    struct rect point = around(cursor.x / FINE, cursor.y / FINE,
                               cursor.x / FINE, cursor.y / FINE, 0);
    int x = rect_mid_x(point), y = rect_mid_y(point);
    int inner = cursor.down ? 2 : 3, outer = cursor.down ? 4 : 6;
    ui_color color = cursor.down ? ui_colors.negative : ui_colors.accent;

    ui_fill((struct rect) { x - outer, y, outer - inner, 1 }, color);
    ui_fill((struct rect) { x + inner + 1, y, outer - inner, 1 }, color);
    ui_fill((struct rect) { x, y - outer, 1, outer - inner }, color);
    ui_fill((struct rect) { x, y + inner + 1, 1, outer - inner }, color);
}

static int select_hint(void)
{
    if (cursor.active)
        return cursor.down ? BT_CHAT_LIFT : BT_CHAT_PEN_DOWN;
    switch (ui_focus())
    {
    case ID_PAPER: return BT_CHAT_DRAW;
    case ID_PEN:   return pens[pen].name;
    case ID_TEXT:  return BT_CHAT_WRITE;
    case ID_UNDO:  return BT_CHAT_UNDO;
    case ID_CLEAR: return BT_CHAT_CLEAR;
    case ID_SEND:  return BT_CHAT_SEND;
    }
    return BT_SELECT;
}

static void write_draw(void)
{
    struct rect area = ui_screen_area();
    bool on_paper;

    ui_header(&area, ui_tr(mp_is_paused() ? BT_CHAT_NEW_NO_LINK : BT_CHAT_NEW),
              false);
    ui_key_hint(&area, ui_tr(select_hint()), NULL);
    draw_tools(ui_cut_buttons(&area));
    rect_cut_bottom(&area, ui_metrics.gap);
    paper_at = note_rect(area);
    on_paper = cursor.active || ui_is_focused(ID_PAPER);
    ui_target(paper_at, ID_PAPER);
    ui_fill_round(paper_at, 3, ui_colors.surface);
    note_draw(paper_at, &paper, ui_colors.text);
    ui_outline_round(rect_inset(paper_at, -1, -1), 3, 1,
                     on_paper ? ui_colors.accent : ui_colors.outline);
    if (cursor.active)
        draw_cursor();
}

/* ---- With keys ---- */

static void use_cursor(bool active)
{
    cursor.active = active;
    cursor.down = false;
    cursor.moved_at = *rb->current_tick;
    ui_set_tick_rate(active ? KEY_TICK_HZ : CHAT_TICK_HZ);
    ui_set_focus(active ? ID_PAPER : ID_SEND);
    ui_redraw();
}

/* The keys of each direction, the player's own and a game controller's */
static int direction_keys(enum ui_event_type direction)
{
    int keys = 0;

    switch (direction)
    {
#ifdef BUTTON_UP
    case UI_KEY_LEFT:  keys |= BUTTON_LEFT;  break;
    case UI_KEY_RIGHT: keys |= BUTTON_RIGHT; break;
    case UI_KEY_UP:    keys |= BUTTON_UP;    break;
    case UI_KEY_DOWN:  keys |= BUTTON_DOWN;  break;
#endif
    default: break;
    }
#ifdef HAVE_PAD_BUTTONS
    switch (direction)
    {
    case UI_KEY_LEFT:  keys |= BUTTON_PAD_LEFT;  break;
    case UI_KEY_RIGHT: keys |= BUTTON_PAD_RIGHT; break;
    case UI_KEY_UP:    keys |= BUTTON_PAD_UP;    break;
    case UI_KEY_DOWN:  keys |= BUTTON_PAD_DOWN;  break;
    default: break;
    }
#endif
    return keys;
}

static bool pressed(int buttons, enum ui_event_type direction)
{
    return (buttons & direction_keys(direction)) != 0;
}

static int clamped(int value, int limit)
{
    return MIN(MAX(value, 0), limit * FINE - 1);
}

static void move_cursor(void)
{
    int buttons = rb->button_status();
    int across = pressed(buttons, UI_KEY_RIGHT) - pressed(buttons, UI_KEY_LEFT);
    int down = pressed(buttons, UI_KEY_DOWN) - pressed(buttons, UI_KEY_UP);
    int ticks = MIN(*rb->current_tick - cursor.moved_at, HZ / 5);
    int x = cursor.x / FINE, y = cursor.y / FINE;

    cursor.moved_at = *rb->current_tick;
    if (across == 0 && down == 0)
    {
        cursor.speed = CURSOR_SLOW;
        return;
    }
    cursor.speed = MIN(cursor.speed + CURSOR_FASTER * ticks / HZ, CURSOR_FAST);
    cursor.x = clamped(cursor.x + across * cursor.speed * ticks / HZ,
                       NOTE_WIDTH);
    cursor.y = clamped(cursor.y + down * cursor.speed * ticks / HZ,
                       NOTE_HEIGHT);
    ui_redraw_rect(around(x, y, cursor.x / FINE, cursor.y / FINE, 7));
    if (cursor.down)
        draw_stroke(x, y, cursor.x / FINE, cursor.y / FINE);
}

/* One press is one pixel at least, however short */
static void step_cursor(enum ui_event_type key)
{
    int x = cursor.x / FINE, y = cursor.y / FINE;
    int across = (key == UI_KEY_RIGHT) - (key == UI_KEY_LEFT);
    int down = (key == UI_KEY_DOWN) - (key == UI_KEY_UP);

    cursor.x = clamped(cursor.x + across * FINE, NOTE_WIDTH);
    cursor.y = clamped(cursor.y + down * FINE, NOTE_HEIGHT);
    ui_redraw_rect(around(x, y, cursor.x / FINE, cursor.y / FINE, 7));
    if (cursor.down)
        draw_stroke(x, y, cursor.x / FINE, cursor.y / FINE);
}

static bool cursor_event(const struct ui_event *event)
{
    int x = cursor.x / FINE, y = cursor.y / FINE;

    switch (event->type)
    {
    case UI_KEY_DOWN:
        /* on from the paper's edge to the tools */
        if (!cursor.down && event->repeat == 0 && y == NOTE_HEIGHT - 1)
            use_cursor(false);
        /* fall through */
    case UI_KEY_UP:
    case UI_KEY_LEFT:
    case UI_KEY_RIGHT:
        if (cursor.active && event->repeat == 0)
            step_cursor(event->type);
        return true;
    case UI_KEY_SELECT:
        cursor.down = !cursor.down;
        if (cursor.down)
        {
            remember();
            draw_stroke(x, y, x, y);
        }
        ui_redraw();                    /* the hint changes */
        return true;
    case UI_KEY_SELECT_LONG:
    case UI_KEY_BACK:
    case UI_KEY_MENU:
        use_cursor(false);
        return true;
    default:
        return false;
    }
}

/* ---- By touch ---- */

static bool finger_event(const struct ui_event *event)
{
    int x = (event->x - paper_at.x) / scale();
    int y = (event->y - paper_at.y) / scale();

    switch (event->type)
    {
    case UI_TOUCH_DOWN:
        finger.drawing = event->target == ID_PAPER;
        if (!finger.drawing)
            return false;
        cursor.active = false;
        remember();
        draw_stroke(x, y, x, y);
        break;
    case UI_TOUCH_DRAG:
        if (!finger.drawing)
            return false;
        draw_stroke(finger.x, finger.y, x, y);
        break;
    case UI_TOUCH_UP:
        if (!finger.drawing)
            return false;
        finger.drawing = false;
        break;
    default:
        return false;
    }
    finger.x = x;
    finger.y = y;
    return true;
}

static bool write_owns_drag(int x, int y)
{
    return rect_contains(paper_at, x, y);
}

/* ---- The tools ---- */

static void undo(void)
{
    struct note now = paper;

    if (!can_undo)
        return;
    paper = before;                     /* a second Undo brings it back */
    before = now;
}

static void send_note(void)
{
    if (note_is_empty(&paper))
        ui_toast(ui_tr(BT_CHAT_EMPTY));
    else if (outbox_is_busy())
        ui_toast(ui_tr(BT_CHAT_SENDING));
    else
    {
        outbox_send(&paper);
        chat_log_add(&paper, true);
        write_clear();
        ui_pop();
    }
}

static bool write_activate(int id)
{
    switch (id)
    {
    case ID_PAPER:
        if (!finger.drawing)            /* the finger's own tap: drawn */
            use_cursor(true);
        finger.drawing = false;
        return true;
    case ID_PEN:
        pen = (pen + 1) % (int)ARRAYLEN(pens);
        break;
    case ID_TEXT:
        write_text();
        break;
    case ID_UNDO:
        undo();
        break;
    case ID_CLEAR:
        remember();
        note_clear(&paper);
        text_line = 0;
        break;
    case ID_SEND:
        send_note();
        break;
    default:
        return false;
    }
    return true;
}

static bool write_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE)
        return write_activate(event->target);
    if (cursor.active && cursor_event(event))
        return true;
    return finger_event(event);
}

static void write_enter(void)
{
    if (cursor.x == 0 && cursor.y == 0)
    {
        cursor.x = NOTE_WIDTH * FINE / 2;
        cursor.y = NOTE_HEIGHT * FINE / 2;
    }
    finger.drawing = false;
    if (!UI_TOUCH)
        use_cursor(true);
}

static void write_tick(void)
{
    outbox_poll();
    if (cursor.active)
        move_cursor();
}

const struct ui_screen write_screen = {
    .name = "write", .enter = write_enter, .draw = write_draw,
    .event = write_event, .owns_drag = write_owns_drag, .tick = write_tick,
    .tick_hz = CHAT_TICK_HZ, .keep_awake = true,
};
