/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Pong between two players, two on one player, or against the computer */
#define TEXTS_FOR_btpong
#include "plugin.h"
#include "../multiplayer/mp_lobby.h"
#include "pong_model.h"
#include "plugintexts/bluetooth_english.h"

#define FRAMES_HZ       50
#define BAT_SEND_MS     50
#define SERVE_AFTER_MS  1200
#define BAT_SPEED       1100    /* with keys, units a second */
#define COMPUTER_SKILL  520

/* The first byte of a message; 16-bit numbers follow, low byte first */
enum { MESSAGE_BAT, MESSAGE_STRIKE, MESSAGE_MISSED };

static const int points_choices[] = { 5, 7, 11 };
static const int speed_choices[] = { 650, 900, 1250 };

static struct pong pong;
static long now, last_bat_sent, serve_at;
static int bat_sent;
static struct rect field;

/* The fingers on the bats */
#ifdef TOUCHSCREEN_POINTS
#define FINGERS TOUCHSCREEN_POINTS
#else
#define FINGERS 1
#endif
static struct finger
{
    bool down;
    int id;
    enum pong_side side;
    int grabbed;                /* the bat's centre less the finger's place */
} fingers[FINGERS];

static long clock_ms(void)
{
    return *rb->current_tick * (1000 / HZ);
}

/* Whether Up or Down can be held together with Left or Right. Where all four
 * are on one line, two of them read as a third one. */
static bool has_keys_for_two(void)
{
#if defined(HAVE_TOUCHSCREEN)
    return true;                        /* a finger each */
#elif defined(YP3_SL6801)               /* the YP3-S and -A: one line; the -V:
                                         * Down is on that of Left and Right */
    return rb->yp3_board() == YP3_BOARD_YP3;
#elif defined(YP4_SL6806) || defined(TS17_LARK) || \
    defined(M7_SL6806)                  /* two touch keys read as none */
    return false;
#else
    return true;
#endif
}

/* Two people on this player: the other bat is the upper one here */
static bool two_here(void)
{
    return mp_is_local() && !mp_against_computer();
}

/* ---- Messages ---- */

static void put16(uint8_t *to, int value)
{
    to[0] = value & 0xFF;
    to[1] = value >> 8 & 0xFF;
}

static int get16(const uint8_t *from)
{
    return (int16_t)(from[0] | from[1] << 8);
}

static void send_strike(void)
{
    uint8_t message[7] = { MESSAGE_STRIKE };

    if (mp_is_local())
        return;
    put16(message + 1, pong.strike.x);
    put16(message + 3, pong.strike.drift);
    put16(message + 5, pong.strike.speed);
    mp_send(message, sizeof(message));
}

static void send_bat(void)
{
    uint8_t message[3] = { MESSAGE_BAT };

    if (mp_is_local() || pong.bat[PONG_ME] == bat_sent
        || now - last_bat_sent < BAT_SEND_MS)
        return;
    put16(message + 1, pong.bat[PONG_ME]);
    if (mp_send_latest(message, sizeof(message)))
    {
        bat_sent = pong.bat[PONG_ME];
        last_bat_sent = now;
    }
}

/* ---- Play ---- */

static void show_result(void)
{
    bool won = pong.score[PONG_ME] > pong.score[PONG_THEM];
    char mine[8], theirs[8];

    rb->snprintf(mine, sizeof(mine), "%d", pong.score[PONG_ME]);
    rb->snprintf(theirs, sizeof(theirs), "%d", pong.score[PONG_THEM]);
    if (two_here())
        mp_show_result(won ? BT_PONG_LOWER_WON : BT_PONG_UPPER_WON, BT_POINTS,
                       mine, theirs);
    else
        mp_show_result(won ? BT_YOU_WON : BT_YOU_LOST, BT_POINTS, mine,
                       theirs);
}

static void after_point(void)
{
    serve_at = now + SERVE_AFTER_MS;
    ui_log("pong: %d to %d", pong.score[PONG_ME], pong.score[PONG_THEM]);
    ui_redraw();
    if (pong_is_over(&pong))
        show_result();
}

static void pong_begin(void)
{
    now = clock_ms();
    pong_start(&pong, mp_moves_first(), points_choices[mp_chosen(0)],
               speed_choices[mp_chosen(1)]);
    serve_at = now + SERVE_AFTER_MS;
    bat_sent = -1;
    rb->memset(fingers, 0, sizeof(fingers));
    rb->srand(*rb->current_tick);
    if (!UI_TOUCH)                      /* the arrows are taken */
        ui_toast(ui_tr(BT_HOLD_CENTRE));
}

static void pong_message(const uint8_t *data, int size)
{
    now = clock_ms();
    if (size == 3 && data[0] == MESSAGE_BAT)
        pong_move_bat(&pong, PONG_THEM, PONG_WIDTH - get16(data + 1));
    else if (size == 7 && data[0] == MESSAGE_STRIKE)
    {
        struct pong_strike strike = {
            .x = get16(data + 1), .drift = get16(data + 3),
            .speed = get16(data + 5),
        };
        pong_they_struck(&pong, strike, now, mp_round_trip() / 2);
    }
    else if (size == 1 && data[0] == MESSAGE_MISSED)
    {
        pong_point_lost(&pong, PONG_THEM);
        after_point();
    }
}

static void pong_resumed(long ticks)
{
    long ms = ticks * (1000 / HZ);

#ifdef HAVE_KEYLOCK_SCREEN_OFF
    now += ms;
#endif
    pong.struck_at += ms;
    serve_at += ms;
}

static void missed(enum pong_side side)
{
    static const uint8_t message = MESSAGE_MISSED;

    if (!mp_is_local())
        mp_send(&message, 1);
    pong_point_lost(&pong, side);
    after_point();
}

/* ---- Drawing ---- */

/* The field as large as fits, in the shape the rules have */
static struct rect fit_field(struct rect area)
{
    int width = MIN(area.w, area.h * PONG_WIDTH / PONG_LENGTH);

    return rect_centered(area, width, width * PONG_LENGTH / PONG_WIDTH);
}

/* Units of the field to sixteenths of a pixel */
static int scaled(int units)
{
    return units * UI_SUBPIXELS(field.w) / PONG_WIDTH;
}

static struct rect bat_rect(enum pong_side side)
{
    int thickness = MAX(field.h / 40, 3);
    int width = field.w * PONG_BAT / PONG_WIDTH;
    int line = field.h * PONG_BAT_LINE / PONG_LENGTH;
    int x = field.x + field.w * pong.bat[side] / PONG_WIDTH - width / 2;
    int y = side == PONG_ME ? rect_bottom(field) - line
                            : field.y + line - thickness;

    return (struct rect) { x, y, width, thickness };
}

static struct rect ball_rect(void)
{
    int x, y, radius = field.w * PONG_BALL / PONG_WIDTH + 2;

    pong_ball(&pong, now, &x, &y);
    return (struct rect) { field.x + field.w * x / PONG_WIDTH - radius,
                           field.y + field.w * y / PONG_WIDTH - radius,
                           2 * radius, 2 * radius };
}

/* The ball and the bats */
enum { MOVING = 3 };
static struct rect drawn[MOVING];

static void moving_rects(struct rect *rects)
{
    rects[0] = ball_rect();
    rects[1] = bat_rect(PONG_ME);
    rects[2] = bat_rect(PONG_THEM);
}

static void draw_score(enum pong_side side)
{
    struct rect half = field;
    char digits[4];

    half.h = field.h / 2;
    if (side == PONG_ME)
        half.y += half.h;
    rb->snprintf(digits, sizeof(digits), "%d", pong.score[side]);
    ui_digits(rect_centered(half, field.w / 2, field.h / 6), digits,
              ui_colors.outline, UI_CENTER);
}

static void draw_net(void)
{
    const int dashes = 11;
    int dash = field.w / (2 * dashes - 1);

    for (int i = 0; i < dashes; i++)
        ui_fill((struct rect) { field.x + 2 * i * dash, rect_mid_y(field) - 1,
                                dash, 2 }, ui_colors.outline);
}

static void play_draw(void)
{
    struct rect area = ui_screen_area();
    int x, y;

    if (ui_corner_rows())
        rect_cut_top(&area, ui_corner_rows());
    field = fit_field(area);
    ui_fill_round(field, ui_metrics.radius, ui_colors.surface);
    draw_net();
    draw_score(PONG_ME);
    draw_score(PONG_THEM);
    ui_fill_round(bat_rect(PONG_THEM), 2, ui_colors.text);
    ui_fill_round(bat_rect(PONG_ME), 2, ui_colors.accent);
    moving_rects(drawn);
    pong_ball(&pong, now, &x, &y);
    ui_circle_sub(UI_SUBPIXELS(field.x) + scaled(x),
                  UI_SUBPIXELS(field.y) + scaled(y), scaled(PONG_BALL),
                  ui_colors.text, 255);
}

/* ---- Moving ---- */

#ifdef HAVE_PAD_BUTTONS
#define PAD_KEY(name)   BUTTON_PAD_##name
#else
#define PAD_KEY(name)   0
#endif
#ifdef BUTTON_LEFT
#define KEYS_LEFT   (BUTTON_LEFT | PAD_KEY(LEFT))
#define KEYS_RIGHT  (BUTTON_RIGHT | PAD_KEY(RIGHT))
#else
#define KEYS_LEFT   PAD_KEY(LEFT)
#define KEYS_RIGHT  PAD_KEY(RIGHT)
#endif
#ifdef BUTTON_UP
#define KEYS_UP     (BUTTON_UP | PAD_KEY(UP))
#define KEYS_DOWN   (BUTTON_DOWN | PAD_KEY(DOWN))
#else
#define KEYS_UP     PAD_KEY(UP)
#define KEYS_DOWN   PAD_KEY(DOWN)
#endif

static void move_by_keys(enum pong_side side, int left, int right,
                         int elapsed_ms)
{
    int buttons = rb->button_status();
    int direction = !!(buttons & right) - !!(buttons & left);

    if (direction != 0)
        pong_move_bat(&pong, side, pong.bat[side]
                      + direction * BAT_SPEED * elapsed_ms / 1000);
}

static int finger_place(int x)
{
    return (x - field.x) * PONG_WIDTH / MAX(field.w, 1);
}

static bool is_held(enum pong_side side)
{
    for (int i = 0; i < FINGERS; i++)
        if (fingers[i].down && fingers[i].side == side)
            return true;
    return false;
}

/* The bat stays under the finger however it was taken */
static void put_finger(int id, int x, int y)
{
    enum pong_side side = two_here() && y < rect_mid_y(field)
                          ? PONG_THEM : PONG_ME;
    struct finger *unused = NULL;

    for (int i = 0; i < FINGERS; i++)
    {
        struct finger *finger = &fingers[i];

        /* a part that sees one finger may go from one player's to the other's
         * without a break */
        if (finger->down && finger->id == id && finger->side != side)
            finger->down = false;
        if (!finger->down)
            unused = finger;
        else if (finger->id == id)
        {
            pong_move_bat(&pong, finger->side,
                          finger_place(x) + finger->grabbed);
            return;
        }
    }
    if (unused && !is_held(side))
        *unused = (struct finger) {
            .down = true, .id = id, .side = side,
            .grabbed = pong.bat[side] - finger_place(x),
        };
}

#ifdef TOUCHSCREEN_POINTS
static bool is_among(const struct touch_point *points, int count, int id)
{
    for (int i = 0; i < count; i++)
        if (points[i].id == id)
            return true;
    return false;
}

/* The events are about one finger only */
static void read_fingers(void)
{
    struct touch_point points[FINGERS];
    int count = rb->touchscreen_read_points(points, FINGERS);

    for (int i = 0; i < FINGERS; i++)
        if (!is_among(points, count, fingers[i].id))
            fingers[i].down = false;
    for (int i = 0; i < count; i++)
        put_finger(points[i].id, points[i].x, points[i].y);
}
#endif

/* What moves is drawn again where it was drawn last and where it is now */
static void redraw_moved(void)
{
    struct rect present[MOVING];

    moving_rects(present);
    for (int i = 0; i < MOVING; i++)
    {
        if (rb->memcmp(&drawn[i], &present[i], sizeof(present[i])) == 0)
            continue;
        ui_redraw_rect(drawn[i]);
        ui_redraw_rect(present[i]);
    }
}

static void play_tick(void)
{
    long previous = now;
    enum pong_result happened;

    now = clock_ms();
#ifdef TOUCHSCREEN_POINTS
    read_fingers();
#endif
    move_by_keys(PONG_ME, KEYS_LEFT, KEYS_RIGHT, now - previous);
    if (two_here())
        move_by_keys(PONG_THEM, KEYS_UP, KEYS_DOWN, now - previous);
    else if (mp_is_local())
        pong_move_computer(&pong, now, now - previous, COMPUTER_SKILL);
    send_bat();
    if (mp_is_local() && pong_update(&pong, PONG_THEM, now) == PONG_MISSED)
    {
        missed(PONG_THEM);
        return;
    }
    if (!pong.flying && now - serve_at >= 0
        && (pong.server == PONG_ME || mp_is_local()))
    {
        pong_serve(&pong, now, rb->rand());
        send_strike();
    }
    happened = pong_update(&pong, PONG_ME, now);
    if (happened == PONG_HIT)
        send_strike();
    else if (happened == PONG_MISSED)
    {
        missed(PONG_ME);
        return;
    }
    redraw_moved();
}

static bool play_event(const struct ui_event *event)
{
    switch (event->type)
    {
#ifndef TOUCHSCREEN_POINTS
    case UI_TOUCH_DOWN:
        fingers[0].down = false;
        /* fallthrough */
    case UI_TOUCH_DRAG:
        put_finger(0, event->x, event->y);
        break;
#else
    case UI_TOUCH_DOWN:         /* play_tick() reads the fingers and keys */
    case UI_TOUCH_DRAG:
#endif
    case UI_TOUCH_UP:
    case UI_TOUCH_TAP:
    case UI_KEY_LEFT:
    case UI_KEY_RIGHT:
    case UI_KEY_UP:
    case UI_KEY_DOWN:
        break;
    case UI_KEY_BACK:
    case UI_KEY_MENU:
    case UI_KEY_SELECT_LONG:
        mp_ask_to_leave();
        return true;
    default:
        return false;
    }
    redraw_moved();
    return true;
}

static bool play_owns_drag(int x, int y)
{
    return y > rect_mid_y(field) || (two_here() && x >= UI_BACK_EDGE);
}

static const struct ui_screen play_screen = {
    .name = "play", .draw = play_draw, .event = play_event,
    .owns_drag = play_owns_drag, .tick = play_tick, .tick_hz = FRAMES_HZ,
    .keep_awake = true, .diagonals = true, .game_keys = true,
    UI_PAUSES_LOCKED(mp_is_local, pong_resumed)
};

enum plugin_status plugin_start(const void *parameter)
{
    static const char *const points[] = { "5", "7", "11" };
    static const ui_text_id speeds[] = { BT_SLOW, BT_NORMAL, BT_FAST };
    static const struct mp_game_option options[] = {
        { .label = BT_PONG_POINTS, .signs = points, .count = ARRAYLEN(points),
          .initial = 1 },
        { .label = BT_SPEED, .choices = speeds, .count = ARRAYLEN(speeds),
          .initial = 1 },
    };
    bool for_two = has_keys_for_two();
    const struct mp_game game = {
        .id = "pong", .version = 1, .texts = &bluetooth_texts,
        .title = BT_PONG, .help = BT_PONG_HELP,
        /* by touch it is what to do on a part that sees one finger: that one
         * follows the finger that came first */
        .help_part = (UI_TOUCH ? FINGERS == 1 : for_two) ? BT_PONG_HELP_TWO
                                                         : 0,
        .options = options, .option_count = ARRAYLEN(options),
        .play = &play_screen, .start = pong_begin, .message = pong_message,
        .resumed = pong_resumed,
        .local_label = for_two ? BT_TWO_HERE : 0,
        .computer_label = BT_PLAY_COMPUTER,
    };

    (void)parameter;
    return mp_run(&game);
}
