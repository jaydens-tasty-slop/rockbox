/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What is drawn again after a key: all of the screen, unless its handler said
 * what changed. That the focus moved doesn't say it. */
#include "../../testing/check.h"
#include "../ui/ui_internal.h"
#include "redraw/library.h"
#include "redraw/panic.h"

/* ---- the player ---- */

static volatile long tick;
static struct rect updated;             /* since the last press */
static struct rect first_updated;       /* a frame's own, before what moved */

static void set_viewport(struct viewport *viewport) { (void)viewport; }
static void set_font(int font) { (void)font; }
static void nothing(void) {}
static void update_all(void)
{
    updated = (struct rect){ 0, 0, LCD_WIDTH, LCD_HEIGHT };
}

static void update(int x, int y, int width, int height)
{
    struct rect r = { x, y, width, height };

    if (rect_is_empty(updated))
        first_updated = r;
    updated = rect_is_empty(updated) ? r : rect_union(updated, r);
}

static void post(long id, intptr_t data) { (void)id; (void)data; }

const struct loop_api loop_api = { &tick, set_viewport, set_font, update_all, update,
                                   nothing, nothing, post, add_event, remove_event };

void panicf(const char *format, ...) { (void)format; }

struct ui_colors ui_colors;
struct ui_metrics ui_metrics = { .row = 24, .target = 24 };

/* ---- a screen: a row of buttons, and a list under it ---- */

#define ROWS 30
enum { ID_ONE = 1, ID_TWO, ID_ROWS };

static const struct rect two = { 60, 0, 40, 24 };
static struct ui_list list;

static void draw_list_row(struct rect r, int index, bool focused)
{
    (void)r; (void)index; (void)focused;
}

static void draw(void)
{
    ui_target((struct rect){ 0, 0, 40, 24 }, ID_ONE);
    ui_target(two, ID_TWO);
    ui_list((struct rect){ 0, 40, LCD_WIDTH, 160 }, &list);
}

static bool is_all(struct rect r)
{
    return r.w == LCD_WIDTH && r.h == LCD_HEIGHT;
}

/* ---- what handlers do ---- */

static bool change_only(void)
{
    return true;
}

static bool change_and_focus(void)
{
    ui_set_focus(ID_TWO);
    return true;
}

static bool only_focus(void)
{
    ui_set_focus_only(ID_TWO);
    return true;
}

static bool change_part(void)
{
    ui_redraw_rect((struct rect){ 200, 0, 20, 20 });
    return true;
}

static bool part_and_focus(void)
{
    ui_set_focus(ID_TWO);
    return change_part();
}

static bool nothing_to_do(void)
{
    return false;
}

/* 10 px to the right, in a language that is read from the right */
static bool scroll_mirrored(void)
{
    ui_mirrored = true;
    ui_scroll_rect((struct rect){ 0, 40, LCD_WIDTH, 160 }, 10, 0);
    CHECK(ui_mirrored);
    return true;
}

/* ---- and what is drawn then ---- */

static void all(void) { CHECK(is_all(updated)); }
static void part(void) { CHECK(updated.x == 200 && updated.w == 20); }

static void all_with_focus(void)
{
    all();
    CHECK(ui_focus() == ID_TWO);
}

static void two_buttons(void)
{
    CHECK(ui_focus() == ID_TWO);
    CHECK(!rect_is_empty(updated));
    CHECK(rect_bottom(updated) < 40);
    CHECK(rect_right(updated) >= rect_right(two));
}

static void buttons_and_part(void)
{
    CHECK(rect_bottom(updated) < 40);
    CHECK(rect_right(updated) == 220);
}

static void left_edge(void)
{
    CHECK(first_updated.x == 0 && first_updated.w == 10);
    CHECK(updated.w == LCD_WIDTH);
    ui_mirrored = false;
}

static void rows(void)
{
    CHECK(ui_focus() == ID_ROWS + 1);
    CHECK(updated.y < 60);
    CHECK(updated.h <= list.area.h + 4);
    CHECK(rect_bottom(updated) >= rect_bottom(list.area));
}

/* Each with the focus on a target, one press, and the handler */
static const struct {
    int focus;
    enum ui_event_type key;
    bool (*handler)(void);              /* NULL: the list's */
    void (*check)(void);
} presses[] = {
    { ID_ONE, UI_KEY_SELECT, change_only, all },
    { ID_ONE, UI_KEY_SELECT, change_and_focus, all_with_focus },
    { ID_ONE, UI_KEY_SELECT, only_focus, two_buttons },
    { ID_ONE, UI_KEY_SELECT, change_part, part },
    { ID_ONE, UI_KEY_SELECT, part_and_focus, buttons_and_part },
    { ID_ONE, UI_KEY_RIGHT, nothing_to_do, two_buttons },   /* the library's */
    { ID_ONE, UI_KEY_SELECT, scroll_mirrored, left_edge },
    { ID_ROWS, UI_KEY_DOWN, NULL, rows },
};
static int current;

static bool event(const struct ui_event *event)
{
    return presses[current].handler ? presses[current].handler()
                                    : ui_list_event(&list, event);
}

/* The loop waits: it has drawn what the last step changed */
enum ui_input_result ui_input_get(struct ui_event *event, int timeout)
{
    static enum { FOCUS, PRESS, LOOK } step;

    if (timeout == 0)
        return UI_INPUT_NONE;
    switch (step++) {
    case FOCUS:
        ui_set_focus(presses[current].focus);
        return UI_INPUT_NONE;
    case PRESS:
        updated.w = 0;
        *event = (struct ui_event){ .type = presses[current].key };
        return UI_INPUT_EVENT;
    default:
        presses[current].check();
        step = FOCUS;
        if (++current == ARRAYLEN(presses))
            ui_quit();
        return UI_INPUT_NONE;
    }
}

int main(void)
{
    static const struct ui_screen screen = {
        .name = "test", .draw = draw, .event = event,
    };
    static const struct ui_app app = { .name = "test", .first = &screen };

    list = (struct ui_list){ .count = ROWS, .draw_row = draw_list_row,
                             .first_id = ID_ROWS };
    ui_run(&app);
    CHECK(current == ARRAYLEN(presses));
    return check_result();
}
