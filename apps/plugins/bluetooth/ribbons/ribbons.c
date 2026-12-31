/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ribbons: two of them grow over the field, and who runs into something loses
 * the round. The rules and how both sides stay in step are in field.h. */
#define TEXTS_FOR_ribbons
#include "plugin.h"
#include "../multiplayer/mp_lobby.h"
#include "field.h"
#include "plugintexts/bluetooth_english.h"

#define TICK_HZ         50
#define READY_TICKS     (HZ * 3 / 2)    /* before a round starts */
#define SHOW_TICKS      (HZ * 3 / 2)    /* how it ended */
#define WANTED_MAX      2               /* turns pressed ahead of a step */

enum { ID_LEAVE = 1 };

/* The first byte of a message */
enum
{
    MESSAGE_ROUND,              /* from the host: the next one begins */
    MESSAGE_TURN,               /* x, y, direction, step (2 bytes) */
    MESSAGE_CRASH,              /* I have */
    MESSAGE_ALIVE,              /* the answer, if I have not */
};
#define TURN_SIZE 6

static const int points_choices[] = { 3, 5, 9 };
static const int step_ms_choices[] = { 125, 90, 65 };

static enum { READY, GROWING, CRASHED, SHOWING } phase;
static struct field field;
static int score[2];
static enum { NOBODY, I_DID, THEY_DID } winner;     /* of the last round */
static long next_at;                    /* of what `phase` waits for */
static long step_at_ms;
static enum direction wanted[WANTED_MAX];
static int wanted_count;
static struct { int x, y; } finger;

static struct rect field_at, score_at;
static int cell;                        /* its side in pixels */

static long now_ms(void)
{
    return *rb->current_tick * (1000 / HZ);
}

/* ---- Rounds ---- */

static void begin_round(void)
{
    field_start(&field);
    wanted_count = 0;
    phase = READY;
    next_at = *rb->current_tick + READY_TICKS;
    ui_redraw();
}

static void show_match_result(void)
{
    bool won = score[MINE] > score[THEIRS];
    char mine[8], theirs[8];

    rb->snprintf(mine, sizeof(mine), "%d", score[MINE]);
    rb->snprintf(theirs, sizeof(theirs), "%d", score[THEIRS]);
    mp_show_result(won ? BT_YOU_WON : BT_YOU_LOST, BT_POINTS, mine, theirs);
}

static void end_round(int round_winner)
{
    winner = round_winner;
    if (winner == I_DID)
        score[MINE]++;
    else if (winner == THEY_DID)
        score[THEIRS]++;
    phase = SHOWING;
    next_at = *rb->current_tick + SHOW_TICKS;
    ui_redraw();
}

static void after_round(void)
{
    static const uint8_t message = MESSAGE_ROUND;

    if (MAX(score[MINE], score[THEIRS]) >= points_choices[mp_chosen(0)])
        show_match_result();
    else if (mp_is_local() || mp_is_host())
    {
        if (!mp_is_local())
            mp_send(&message, 1);
        begin_round();
    }
}

static void i_crash(void)
{
    static const uint8_t message = MESSAGE_CRASH;

    phase = CRASHED;                    /* until they say how they are */
    mp_send(&message, 1);
    ui_redraw();
}

/* ---- Growing ---- */

static void send_turn(void)
{
    const struct turn *turn = &field.last[MINE];
    uint8_t message[TURN_SIZE] = {
        MESSAGE_TURN, turn->x, turn->y, turn->direction, turn->step & 0xFF,
        turn->step >> 8,
    };

    if (!mp_is_local())
        mp_send(message, sizeof(message));
}

static void take_wanted_turn(void)
{
    if (wanted_count == 0)
        return;
    if (field_turn(&field, MINE, wanted[0]))
        send_turn();
    wanted[0] = wanted[1];
    wanted_count--;
}

/* How old what I see of the other ribbon may be, in steps */
static int unsure_steps(void)
{
    return mp_is_local() ? 0
         : mp_round_trip() / 2 / step_ms_choices[mp_chosen(1)] + 1;
}

static struct rect cell_rect(int x, int y)
{
    return (struct rect) { field_at.x + x * cell, field_at.y + y * cell,
                           cell, cell };
}

/* The head has a rim that reaches into its neighbours */
static void redraw_head(enum side side)
{
    int x, y;

    field_head(&field, side, &x, &y);
    ui_redraw_rect(rect_inset(cell_rect(x, y), -cell, -cell));
}

static void check_local_crashes(void)
{
    bool i_did = field_crashed(&field, MINE, 0);
    bool they_did = field_crashed(&field, THEIRS, 0);

    if (i_did || they_did)
        end_round(i_did && they_did ? NOBODY : i_did ? THEY_DID : I_DID);
}

static void grow(void)
{
    take_wanted_turn();
    if (mp_is_local())
        field_turn(&field, THEIRS, field_computers_way(&field, rb->rand));
    redraw_head(MINE);
    redraw_head(THEIRS);
    field_advance(&field);
    redraw_head(MINE);
    redraw_head(THEIRS);
    if (mp_is_local())
        check_local_crashes();
    else if (field_crashed(&field, MINE, unsure_steps()))
        i_crash();
}

static void ribbons_tick(void)
{
    if (phase == GROWING && now_ms() - step_at_ms >= 0)
    {
        step_at_ms += step_ms_choices[mp_chosen(1)];
        grow();
    }
    else if (phase == READY && *rb->current_tick - next_at >= 0)
    {
        phase = GROWING;
        step_at_ms = now_ms();
        ui_redraw();
    }
    else if (phase == SHOWING && *rb->current_tick - next_at >= 0)
    {
        next_at += 100 * HZ;            /* once; a guest waits for the host */
        after_round();
    }
}

/* ---- Messages ---- */

static void take_crash(void)
{
    static const uint8_t alive = MESSAGE_ALIVE;

    if (phase == CRASHED)               /* both, and both know now */
        end_round(NOBODY);
    else if (phase == GROWING)
    {
        mp_send(&alive, 1);
        end_round(I_DID);
    }
}

static void ribbons_message(const uint8_t *data, int size)
{
    if (size == TURN_SIZE && data[0] == MESSAGE_TURN)
    {
        struct turn turn = { .x = data[1], .y = data[2],
                             .direction = data[3] % 4,
                             .step = data[4] | data[5] << 8 };
        if (field_take_turn(&field, turn))
            ui_redraw_rect(field_at);
        return;
    }
    if (size != 1)
        return;
    if (data[0] == MESSAGE_ROUND)
    {
        /* I may still be looking at the last one: the end comes first */
        if (MAX(score[MINE], score[THEIRS]) < points_choices[mp_chosen(0)])
            begin_round();
    }
    else if (data[0] == MESSAGE_CRASH)
        take_crash();
    else if (data[0] == MESSAGE_ALIVE && phase == CRASHED)
        end_round(THEY_DID);
}

static void ribbons_begin(void)
{
    rb->srand(*rb->current_tick);
    score[MINE] = score[THEIRS] = 0;
    winner = NOBODY;
    begin_round();
    if (!UI_TOUCH)                      /* the arrows are taken */
        ui_toast(ui_tr(BT_HOLD_CENTRE));
}

static void ribbons_resumed(long ticks)
{
    next_at += ticks;
    step_at_ms += ticks * (1000 / HZ);
}

/* ---- Drawing ---- */

static void lay_out(void)
{
    struct rect area = ui_screen_area();

    if (ui_corner_rows())
        rect_cut_top(&area, ui_corner_rows());
    score_at = rect_cut_top(&area, UI_TOUCH ? ui_metrics.button
                                            : ui_metrics.text);
    cell = MIN(area.w / FIELD_WIDTH, area.h / FIELD_HEIGHT);
    field_at = rect_centered(area, cell * FIELD_WIDTH, cell * FIELD_HEIGHT);
}

static ui_color their_color(void)
{
    return ui_colors.negative;
}

/* Mine is solid, theirs has a darker thread, so that it isn't the colour
 * alone */
static void draw_cell(int x, int y)
{
    struct rect r = cell_rect(x, y);
    int what = field_cell(&field, x, y);

    if (what == CELL_MINE)
        ui_fill(r, ui_colors.accent);
    else if (what == CELL_THEIRS)
        ui_fill(r, (x + y) % 2 ? their_color()
                               : ui_mix(their_color(), 0x000000, 45));
}

static void draw_head(enum side side)
{
    int x, y;

    field_head(&field, side, &x, &y);
    x = MIN(MAX(x, 0), FIELD_WIDTH - 1);
    y = MIN(MAX(y, 0), FIELD_HEIGHT - 1);
    struct rect r = cell_rect(x, y);
    ui_circle(rect_mid_x(r), rect_mid_y(r), cell * 3 / 4 + 1, ui_colors.text);
}

static void draw_score(void)
{
    struct rect r = score_at;
    char mine[40], theirs[64];

    if (UI_TOUCH)
        ui_icon_button(rect_cut_left(&r, r.h), UI_ICON_CLOSE, UI_SECONDARY,
                       ID_LEAVE);
    rb->snprintf(mine, sizeof(mine), ui_tr(BT_RIBBONS_YOU), score[MINE]);
    rb->snprintf(theirs, sizeof(theirs), "%s %d",
                 mp_is_local() ? ui_tr(BT_COMPUTER) : mp_other_name(),
                 score[THEIRS]);
    rect_cut_left(&r, ui_metrics.gap);
    if (ui_has_large_font())
    {
        ui_text_pair(r, mine, ui_colors.accent, theirs, their_color());
        return;
    }
    ui_text(rect_cut_left(&r, ui_text_width(mine) + ui_metrics.gap), mine,
            ui_colors.accent, UI_LEFT);
    ui_text(r, theirs, their_color(), UI_RIGHT);
}

static const char *announcement(void)
{
    if (phase == READY)
        return ui_tr(BT_RIBBONS_READY);
    if (phase != SHOWING)
        return NULL;
    return ui_tr(winner == I_DID ? BT_RIBBONS_YOURS
                 : winner == THEY_DID ? BT_RIBBONS_THEIRS : BT_RIBBONS_BOTH);
}

static void draw_announcement(void)
{
    const char *text = announcement();
    int width;

    if (!text)
        return;
    width = ui_text_width(text) + 4 * ui_metrics.gap;
    struct rect r = rect_centered(field_at, width, ui_metrics.text * 2);
    ui_fill_round(r, ui_metrics.radius, ui_colors.surface_high);
    ui_text(r, text, ui_colors.text, UI_CENTER);
}

static void ribbons_draw(void)
{
    lay_out();
    if (ui_visible(score_at))
        draw_score();
    ui_fill(field_at, ui_colors.surface);
    ui_outline_round(rect_inset(field_at, -1, -1), 1, 1, ui_colors.outline);
    for (int i = 0; i < FIELD_WIDTH * FIELD_HEIGHT; i++)
    {
        int x = i % FIELD_WIDTH, y = i / FIELD_WIDTH;
        if (ui_visible(cell_rect(x, y)))
            draw_cell(x, y);
    }
    draw_head(THEIRS);
    draw_head(MINE);
    draw_announcement();
}

/* ---- Keys and touch ---- */

static void want(enum direction direction)
{
    if (wanted_count < WANTED_MAX && phase == GROWING)
        wanted[wanted_count++] = direction;
}

/* A stroke in any direction turns; the finger may stay down for the next */
static void follow_finger(int x, int y)
{
    int dx = x - finger.x, dy = y - finger.y;

    if (MAX(abs(dx), abs(dy)) < ui_metrics.target / 3)
        return;
    if (abs(dx) > abs(dy))
        want(dx > 0 ? RIGHT : LEFT);
    else
        want(dy > 0 ? DOWN : UP);
    finger.x = x;
    finger.y = y;
}

static bool ribbons_event(const struct ui_event *event)
{
    switch (event->type)
    {
    case UI_KEY_UP:    if (!event->repeat) want(UP);    return true;
    case UI_KEY_RIGHT: if (!event->repeat) want(RIGHT); return true;
    case UI_KEY_DOWN:  if (!event->repeat) want(DOWN);  return true;
    case UI_KEY_LEFT:  if (!event->repeat) want(LEFT);  return true;
    case UI_TOUCH_DOWN:
        finger.x = event->x;
        finger.y = event->y;
        return event->target == 0;
    case UI_TOUCH_DRAG:
        follow_finger(event->x, event->y);
        return true;
    case UI_ACTIVATE:
    case UI_KEY_BACK:
    case UI_KEY_MENU:
    case UI_KEY_SELECT_LONG:
        mp_ask_to_leave();
        return true;
    case UI_KEY_SELECT:
        return true;
    default:
        return false;
    }
}

static bool ribbons_owns_drag(int x, int y)
{
    (void)x;
    (void)y;
    return true;
}

static const struct ui_screen ribbons_screen = {
    .name = "ribbons", .draw = ribbons_draw, .event = ribbons_event,
    .owns_drag = ribbons_owns_drag, .tick = ribbons_tick, .tick_hz = TICK_HZ,
    .keep_awake = true, .diagonals = true, .game_keys = true,
    UI_PAUSES_LOCKED(mp_is_local, ribbons_resumed)
};

enum plugin_status plugin_start(const void *parameter)
{
    static const char *const points[] = { "3", "5", "9" };
    static const ui_text_id speeds[] = { BT_SLOW, BT_NORMAL, BT_FAST };
    static const struct mp_game_option options[] = {
        { .label = BT_RIBBONS_ROUNDS, .signs = points,
          .count = ARRAYLEN(points), .initial = 1 },
        { .label = BT_SPEED, .choices = speeds, .count = ARRAYLEN(speeds),
          .initial = 1 },
    };
    static const struct mp_game game = {
        .id = "ribbons", .version = 1, .texts = &bluetooth_texts,
        .title = BT_RIBBONS, .help = BT_RIBBONS_HELP,
        .options = options, .option_count = ARRAYLEN(options),
        .play = &ribbons_screen, .start = ribbons_begin,
        .message = ribbons_message, .resumed = ribbons_resumed,
        .computer_label = BT_PLAY_COMPUTER,
    };

    (void)parameter;
    return mp_run(&game);
}
