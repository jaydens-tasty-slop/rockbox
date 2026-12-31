/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A match of darts: who has how much left, the darts of this visit with what
 * to aim at next, and a key for every number. After a leg its result is in
 * the keys' place. */
#include "score.h"
#include "score_checkout.h"

/* For a finger on a tight screen the numbers are on two pages of ten */
#define HAS_PAGES UI_TIGHT_TOUCH
#define COLUMNS 5
#define ROWS    (HAS_PAGES ? 3 : 5)
#define NUMBERS_A_PAGE 10

/* The numbers' ids are the numbers */
enum { ID_BULL = BULL, ID_MISS = 30, ID_DOUBLE_BULL, ID_UNDO, ID_TWICE,
       ID_THRICE, ID_PAGE, ID_SLOTS = 40, ID_NEXT_LEG = 50, ID_TABLE };

/* With keys there is no header with an arrow to undo; by touch there is */
static const uint8_t last_row[COLUMNS] = {
#if HAS_PAGES                           /* 50 is x2 and Bull */
    ID_MISS, ID_BULL, ID_TWICE, ID_THRICE, ID_PAGE,
#else
    ID_MISS, ID_BULL, UI_TOUCH ? ID_DOUBLE_BULL : ID_UNDO, ID_TWICE, ID_THRICE,
#endif
};

static int times = 1;           /* what the next number counts */
static int last_number = 20;    /* back to it after x2 or x3 */
static bool on_second_page = true;      /* the 20 is there */

/* This visit: what was thrown, and then what to aim at */
static struct aim {
    dart darts[DARTS_A_VISIT];
    int count;                  /* 0: over */
} aim;

/* ---- names of darts ---- */

static void write_dart(char *text, size_t size, dart thrown)
{
    static const char *const prefixes[] = { "", "", "D", "T" };
    int number = dart_number(thrown);

    if (number == 0)
        rb->strlcpy(text, ui_tr(TABLETOP_MISS), size);
    else if (thrown == DART(2, BULL))
        rb->strlcpy(text, ui_tr(TABLETOP_BULL), size);
    else
        rb->snprintf(text, size, "%s%d", prefixes[dart_times(thrown)],
                     number);
}

/* ---- what to aim at ---- */

/* The way to finish, else the most points */
static void work_out_aim(void)
{
    const struct visit *visit = &state.darts.table.now;
    int left = state.darts.table.players[visit->player].left;
    int thrown = visit->count;

    memcpy(aim.darts, visit->darts, sizeof(aim.darts));
    if (darts_leg_is_over(&state.darts)) {
        aim.count = thrown;
        return;
    }
    aim.count = thrown + checkout_find(left, DARTS_A_VISIT - thrown,
                                       state.darts.rules.any_checkout,
                                       &aim.darts[thrown]);
    if (aim.count == thrown && left > 60)
        aim.darts[aim.count++] = DART(3, 20);
}

/* ---- layout ---- */

struct layout { struct rect players, slots, keys; };

static struct layout lay_out(struct rect area)
{
    struct layout layout;

    if (HAS_PAGES) {
        /* almost to the edge of the glass */
        area = rect_inset(area, 6 - ui_metrics.margin, 0);
        layout.keys = rect_cut_bottom(&area, ROWS * ui_metrics.target);
        rect_cut_bottom(&area, ui_metrics.gap / 2);
        layout.players = rect_row(area, 0, 2, 0);
        layout.slots = rect_row(area, 1, 2, 0);
        return layout;
    }
    int slot_height = ui_metrics.text + (UI_SMALL ? 3 : 6);
    /* what the names and lines need, and digits of a good size */
    int players_height = MIN(area.h * 34 / 100,
                             2 * ui_metrics.text + LCD_HEIGHT / 7);

    layout.players = rect_cut_top(&area, players_height);
    rect_cut_top(&area, ui_metrics.gap / 2);
    layout.slots = rect_cut_top(&area, slot_height);
    rect_cut_top(&area, ui_metrics.gap / 2);
    layout.keys = area;
    return layout;
}

/* ---- the players ---- */

/* Whoever has just thrown sees what it gave, the others their average */
static void write_player(char *text, size_t size, int player)
{
    const struct darts_player *of = &state.darts.table.players[player];
    const struct visit *last = &state.darts.table.last;
    int average = darts_average(of);

    if (last->result != VISIT_NONE && last->player == player &&
        state.darts.table.now.player != player) {
        rb->snprintf(text, size, ui_tr(visit_is_bust(last) ? TABLETOP_BUST
                                                           : TABLETOP_SCORED),
                     visit_points(last));
        return;
    }
    char number[8];
    write_average(number, average);
    rb->snprintf(text, size, ui_tr(TABLETOP_AVERAGE), number);
}

static void draw_player(struct rect r, int player)
{
    char detail[40], name[NAME_SIZE];
    const struct score_card card = {
        .name = player_name(name, &state.darts_names, player),
        .detail = detail,
        .score = state.darts.table.players[player].left,
        .stars = state.darts.rules.legs_to_win > 1
                 ? state.darts.table.players[player].legs : 0,
        .is_active = player == state.darts.table.now.player,
    };

    write_player(detail, sizeof(detail), player);
    score_card_draw(r, &card, UI_TOUCH ? ID_TABLE : 0);
}

/* Those who come next, a line for each; the whole list is on a tap */
static void draw_others(struct rect r, int current)
{
    int players = state.darts.rules.players;
    int height = ui_metrics.text + (UI_SMALL ? 0 : 2);
    int lines = MIN(r.h / height, players - 1);

    if (UI_TOUCH)
        ui_target(r, ID_TABLE);
    for (int i = 0; i < lines; i++) {
        int player = (current + 1 + i) % players;
        char left[8];

        rb->snprintf(left, sizeof(left), "%d",
                     state.darts.table.players[player].left);
        struct rect line = rect_row(r, i, lines, 0);
        ui_text(rect_cut_right(&line, ui_text_width(left) + 2), left,
                ui_colors.text_dim, UI_RIGHT);
        char name[NAME_SIZE];
        ui_text(line, player_name(name, &state.darts_names, player),
                ui_colors.text, UI_LEFT);
    }
}

/* Whose turn it is and who comes next, in a line */
static void draw_players_line(struct rect r)
{
    int players = state.darts.rules.players;
    int current = state.darts.table.now.player;
    int shown = MIN(players, 2);

    for (int i = 0; i < shown; i++) {
        int player = players > 2 ? (current + i) % players : i;
        struct rect half = rect_column(r, i, shown, 2 * ui_metrics.gap);
        ui_color color = player == current ? ui_colors.accent
                                           : ui_colors.text_dim;
        int height = half.h - 6;
        char left[8];

        rb->snprintf(left, sizeof(left), "%d",
                     state.darts.table.players[player].left);
        ui_digits(rect_centered(rect_cut_right(&half,
                                    ui_digits_width(height, left)),
                                LCD_WIDTH, height), left, color, UI_CENTER);
        rect_cut_right(&half, ui_metrics.gap / 2);
        ui_text(half, state.darts_names.of[player], color, UI_LEFT);
    }
}

static void draw_players(struct rect r)
{
    int players = state.darts.rules.players;
    int current = state.darts.table.now.player;

    if (players > 2) {
        draw_player(rect_cut_left(&r, r.w * 45 / 100), current);
        rect_cut_left(&r, ui_metrics.gap);
        draw_others(r, current);
        return;
    }
    for (int i = 0; i < players; i++)
        draw_player(rect_column(r, i, players, ui_metrics.gap), i);
}

/* ---- the darts of this visit ---- */

static void draw_slot(struct rect r, int index)
{
    bool is_thrown = index < state.darts.table.now.count;
    int radius = MIN(ui_metrics.radius, r.h / 2), id = ID_SLOTS + index;
    char name[16];

    if (is_thrown)
        ui_fill_round(r, radius, ui_colors.surface_high);
    else
        ui_outline_round(r, radius, 1, ui_colors.outline);
    if (index >= aim.count)
        return;
    if (!is_thrown) {
        if (index == state.darts.table.now.count)
            ui_target(r, id);
        if (ui_is_pressed(id) || ui_is_focused(id))
            ui_outline_round(r, radius, 2, ui_colors.accent);
    }
    write_dart(name, sizeof(name), aim.darts[index]);
    ui_text(r, name, is_thrown ? ui_colors.text : ui_colors.accent,
            UI_CENTER);
}

/* ---- the keys ---- */

/* 0: not a number */
static int number_of(int id)
{
    return id <= ID_BULL ? id : 0;
}

/* It has Latin letters only */
static bool is_in_system_font(const char *word)
{
    while (*word && !(*word & 0x80))
        word++;
    return !*word;
}

/* A number says what it counts for once x2 or x3 is chosen. A large font
 * has no room for that, or for the longer words. */
static void write_key(char *text, size_t size, int id, int width)
{
    bool is_wide = width >= ui_text_width("T20");

    if (id == ID_PAGE)
        rb->strlcpy(text, on_second_page ? "1-10" : "11-20", size);
    else if (id == ID_TWICE || id == ID_THRICE)
        rb->strlcpy(text, id == ID_TWICE ? "x2" : "x3", size);
    else if (number_of(id))
        write_dart(text, size, DART(is_wide ? times : 1, id));
    else
        write_dart(text, size, id == ID_MISS ? DART_MISS : DART(2, BULL));
    if (ui_text_width(text) <= width)
        return;
    if (id == ID_DOUBLE_BULL)
        rb->strlcpy(text, "50", size);
    else if (id == ID_MISS && (!UI_TIGHT || !is_in_system_font(text)))
        rb->strlcpy(text, "0", size);
}

/* A word that is too wide for its key even when drawn narrower, in the small
 * font of the system */
static void draw_small_word(struct rect r, const char *text, ui_color color)
{
    struct rect line = { 0, 0, ui_text_width(text), ui_metrics.text };
    int width, height;

    /* ui_text() measures with the large font: in the middle by hand */
    rb->lcd_setfont(FONT_SYSFIXED);
    rb->lcd_getstringsize(text, &width, &height);
    line.x = rect_mid_x(r) - width / 2;
    line.y = rect_mid_y(r) - height / 2;
    ui_text(line, text, color, UI_LEFT);
    rb->lcd_setfont(FONT_UI);
}

static void draw_key(struct rect r, int id)
{
    bool is_chosen = (id == ID_TWICE && times == 2) ||
                     (id == ID_THRICE && times == 3);
    bool is_possible = !number_of(id) || dart_is_possible(DART(times, id));
    ui_color fill = is_chosen ? ui_colors.accent
                  : ui_is_pressed(id) ? ui_colors.surface_high
                  : ui_colors.surface;
    int radius = MIN(ui_metrics.radius, r.h / 2);
    char name[16];

    ui_target(r, id);
    if (id == ID_PAGE)
        ui_name(id, on_second_page ? "1 to 10" : "11 to 20");
    ui_fill_round(r, radius, fill);
    if (ui_is_focused(id))
        ui_outline_round(r, radius, 2, is_chosen ? ui_colors.text
                                                 : ui_colors.accent);
    if (id == ID_UNDO) {
        ui_icon(rect_centered(r, ui_metrics.icon, ui_metrics.icon),
                UI_ICON_UNDO, ui_colors.text_dim);
        return;
    }
    /* beside the numbers of a page they would look switched off */
    bool is_dim = id >= ID_MISS && !HAS_PAGES;
    ui_color color = is_chosen ? ui_colors.on_accent
                   : is_dim || !is_possible ? ui_colors.text_dim
                   : ui_colors.text;
    if (is_chosen)
        ui_spoken_state(r, true);
    write_key(name, sizeof(name), id, r.w);
    /* a large font is higher than the keys, and the focus would cut into it */
    if (UI_TIGHT && ui_metrics.text > r.h && number_of(id) &&
        times == 1)
        ui_digits(rect_centered(r, r.w, r.h - 8), name, color, UI_CENTER);
    else if (id == ID_MISS && ui_text_least_width(name) > r.w)
        draw_small_word(r, name, color);
    else
        ui_text(r, name, color, UI_CENTER);
}

static void draw_keys(struct rect r)
{
    int first = HAS_PAGES && on_second_page ? NUMBERS_A_PAGE + 1 : 1;
    bool mirrored = ui_mirror_pause();  /* a keypad */

    for (int i = 0; i < COLUMNS * ROWS; i++) {
        int row = i / COLUMNS, column = i % COLUMNS;

        draw_key(rect_cell(r, column, COLUMNS, row, ROWS,
                           UI_SMALL ? 2 : ui_metrics.gap / 2),
                 row < ROWS - 1 ? first + i : last_row[column]);
    }
    ui_mirror_resume(mirrored);
}

/* ---- the result ---- */

static void draw_result(struct rect r)
{
    const struct visit *last = &state.darts.table.now;
    const struct darts_player *winner =
        &state.darts.table.players[last->player];
    bool is_all = darts_match_is_over(&state.darts);
    struct rect buttons = ui_cut_button_row(&r);
    char title[NAME_SIZE + 40], detail[80], name[NAME_SIZE];
    char points[8], average[8];

    ui_buttons_in(buttons,
                  (struct ui_choice){ ui_tr(TABLETOP_UNDO), UI_SECONDARY,
                                      ID_UNDO },
                  (struct ui_choice){ ui_tr(is_all ? TABLETOP_NEW_MATCH
                                                   : TABLETOP_NEXT_LEG),
                                      UI_PRIMARY, ID_NEXT_LEG });
    rb->snprintf(title, sizeof(title),
                 ui_tr(is_all ? TABLETOP_WINS : TABLETOP_WINS_LEG),
                 player_name(name, &state.darts_names, last->player));
    rb->snprintf(points, sizeof(points), "%d", visit_points(last));
    write_average(average, darts_average(winner));
    ui_format(detail, sizeof(detail), ui_tr(TABLETOP_FINISHED), points,
              average);
    ui_message(r, UI_ICON_NONE, title, detail);
}

/* ---- the screen ---- */

static void draw(void)
{
    struct rect area = ui_screen_area();
    struct layout layout;
    char title[32];

    if (UI_TOUCH) {
        if (state.darts.rules.legs_to_win > 1)
            rb->snprintf(title, sizeof(title), ui_tr(TABLETOP_LEG),
                         state.darts.table.leg + 1);
        else
            rb->snprintf(title, sizeof(title), "%d",
                         state.darts.rules.start);
        ui_header_action(&area, title, true, UI_ICON_UNDO, ID_UNDO);
    } else {                            /* no header: the room is short */
        rect_cut_top(&area, MAX(ui_metrics.margin / 2, ui_corner_rows()));
        rect_cut_bottom(&area, ui_metrics.margin / 2);
    }
    layout = lay_out(area);
    if (HAS_PAGES)
        draw_players_line(layout.players);
    else
        draw_players(layout.players);
    for (int i = 0; i < DARTS_A_VISIT; i++)
        draw_slot(rect_column(layout.slots, i, DARTS_A_VISIT,
                              ui_metrics.gap), i);
    if (darts_leg_is_over(&state.darts))
        draw_result(layout.keys);
    else
        draw_keys(layout.keys);
}

static void enter(void)
{
    static bool knows_the_way_out;

    state.last_screen = LAST_DARTS;
    work_out_aim();
    if (!UI_TOUCH && !knows_the_way_out)
        ui_toast(ui_tr(UI_HOLD_LEFT));
    knows_the_way_out = true;
}

/* ---- events ---- */

static void explain_bust(void)
{
    static const ui_text_id busts[] = {
        [VISIT_TOO_MUCH] = TABLETOP_BUST_TOO_MUCH,
        [VISIT_ONE_LEFT] = TABLETOP_BUST_ONE_LEFT,
        [VISIT_NO_DOUBLE] = TABLETOP_BUST_NOT_DOUBLE,
    };
    const struct visit *last = &state.darts.table.last;

    if (visit_is_bust(last))
        ui_toast(ui_tr(busts[last->result]));
}

/* "T20. 441" */
static const char *dart_words(dart thrown, int player)
{
    static char text[32];

    write_dart(text, sizeof(text) - 12, thrown);
    rb->snprintf(text + rb->strlen(text), 12, ". %d",
                 state.darts.table.players[player].left);
    return text;
}

static void hit(dart thrown)
{
    int player = state.darts.table.now.player;

    if (!dart_is_possible(thrown)) {
        ui_toast(ui_tr(TABLETOP_NO_TREBLE_BULL));
        return;
    }
    if (!darts_throw(&state.darts, thrown))
        return;
    times = 1;
    ui_say(dart_words(thrown, player));
    ui_log("dart %d left %d", dart_value(thrown),
           state.darts.table.players[0].left);
    if (darts_leg_is_over(&state.darts))
        ui_set_focus(ID_NEXT_LEG);
    else if (state.darts.table.now.count == 0)
        explain_bust();
}

static void undo(void)
{
    times = 1;
    if (darts_undo(&state.darts))
        ui_say("OK");
    else
        ui_toast(ui_tr(TABLETOP_NOTHING_TO_UNDO));
}

static void start_new_match(void)
{
    if (!darts_match_is_over(&state.darts) &&
        !ui_confirm(ui_tr(TABLETOP_END_MATCH)))
        return;
    state.darts_is_on = 0;
    ui_pop();
    darts_setup_open();
}

static void go_on(void)
{
    if (darts_match_is_over(&state.darts)) {
        start_new_match();
        return;
    }
    darts_next_leg(&state.darts);
    ui_set_focus(last_number);
}

static void change_names(void)
{
    names_open(&state.darts_names, &state.darts.rules.players, true);
}

static void open_menu(void)
{
    const char *const entries[] = {
        ui_tr(TABLETOP_UNDO), ui_tr(TABLETOP_TABLE), ui_tr(TABLETOP_NAMES),
        ui_tr(TABLETOP_NEW_MATCH),
    };
    static void (*const actions[])(void) = {
        undo, darts_table_open, change_names, start_new_match,
    };
    int chosen = score_menu(ui_tr(TABLETOP_DARTS), entries,
                            ARRAYLEN(entries));

    if (chosen >= 0)
        actions[chosen]();
}

/* x2 or x3; chosen again, it is let go */
static void choose_times(int chosen)
{
    times = times == chosen ? 1 : chosen;
    if (!HAS_PAGES || on_second_page == (last_number > NUMBERS_A_PAGE))
        ui_set_focus(last_number);
}

static void turn_page(void)
{
    on_second_page = !on_second_page;
}

static void activate(int target)
{
    if (number_of(target)) {
        last_number = target;
        hit(DART(times, target));
        return;
    }
    switch (target) {
    case ID_MISS:
        hit(DART_MISS);
        break;
    case ID_DOUBLE_BULL:
        hit(DART(2, BULL));
        break;
    case ID_TWICE:
    case ID_THRICE:
        choose_times(target == ID_TWICE ? 2 : 3);
        break;
    case ID_PAGE:
        turn_page();
        break;
    case ID_UNDO:
        undo();
        break;
    case ID_NEXT_LEG:
        go_on();
        break;
    case ID_TABLE:
        darts_table_open();
        break;
    default:
        hit(aim.darts[target - ID_SLOTS]);
        break;
    }
}

static bool event(const struct ui_event *event)
{
    if (event->type == UI_KEY_MENU)
        open_menu();
    else if (event->type == UI_ACTIVATE)
        activate(event->target);
#if HAS_PAGES
    else if (ui_swipe(event))
        turn_page();
#endif
    else
        return false;
    work_out_aim();
    state_changed();
    return true;
}

void darts_play_open(void)
{
    static const struct ui_screen darts_screen = {
        .name = "darts", .enter = enter, .draw = draw, .event = event,
        .grid = true, .keep_awake = true,
    };

    times = 1;
    ui_push(&darts_screen);
    ui_set_focus(darts_leg_is_over(&state.darts) ? ID_NEXT_LEG : last_number);
}
