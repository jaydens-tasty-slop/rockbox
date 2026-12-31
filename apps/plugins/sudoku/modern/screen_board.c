/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The board, a row of numbers and a row of tools. By touch: tap a cell, tap
 * a number. With keys the direction keys go from the board to the rows below
 * it, and Select in the board goes to the numbers. */
#include "app.h"
#include "game.h"
#include "../../puzzles/touch/icon_bar.h"
#include "../../puzzles/touch/lettering.h"
#include "plugintexts/sudoku.h"

enum { ID_TOOLS = 1, ID_NUMBERS = 20, ID_BOARD = 40 };

enum tool {
    TOOL_BACK, TOOL_UNDO, TOOL_REDO, TOOL_PENCIL, TOOL_ERASE, TOOL_MENU,
    TOOLS
};

/* Where the direction keys are */
enum place { ON_BOARD, ON_NUMBERS, ON_TOOLS };

static enum place place;
static int chosen = CELLS / 2;          /* a cell */
static int number_key = 1, tool_key = TOOL_PENCIL;
static bool pencil;
static bool said_solved;
static bool keys_used;                  /* show where they are */
static long finger_landed;              /* tick */

static struct rect board_area, numbers_area, tools_area;

/* ---- layout ---- */

#define LOWEST_ROWS 80          /* the tools and the numbers, for a finger */

/* Cells differ by no pixel: the board is a multiple of 9 */
static void lay_out(void)
{
    struct rect screen = { 0, 0, LCD_WIDTH, LCD_HEIGHT };
    int room = UI_TOUCH ? MIN(LCD_WIDTH, LCD_HEIGHT - LOWEST_ROWS) : LCD_WIDTH;
    int side = room / SIDE * SIDE;
    int spare = LCD_HEIGHT - side;

    if (UI_TOUCH)
        tools_area = rect_cut_top(&screen, spare * 9 / 20);
    else
        tools_area = rect_cut_bottom(&screen, spare / 2);
    numbers_area = rect_cut_bottom(&screen, UI_TOUCH ? spare / 2
                                                     : spare - spare / 2);
    board_area = rect_centered(screen, side, side);
}

static struct rect cell_rect(int cell)
{
    return rect_cell(board_area, cell % SIDE, SIDE, cell / SIDE, SIDE, 0);
}

/* ---- the board ---- */

/* A colour for each number, told apart in light and dark */
static ui_color number_color(int number)
{
    static const ui_color hues[SIDE] = {
        0xE0393E, 0xE8820C, 0xB89A00, 0x3FA535, 0x14A098,
        0x2F86E6, 0x6F5BE0, 0xB44BD0, 0xD8478F,
    };

    return hues[number - 1];
}

/* What the board mixes from the look's colours, for a player that shows few
 * colours at a time: what matters most comes first */
enum mixed_color { CHOSEN, SAME_NUMBER, MEETS_CHOSEN, OWN_NUMBER, THIN_LINE,
                   THICK_LINE, BOARD, MIXED_COLORS };

static ui_color mixed_color(enum mixed_color which)
{
    ui_color board = ui_mix(ui_colors.background, ui_colors.surface, 40);

    switch (which) {
    case CHOSEN:
        return ui_mix(board, ui_colors.accent, 45);
    case SAME_NUMBER:
        return ui_mix(board, ui_colors.accent, 25);
    case MEETS_CHOSEN:
        return ui_mix(board, ui_colors.text, 9);
    case OWN_NUMBER:
        return ui_mix(ui_colors.accent, ui_colors.text, 25);
    case THIN_LINE:
        return ui_mix(ui_colors.background, ui_colors.text, 25);
    case THICK_LINE:
        return ui_mix(ui_colors.background, ui_colors.text, 75);
    default:
        return board;
    }
}

static void show_colors(void)
{
    ui_color colors[MIXED_COLORS + SIDE];
    int count = 0;

    for (int i = 1; i <= SIDE && settings.coloured_numbers; i++)
        colors[count++] = number_color(i);
    for (int i = 0; i < MIXED_COLORS; i++)
        colors[count++] = mixed_color(i);
    ui_use_colors(colors, count);
}

static ui_color cell_color(int cell)
{
    int number = game_number(chosen);

    if (cell == chosen)
        return mixed_color(CHOSEN);
    if (number && game_number(cell) == number)
        return mixed_color(SAME_NUMBER);
    if (game_cells_meet(cell, chosen))
        return mixed_color(MEETS_CHOSEN);
    return mixed_color(BOARD);
}

static ui_color ink_color(int cell)
{
    if (game_is_in_conflict(cell))
        return ui_colors.negative;
    if (settings.coloured_numbers)
        return number_color(game_number(cell));
    return game_is_given(cell) ? ui_colors.text : mixed_color(OWN_NUMBER);
}

/* As small numbers where they fit, else as dots in the numbers' places */
static void draw_marks(struct rect r, int marks)
{
    struct rect field = rect_inset(r, r.w / 9, r.h / 12);

    for (int number = 1; number <= SIDE; number++) {
        struct rect part = rect_cell(field, (number - 1) % 3, 3,
                                     (number - 1) / 3, 3, 0);
        char text[2] = { number + '0', '\0' };

        if (!(marks & 1 << number))
            continue;
        if (part.h >= 7)
            lettering(rect_mid_x(part), rect_mid_y(part) - 3, 5, text,
                      ui_colors.text_dim, UI_CENTER);
        else
            ui_fill(rect_centered(part, 2, 2), ui_colors.text_dim);
    }
}

static void draw_number(struct rect r, int cell)
{
    int height = r.h * 6 / 10;
    char text[2] = { game_number(cell) + '0', '\0' };
    ui_color color = ink_color(cell);

    lettering(rect_mid_x(r) + 1, r.y + (r.h - height) / 2, height, text,
              color, UI_CENTER);
    /* what the player entered is told apart without colour too */
    if (game_is_given(cell) && !game.editmode)
        lettering(rect_mid_x(r) + 2, r.y + (r.h - height) / 2, height, text,
                  color, UI_CENTER);
    if (game_is_in_conflict(cell))
        ui_fill((struct rect){ r.x + r.w / 5, rect_bottom(r) - 2 - r.h / 14,
                               r.w - r.w / 5 * 2, MAX(r.h / 14, 1) }, color);
}

static void draw_cell(int cell)
{
    struct rect r = cell_rect(cell);

    if (!ui_visible(r))
        return;
    ui_fill(r, cell_color(cell));
    if (game_number(cell))
        draw_number(r, cell);
    else if (settings.show_marks)
        draw_marks(r, game_marks(cell));
    if (cell == chosen)
        ui_outline_round(rect_inset(r, 1, 1), 2, place == ON_BOARD ? 2 : 1,
                         ui_colors.accent);
}

static void draw_lines(void)
{
    ui_color thin = mixed_color(THIN_LINE);
    ui_color thick = mixed_color(THICK_LINE);

    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i <= SIDE; i++) {
            bool edge_of_box = i % 3 == 0;
            int width = edge_of_box && board_area.w > 200 ? 2 : 1;
            int at = i * (board_area.w / SIDE) - (i == SIDE ? width : 0);
            struct rect across = board_area, down = board_area;

            if (edge_of_box != (pass == 1))
                continue;
            across.y += at;
            across.h = width;
            down.x += at;
            down.w = width;
            ui_fill(across, edge_of_box ? thick : thin);
            ui_fill(down, edge_of_box ? thick : thin);
        }
}

/* ---- the numbers and the tools ---- */

static void draw_number_key(int number)
{
    struct rect r = rect_column(numbers_area, number - 1, SIDE, 1);
    struct rect key = rect_inset(r, 0, r.h > 24 ? 2 : 1);
    int id = ID_NUMBERS + number, height = MIN(key.h * 6 / 10, key.w);
    bool focused = keys_used && place == ON_NUMBERS && number_key == number;
    bool in_marks = !game_number(chosen) &&
                    game_marks(chosen) & 1 << number;
    char text[2] = { number + '0', '\0' };
    ui_color color = focused || ui_is_pressed(id) ? ui_colors.on_accent
        : game_count_of(number) >= SIDE ? ui_colors.outline
        : settings.coloured_numbers ? number_color(number) : ui_colors.text;

    ui_target(r, id);
    ui_fill_round(key, key.w / 5, focused || ui_is_pressed(id)
                  ? ui_colors.accent
                  : pencil ? ui_colors.background : ui_colors.surface_high);
    if (pencil)
        ui_outline_round(key, key.w / 5, 1, ui_colors.outline);
    if (pencil)
        height = height * 3 / 4;
    lettering(rect_mid_x(key), rect_mid_y(key) - height / 2, height, text,
              color, UI_CENTER);
    if (in_marks)
        ui_fill((struct rect){ key.x + key.w / 4, rect_bottom(key) - 3,
                               key.w - key.w / 4 * 2, 2 }, ui_colors.accent);
}

static const struct picture *const pictures[TOOLS] = {
    &picture_back, &picture_undo, &picture_redo, &picture_pencil,
    &picture_erase, &picture_menu,
};

static void draw_tools(void)
{
    struct bar_button buttons[TOOLS];

    for (int tool = 0; tool < TOOLS; tool++)
        buttons[tool] = (struct bar_button){
            .id = ID_TOOLS + tool, .picture = pictures[tool],
            .on = tool == TOOL_PENCIL && pencil,
            .idle = (tool == TOOL_UNDO && !game_can_undo()) ||
                    (tool == TOOL_REDO && !game_can_redo()),
        };
    icon_bar(tools_area, buttons, TOOLS);
    if (keys_used && place == ON_TOOLS)
        ui_outline_round(rect_column(tools_area, tool_key, TOOLS, 0), 3, 1,
                         ui_colors.accent);
}

/* ---- for speech ---- */

/* "C4, 5": the column, the row, the number. The pencil marks follow the
 * pencil's name. */
static void write_cell(char *text, size_t size)
{
    int used = rb->snprintf(text, size, "%c%d", 'A' + chosen % SIDE,
                            chosen / SIDE + 1);

    if (game_number(chosen)) {
        rb->snprintf(text + used, size - used, ", %d%s", game_number(chosen),
                     game_is_in_conflict(chosen) ? ", Error" : "");
        return;
    }
    if (!game_marks(chosen) || !settings.show_marks)
        return;
    used += rb->snprintf(text + used, size - used, ", %s",
                         picture_name(&picture_pencil));
    for (int number = 1; number <= SIDE; number++)
        if (game_marks(chosen) & 1 << number)
            used += rb->snprintf(text + used, size - used, ", %d", number);
}

/* Where the direction keys are: the library's focus stays where it is */
static void say_place(void)
{
    char text[64];
    bool is_marked = !game_number(chosen) &&
                     game_marks(chosen) & 1 << number_key;

    if (place == ON_BOARD)
        write_cell(text, sizeof(text));
    else if (place == ON_NUMBERS)
        rb->snprintf(text, sizeof(text), "%d%s", number_key,
                     is_marked ? ", On" : "");
    else
        rb->snprintf(text, sizeof(text), "%s%s",
                     picture_name(pictures[tool_key]),
                     tool_key != TOOL_PENCIL ? "" : pencil ? ", On" : ", Off");
    ui_name(UI_ID_SCREEN, text);
    if (keys_used)
        ui_name(ui_focus(), text);
}

static void board_draw(void)
{
    /* a board and its keypad read the same way in every language */
    bool mirrored = ui_mirror_pause();

    lay_out();
    if (ui_is_read())
        say_place();
    ui_fill((struct rect){ 0, 0, LCD_WIDTH, LCD_HEIGHT },
            ui_colors.background);
    for (int cell = 0; cell < CELLS; cell++)
        draw_cell(cell);
    draw_lines();
    for (int number = 1; number <= SIDE; number++)
        draw_number_key(number);
    draw_tools();
    ui_mirror_resume(mirrored);
}

/* ---- playing ---- */

void board_screen_reset(void)
{
    place = ON_BOARD;
    chosen = CELLS / 2;
    pencil = false;
    said_solved = game_is_solved();
}

void board_screen_check(void)
{
    bool solved = !game.editmode && game_is_solved();

    if (solved && !said_solved)
        ui_toast(ui_tr(SUDOKU_SOLVED));
    said_solved = solved;
}

static void use_number(int number)
{
    if (game_is_given(chosen) && !game.editmode) {
        ui_toast(ui_tr(SUDOKU_NUMBER_IS_GIVEN));
        return;
    }
    if (pencil && game_number(chosen))
        ui_toast(ui_tr(SUDOKU_ERASE_FIRST));
    else if (pencil)
        game_toggle_mark(chosen, number);
    else
        game_enter(chosen, number, settings.tidy_marks);
    board_screen_check();
}

static void use_tool(enum tool tool)
{
    switch (tool) {
    case TOOL_BACK:
        ui_quit();
        break;
    case TOOL_UNDO:
        if (game_can_undo())
            chosen = game_undo();
        break;
    case TOOL_REDO:
        if (game_can_redo())
            chosen = game_redo();
        break;
    case TOOL_PENCIL:
        pencil = !pencil && !game.editmode;
        break;
    case TOOL_ERASE:
        game_erase(chosen);
        break;
    default:
        app_menu();
        break;
    }
    board_screen_check();
}

/* ---- keys ---- */

/* A step in a row of `count`, round its ends */
static int step(int from, int by, int count)
{
    return (from + by + count) % count;
}

static void move_on_board(int across, int down)
{
    int row = chosen / SIDE + down;

    if (row >= SIDE)
        place = ON_NUMBERS;
    else if (row < 0)
        place = ON_TOOLS;
    else
        chosen = row * SIDE + step(chosen % SIDE, across, SIDE);
}

static void move(int across, int down)
{
    if (place == ON_BOARD)
        move_on_board(across, down);
    else if (place == ON_NUMBERS) {
        number_key = step(number_key - 1, across, SIDE) + 1;
        if (down)
            place = down > 0 ? ON_TOOLS : ON_BOARD;
    } else {
        tool_key = step(tool_key, across, TOOLS);
        if (down)
            place = down > 0 ? ON_BOARD : ON_NUMBERS;
    }
}

static void select_here(void)
{
    if (place == ON_BOARD)
        place = ON_NUMBERS;
    else if (place == ON_TOOLS)
        use_tool(tool_key);
    else {
        use_number(number_key);
        if (!pencil)                    /* marks often come together */
            place = ON_BOARD;
    }
}

static bool key_event(const struct ui_event *event)
{
    keys_used = true;
    switch (event->type) {
    case UI_KEY_UP:          move(0, -1); break;
    case UI_KEY_DOWN:        move(0, 1); break;
    case UI_KEY_LEFT:        move(-1, 0); break;
    case UI_KEY_RIGHT:       move(1, 0); break;
    case UI_KEY_SELECT:      select_here(); break;
    case UI_KEY_SELECT_LONG:
    case UI_KEY_MENU:        app_menu(); break;
    default:                 return false;
    }
    return true;
}

/* ---- touch ---- */

static int cell_at(int x, int y)
{
    int size = board_area.w / SIDE;

    if (!rect_contains(board_area, x, y))
        return -1;
    return (y - board_area.y) / size * SIDE + (x - board_area.x) / size;
}

static bool touch_event(const struct ui_event *event)
{
    int cell = cell_at(event->start_x, event->start_y);

    if (event->type == UI_TOUCH_DOWN)
        finger_landed = *rb->current_tick;
    if (cell < 0 || (event->type != UI_TOUCH_TAP &&
                     event->type != UI_TOUCH_UP))
        return false;
    /* UP ends a drag or a hold: a hold ends in the cell it began in */
    if (event->type == UI_TOUCH_UP) {
        if (cell_at(event->x, event->y) != cell ||
            TIME_BEFORE(*rb->current_tick, finger_landed + HZ * 4 / 10))
            return false;
        pencil = !pencil && !game.editmode;
    }
    chosen = cell;
    place = ON_BOARD;
    keys_used = false;
    return true;
}

static bool board_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE && event->target >= ID_NUMBERS)
        use_number(event->target - ID_NUMBERS);
    else if (event->type == UI_ACTIVATE)
        use_tool(event->target - ID_TOOLS);
    else if (event->type >= UI_KEY_UP && event->type <= UI_KEY_MENU)
        return key_event(event);
    else
        return touch_event(event);
    return true;
}

static void board_enter(void)
{
    keys_used = !UI_TOUCH;
    show_colors();
}

const struct ui_screen board_screen = {
    .name = "board",
    .enter = board_enter,
    .draw = board_draw,
    .event = board_event,
    .grid = true,                       /* Left goes back when held */
};
