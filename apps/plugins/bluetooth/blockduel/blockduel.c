/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Rockblox for two: both get the same pieces, and lines cleared together come
 * up from below in the other's well. The rules are in well.c. */
#define TEXTS_FOR_blockduel
#include "plugin.h"
#include "../multiplayer/mp_lobby.h"
#include "block_draw.h"
#include "well.h"
#include "plugintexts/bluetooth_english.h"

#define TICK_HZ         50
#define FASTER_TICKS    (30 * HZ)       /* a level every so often, for both */
#define LEVEL_MAX       15

enum { ID_LEAVE = 1 };

/* The first byte of a message */
enum
{
    MESSAGE_WELL,               /* WELL_PACKED bytes, soon out of date */
    MESSAGE_ATTACK,             /* lines */
    MESSAGE_FULL,               /* mine is: I lost, unless you did too */
    MESSAGE_WON,                /* the answer: mine is not */
};

static struct well mine, computers;
static uint8_t their_well[WELL_PACKED];
static bool show_well;                  /* the last landing's is to be sent */
static long begun, fall_at, computer_at;
static bool over;                       /* waits for their word, or shown */
static struct { int columns, rows; } finger;

static struct rect well_at, side_at;
static int block;                       /* a square's side */

/* ---- The course of the game ---- */

static int level(void)
{
    return MIN(1 + (*rb->current_tick - begun) / FASTER_TICKS, LEVEL_MAX);
}

/* Rockblox's speeds */
static int fall_ticks(void)
{
    return 5 * HZ / (level() + 9);
}

static void show_end(int headline)
{
    char lines[8];

    rb->snprintf(lines, sizeof(lines), "%d", mine.lines);
    mp_show_result(headline, BT_DUEL_CLEARED, lines, NULL);
}

static void attack_them(int lines)
{
    uint8_t message[2] = { MESSAGE_ATTACK, lines };

    if (lines == 0)
        return;
    if (mp_is_local())
        well_threaten(&computers, lines);
    else
        mp_send(message, sizeof(message));
}

static void i_am_full(void)
{
    static const uint8_t message = MESSAGE_FULL;

    over = true;
    if (mp_is_local())
        show_end(BT_YOU_LOST);
    else
        mp_send(&message, 1);
}

static void land(void)
{
    struct landing landing = well_land(&mine);

    attack_them(landing.attack);
    show_well = true;
    fall_at = *rb->current_tick + fall_ticks();
    ui_redraw();
    if (mine.full)
        i_am_full();
}

static void fall(void)
{
    fall_at = *rb->current_tick + fall_ticks();
    if (!well_move(&mine, 0, 1))
        land();
    else
        ui_redraw_rect(well_at);
}

static void drop(void)
{
    mine.piece = well_resting(&mine);
    land();
}

static void send_well(void)
{
    uint8_t message[1 + WELL_PACKED] = { MESSAGE_WELL };

    well_pack(&mine, message + 1);
    if (mp_is_local() || mp_send_latest(message, sizeof(message)))
        show_well = false;
}

/* A piece at a time, as fast as its level says */
static void computer_plays(void)
{
    static const int piece_ticks[] = { 3 * HZ, 7 * HZ / 4, HZ };
    struct landing landing;

    if (*rb->current_tick - computer_at < 0)
        return;
    computer_at = *rb->current_tick + piece_ticks[mp_chosen(0)];
    computers.piece = well_best_place(&computers);
    computers.piece = well_resting(&computers);
    landing = well_land(&computers);
    well_threaten(&mine, landing.attack);
    well_pack(&computers, their_well);
    ui_redraw();
    if (computers.full)
    {
        over = true;
        show_end(BT_YOU_WON);
    }
}

static void duel_message(const uint8_t *data, int size)
{
    static const uint8_t won = MESSAGE_WON;

    if (size == 1 + WELL_PACKED && data[0] == MESSAGE_WELL)
        rb->memcpy(their_well, data + 1, WELL_PACKED);
    else if (size == 2 && data[0] == MESSAGE_ATTACK)
        well_threaten(&mine, data[1]);
    else if (size == 1 && data[0] == MESSAGE_WON && over)
        show_end(BT_YOU_LOST);
    else if (size == 1 && data[0] == MESSAGE_FULL)
    {
        if (!over)
            mp_send(&won, 1);
        show_end(over ? BT_DRAW : BT_YOU_WON);
        over = true;
    }
    ui_redraw();
}

static void duel_begin(void)
{
    well_start(&mine, mp_seed());
    if (mp_is_local())
        well_start(&mine, *rb->current_tick);
    computers = mine;
    rb->memset(their_well, 0, sizeof(their_well));
    begun = *rb->current_tick;
    fall_at = begun + fall_ticks();
    computer_at = begun + HZ;
    over = show_well = false;
    if (!UI_TOUCH)                      /* the arrows are taken */
        ui_toast(ui_tr(BT_HOLD_CENTRE));
}

static void duel_resumed(long ticks)
{
    begun += ticks;
    fall_at += ticks;
#ifdef HAVE_KEYLOCK_SCREEN_OFF
    computer_at += ticks;
#endif
}

static void duel_tick(void)
{
    if (over)
        return;
    if (show_well)
        send_well();
    if (*rb->current_tick - fall_at >= 0)
        fall();
    if (mp_is_local() && !over)
        computer_plays();
}

/* ---- Drawing ---- */

static void lay_out(void)
{
    struct rect area = ui_screen_area();

    /* the whole height between rounded corners: there is no title */
    rect_cut_top(&area, ui_corner_rows());
    block = MIN(area.h / WELL_HEIGHT, area.w * 5 / 8 / WELL_WIDTH);
    well_at = rect_cut_left(&area, block * WELL_WIDTH);
    well_at = rect_centered(well_at, well_at.w, block * WELL_HEIGHT);
    rect_cut_left(&area, ui_metrics.gap * 2);
    side_at = area;
}

static void draw_squares(void)
{
    for (int i = 0; i < WELL_WIDTH * WELL_HEIGHT; i++)
    {
        int x = i % WELL_WIDTH, y = i / WELL_WIDTH;
        struct rect square = { well_at.x + x * block, well_at.y + y * block,
                               block, block };
        if (mine.squares[y][x] != WELL_EMPTY && ui_visible(square))
            draw_block(square, mine.squares[y][x], false);
    }
}

/* What will come from below, as a bar beside the well */
static void draw_threat(void)
{
    int height = mine.threat * block;

    ui_fill((struct rect) { rect_right(well_at) + 1,
                            rect_bottom(well_at) - height,
                            MAX(ui_metrics.gap / 2, 2), height },
            ui_colors.negative);
}

static void draw_side(struct rect r)
{
    const char *name = mp_is_local() ? ui_tr(BT_COMPUTER) : mp_other_name();
    char lines[16];

    if (UI_TOUCH)
    {
        ui_icon_button(rect_cut_top(&r, ui_metrics.button), UI_ICON_CLOSE,
                       UI_SECONDARY, ID_LEAVE);
        rect_cut_top(&r, ui_metrics.gap);
    }
    ui_text(rect_cut_top(&r, ui_metrics.text), ui_tr(BT_DUEL_NEXT),
            ui_colors.text_dim, UI_CENTER);
    draw_preview(rect_cut_top(&r, block * 3), mine.next, block);
    rb->snprintf(lines, sizeof(lines), "%d", mine.lines);
    ui_text(rect_cut_top(&r, ui_metrics.text), ui_tr(BT_DUEL_LINES),
            ui_colors.text_dim, UI_CENTER);
    ui_text(rect_cut_top(&r, ui_metrics.text), lines, ui_colors.text,
            UI_CENTER);
    if (ui_text_width(name) > r.w && mp_is_local())
        name = "CPU";
    ui_text(rect_cut_bottom(&r, ui_metrics.text), name, ui_colors.text_dim,
            UI_CENTER);
    draw_small_well(r, their_well);
}

static void duel_draw(void)
{
    struct piece resting;

    lay_out();
    ui_fill(well_at, ui_colors.surface);
    ui_outline_round(rect_inset(well_at, -1, -1), 1, 1, ui_colors.outline);
    draw_squares();
    if (!mine.full)
    {
        resting = well_resting(&mine);
        draw_piece(&resting, well_at.x, well_at.y, block, true);
        draw_piece(&mine.piece, well_at.x, well_at.y, block, false);
    }
    draw_threat();
    if (ui_visible(side_at))
        draw_side(side_at);
}

/* ---- Keys and touch ---- */

/* Slide sideways to move, down to hurry, tap to turn, flick down to drop */
static bool finger_event(const struct ui_event *event)
{
    int columns, rows;

    switch (event->type)
    {
    case UI_TOUCH_DOWN:
        finger.columns = finger.rows = 0;
        return event->target != ID_LEAVE;
    case UI_TOUCH_DRAG:
        columns = (event->x - event->start_x) / block;
        rows = (event->y - event->start_y) / block;
        for (; finger.columns < columns; finger.columns++)
            well_move(&mine, 1, 0);
        for (; finger.columns > columns; finger.columns--)
            well_move(&mine, -1, 0);
        for (; finger.rows < rows; finger.rows++)
            well_move(&mine, 0, 1);
        break;
    case UI_TOUCH_UP:
        if (event->velocity_y > 40 * block
            && event->velocity_y > 2 * abs(event->velocity_x))
            drop();
        return true;
    case UI_TOUCH_TAP:
        well_turn(&mine);
        break;
    default:
        return false;
    }
    ui_redraw_rect(well_at);
    return true;
}

static bool key_event(const struct ui_event *event)
{
    switch (event->type)
    {
    case UI_KEY_LEFT:
        well_move(&mine, -1, 0);
        break;
    case UI_KEY_RIGHT:
        well_move(&mine, 1, 0);
        break;
    case UI_KEY_UP:
        if (event->repeat == 0)
            well_turn(&mine);
        break;
    case UI_KEY_B:
        well_turn(&mine);
        break;
    case UI_KEY_DOWN:
        well_move(&mine, 0, 1);
        break;
    case UI_KEY_SELECT:
    case UI_KEY_A:
        drop();
        break;
    default:
        return false;
    }
    ui_redraw_rect(well_at);
    return true;
}

static bool duel_event(const struct ui_event *event)
{
    if (event->type == UI_KEY_BACK || event->type == UI_KEY_MENU
        || event->type == UI_KEY_SELECT_LONG
        || (event->type == UI_ACTIVATE && event->target == ID_LEAVE))
    {
        mp_ask_to_leave();
        return true;
    }
    return over || key_event(event) || finger_event(event);
}

static bool duel_owns_drag(int x, int y)
{
    (void)x;
    (void)y;
    return true;
}

static const struct ui_screen duel_screen = {
    .name = "duel", .draw = duel_draw, .event = duel_event,
    .owns_drag = duel_owns_drag, .tick = duel_tick, .tick_hz = TICK_HZ,
    .keep_awake = true, .diagonals = true, .game_keys = true,
    UI_PAUSES_LOCKED(mp_is_local, duel_resumed)
};

#if CONFIG_KEYPAD == YP3_PAD && defined(BUTTON_BACK)     /* YP4, M7 */
#define KEYS_THAT_TURN_AND_DROP BT_DUEL_KEYS_AB
#else
#define KEYS_THAT_TURN_AND_DROP BT_DUEL_KEYS
#endif

enum plugin_status plugin_start(const void *parameter)
{
    static const ui_text_id computers_speeds[] = { BT_EASY, BT_MEDIUM, BT_HARD };
    static const struct mp_game_option options[] = {
        { .label = BT_COMPUTER, .choices = computers_speeds,
          .count = ARRAYLEN(computers_speeds), .computer_only = true },
    };
    static const struct mp_game game = {
        .id = "blockduel", .version = 1, .texts = &bluetooth_texts,
        .title = BT_DUEL, .help = BT_DUEL_HELP,
        .help_part = KEYS_THAT_TURN_AND_DROP, .about = BT_DUEL_ABOUT,
        .options = options, .option_count = ARRAYLEN(options),
        .play = &duel_screen, .start = duel_begin, .message = duel_message,
        .resumed = duel_resumed, .computer_label = BT_PLAY_COMPUTER,
    };

    (void)parameter;
    return mp_run(&game);
}
