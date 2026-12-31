/* SPDX-License-Identifier: GPL-2.0-or-later */
/* An expression, its result and a keypad: the Basic and Sci tabs, and the
 * screen the tools use to have a number or a function typed. */
#include "app.h"
#include "display.h"
#include "keys.h"
#include "number.h"

enum { ID_DISPLAY = ID_OWN, ID_HISTORY };

static const struct entry_request *entry;       /* NULL: a tab */
static struct calculator entry_calculator;

static struct calculator *current(void)
{
    return entry ? &entry_calculator : &state.calculator;
}

/* ---- drawing ---- */

/* Where things were drawn, for touch and for drawing them again */
static struct rect display_area, expression_area;
static struct ui_anim result_rise;      /* percent of the way up */
static struct ui_anim page_slide;       /* pixels from its place */

#if UI_TOUCH && !defined(CALC_PAGES)
/* With keys the display itself is the way to the history */
static void draw_history_button(struct rect *line)
{
    struct rect icon = rect_cut_left(line, ui_metrics.icon);

    ui_target(icon, ID_HISTORY);
    ui_icon(icon, UI_ICON_CLOCK,
            ui_is_pressed(ID_HISTORY) ? ui_colors.accent : ui_colors.text_dim);
    rect_cut_left(line, ui_metrics.gap);
}
#endif

static void draw_expression(struct rect line)
{
    const struct calculator *calculator = current();
    const struct editor *editor = &calculator->editor;
    bool editing = ui_is_focused(ID_DISPLAY) ||
                   keys_are_scientific() ||
                   (entry && entry->is_function) ||
                   editor->cursor < editor->length;
    bool show_cursor = editing && !calculator->answered;

#if UI_TOUCH && !defined(CALC_PAGES)
    if (!entry)
        draw_history_button(&line);
#endif
    expression_area = line;
    /* a number alone is on the large line already */
    if (!editing && calculator_is_number(calculator)) {
#ifdef CALC_PAGES
        if (entry)                      /* there is no header */
            ui_text(line, entry->title, ui_colors.text_dim, UI_RIGHT);
#endif
        return;
    }
    expression_draw(line, editor->tokens,
                    show_cursor ? editor->cursor : EXPRESSION_NO_CURSOR,
                    calculator->answered ? ui_colors.text_dim
                                         : ui_colors.text);
}

static const char *error_text(enum calc_error error)
{
    static const ui_text_id texts[] = {
        [CALC_INCOMPLETE] = CALC_ERROR_INCOMPLETE,
        [CALC_MISSING_BRACKET] = CALC_ERROR_MISSING_BRACKET,
        [CALC_MISPLACED] = CALC_ERROR_MISPLACED,
        [CALC_BAD_NUMBER] = CALC_ERROR_BAD_NUMBER,
        [CALC_TOO_DEEP] = CALC_ERROR_TOO_LONG,
        [CALC_DIVIDE_BY_ZERO] = CALC_ERROR_DIVIDE_BY_ZERO,
        [CALC_TOO_LARGE] = CALC_ERROR_TOO_LARGE,
        [CALC_NOT_REAL] = CALC_ERROR_NOT_REAL,
        [CALC_UNDEFINED] = CALC_ERROR_UNDEFINED,
        [CALC_WHOLE_ONLY] = CALC_ERROR_WHOLE_ONLY,
    };

    return error == CALC_EMPTY ? "" : ui_tr(texts[error]);
}

/* The large line: an error, or the number as far as it goes */
static void draw_result(struct rect line)
{
    const struct calculator *calculator = current();
    bool so_far = !calculator->answered && !calculator_is_number(calculator);
    ui_color color = so_far ? ui_colors.text_dim : ui_colors.text;
    char text[NUMBER_TEXT_SIZE];
    struct rect previous = ui_clip(line);

    if (ui_anim_running(&result_rise)) {
        int percent = ui_anim_value(&result_rise);
        ui_animate(line);
        color = ui_mix(ui_colors.accent, color, percent);
        line.y += line.h * (100 - percent) / 100;
    }
    if (calculator->error)
        ui_text(line, error_text(calculator->error), ui_colors.negative,
                UI_RIGHT);
    else if (entry && entry->is_function)
        ui_text(line, ui_tr(CALC_FUNCTION_OF_X), ui_colors.text_dim, UI_RIGHT);
    else {
        calculator_shown_text(calculator, text);
        number_draw(rect_inset(line, 0, UI_SMALL ? 1 : 2), text, color);
    }
    ui_clip_restore(previous);
}

/* From the left in every language, as the keys are */
static void draw_display(struct rect r)
{
    bool mirrored = ui_mirror_pause();
    int height = ui_metrics.text + (UI_SMALL ? 2 : 6);
    struct rect line;

    display_area = r;
    ui_target(r, UI_TOUCH ? 0 : ID_DISPLAY);
    if (ui_is_focused(ID_DISPLAY))
        ui_outline_round(rect_inset(r, -2, 0), ui_metrics.radius, 1,
                         ui_colors.accent);
#ifdef CALC_PAGES
    rect_cut_top(&r, 3);
    height = ui_metrics.text;
#endif
    line = rect_cut_top(&r, height);
    draw_expression(ui_bar_inside_corners(line));
    rect_cut_bottom(&r, UI_SMALL ? 2 : 4);
    if (current()->answered || current()->error)
        ui_say_changes(r);
    draw_result(ui_inside_corners(r, 0));
    ui_mirror_resume(mirrored);
}

/* With CALC_PAGES the keys go almost to the edge of the glass */
#define KEYS_MARGIN 6
/* The large digits with the space around them, below the sum */
#define RESULT_HEIGHT 34

static void calculator_draw(void)
{
    struct rect area = ui_screen_area();
#ifdef CALC_PAGES
    struct rect display = ui_header_room(&area, entry ? entry->title
                                                      : ui_tr(CALC_NAME));
    int short_of = ui_metrics.text + RESULT_HEIGHT - display.h;
    if (short_of > 0)           /* a large font takes nothing off the result */
        display.h += rect_cut_top(&area, short_of).h;
    display.w = LCD_WIDTH - KEYS_MARGIN - display.x;
    draw_display(display);
    area = rect_inset(area, KEYS_MARGIN - ui_metrics.margin, 0);
#else
    int result_height = UI_SMALL ? 20 : 46;

    if (entry)
        ui_header(&area, entry->title, false);
    else
        tabs_draw(&area);
    rect_cut_top(&area, UI_SMALL ? 2 : 4);
    draw_display(rect_cut_top(&area, ui_metrics.text + result_height));
    rect_cut_top(&area, UI_SMALL ? 1 : 4);
    if (!UI_TOUCH)
        rect_cut_bottom(&area, 3);      /* where the focus is drawn */
#endif
    if (ui_anim_running(&page_slide)) {
        ui_animate((struct rect){ 0, area.y, LCD_WIDTH, LCD_HEIGHT - area.y });
        area = rect_offset(area, ui_anim_value(&page_slide), 0);
    }
    keypad_draw(area, keys_keypad());
}

static void redraw_display(void)
{
    ui_redraw_rect(rect_inset(display_area, -3, -1));
}

/* ---- the entry screen's OK ---- */

/* A function is accepted unless it is badly written: it need not have a
 * value at every x */
static void accept_function(void)
{
    struct calculator *calculator = current();
    enum calc_error error = evaluate(calculator->editor.tokens,
                                     &calculator->values).error;
    bool well_written = error == CALC_OK || error == CALC_EMPTY ||
                        error >= CALC_DIVIDE_BY_ZERO;

    if (!well_written) {
        calculator->error = error;
        return;
    }
    calculator_close_brackets(calculator);
    entry->done(calculator->editor.tokens, 0);
    ui_pop();
}

static void accept_number(void)
{
    struct calculator *calculator = current();

    if (!calculator->answered)
        calculator_press(calculator, KEY_EQUALS, NULL);
    if (calculator->error)
        return;
    /* nothing typed is 0 */
    entry->done(calculator->editor.tokens, calculator->shown);
    ui_pop();
}

static void accept_entry(void)
{
    if (entry->is_function)
        accept_function();
    else
        accept_number();
}

/* ---- keys ---- */

/* A new answer comes up from below */
static void show_answer(bool was_answered)
{
    ui_anim_start(&result_rise, was_answered ? 40 : 0, 100, HZ / 5,
                  UI_EASE_OUT);
}

#ifdef CALC_PAGES
static void open_menu(void);

/* false: a key like the others */
static bool press_page_key(int code)
{
    if (code != KEY_PAGE && code != KEY_MENU)
        return false;
    if (code == KEY_MENU)
        open_menu();
    keys_turn_page();
    return true;
}

/* A swipe across the keys, not the display */
static bool swipe_turns_page(const struct ui_event *event)
{
    if (!ui_swipe(event) || event->start_y < rect_bottom(display_area))
        return false;
    keys_turn_page();
    return true;
}
#else
static bool press_page_key(int code) { (void)code; return false; }
static bool swipe_turns_page(const struct ui_event *event)
{
    (void)event;
    return false;
}
#endif

static void press(int key)
{
    int code = keys_code(key);
    bool was_answered = current()->answered;

    if (press_page_key(code))
        return;

    if (keys_change_layer(code))
        return;                         /* all the keys look different */
    if (entry && code == KEY_EQUALS) {
        accept_entry();
        return;
    }
    if (calculator_press(current(), code, &state.history) &&
        ui_speaks())
        keypad_say(keys_keypad(), key);
    result_rise.duration = 0;
    if (code == KEY_EQUALS && current()->answered)
        show_answer(was_answered);

    bool keys_changed = keys_leave_layer(code) || code == KEY_ANGLE ||
                        (code >= KEY_MEMORY_CLEAR &&
                         code <= KEY_MEMORY_SUBTRACT);
    if (!keys_changed)
        redraw_display();
}

static bool key_activated(const struct ui_event *event)
{
    int key = keypad_code(keys_keypad(), event->target);

    if (!key)
        return false;
    press(key);
    return true;
}

/* Held: backspace clears. With keys any other means =, which saves the way
 * there; a slow finger just presses the key. */
static bool key_held(const struct ui_event *event)
{
    int key = keypad_code(keys_keypad(), event->target);

    if (key == KEY_BACKSPACE)
        press(KEY_CLEAR);
    else if (ui_is_focused(event->target))
        press(KEY_EQUALS);
    else
        return key_activated(event);
    return true;
}

/* ---- the display ---- */

static void open_history(void)
{
    if (!entry)
        ui_push(&history_screen);
}

static bool cursor_key(const struct ui_event *event)
{
    if (!ui_is_focused(ID_DISPLAY))
        return false;
    calculator_move_cursor(current(), event->type == UI_KEY_LEFT ? -1 : 1);
    redraw_display();
    return true;
}

/* A finger puts the cursor where it is; on the result it opens the history */
static bool touch_display(const struct ui_event *event)
{
    const struct editor *editor = &current()->editor;

    if (!rect_contains(display_area, event->start_x, event->start_y))
        return false;
    if (event->start_y > rect_bottom(expression_area)) {
        if (event->type != UI_TOUCH_TAP)
            return false;
        open_history();
        return true;
    }
    int cursor = expression_cursor_at(expression_area, editor->tokens,
                                      editor->cursor, event->x);
    calculator_move_cursor(current(), cursor - editor->cursor);
    redraw_display();
    return true;
}

static void open_menu(void)
{
#ifdef CALC_PAGES
    int chosen = open_keys_menu(entry ? MENU_MEMORY : 0);

    if (chosen == MENU_HISTORY)
        open_history();
    else if (chosen == MENU_TOOLS)
        ui_push(&tools_screen);
    else if (chosen >= MENU_MEMORY && chosen < MENU_CLEAR)
        press(KEY_MEMORY_CLEAR + chosen - MENU_MEMORY);
#else
    open_app_menu();
#endif
}

static bool calculator_event(const struct ui_event *event)
{
    if ((!entry && tabs_event(event)) || swipe_turns_page(event))
        return true;
    switch (event->type) {
    case UI_ACTIVATE:
        if (event->target == ID_HISTORY || event->target == ID_DISPLAY) {
            open_history();
            return true;
        }
        return key_activated(event);
    case UI_ACTIVATE_LONG:
        return key_held(event);
    case UI_KEY_LEFT:
    case UI_KEY_RIGHT:
        return cursor_key(event);
    case UI_TOUCH_TAP:
    case UI_TOUCH_DRAG:
        return touch_display(event);
    case UI_KEY_MENU:
        open_menu();
        return true;
    default:
        return false;
    }
}

/* ---- entering ---- */

/* The first few times, say what the keys do that nothing on screen shows */
static void show_tip(void)
{
    static bool shown;

    if (!UI_TOUCH && !shown && state.starts < 3) {
        state.starts++;
        ui_toast(ui_tr(CALC_TIP_EQUALS));
    }
    shown = true;
}

static void calculator_enter(void)
{
    static int last_tab = -1;

    entry = NULL;
    keypad_use_colors();
    keys_begin(KEYS_CALCULATOR);
    if (last_tab >= 0 && last_tab != state.tab)
        ui_anim_page_in(&page_slide, tabs_direction() * LCD_WIDTH);
    last_tab = state.tab;
    show_tip();
    if (!tabs_have_focus())
        ui_set_focus(keypad_target(keys_keypad(), '5'));
}

const struct ui_screen calculator_screen = {
    .name = "calculator", .enter = calculator_enter, .draw = calculator_draw,
    .event = calculator_event, .grid = true,
};

static const struct ui_screen entry_screen = {
    .name = "entry", .enter = keypad_use_colors, .draw = calculator_draw,
    .event = calculator_event, .grid = true,
};

void entry_open(const struct entry_request *new_entry, const char *tokens)
{
    entry = new_entry;
    keys_begin(entry->is_function ? KEYS_FUNCTION : KEYS_NUMBER);
    calculator_reset(&entry_calculator);
    entry_calculator.values = state.calculator.values;
    entry_calculator.memory = state.calculator.memory;
    calculator_edit(&entry_calculator, tokens);
    ui_push(&entry_screen);
    ui_set_focus(keypad_target(keys_keypad(), '5'));
}

void entry_open_number(const struct entry_request *new_entry, double number)
{
    char text[NUMBER_TEXT_SIZE];

    number_format(text, number, NUMBER_KEPT_DIGITS);
    /* 0 is as good as nothing */
    entry_open(new_entry, number != 0 ? text : "");
    calculator_press(&entry_calculator, KEY_EQUALS, NULL);
}
