/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The programmer's page: one number in four bases, and a keypad or the bits
 * themselves below. */
#include "app.h"
#include "keypad.h"
#include "label.h"

enum { ID_WIDTH = ID_OWN, ID_SIGNED, ID_BITS, ID_GRID, ID_BASES };

static const struct { int base; const char *name; } bases[] = {
    { 16, "Hex" }, { 10, "Dec" }, { 8, "Oct" }, { 2, "Bin" },
};

static bool shows_grid;         /* the bits, not the keys */
static struct rect numbers_area, grid_area;

/* ---- the keys ---- */

/* Digits are their characters; operations follow them */
enum {
    CODE_OPERATION = 128,
    CODE_INVERT = CODE_OPERATION + BITS_OPERATIONS,
    CODE_NEGATE, CODE_BACKSPACE, CODE_CLEAR, CODE_EQUALS,
};

#define OPERATION(name) { CODE_OPERATION + (name), ROLE_OPERATOR }

static const struct key keys[] = {
    { 'A', ROLE_DIGIT }, { 'B', ROLE_DIGIT }, { 'C', ROLE_DIGIT },
    { 'D', ROLE_DIGIT }, { 'E', ROLE_DIGIT }, { 'F', ROLE_DIGIT },

    { '7', ROLE_DIGIT }, { '8', ROLE_DIGIT }, { '9', ROLE_DIGIT },
    { CODE_BACKSPACE, ROLE_FUNCTION }, { CODE_CLEAR, ROLE_CLEAR },
    { CODE_INVERT, ROLE_FUNCTION },

    { '4', ROLE_DIGIT }, { '5', ROLE_DIGIT }, { '6', ROLE_DIGIT },
    OPERATION(BITS_MULTIPLY), OPERATION(BITS_DIVIDE), OPERATION(BITS_AND),

    { '1', ROLE_DIGIT }, { '2', ROLE_DIGIT }, { '3', ROLE_DIGIT },
    OPERATION(BITS_ADD), OPERATION(BITS_SUBTRACT), OPERATION(BITS_OR),

    { CODE_NEGATE, ROLE_FUNCTION }, { '0', ROLE_DIGIT },
    OPERATION(BITS_SHIFT_LEFT), OPERATION(BITS_SHIFT_RIGHT),
    OPERATION(BITS_XOR), { CODE_EQUALS, ROLE_EQUALS },
};

static const char *key_label(int code)
{
    static const char *const labels[] = {
        [BITS_ADD] = SIGN_PLUS, [BITS_SUBTRACT] = SIGN_MINUS,
        [BITS_MULTIPLY] = SIGN_TIMES, [BITS_DIVIDE] = SIGN_DIVIDE,
        [BITS_AND] = "&", [BITS_OR] = "|", [BITS_XOR] = "^",
        [BITS_SHIFT_LEFT] = "<<", [BITS_SHIFT_RIGHT] = ">>",
        [CODE_INVERT - CODE_OPERATION] = "~",
        [CODE_NEGATE - CODE_OPERATION] = SIGN_PLUS_MINUS,
        [CODE_BACKSPACE - CODE_OPERATION] = SIGN_BACKSPACE,
        [CODE_CLEAR - CODE_OPERATION] = UI_SMALL ? "Cl" : "Clr",
        [CODE_EQUALS - CODE_OPERATION] = SIGN_EQUALS,
    };
    static char digit[2];

    if (code >= CODE_OPERATION)
        return labels[code - CODE_OPERATION];
    digit[0] = code;
    return digit;
}

static int digit_value(int code)
{
    return code <= '9' ? code - '0' : code - 'A' + 10;
}

static bool key_is_on(int code)
{
    return code > CODE_OPERATION &&
           code - CODE_OPERATION == state.bits.operation;
}

static bool key_is_off(int code)
{
    return code < CODE_OPERATION && digit_value(code) >= state.bits.base;
}

static const struct keypad keypad = {
    .keys = keys, .columns = 6, .rows = ARRAYLEN(keys) / 6,
    .label = key_label, .is_on = key_is_on, .is_off = key_is_off,
    .first_id = ID_KEYS,
};

/* false: nothing could be done */
static bool press(int code)
{
    struct bits *bits = &state.bits;

    if (code < CODE_OPERATION)
        return bits_type(bits, digit_value(code));
    switch (code) {
    case CODE_INVERT:
        bits_invert(bits);
        return true;
    case CODE_NEGATE:
        bits_negate(bits);
        return true;
    case CODE_BACKSPACE:
        bits_backspace(bits);
        return true;
    case CODE_CLEAR:
        bits_clear(bits);
        return true;
    }
    bool worked = code == CODE_EQUALS
                  ? bits_equals(bits)
                  : bits_operate(bits, code - CODE_OPERATION);
    if (!worked)
        ui_toast(ui_tr(CALC_ERROR_DIVIDE_BY_ZERO));
    return worked;
}

/* The digits are said as they are typed; what an operation gives, by the
 * number line */
static void press_and_say(int code)
{
    if (press(code) && ui_speaks())
        keypad_say(&keypad, code);
}

/* ---- the numbers ---- */

/* As many groups of digits as fit, with two dots for those left out: the low
 * end counts more than the high */
static const char *low_groups(char *text, int width)
{
    char *start = text, *space;

    while (ui_text_width(start) > width &&
           (space = rb->strchr(start + 2, ' ')) != NULL) {
        start = space - 2;
        start[0] = start[1] = '.';
    }
    return start;
}

/* One by one, "1 0 1 1", unless it is a decimal number */
static void say_digits(struct rect r, const char *text, int base)
{
    char words[2 * BITS_TEXT_SIZE];
    int length = 0;

    for (; *text; text++) {
        words[length++] = *text;
        if (base != 10)
            words[length++] = ' ';
    }
    words[length] = '\0';
    ui_spoken(r, words);
}

static void draw_number(struct rect r, int index)
{
    char text[BITS_TEXT_SIZE];
    int id = ID_BASES + index;
    bool typed_in = bases[index].base == state.bits.base;
    ui_color color = typed_in ? ui_colors.text : ui_colors.text_dim;

    ui_target(r, id);
    if (typed_in && !state.bits.typing)
        ui_say_changes(r);
    if (typed_in || ui_is_pressed(id))
        ui_fill_round(r, ui_metrics.radius / 2, ui_colors.surface);
    if (ui_is_focused(id))
        ui_outline_round(r, ui_metrics.radius / 2, 1, ui_colors.accent);
    r = rect_inset(r, UI_SMALL ? 3 : 6, 0);
    ui_text(rect_cut_left(&r, ui_text_width("Hex ") + 2), bases[index].name,
            typed_in ? ui_colors.accent : ui_colors.text_dim, UI_LEFT);

    bits_format(&state.bits, state.bits.value, bases[index].base, text);
    if (ui_is_read())
        say_digits(r, text, bases[index].base);
    else {
        ui_number_signs(text);
        ui_text(r, low_groups(text, r.w), color, UI_RIGHT);
    }
}

/* ---- the bits, eight in a row ---- */

#define GRID_COLUMNS 8

static int focused_bit = 7;     /* the bit the keys are on */

static int grid_rows(void)
{
    return state.bits.width / GRID_COLUMNS;
}

static struct rect bit_rect(int bit)
{
    struct rect cells = grid_area;
    bool mirrored = ui_mirror_pause();

    rect_cut_left(&cells, ui_text_width("63 "));
    cells = rect_cell(cells, GRID_COLUMNS - 1 - bit % GRID_COLUMNS,
                      GRID_COLUMNS, grid_rows() - 1 - bit / GRID_COLUMNS,
                      grid_rows(), UI_SMALL ? 2 : 4);
    ui_mirror_resume(mirrored);
    return cells;
}

static void draw_bit(int bit)
{
    struct rect r = bit_rect(bit);
    bool on = (state.bits.value >> bit) & 1;
    bool focused = ui_is_focused(ID_GRID) && bit == focused_bit;
    int radius = MIN(r.h / 3, ui_metrics.radius / 2);
    int digit = MIN(r.h * 3 / 5, UI_SMALL ? 8 : 14);

    ui_fill_round(r, radius, on ? ui_colors.accent : ui_colors.surface_high);
    if (focused)
        ui_outline_round(rect_inset(r, -1, -1), radius + 1, 2,
                         ui_colors.text);
    ui_digits(rect_centered(r, r.w, digit), on ? "1" : "0",
              on ? ui_colors.on_accent : ui_colors.text_dim, UI_CENTER);
}

static void name_bit(void)
{
    char name[24];

    if (!ui_is_read())
        return;
    rb->snprintf(name, sizeof(name), "%d: %d", focused_bit,
                 (int)(state.bits.value >> focused_bit) & 1);
    ui_name(ID_GRID, name);
}

static void draw_grid(void)
{
    char number[4];

    ui_target(grid_area, ID_GRID);
    name_bit();
    for (int bit = 0; bit < state.bits.width; bit++) {
        if (bit % GRID_COLUMNS == GRID_COLUMNS - 1) {
            struct rect line = bit_rect(bit);
            line.x = grid_area.x;
            line.w = ui_text_width("63");
            rb->snprintf(number, sizeof(number), "%d", bit);
            ui_text(line, number, ui_colors.text_dim, UI_RIGHT);
        }
        draw_bit(bit);
    }
}

/* The bit whose cell is nearest */
static int bit_at(int x, int y)
{
    int nearest = 0, shortest = INT_MAX;

    for (int bit = 0; bit < state.bits.width; bit++) {
        struct rect r = bit_rect(bit);
        int distance = abs(rect_mid_x(r) - x) + abs(rect_mid_y(r) - y);
        if (distance < shortest) {
            shortest = distance;
            nearest = bit;
        }
    }
    return nearest;
}

/* false: past the top or bottom, the focus leaves the grid */
static bool move_bit(enum ui_event_type direction)
{
    int row = focused_bit / GRID_COLUMNS, column = focused_bit % GRID_COLUMNS;

    if (direction == UI_KEY_LEFT)
        column = (column + 1) % GRID_COLUMNS;
    else if (direction == UI_KEY_RIGHT)
        column = (column + GRID_COLUMNS - 1) % GRID_COLUMNS;
    else
        row += direction == UI_KEY_UP ? 1 : -1;
    if (row < 0 || row >= grid_rows())
        return false;
    focused_bit = row * GRID_COLUMNS + column;
    ui_redraw_rect(rect_inset(grid_area, -2, -2));
    return true;
}

/* ---- the screen ---- */

static void draw_options(struct rect bar)
{
    const int gap = UI_SMALL ? 2 : 6;
    char width[32];
    struct rect button = rect_column(bar, 0, 3, gap);

    rb->snprintf(width, sizeof(width), ui_tr(CALC_WIDTH), state.bits.width);
    if (UI_TIGHT && !ui_is_read() &&
        ui_text_width(width) + 2 * gap > button.w)
        rb->snprintf(width, sizeof(width), "%d", state.bits.width);
    ui_button(button, width, UI_SECONDARY, ID_WIDTH);
    ui_button(rect_column(bar, 1, 3, gap),
              has_large_font() && !ui_is_read() ? "+/-"
                                                : ui_tr(CALC_SIGN),
              state.bits.is_signed ? UI_PRIMARY : UI_SECONDARY, ID_SIGNED);
    ui_spoken_state(rect_column(bar, 1, 3, gap), state.bits.is_signed);
    const char *other = ui_tr(shows_grid ? CALC_KEYS : CALC_BITS_BUTTON);
    if (has_large_font() && !ui_is_read())
        other = shows_grid ? "12" : "01";
    ui_button(rect_column(bar, 2, 3, gap), other, UI_SECONDARY, ID_BITS);
}

static void bits_draw(void)
{
    struct rect area = ui_screen_area(), bar = area;
    int line = ui_metrics.text + (UI_SMALL ? 0 : 2);

    if (has_large_font())
        line = ui_metrics.text - 4;     /* a large font: the keys need room */
    bar.h = ui_metrics.header;
    bar = rect_inset(bar, 0, UI_SMALL ? 0 : 5);
    bar = ui_inside_corners(bar, bar.h / 2);
    ui_header(&area, "", false);
    rect_cut_left(&bar, (UI_TOUCH ? ui_metrics.header : ui_metrics.icon) +
                        ui_metrics.gap);
    draw_options(bar);

    bool mirrored = ui_mirror_pause();
    rect_cut_top(&area, UI_SMALL ? 1 : 3);
    numbers_area = rect_cut_top(&area, line * ARRAYLEN(bases));
    for (unsigned i = 0; i < ARRAYLEN(bases); i++)
        draw_number(rect_row(numbers_area, i, ARRAYLEN(bases), 0), i);
    rect_cut_top(&area, UI_SMALL ? 3 : 8);
    if (!UI_TOUCH)
        rect_cut_bottom(&area, 3);

    if (shows_grid) {
        int row_height = UI_SMALL ? 16 : 30;
        grid_area = rect_cut_top(&area, MIN(area.h, grid_rows() * row_height));
        draw_grid();
    } else
        keypad_draw(area, &keypad);
    ui_mirror_resume(mirrored);
}

static void next_width(void)
{
    int width = state.bits.width == 64 ? 8 : state.bits.width * 2;

    bits_set_width(&state.bits, width);
    focused_bit = MIN(focused_bit, width - 1);
}

static bool activated(const struct ui_event *event)
{
    int target = event->target;
    int code = keypad_code(&keypad, target);

    if (code) {
        int operation = state.bits.operation;
        press_and_say(code);
        if (operation == state.bits.operation)
            ui_redraw_rect(numbers_area);       /* no key looks different */
        return true;
    }
    if (target >= ID_BASES && target < ID_BASES + (int)ARRAYLEN(bases)) {
        state.bits.base = bases[target - ID_BASES].base;
        state.bits.typing = false;
        return true;
    }
    switch (target) {
    case ID_WIDTH:
        next_width();
        return true;
    case ID_SIGNED:
        state.bits.is_signed = !state.bits.is_signed;
        return true;
    case ID_BITS:
        shows_grid = !shows_grid;
        return true;
    case ID_GRID:
        if (!ui_is_focused(ID_GRID))
            focused_bit = bit_at(event->x, event->y);
        bits_flip(&state.bits, focused_bit);
        return true;
    default:
        return false;
    }
}

/* As on the other keypads: with keys any key held means =, and backspace
 * held clears */
static bool held(const struct ui_event *event)
{
    int code = keypad_code(&keypad, event->target);

    if (!code)
        return false;
    if (code == CODE_BACKSPACE)
        press_and_say(CODE_CLEAR);
    else if (ui_is_focused(event->target))
        press_and_say(CODE_EQUALS);
    else
        press_and_say(code);
    return true;
}

static bool bits_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_ACTIVATE:
        return activated(event);
    case UI_ACTIVATE_LONG:
        return held(event);
    case UI_KEY_UP:
    case UI_KEY_DOWN:
    case UI_KEY_LEFT:
    case UI_KEY_RIGHT:
        return ui_is_focused(ID_GRID) && move_bit(event->type);
    case UI_KEY_MENU:
        open_app_menu();
        return true;
    default:
        return false;
    }
}

static void bits_enter(void)
{
    keypad_use_colors();
    ui_set_focus(keypad_target(&keypad, '5'));
}

const struct ui_screen bits_screen = {
    .name = "programmer", .enter = bits_enter, .draw = bits_draw,
    .event = bits_event, .grid = true,
};
